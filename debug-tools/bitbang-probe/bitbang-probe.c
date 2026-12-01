// SPDX-License-Identifier: GPL-2.0
/*
 * GPIO bit-bang SPI probe for the Novatek NT36672A touch controller on
 * Xiaomi lime.  Drives the QUP2 pins (gpio6/gpio7/gpio71 + CS gpio80)
 * manually to find out whether the GENI controller or the IC protocol is
 * responsible for the broken xdata accesses.
 *
 * Order of bitbang-gpios: <candidate clk>, <candidate mosi>,
 *                         <candidate miso>, <chip-select>
 */
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/gpio/consumer.h>
#include <linux/delay.h>
#include <linux/kernel.h>
#include <linux/slab.h>

#define NUM_GPIO	4
#define CS_IDX		3

#define TRIM_ADDR	0x1F64Eu
#define TRIM_LEN	6
#define EVENT_ADDR	0x21C00u
#define REG_ADDR	0x3F10Du
#define SCRATCH_ADDR	0x2F000u

struct bbspi {
	struct device *dev;
	struct gpio_desc *g[NUM_GPIO];
};

static void dump_hex(const char *tag, const u8 *buf, int len)
{
	char line[192];
	int i, off = 0;

	off += scnprintf(line + off, sizeof(line) - off, "%s:", tag);
	for (i = 0; i < len && off < (int)sizeof(line) - 4; i++)
		off += scnprintf(line + off, sizeof(line) - off, " %02x", buf[i]);
	pr_info("BITBANG %s\n", line);
}

static int bb_delay_us = 3;
static const int clk_idx_now = 2;   /* gpio71 */
static const int mosi_idx_now = 1;  /* gpio7 */
static const int miso_idx_now = 0;  /* gpio6 */

static inline void cs_set(struct bbspi *s, int v)
{
	gpiod_set_value(s->g[CS_IDX], v);
}

static void bb_xfer(struct bbspi *s, int clk, int mosi, int miso,
		    const u8 *tx, u8 *rx, int nbytes, bool sample_rise)
{
	int i, b;
	u8 v;

	for (i = 0; i < nbytes; i++) {
		v = 0;
		for (b = 7; b >= 0; b--) {
			gpiod_set_value(s->g[mosi], (tx[i] >> b) & 1);
			if (bb_delay_us) udelay(bb_delay_us);
			gpiod_set_value(s->g[clk], 1);
			if (bb_delay_us) udelay(bb_delay_us);
			if (rx && sample_rise)
				v |= (gpiod_get_value(s->g[miso]) & 1) << b;
			if (bb_delay_us) udelay(bb_delay_us);
			gpiod_set_value(s->g[clk], 0);
			if (bb_delay_us) udelay(bb_delay_us);
			if (rx && !sample_rise)
				v |= (gpiod_get_value(s->g[miso]) & 1) << b;
		}
		if (rx)
			rx[i] = v;
	}
}

/* page select: 0xff, (addr >> 15) & 0xff, (addr >> 7) & 0xff */
static void bb_page_select(struct bbspi *s, int clk, int mosi, int miso,
			   u32 addr, bool rise)
{
	u8 p[3] = { 0xff, (addr >> 15) & 0xff, (addr >> 7) & 0xff };

	cs_set(s, 0);
	udelay(5);
	bb_xfer(s, clk, mosi, miso, p, NULL, 3, rise);
	cs_set(s, 1);
	udelay(5);
}

/* read payload bytes: transfer = payload + 2, payload starts at rx[2] */
static int bb_read(struct bbspi *s, int clk, int mosi, int miso, u32 addr,
		   u8 *out, int payload, bool rise)
{
	int n = payload + 2;
	u8 *tx, *rx;
	int ret = 0;

	tx = kzalloc(n, GFP_KERNEL);
	rx = kzalloc(n, GFP_KERNEL);
	if (!tx || !rx) {
		ret = -ENOMEM;
		goto out;
	}
	tx[0] = addr & 0x7f;

	bb_page_select(s, clk, mosi, miso, addr, rise);
	cs_set(s, 0);
	udelay(5);
	bb_xfer(s, clk, mosi, miso, tx, rx, n, rise);
	cs_set(s, 1);
	udelay(5);
	memcpy(out, rx + 2, payload);
out:
	kfree(tx);
	kfree(rx);
	return ret;
}

/* write payload: page select + transfer of [addr&0x7f|0x80, payload] */
static void bb_write(struct bbspi *s, int clk, int mosi, int miso, u32 addr,
		     const u8 *data, int payload, bool rise)
{
	u8 *frame;

	frame = kzalloc(payload + 1, GFP_KERNEL);
	if (!frame)
		return;
	frame[0] = (addr & 0x7f) | 0x80;
	memcpy(frame + 1, data, payload);

	bb_page_select(s, clk, mosi, miso, addr, rise);
	cs_set(s, 0);
	udelay(5);
	bb_xfer(s, clk, mosi, miso, frame, NULL, payload + 1, rise);
	cs_set(s, 1);
	udelay(5);
	kfree(frame);
}

static void set_pins(struct bbspi *s, int clk, int mosi, int miso)
{
	gpiod_direction_output(s->g[clk], 0);
	gpiod_direction_output(s->g[mosi], 0);
	gpiod_direction_input(s->g[miso]);
	udelay(20);
}

static const int perms[6][3] = {
	{ 0, 1, 2 }, { 0, 2, 1 }, { 1, 0, 2 },
	{ 1, 2, 0 }, { 2, 0, 1 }, { 2, 1, 0 },
};

static int nt_probe(struct platform_device *pdev)
{
	static const u8 trim_expect[TRIM_LEN] = { 0x0a, 0x00, 0x00, 0x72, 0x66, 0x03 };
	static const u8 pattern[16] = {
		0xa5, 0x5a, 0xc3, 0x3c, 0x11, 0x22, 0x33, 0x44,
		0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb, 0xcc,
	};
	struct bbspi *s;
	u8 rx[64];
	char tag[80];
	int i, rise, found = -1;
	bool found_rise = false;
	int ret, clk, mosi, miso;

	s = devm_kzalloc(&pdev->dev, sizeof(*s), GFP_KERNEL);
	if (!s)
		return -ENOMEM;
	s->dev = &pdev->dev;

	for (i = 0; i < NUM_GPIO; i++) {
		s->g[i] = devm_gpiod_get_index(&pdev->dev, "bitbang", i,
					       i == CS_IDX ? GPIOD_OUT_HIGH
							   : GPIOD_OUT_LOW);
		if (IS_ERR(s->g[i])) {
			pr_err("BITBANG: gpio %d: %ld\n", i, PTR_ERR(s->g[i]));
			return PTR_ERR(s->g[i]);
		}
	}
	pr_info("BITBANG: probe start (CS idx %d)\n", CS_IDX);
	cs_set(s, 1);
	udelay(50);

	for (i = 0; i < 6; i++) {
		clk = perms[i][0];
		mosi = perms[i][1];
		miso = perms[i][2];
		set_pins(s, clk, mosi, miso);
		for (rise = 1; rise >= 1; rise--) {
			udelay(100);
			memset(rx, 0, sizeof(rx));
			ret = bb_read(s, clk, mosi, miso, TRIM_ADDR, rx,
				      TRIM_LEN, rise);
			snprintf(tag, sizeof(tag), "trim p=%d(c%d m%d s%d) rise=%d ret=%d",
				 i, clk, mosi, miso, rise, ret);
			dump_hex(tag, rx, TRIM_LEN);
			if (!ret && !memcmp(rx, trim_expect, TRIM_LEN) && found < 0) {
				found = i;
				found_rise = rise;
			}
		}
	}

	if (found < 0) {
		/* try the other sampling edge on every permutation */
		for (i = 0; i < 6; i++) {
			clk = perms[i][0];
			mosi = perms[i][1];
			miso = perms[i][2];
			set_pins(s, clk, mosi, miso);
			udelay(100);
			memset(rx, 0, sizeof(rx));
			ret = bb_read(s, clk, mosi, miso, TRIM_ADDR, rx,
				      TRIM_LEN, false);
			snprintf(tag, sizeof(tag), "trim p=%d(c%d m%d s%d) rise=0 ret=%d",
				 i, clk, mosi, miso, ret);
			dump_hex(tag, rx, TRIM_LEN);
			if (!ret && !memcmp(rx, trim_expect, TRIM_LEN) && found < 0) {
				found = i;
				found_rise = false;
			}
		}
	}

	if (found < 0) {
		pr_err("BITBANG: no permutation produced a valid trim ID\n");
		return 0;
	}

	{
		struct { u8 pg[3]; u8 cmd; const char *name; } tests[] = {
			{ {0xff, 0x03, 0xec}, 0x4e, "trim A" },
			{ {0xff, 0xec, 0x03}, 0x4e, "trim B" },
			{ {0xff, 0x07, 0xe2}, 0x0d, "reg A" },
			{ {0xff, 0xe2, 0x07}, 0x0d, "reg B" },
			{ {0xff, 0x07, 0xe2}, 0x00, "reg cmd0" },
			{ {0xff, 0x07, 0xe2}, 0x8d, "reg cmdw" },
			{ {0xff, 0x01, 0xf6}, 0x4e, "trim C(16/8)" },
		};
		int ti, k;
		u8 tx[16], rxb[16];

		set_pins(s, clk_idx_now, mosi_idx_now, miso_idx_now);
		for (ti = 0; ti < (int)ARRAY_SIZE(tests); ti++) {
			char tag[64];

			for (k = 0; k < 8; k++) {
				/* page select via generic xfer with chosen bytes */
				cs_set(s, 0);
				udelay(10);
				bb_xfer(s, clk_idx_now, mosi_idx_now, miso_idx_now,
					tests[ti].pg, NULL, 3, true);
				cs_set(s, 1);
				udelay(10);
				memset(tx, 0, sizeof(tx));
				tx[0] = tests[ti].cmd;
				cs_set(s, 0);
				udelay(10);
				memset(rxb, 0xff, sizeof(rxb));
				bb_xfer(s, clk_idx_now, mosi_idx_now, miso_idx_now,
					tx, rxb, 10, true);
				cs_set(s, 1);
				udelay(10);
				snprintf(tag, sizeof(tag), "%s run%d", tests[ti].name, k);
				dump_hex(tag, rxb, 10);
			}
		}
	}

	pr_info("BITBANG: done\n");
	return 0;
}

static const struct of_device_id nt_match[] = {
	{ .compatible = "lime,spi-bitbang" },
	{ }
};
MODULE_DEVICE_TABLE(of, nt_match);

static struct platform_driver nt_driver = {
	.driver = {
		.name = "lime-spi-bitbang",
		.of_match_table = nt_match,
	},
	.probe = nt_probe,
};
module_platform_driver(nt_driver);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("GPIO bit-bang SPI probe for Novatek touch");
