// SPDX-License-Identifier: GPL-2.0-only
/*
 * Xiaomi Redmi 9T / Redmi Note 9 4G (lime) - NT36672D Xinli v2 video panel
 *
 * Init sequence and timings taken from the running device tree of a real
 * Redmi Note 9 4G (extracted from /sys/firmware/fdt):
 *   qcom,mdss_dsi_nt36672d_xinli_v2_video
 *
 * The panel reset line is TLMM GPIO 85 (active low) and the backlight is
 * provided by the PM6125 LPG PWM (TLMM GPIO 99 enable) - wired up in the
 * board DTS, this driver only handles the panel itself.
 */

#include <linux/backlight.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regulator/consumer.h>

#include <video/mipi_display.h>

#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>

struct lime_nt36672d_xinli {
	struct drm_panel panel;
	struct mipi_dsi_device *dsi;

	struct regulator *vddio;

	struct gpio_desc *reset_gpio;

	bool prepared;
};

static inline
struct lime_nt36672d_xinli *to_lime_nt36672d_xinli(struct drm_panel *panel)
{
	return container_of(panel, struct lime_nt36672d_xinli, panel);
}

static void lime_nt36672d_xinli_reset(struct lime_nt36672d_xinli *ctx)
{
	/* Vendor: qcom,mdss-dsi-reset-sequence = <1 10>, <0 10>, <1 20> */
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	msleep(10);
	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	msleep(10);
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	msleep(20);
}

static int lime_nt36672d_xinli_on(struct lime_nt36672d_xinli *ctx)
{
	struct mipi_dsi_device *dsi = ctx->dsi;
	struct mipi_dsi_multi_context dsi_ctx = { .dsi = dsi };

	dsi->mode_flags |= MIPI_DSI_MODE_LPM;

	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0x23);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x00, 0x80);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x07, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x08, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x09, 0x54);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0x20);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x56, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0xf0);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x1c, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x33, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xd2, 0x52);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0xd0);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x53, 0x22);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x54, 0x02);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0xc0);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x9c, 0x11);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x9d, 0x11);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0x10);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xc0, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x11, 0x00);
	mipi_dsi_msleep(&dsi_ctx, 120);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x35, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x51, 0x0f, 0xff);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x53, 0x2c);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x68, 0x02, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x55, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0x23);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x10, 0x50);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x11, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x12, 0x8a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x15, 0x6a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x16, 0x0b);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x29, 0x80);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x30, 0xfd);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x31, 0xfc);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x32, 0xf8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x33, 0xf6);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x34, 0xf5);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x35, 0xf4);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x36, 0xf3);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x37, 0xf3);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x38, 0xf2);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x39, 0xf0);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3a, 0xee);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3b, 0xec);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3d, 0xea);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x3f, 0xe8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x40, 0xe6);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x41, 0xe5);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x45, 0xe4);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x46, 0xe4);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x47, 0xe4);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x48, 0xe4);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x49, 0xe4);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x4a, 0xe4);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x4b, 0xd0);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x4c, 0xb2);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x4d, 0xaf);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x4e, 0xaa);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x4f, 0xa4);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x50, 0x9a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x51, 0x90);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x52, 0x85);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x53, 0x7a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x54, 0x66);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x2b, 0x87);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x58, 0xe4);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x59, 0xe4);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5a, 0xe4);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5b, 0xe4);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5c, 0xe4);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5d, 0xe4);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5e, 0xdf);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x5f, 0xda);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x60, 0xd7);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x61, 0xd0);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x62, 0xcd);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x63, 0xca);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x64, 0xc8);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x65, 0xc1);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x66, 0xbb);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x67, 0xb3);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xff, 0x10);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x29, 0x00);
	mipi_dsi_msleep(&dsi_ctx, 20);

	return dsi_ctx.accum_err;
}

static int lime_nt36672d_xinli_off(struct lime_nt36672d_xinli *ctx)
{
	struct mipi_dsi_device *dsi = ctx->dsi;
	struct mipi_dsi_multi_context dsi_ctx = { .dsi = dsi };

	dsi->mode_flags &= ~MIPI_DSI_MODE_LPM;

	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x28, 0x00);
	mipi_dsi_msleep(&dsi_ctx, 20);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x10, 0x00);
	mipi_dsi_msleep(&dsi_ctx, 140);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x00, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf7, 0x5a, 0xa5, 0x95, 0x27);

	return dsi_ctx.accum_err;
}

static int lime_nt36672d_xinli_prepare(struct drm_panel *panel)
{
	struct lime_nt36672d_xinli *ctx = to_lime_nt36672d_xinli(panel);
	struct device *dev = &ctx->dsi->dev;
	int ret;

	if (ctx->vddio) {
		ret = regulator_enable(ctx->vddio);
		if (ret)
			return ret;
	}

	lime_nt36672d_xinli_reset(ctx);

	ret = lime_nt36672d_xinli_on(ctx);
	if (ret < 0) {
		dev_err(dev, "Failed to initialize panel: %d\n", ret);
		gpiod_set_value_cansleep(ctx->reset_gpio, 1);
		if (ctx->vddio)
			regulator_disable(ctx->vddio);
		return ret;
	}

	ctx->prepared = true;

	return 0;
}

static int lime_nt36672d_xinli_unprepare(struct drm_panel *panel)
{
	struct lime_nt36672d_xinli *ctx = to_lime_nt36672d_xinli(panel);

	if (!ctx->prepared)
		return 0;

	ctx->prepared = false;

	lime_nt36672d_xinli_off(ctx);

	gpiod_set_value_cansleep(ctx->reset_gpio, 1);

	if (ctx->vddio)
		regulator_disable(ctx->vddio);

	return 0;
}

static const struct drm_display_mode lime_nt36672d_xinli_mode = {
	.clock = (1080 + 76 + 12 + 56) * (2340 + 15 + 2 + 32) * 60 / 1000,
	.hdisplay = 1080,
	.hsync_start = 1080 + 76,
	.hsync_end = 1080 + 76 + 12,
	.htotal = 1080 + 76 + 12 + 56,
	.vdisplay = 2340,
	.vsync_start = 2340 + 32,
	.vsync_end = 2340 + 32 + 2,
	.vtotal = 2340 + 32 + 2 + 15,
	.width_mm = 69,
	.height_mm = 150,
};

static int lime_nt36672d_xinli_get_modes(struct drm_panel *panel,
					 struct drm_connector *connector)
{
	struct drm_display_mode *mode;

	mode = drm_mode_duplicate(connector->dev, &lime_nt36672d_xinli_mode);
	if (!mode)
		return -ENOMEM;

	drm_mode_set_name(mode);

	mode->type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED;
	connector->display_info.width_mm = mode->width_mm;
	connector->display_info.height_mm = mode->height_mm;
	drm_mode_probed_add(connector, mode);

	return 1;
}

static const struct drm_panel_funcs lime_nt36672d_xinli_panel_funcs = {
	.prepare = lime_nt36672d_xinli_prepare,
	.unprepare = lime_nt36672d_xinli_unprepare,
	.get_modes = lime_nt36672d_xinli_get_modes,
};

static int lime_nt36672d_xinli_probe(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	struct lime_nt36672d_xinli *ctx;
	int ret;

	ctx = devm_drm_panel_alloc(dev, struct lime_nt36672d_xinli, panel,
				   &lime_nt36672d_xinli_panel_funcs,
				   DRM_MODE_CONNECTOR_DSI);
	if (IS_ERR(ctx))
		return PTR_ERR(ctx);

	ctx->vddio = devm_regulator_get_optional(dev, "vddio");
	if (IS_ERR(ctx->vddio)) {
		if (PTR_ERR(ctx->vddio) != -ENODEV)
			return dev_err_probe(dev, PTR_ERR(ctx->vddio),
					     "Failed to get vddio regulator\n");
		ctx->vddio = NULL;
	}

	ctx->reset_gpio = devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH);
	if (IS_ERR(ctx->reset_gpio))
		return dev_err_probe(dev, PTR_ERR(ctx->reset_gpio),
				     "Failed to get reset-gpios\n");

	ctx->dsi = dsi;
	mipi_dsi_set_drvdata(dsi, ctx);

	dsi->lanes = 4;
	dsi->format = MIPI_DSI_FMT_RGB888;
	dsi->mode_flags = MIPI_DSI_MODE_VIDEO |
			  MIPI_DSI_CLOCK_NON_CONTINUOUS;

	/*
	 * The vendor init sequence must be sent over a live DSI link, i.e.
	 * after the DSI host has been powered on.  Without this flag the
	 * panel bridge is pre-enabled before its previous bridge (the MSM
	 * DSI host), and every DCS transfer fails with -EINVAL.
	 */
	ctx->panel.prepare_prev_first = true;

	ret = drm_panel_of_backlight(&ctx->panel);
	if (ret)
		return dev_err_probe(dev, ret, "Failed to get backlight\n");

	drm_panel_add(&ctx->panel);

	ret = mipi_dsi_attach(dsi);
	if (ret < 0) {
		dev_err(dev, "Failed to attach to DSI host: %d\n", ret);
		drm_panel_remove(&ctx->panel);
		return ret;
	}

	return 0;
}

static void lime_nt36672d_xinli_remove(struct mipi_dsi_device *dsi)
{
	struct lime_nt36672d_xinli *ctx = mipi_dsi_get_drvdata(dsi);
	int ret;

	ret = mipi_dsi_detach(dsi);
	if (ret < 0)
		dev_err(&dsi->dev, "Failed to detach from DSI host: %d\n", ret);

	drm_panel_remove(&ctx->panel);
}

static const struct of_device_id lime_nt36672d_xinli_of_match[] = {
	{ .compatible = "xiaomi,lime-nt36672d-xinli" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, lime_nt36672d_xinli_of_match);

static struct mipi_dsi_driver lime_nt36672d_xinli_driver = {
	.probe = lime_nt36672d_xinli_probe,
	.remove = lime_nt36672d_xinli_remove,
	.driver = {
		.name = "panel-xiaomi-lime-nt36672d-xinli",
		.of_match_table = lime_nt36672d_xinli_of_match,
	},
};
module_mipi_dsi_driver(lime_nt36672d_xinli_driver);

MODULE_AUTHOR("lime mainline port");
MODULE_DESCRIPTION("DRM driver for Xiaomi lime NT36672D Xinli video mode DSI panel");
MODULE_LICENSE("GPL v2");
