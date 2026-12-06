// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * NT36XXX SPI Touchscreen Driver
 *
 * Copyright (C) 2020 - 2021 Goodix, Inc.
 * Copyright (C) 2023 Linaro Ltd.
 * Copyright (C) 2023-2024 George Chan <gchan9527@gmail.com>
 *
 * Based on goodix_ts_berlin driver.
 */
#include <linux/input.h>
#include <linux/input/touchscreen.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_device.h>
#include <linux/regmap.h>
#include <linux/slab.h>
#include <linux/moduleparam.h>
#include <linux/spi/spi.h>
#include <linux/unaligned.h>
#include <linux/io.h>
#include <linux/of_address.h>

#include "nt36xxx.h"

static unsigned int dump_reg_cnt, dump_trim_cnt, dump_event_cnt, dump_write_cnt;
static unsigned int dump_limit = 400;

#define SPI_READ_PREFIX_LEN	1
#define SPI_WRITE_PREFIX_LEN	1

#define DEBUG 0

/*
 * there are two kinds of spi read/write:
 * 	(a)spi_read()/spi_write()/spi_write_then_read(),
 * 	(b)and the spi_sync itself.
 *
 * we have to choose one and stick together, cross-use otherwise caused problem.
 * the addressing mode is | 0xff 0xXX 0xYY | 0xZ1 ... data1...| 0xZ2 ...data2... | ...
 * 	0xXX is bit[23..16]
 * 	0xYY is bit[15..7]
 * above describe a 'page select' ops
 * 	0xZ1 is bit[7..0], addr for read ops
 *	0xZ2 is bit[7..0] | 0x80, addr for write ops
 * there is no restriction on the read write order.
*/




/*
 * Novatek SPI read: page select write, then a read transaction whose
 * returned bytes are shifted by "read_skew" bytes (vendor stack: the data
 * starts at rx[2], i.e. one dummy byte plus one pipelined byte).
 *
 * On lime the trim ID is at the legacy address 0x1F64E.  Vendor source reads
 * payload bytes from rx[2] of a full-duplex transfer (DUMMY_BYTES = 1); the
 * driver core now treats every read as "pure payload" starting at byte 0.
 */
static int read_skew = 1;
module_param(read_skew, int, 0444);
MODULE_PARM_DESC(read_skew, "reg reads: bytes to discard from raw transfer (default 1)");

/*
 * read_mode (vendor NT36xxx SPI protocol):
 *   1 - one full-duplex transfer: tx = [addr&0x7f, 0...], rx same length;
 *       the vendor driver allocates DUMMY_BYTES=1 extra byte and copies the
 *       payload from rx[2], i.e. the payload starts at rx[read_skew] with
 *       read_skew = 2 and val_size payload bytes need a val_size+2 transfer.
 *       This is the DEFAULT and returns pure payload bytes.
 *   0 - legacy spi_write_then_read(): tx 1 addr byte, then rx val_size+skew
 *       bytes.  Use read_skew = 1 to get pure payload bytes with this mode
 *       (measured on lime).
 */
static int read_mode = 0;
module_param(read_mode, int, 0444);
MODULE_PARM_DESC(read_mode, "reg reads: 0=write_then_read (default), 1=full-duplex");

/*
 * Page-select encoding for xdata access (v11 experiment).
 *   0: [0xFF, (addr>>15)&0xFF, (addr>>7)&0xFF]   (vendor / current)
 *   1: [0xFF, (addr>>16)&0xFF, (addr>>8)&0xFF]
 *   2: [0xFF] then [(addr>>15)&0xFF, (addr>>7)&0xFF] as two writes
 */
int page_mode = 0;
module_param(page_mode, int, 0644);
MODULE_PARM_DESC(page_mode, "page select encoding: 0=[ff,>>15,>>7] 1=[ff,>>16,>>8] 2=ff then [>>15,>>7]");

/* delay between the page-select write and the following transfer */
uint page_delay_us;
module_param(page_delay_us, uint, 0644);
MODULE_PARM_DESC(page_delay_us, "udelay after page select before next transfer (try 100/200/500/1000)");

/*
 * write framing used for all regmap writes (firmware SRAM writes included):
 *   0: page select and data as two spi_write calls (vendor style)
 *   1: page select + data in one spi_message (CS held low)
 *   2: page select + data in one spi_write transfer
 */
int write_mode;
module_param(write_mode, int, 0644);
MODULE_PARM_DESC(write_mode, "write framing: 0=two writes (default), 1=one message, 2=one transfer");

/* 1 = page-select writes via full-duplex transfer (tx+rx); GENI may drop tx-only */
static int page_fd = 1;
module_param(page_fd, int, 0644);
MODULE_PARM_DESC(page_fd, "1 = page select/reg writes use full-duplex transfers (default 1)");

/* full-duplex small write: same bytes as spi_write but with an rx buffer attached */
static int nt36xxx_spi_write_fd(struct spi_device *spi, const u8 *buf, size_t len)
{
	u8 *tx, *rx;
	struct spi_transfer t = { 0 };
	struct spi_message m;
	int ret;

	tx = kmemdup(buf, len, GFP_KERNEL | GFP_DMA);
	rx = kzalloc(len, GFP_KERNEL | GFP_DMA);
	if (!tx || !rx) {
		kfree(tx);
		kfree(rx);
		return -ENOMEM;
	}
	t.tx_buf = tx;
	t.rx_buf = rx;
	t.len = len;
	spi_message_init(&m);
	spi_message_add_tail(&t, &m);
	ret = spi_sync(spi, &m);
	kfree(tx);
	kfree(rx);
	return ret;
}

/*
 * Qualcomm GENI SPI "SE_SPI_DELAY_COUNTERS" (0x278):
 *   bits [9:0]  = inter-words delay
 *   bits[19:10] = CS-to-clock delay
 * The vendor (Android) geni SPI driver programs these per slave; mainline
 * geni-spi does not, and this Novatek IC needs the CS delay or it drops
 * xdata page-select commands.  Programmed directly from this driver since
 * CONFIG_SPI_QCOM_GENI is built-in.
 */
static int cs_clk_delay = 200;
module_param(cs_clk_delay, int, 0444);
MODULE_PARM_DESC(cs_clk_delay, "GENI SE_SPI_DELAY_COUNTERS CS-to-clock delay (vendor: 200)");

static int inter_words_delay;
module_param(inter_words_delay, int, 0444);
MODULE_PARM_DESC(inter_words_delay, "GENI SE_SPI_DELAY_COUNTERS inter-words delay (vendor: 0)");

#define SE_SPI_DELAY_COUNTERS_REG	0x278
#define SE_SPI_DELAY_MASK		0x000fffff

static void nt36xxx_spi_program_se_delay(struct spi_device *spi, struct device *dev)
{
	struct spi_controller *ctlr = spi->controller;
	struct resource res;
	void __iomem *base;
	u32 old, val;

	if (!cs_clk_delay && !inter_words_delay)
		return;
	if (!ctlr || !ctlr->dev.of_node)
		return;
	if (of_address_to_resource(ctlr->dev.of_node, 0, &res)) {
		dev_warn(dev, "SE delay: no reg for SPI controller");
		return;
	}

	base = devm_ioremap(dev, res.start, resource_size(&res));
	if (!base) {
		dev_warn(dev, "SE delay: ioremap 0x%pa failed", &res.start);
		return;
	}

	old = readl(base + SE_SPI_DELAY_COUNTERS_REG);
	val = old & ~SE_SPI_DELAY_MASK;
	val |= (inter_words_delay & 0x3ff) |
	       ((cs_clk_delay & 0x3ff) << 10);
	writel(val, base + SE_SPI_DELAY_COUNTERS_REG);
	dev_info(dev,
		 "SE delay (0x%03x): 0x%08X -> 0x%08X (cs_clk=%d inter_words=%d)",
		 SE_SPI_DELAY_COUNTERS_REG, old, val, cs_clk_delay, inter_words_delay);
	devm_iounmap(dev, base);
}

/* 0 = use the frequency from DT; otherwise override in Hz (e.g. 1000000) */
static uint spi_speed;
module_param(spi_speed, uint, 0444);
MODULE_PARM_DESC(spi_speed, "SPI clock override in Hz (0 = use DT spi-max-frequency)");

/* extra SPI mode bits (default SPI_MODE_0; e.g. 3 = SPI_MODE_3) */
static uint spi_mode_bits;
module_param(spi_mode_bits, uint, 0444);
MODULE_PARM_DESC(spi_mode_bits, "extra SPI mode bits OR-ed into SPI_MODE_0");

static int nt36xxx_spi_write(void *dev, const void *data, size_t len)
{
	struct spi_device *ddev = (struct spi_device *)dev;
	struct device *d = &ddev->dev;
	u32 reg = get_unaligned_le32(data);
	size_t plen = len - 4;		/* regmap gives 4-byte reg + payload */
	u8 *pg, *fr, *comb;
	int ret = -ENOMEM;

	if (plen == 0 || plen > 65536)
		return -EINVAL;

	pg = kmalloc(3, GFP_KERNEL | GFP_DMA);
	fr = kmalloc(plen + 1, GFP_KERNEL | GFP_DMA);
	if (!pg || !fr)
		goto out_free;

	pg[0] = 0xff;
	pg[1] = (reg >> 15) & 0xff;
	pg[2] = (reg >> 7) & 0xff;
	fr[0] = (reg & 0x7f) | 0x80;
	memcpy(fr + 1, (const u8 *)data + 4, plen);

	if (dbg_dump && (dump_write_cnt < dump_limit || (dump_write_cnt % 500) == 0)) {
		if (dump_write_cnt == dump_limit)
			dev_info(d, "[write] further dumps limited (every 500th)");
		dev_info(d,
			 "[write] addr=0x%05X page=%*ph len=%zu frame=%*ph (pg=%px fr=%px)",
			 reg, 3, pg, plen, (int)min(plen + 1, (size_t)10), fr,
			 pg, fr);
	}
	dump_write_cnt++;

	if (write_mode == 3) {
		comb = kmalloc(plen + 4, GFP_KERNEL | GFP_DMA);
		if (!comb)
			goto out_free;
		memcpy(comb, pg, 3);
		memcpy(comb + 3, fr, plen + 1);
		ret = nt36xxx_spi_write_fd(ddev, comb, plen + 4);
		kfree(comb);
	} else if (write_mode == 2) {
		comb = kmalloc(plen + 4, GFP_KERNEL | GFP_DMA);
		if (!comb)
			goto out_free;
		memcpy(comb, pg, 3);
		memcpy(comb + 3, fr, plen + 1);
		ret = spi_write(ddev, comb, plen + 4);
		kfree(comb);
	} else if (write_mode == 1) {
		struct spi_transfer t[2] = {
			{ .tx_buf = pg, .len = 3 },
			{ .tx_buf = fr, .len = plen + 1 },
		};
		struct spi_message m;

		spi_message_init(&m);
		spi_message_add_tail(&t[0], &m);
		spi_message_add_tail(&t[1], &m);
		ret = spi_sync(ddev, &m);
	} else {
		ret = spi_write(ddev, pg, 3);
		if (!ret && page_delay_us)
			udelay(page_delay_us);
		if (!ret)
			ret = spi_write(ddev, fr, plen + 1);
	}

	if (ret)
		dev_err(d, "write 0x%05X failed: %d", reg, ret);
out_free:
	kfree(pg);
	kfree(fr);
	return ret;
}
static void spi_read_dump(struct device *dev, const char *tag, u32 addr,
			  int mode, int skew, size_t tx_len, size_t rx_len,
			  const u8 *rx, const u8 *payload, size_t plen, int ret)
{
	unsigned int *cnt;
	size_t nr = min(rx_len, (size_t)10);
	size_t np = min(plen, (size_t)8);

	if (!dbg_dump)
		return;
	if (!strcmp(tag, "trim"))
		cnt = &dump_trim_cnt;
	else if (!strcmp(tag, "event"))
		cnt = &dump_event_cnt;
	else
		cnt = &dump_reg_cnt;

	if (*cnt >= dump_limit && (*cnt % 500))
		goto out;
	if (*cnt == dump_limit)
		dev_info(dev, "[%s] further dumps limited (every 500th)", tag);
	dev_info(dev,
		 "[%s] addr=0x%05X mode=%d skew=%d tx=%zu rx=%zu ret=%d rxbuf=%px rx=%*ph payload=%*ph",
		 tag, addr, mode, skew, tx_len, rx_len, ret, rx, (int)nr, rx,
		 (int)np, payload);
out:
	(*cnt)++;
}

/*
 * Generic Novatek read.
 *   mode 0: separate tx [addr] then rx (write_then_read), payload = rx[skew..]
 *   mode 1: single full-duplex transfer, tx = [addr, 0...], payload = rx[skew..]
 * skew = number of leading bytes in the received stream to discard.
 */
/* Send the xdata page select for @addr using the configured page_mode. */
int nt36xxx_spi_page_select(struct device *dev, u32 addr, const char *tag)
{
	struct spi_device *spi = to_spi_device(dev);
	u8 b[2];
	int ret;

	switch (page_mode) {
	case 1:
		b[0] = (addr >> 16) & 0xff;
		b[1] = (addr >> 8) & 0xff;
		break;
	case 2:
		b[0] = 0xff;
		ret = spi_write(spi, b, 1);
		if (ret)
			return ret;
		b[0] = (addr >> 15) & 0xff;
		b[1] = (addr >> 7) & 0xff;
		break;
	default:
		b[0] = (addr >> 15) & 0xff;
		b[1] = (addr >> 7) & 0xff;
		break;
	}

	if (page_mode == 2) {
		ret = page_fd ? nt36xxx_spi_write_fd(spi, b, 2) : spi_write(spi, b, 2);
		dev_info(dev, "[%s] page select addr=0x%05X mode=2 bytes=ff %02x %02x ret=%d",
			 tag, addr, b[0], b[1], ret);
		return ret;
	}

	{
		u8 hdr[3] = { 0xff, b[0], b[1] };
		ret = page_fd ? nt36xxx_spi_write_fd(spi, hdr, sizeof(hdr))
			      : spi_write(spi, hdr, sizeof(hdr));
		dev_info(dev, "[%s] page select addr=0x%05X mode=%d bytes=%*ph ret=%d",
			 tag, addr, page_mode, 3, hdr, ret);
	}
	return ret;
}
EXPORT_SYMBOL_GPL(nt36xxx_spi_page_select);

/* Read without issuing a page select: the current xdata page is used.
 * Vendor IRQ handler reads the event buffer this way (page set once at init). */
int nt36xxx_spi_read_nopage(struct device *dev, u32 addr, void *buf,
			    size_t len, int mode, int skew, const char *tag)
{
	struct spi_device *spi = to_spi_device(dev);
	u8 cmd = addr & 0x7f;
	u8 *rx, *tx = NULL;
	size_t rx_len;
	int ret;

	if (mode < 0 || mode > 1)
		mode = read_mode;
	if (skew < 0 || skew > 8)
		skew = read_skew;

	rx_len = len + skew;
	rx = kmalloc(rx_len, GFP_KERNEL | GFP_DMA);
	if (!rx)
		return -ENOMEM;
	memset(rx, 0, rx_len);

	if (mode == 1) {
		struct spi_transfer t = { };
		struct spi_message m;

		tx = kzalloc(rx_len, GFP_KERNEL | GFP_DMA);
		if (!tx) {
			kfree(rx);
			return -ENOMEM;
		}
		tx[0] = cmd;
		t.tx_buf = tx;
		t.rx_buf = rx;
		t.len = rx_len;
		spi_message_init(&m);
		spi_message_add_tail(&t, &m);
		ret = spi_sync(spi, &m);
		kfree(tx);
	} else {
		ret = spi_write_then_read(spi, &cmd, 1, rx, rx_len);
	}

	if (!ret)
		memcpy(buf, rx + skew, len);
	spi_read_dump(dev, tag, addr, mode, skew,
		      mode == 1 ? rx_len : 1, rx_len, rx, buf, len, ret);
	kfree(rx);
	return ret;
}
EXPORT_SYMBOL_GPL(nt36xxx_spi_read_nopage);

int nt36xxx_spi_read_addr(struct device *dev, u32 addr, void *buf,
			  size_t len, int mode, int skew, const char *tag)
{
	struct spi_device *spi = to_spi_device(dev);
	u8 cmd = addr & 0x7f;
	u8 *rx;
	size_t rx_len, tx_len;
	int ret;

	if (mode < 0 || mode > 1)
		mode = read_mode;
	if (skew < 0 || skew > 8)
		skew = read_skew;

	rx_len = len + skew;
	/* geni SPI may use DMA for rx; the buffer must be DMA-safe and aligned */
	rx = kmalloc(rx_len, GFP_KERNEL | GFP_DMA);
	if (!rx)
		return -ENOMEM;
	memset(rx, 0, rx_len);

	ret = nt36xxx_spi_page_select(dev, addr, tag);
	if (ret) {
		dev_err(dev, "page select for read 0x%05X failed: %d", addr, ret);
		goto out;
	}

	if (mode == 1) {
		u8 *tx = kmalloc(rx_len, GFP_KERNEL | GFP_DMA);
		struct spi_transfer t;
		struct spi_message m;

		if (!tx) {
			ret = -ENOMEM;
			goto out;
		}
		memset(tx, 0, rx_len);
		tx[0] = cmd;
		memset(&t, 0, sizeof(t));
		t.tx_buf = tx;
		t.rx_buf = rx;
		t.len = rx_len;
		spi_message_init(&m);
		spi_message_add_tail(&t, &m);
		ret = spi_sync(spi, &m);
		kfree(tx);
		tx_len = rx_len;
	} else {
		ret = spi_write_then_read(spi, &cmd, 1, rx, rx_len);
		tx_len = 1;
	}

	if (!ret)
		memcpy(buf, rx + skew, len);

	spi_read_dump(dev, tag, addr, mode, skew, tx_len, rx_len, rx, buf, len, ret);
out:
	kfree(rx);
	return ret;
}
EXPORT_SYMBOL_GPL(nt36xxx_spi_read_addr);

static int nt36xxx_spi_read(void *dev, const void *reg_buf,
				  size_t reg_size, void *val_buf,
				  size_t val_size)
{
	u32 addr = get_unaligned_le32(reg_buf); /* regmap formats regs little-endian (measured) */

	return nt36xxx_spi_read_addr((struct device *)dev, addr, val_buf,
				     val_size, read_mode, read_skew, "reg");
}

static unsigned int wtest_cnt;

/*
 * Generic Novatek write used by the v9 selftest (and potentially by the
 * firmware writer later).  len is the payload length; the 0x80 write mask is
 * added to the address byte automatically.
 *   mode 0: page select via spi_write(3), then payload via spi_write(len+1)
 *           (this is what the normal regmap write path does)
 *   mode 1: page select and payload in ONE spi_message, CS stays asserted
 *   mode 2: page select + payload in ONE spi_write() transfer
 */
int nt36xxx_spi_write_addr(struct device *dev, u32 addr, const void *data,
			   size_t len, int mode, const char *tag)
{
	struct spi_device *spi = to_spi_device(dev);
	u8 *page, *frame;
	int ret = -EINVAL;

	if (len + 1 > 128)
		return -EINVAL;
	page = kmalloc(3, GFP_KERNEL | GFP_DMA);
	frame = kmalloc(len + 1, GFP_KERNEL | GFP_DMA);
	if (!page || !frame) {
		kfree(page);
		kfree(frame);
		return -ENOMEM;
	}
	page[0] = 0xff;
	page[1] = (addr >> 15) & 0xff;
	page[2] = (addr >> 7) & 0xff;
	frame[0] = (addr & 0x7f) | 0x80;
	memcpy(frame + 1, data, len);

	if (mode == 0) {
		ret = nt36xxx_spi_page_select(dev, addr, tag);
		if (ret) {
			dev_err(dev, "[%s] page select failed: %d", tag, ret);
			kfree(page);
			kfree(frame);
			return ret;
		}
		if (page_delay_us)
			udelay(page_delay_us);
		ret = spi_write(spi, frame, len + 1);
	} else if (mode == 3) {
		/* 0xFF command byte, then high/mid page bytes, then data - one CS */
		struct spi_transfer t[3];
		struct spi_message m;

		memset(t, 0, sizeof(t));
		t[0].tx_buf = page;		/* page[0] == 0xff */
		t[0].len = 1;
		t[1].tx_buf = page + 1;
		t[1].len = 2;
		t[2].tx_buf = frame;
		t[2].len = len + 1;
		spi_message_init(&m);
		spi_message_add_tail(&t[0], &m);
		spi_message_add_tail(&t[1], &m);
		spi_message_add_tail(&t[2], &m);
		ret = spi_sync(spi, &m);
	} else if (mode == 1) {
		struct spi_transfer t[2] = {
			{ .tx_buf = page, .len = 3 },
			{ .tx_buf = frame, .len = len + 1 },
		};
		struct spi_message m;

		spi_message_init(&m);
		spi_message_add_tail(&t[0], &m);
		spi_message_add_tail(&t[1], &m);
		ret = spi_sync(spi, &m);
	} else if (mode == 2) {
		u8 *comb = kmalloc(len + 4, GFP_KERNEL | GFP_DMA);

		if (!comb) {
			kfree(page);
			kfree(frame);
			return -ENOMEM;
		}
		memcpy(comb, page, 3);
		memcpy(comb + 3, frame, len + 1);
		ret = spi_write(spi, comb, len + 4);
		kfree(comb);
	}

	dev_info(dev,
		 "[%s] write addr=0x%05X mode=%d len=%zu ret=%d frame=%*ph (page=%px frame=%px)",
		 tag, addr, mode, len, ret, (int)min(len + 1, (size_t)10),
		 frame, page, frame);
	wtest_cnt++;
	kfree(page);
	kfree(frame);
	return ret;
}
EXPORT_SYMBOL_GPL(nt36xxx_spi_write_addr);

const struct regmap_config nt36xxx_regmap_config_32bit = {
	.name = "nt36xxx_hw",
	.reg_bits = 32,
	.val_bits = 8,
	.read = nt36xxx_spi_read,
	.write = nt36xxx_spi_write,

	.max_raw_read = NT36XXX_TRANSFER_LEN + 8,
	.max_raw_write = NT36XXX_TRANSFER_LEN + 8,

	.zero_flag_mask = true, /* this is needed to make sure addr is not write_masked */
	.cache_type = REGCACHE_NONE,
};

static const struct input_id nt36xxx_spi_input_id = {
	.bustype = BUS_SPI,
};

static int nt36xxx_spi_probe(struct spi_device *spi)
{
	struct regmap_config *regmap_config;
	struct regmap *regmap;
	size_t max_size;
	int ret = 0;

	dev_dbg(&spi->dev, "%s %d", __func__, __LINE__);

	regmap_config = devm_kmemdup(&spi->dev, &nt36xxx_regmap_config_32bit,
				     sizeof(*regmap_config), GFP_KERNEL);
	if (!regmap_config) {
		dev_err(&spi->dev, "memdup regmap_config fail\n");
		return -ENOMEM;
	}

	spi->mode = SPI_MODE_0 | (spi_mode_bits & (SPI_MODE_3 | SPI_LOOP));
	spi->bits_per_word = 8;
	if (spi_speed)
		spi->max_speed_hz = spi_speed;
	ret = spi_setup(spi);
	dev_info(&spi->dev,
		 "SPI setup: max_speed_hz=%u mode=0x%x bits=%u chip_select=%u irq=%d (speed %s, read_skew=%d, read_mode=%d)\n",
		 spi->max_speed_hz, spi->mode, spi->bits_per_word, spi_get_chipselect(spi, 0),
		 spi->irq, spi_speed ? "overridden" : "from DT",
		 read_skew, read_mode);
	if (ret) {
		dev_err(&spi->dev, "SPI setup error %d\n", ret);
		return ret;
	}

	nt36xxx_spi_program_se_delay(spi, &spi->dev);

	/* don't exceed max specified SPI CLK frequency */
	if (spi->max_speed_hz > MAX_SPI_FREQ_HZ) {
		dev_err(&spi->dev, "SPI CLK %d Hz?\n", spi->max_speed_hz);
		return -EINVAL;
	}

	max_size = spi_max_transfer_size(spi);
	regmap_config->max_raw_read = max_size - SPI_READ_PREFIX_LEN;
	regmap_config->max_raw_write = max_size - SPI_WRITE_PREFIX_LEN;

	regmap = devm_regmap_init(&spi->dev, NULL, spi, regmap_config);
	if (IS_ERR(regmap))
		return PTR_ERR(regmap);

	return nt36xxx_probe(&spi->dev, spi->irq,
				   &nt36xxx_spi_input_id, regmap);
}

const struct nt36xxx_chip_data default_config = {
	.config = &nt36xxx_regmap_config_32bit,
	.mmap = nt36676f_memory_maps,
	.max_x = 1080,
	.max_y = 2400,
	.abs_x_max = 1080,
	.abs_y_max = 2400,
	.id = &nt36xxx_spi_input_id,
};

const struct nt36xxx_chip_data miatoll_tianma_nt36675 = {
	.config = &nt36xxx_regmap_config_32bit,
	.mmap = nt36675_memory_maps,
	.fw_name = "novatek_ts_tianma_fw.bin",
	.max_x = 1080,
	.max_y = 2400,
	.abs_x_max = 1080,
	.abs_y_max = 2400,
	.id = &nt36xxx_spi_input_id,
};

const struct nt36xxx_chip_data generic_nt36676f = {
	.config = &nt36xxx_regmap_config_32bit,
	.mmap = nt36676f_memory_maps,
	.max_x = 1080,
	.max_y = 2400,
	.abs_x_max = 1080,
	.abs_y_max = 2400,
	.id = &nt36xxx_spi_input_id,
};

const struct nt36xxx_chip_data generic_nt36772 = {
	.config = &nt36xxx_regmap_config_32bit,
	.mmap = nt36772_memory_maps,
	.max_x = 1080,
	.max_y = 2400,
	.abs_x_max = 1080,
	.abs_y_max = 2400,
	.id = &nt36xxx_spi_input_id,
};

const struct nt36xxx_chip_data generic_nt36525 = {
	.config = &nt36xxx_regmap_config_32bit,
	.mmap = nt36525_memory_maps,
	.max_x = 1080,
	.max_y = 2400,
	.abs_x_max = 1080,
	.abs_y_max = 2400,
	.id = &nt36xxx_spi_input_id,
};

/* Xiaomi lime (Redmi Note 9 4G / 9T): NT36672A host-download firmware IC */
const struct nt36xxx_chip_data lime_nt36672a = {
	.config = &nt36xxx_regmap_config_32bit,
	.mmap = nt36672a_memory_maps,
	.fw_name = "nt33672d_xinli_novatek_ts_fw.bin",
	.max_x = 1080,
	.max_y = 2340,
	.abs_x_max = 1080,
	.abs_y_max = 2340,
	.id = &nt36xxx_spi_input_id,
};

static const struct spi_device_id nt36xxx_spi_ids[] = {
	{ "nt36675-spi", 0 },
	{ },
};
MODULE_DEVICE_TABLE(spi, nt36xxx_spi_ids);

static const struct of_device_id nt36xxx_spi_of_match[] = {
	{ .compatible = "novatek,nt36675-spi", .data = &miatoll_tianma_nt36675, },
	{ .compatible = "novatek,nt36672a-spi", .data = &lime_nt36672a, },
	{ .compatible = "novatek,NVT-ts-spi", .data = &lime_nt36672a, },   /* vendor compatible */
	{ .compatible = "novatek,nt36676f-spi", .data = &generic_nt36676f, },
	{ .compatible = "novatek,nt36772-spi", .data = &generic_nt36772, },
	{ .compatible = "novatek,nt36525-spi", .data = &generic_nt36525, },
	/*
	 * this is served for two special purpose.
	 * (1) detect/display model only, and bail out in the end
	 * (2) checking device varients, mixed use of novatek and focaltech spi ic
	 * TODO: might add auto select mmap for unknown nvt device.
	 */
	{ .compatible = "novatek,NVT-default-spi", .data = &default_config, },
	{ }
};
MODULE_DEVICE_TABLE(of, nt36xxx_spi_of_match);

static void nt36xxx_spi_remove(struct spi_device *spi)
{
	nt36xxx_remove(&spi->dev);
}

static void nt36xxx_spi_shutdown(struct device *dev)
{
	nt36xxx_shutdown(dev);
}

static struct spi_driver nt36xxx_spi_driver = {
	.driver = {
		.name   = "novatek-nt36xxx-spi",
		.of_match_table = nt36xxx_spi_of_match,
		.pm = pm_sleep_ptr(&nt36xxx_pm_ops),
		.shutdown = nt36xxx_spi_shutdown,
	},
	.probe = nt36xxx_spi_probe,
	.remove = nt36xxx_spi_remove,
	.id_table = nt36xxx_spi_ids,
};
module_spi_driver(nt36xxx_spi_driver);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Novatek NT36XXX (NT36672A) SPI touchscreen driver, host-download firmware");
MODULE_AUTHOR("Neil Armstrong <neil.armstrong@linaro.org>");
MODULE_AUTHOR("George Chan <gchan9527@gmail.com>");
MODULE_AUTHOR("lime port (mainline 7.2.3 adaptation)");
