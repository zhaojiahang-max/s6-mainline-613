// SPDX-License-Identifier: GPL-2.0-only
/*
 * EEBBK H130 dual-DSI Sharp WQHD panel -- Linux 6.13 bring-up driver.
 *
 * Hardware data comes from the downstream 4.14 DTBO and the live DRM state.
 * This is intentionally board-specific until the actual panel controller
 * model is identified. It has not been validated on hardware yet.
 *
 * The panel is one 1600x2176 display driven by two bonded DSI links. The MSM
 * DSI manager halves the horizontal timings for each link. With
 * qcom,sync-dual-dsi, writes on the master link are mirrored to both links;
 * this driver therefore registers only the master panel device.
 */

#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regulator/consumer.h>

#include <drm/drm_connector.h>
#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>

#include <linux/media-bus-format.h>

struct sharp_h130 {
	struct drm_panel base;
	struct mipi_dsi_device *dsi;
	struct regulator *vddio;
	struct gpio_desc *reset_gpio;
	struct gpio_desc *enp_gpio;
	struct gpio_desc *enn_gpio;
};

static inline struct sharp_h130 *to_sharp_h130(struct drm_panel *panel)
{
	return container_of(panel, struct sharp_h130, base);
}

static int sharp_h130_dcs_write_buffer(struct sharp_h130 *ctx,
				       const u8 *buf, size_t len)
{
	ssize_t ret;

	ret = mipi_dsi_dcs_write_buffer(ctx->dsi, buf, len);
	if (ret < 0) {
		dev_err(&ctx->dsi->dev, "DCS write 0x%02x failed: %zd\n",
			buf[0], ret);
		return ret;
	}

	if (ret != len) {
		dev_err(&ctx->dsi->dev,
			"short DCS write 0x%02x: %zd of %zu bytes\n",
			buf[0], ret, len);
		return -EIO;
	}

	return 0;
}

static int sharp_h130_write_nop_pair(struct sharp_h130 *ctx)
{
	/* Downstream emits a DCS long write: 00 00, not a one-byte NOP. */
	static const u8 nop_pair[] = { 0x00, 0x00 };

	return sharp_h130_dcs_write_buffer(ctx, nop_pair, sizeof(nop_pair));
}

static int sharp_h130_select_page(struct sharp_h130 *ctx, bool init_page)
{
	static const u8 init_page_cmd[] = { 0x99, 0x95, 0x27 };
	static const u8 default_page_cmd[] = { 0x99, 0x00, 0x00 };
	const u8 *cmd = init_page ? init_page_cmd : default_page_cmd;
	size_t len = init_page ? sizeof(init_page_cmd) : sizeof(default_page_cmd);

	return sharp_h130_dcs_write_buffer(ctx, cmd, len);
}

static int sharp_h130_power_on(struct sharp_h130 *ctx)
{
	int ret;

	ret = regulator_enable(ctx->vddio);
	if (ret) {
		dev_err(&ctx->dsi->dev, "failed to enable vddio: %d\n", ret);
		return ret;
	}

	gpiod_set_value_cansleep(ctx->enp_gpio, 1);
	gpiod_set_value_cansleep(ctx->enn_gpio, 1);

	/*
	 * Downstream reset sequence is <1 20 0 20 1 20>. reset-gpios is
	 * GPIO_ACTIVE_LOW, so logical 0/1/0 below produces physical 1/0/1.
	 * The first 20 ms also provides the post-power delay.
	 */
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	msleep(20);
	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	msleep(20);
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	msleep(20);

	return 0;
}

static int sharp_h130_power_off(struct sharp_h130 *ctx)
{
	int ret;

	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	gpiod_set_value_cansleep(ctx->enn_gpio, 0);
	gpiod_set_value_cansleep(ctx->enp_gpio, 0);

	ret = regulator_disable(ctx->vddio);
	if (ret)
		dev_err(&ctx->dsi->dev, "failed to disable vddio: %d\n", ret);

	return ret;
}

static int sharp_h130_prepare(struct drm_panel *panel)
{
	struct sharp_h130 *ctx = to_sharp_h130(panel);
	int ret;

	ret = sharp_h130_power_on(ctx);
	if (ret)
		return ret;

	/* Preserve the downstream on-command order, splitting at Display On. */
	ret = sharp_h130_write_nop_pair(ctx);
	if (ret)
		goto err_power_off;

	ret = sharp_h130_select_page(ctx, true);
	if (ret)
		goto err_power_off;

	ret = mipi_dsi_dcs_exit_sleep_mode(ctx->dsi);
	if (ret < 0) {
		dev_err(&ctx->dsi->dev, "failed to exit sleep mode: %d\n", ret);
		goto err_power_off;
	}

	msleep(120);
	return 0;

err_power_off:
	sharp_h130_power_off(ctx);
	return ret;
}

static int sharp_h130_enable(struct drm_panel *panel)
{
	struct sharp_h130 *ctx = to_sharp_h130(panel);
	int ret;

	ret = mipi_dsi_dcs_set_display_on(ctx->dsi);
	if (ret < 0) {
		dev_err(&ctx->dsi->dev, "failed to set display on: %d\n", ret);
		return ret;
	}

	/* The downstream packet specifies a 1 ms delay after Display On. */
	usleep_range(1000, 1100);

	ret = sharp_h130_write_nop_pair(ctx);
	if (ret)
		return ret;

	return sharp_h130_select_page(ctx, false);
}

static int sharp_h130_disable(struct drm_panel *panel)
{
	struct sharp_h130 *ctx = to_sharp_h130(panel);
	int first_error = 0;
	int ret;

	ret = sharp_h130_write_nop_pair(ctx);
	if (ret && !first_error)
		first_error = ret;

	ret = sharp_h130_select_page(ctx, true);
	if (ret && !first_error)
		first_error = ret;

	ret = mipi_dsi_dcs_set_display_off(ctx->dsi);
	if (ret < 0) {
		dev_err(&ctx->dsi->dev, "failed to set display off: %d\n", ret);
		if (!first_error)
			first_error = ret;
	}

	usleep_range(1000, 1100);

	/* Continue to Sleep In even if Display Off failed. */
	ret = mipi_dsi_dcs_enter_sleep_mode(ctx->dsi);
	if (ret < 0) {
		dev_err(&ctx->dsi->dev, "failed to enter sleep mode: %d\n", ret);
		if (!first_error)
			first_error = ret;
	}

	msleep(120);
	return first_error;
}

static int sharp_h130_unprepare(struct drm_panel *panel)
{
	return sharp_h130_power_off(to_sharp_h130(panel));
}

static const struct drm_display_mode sharp_h130_mode = {
	/* 1654 * 2471 * 60 / 1000 = 245222 kHz (rounded, as in live DRM). */
	.clock = 245222,
	.hdisplay = 1600,
	.hsync_start = 1612,
	.hsync_end = 1622,
	.htotal = 1654,
	.vdisplay = 2176,
	.vsync_start = 2431,
	.vsync_end = 2437,
	.vtotal = 2471,
	.type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED,
};

static int sharp_h130_get_modes(struct drm_panel *panel,
				struct drm_connector *connector)
{
	struct drm_display_mode *mode;
	u32 bus_format = MEDIA_BUS_FMT_RGB888_1X24;

	mode = drm_mode_duplicate(connector->dev, &sharp_h130_mode);
	if (!mode)
		return -ENOMEM;

	drm_mode_set_name(mode);
	drm_mode_probed_add(connector, mode);

	/* Downstream's 147 x 197 mm matches the complete native portrait area. */
	connector->display_info.width_mm = 147;
	connector->display_info.height_mm = 197;
	connector->display_info.bpc = 8;
	drm_display_info_set_bus_formats(&connector->display_info,
					 &bus_format, 1);

	return 1;
}

static const struct drm_panel_funcs sharp_h130_funcs = {
	.prepare = sharp_h130_prepare,
	.enable = sharp_h130_enable,
	.disable = sharp_h130_disable,
	.unprepare = sharp_h130_unprepare,
	.get_modes = sharp_h130_get_modes,
};

static int sharp_h130_probe(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	struct sharp_h130 *ctx;
	int ret;

	ctx = devm_kzalloc(dev, sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;

	mipi_dsi_set_drvdata(dsi, ctx);
	ctx->dsi = dsi;

	ctx->vddio = devm_regulator_get(dev, "vddio");
	if (IS_ERR(ctx->vddio))
		return dev_err_probe(dev, PTR_ERR(ctx->vddio),
				     "failed to get vddio regulator\n");

	ctx->reset_gpio = devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH);
	if (IS_ERR(ctx->reset_gpio))
		return dev_err_probe(dev, PTR_ERR(ctx->reset_gpio),
				     "failed to get reset GPIO\n");

	ctx->enp_gpio = devm_gpiod_get(dev, "enp", GPIOD_OUT_LOW);
	if (IS_ERR(ctx->enp_gpio))
		return dev_err_probe(dev, PTR_ERR(ctx->enp_gpio),
				     "failed to get ENP GPIO\n");

	ctx->enn_gpio = devm_gpiod_get(dev, "enn", GPIOD_OUT_LOW);
	if (IS_ERR(ctx->enn_gpio))
		return dev_err_probe(dev, PTR_ERR(ctx->enn_gpio),
				     "failed to get ENN GPIO\n");

	dsi->lanes = 4;
	dsi->format = MIPI_DSI_FMT_RGB888;
	dsi->mode_flags = MIPI_DSI_MODE_VIDEO |
			  MIPI_DSI_MODE_VIDEO_BURST |
			  MIPI_DSI_MODE_LPM;

	drm_panel_init(&ctx->base, dev, &sharp_h130_funcs,
		       DRM_MODE_CONNECTOR_DSI);

	ret = drm_panel_of_backlight(&ctx->base);
	if (ret)
		return ret;

	drm_panel_add(&ctx->base);

	ret = mipi_dsi_attach(dsi);
	if (ret < 0) {
		drm_panel_remove(&ctx->base);
		return dev_err_probe(dev, ret, "failed to attach DSI panel\n");
	}

	return 0;
}

static void sharp_h130_remove(struct mipi_dsi_device *dsi)
{
	struct sharp_h130 *ctx = mipi_dsi_get_drvdata(dsi);
	int ret;

	ret = mipi_dsi_detach(dsi);
	if (ret < 0)
		dev_err(&dsi->dev, "failed to detach DSI panel: %d\n", ret);

	drm_panel_remove(&ctx->base);
}

static const struct of_device_id sharp_h130_of_match[] = {
	{ .compatible = "eebbk,h130-sharp-wqhd" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, sharp_h130_of_match);

static struct mipi_dsi_driver sharp_h130_driver = {
	.driver = {
		.name = "panel-sharp-h130-wqhd",
		.of_match_table = sharp_h130_of_match,
	},
	.probe = sharp_h130_probe,
	.remove = sharp_h130_remove,
};
module_mipi_dsi_driver(sharp_h130_driver);

MODULE_DESCRIPTION("EEBBK H130 dual-DSI Sharp WQHD panel bring-up driver");
MODULE_LICENSE("GPL");
