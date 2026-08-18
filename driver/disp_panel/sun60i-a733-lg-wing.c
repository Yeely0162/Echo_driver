// SPDX-License-Identifier: GPL-2.0
// Modified for Orange Pi Zero 3W (Allwinner A733)
// Original: https://github.com/Forairaaaaa/rebecca_drivers/tree/main/drivers/disp_panel
// Screen: Visionox RM692C9 (LG Wing 3.92" 1080x1240 G-OLED MIPI DSI)

#include <linux/backlight.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regulator/consumer.h>

#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>

#include <video/mipi_display.h>

struct visionox_rm692c9_panel {
	struct drm_panel panel;
	struct mipi_dsi_device *dsi;
	struct gpio_desc *reset_gpio;
};

static inline struct visionox_rm692c9_panel *
to_visionox_rm692c9_panel(struct drm_panel *panel)
{
	return container_of(panel, struct visionox_rm692c9_panel, panel);
}

static void visionox_rm692c9_panel_reset(struct visionox_rm692c9_panel *ctx)
{
	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	msleep(200);
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	msleep(120);
}

static int visionox_rm692c9_panel_on(struct mipi_dsi_device *dsi)
{
	int ret;
	u8 payload[3];

	/* 0xFE 0x00 */
	payload[0] = 0x00;
	ret = mipi_dsi_dcs_write(dsi, 0xFE, payload, 1);
	if (ret < 0)
		return ret;

	/* 0xC2 0x08 */
	payload[0] = 0x08;
	ret = mipi_dsi_dcs_write(dsi, 0xC2, payload, 1);
	if (ret < 0)
		return ret;

	/* 0x35 0x00 */
	payload[0] = 0x00;
	ret = mipi_dsi_dcs_write(dsi, 0x35, payload, 1);
	if (ret < 0)
		return ret;

	/* 0x51 0x07 0xFF */
	payload[0] = 0x07;
	payload[1] = 0xFF;
	ret = mipi_dsi_dcs_write(dsi, 0x51, payload, 2);
	if (ret < 0)
		return ret;

	/* 0x11 - Sleep Out */
	ret = mipi_dsi_dcs_write(dsi, MIPI_DCS_EXIT_SLEEP_MODE, NULL, 0);
	if (ret < 0)
		return ret;

	msleep(120);

	/* 0x29 - Display On */
	ret = mipi_dsi_dcs_write(dsi, MIPI_DCS_SET_DISPLAY_ON, NULL, 0);
	if (ret < 0)
		return ret;

	msleep(80);

	return 0;
}

static void visionox_rm692c9_panel_off(struct visionox_rm692c9_panel *ctx)
{
	mipi_dsi_dcs_set_display_off(ctx->dsi);
	msleep(120);
	mipi_dsi_dcs_enter_sleep_mode(ctx->dsi);
	msleep(120);
	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
}

static int visionox_rm692c9_panel_prepare(struct drm_panel *panel)
{
	struct visionox_rm692c9_panel *ctx = to_visionox_rm692c9_panel(panel);
	int ret;

	visionox_rm692c9_panel_reset(ctx);

	ret = visionox_rm692c9_panel_on(ctx->dsi);
	if (ret)
		return ret;

	return 0;
}

static int visionox_rm692c9_panel_unprepare(struct drm_panel *panel)
{
	struct visionox_rm692c9_panel *ctx = to_visionox_rm692c9_panel(panel);

	visionox_rm692c9_panel_off(ctx);

	return 0;
}

static const struct drm_display_mode panel_mode = {
	.clock = 83333,
	.hdisplay = 1080,
	.hsync_start = 1080 + 28,
	.hsync_end = 1080 + 28 + 4,
	.htotal = 1080 + 28 + 4 + 36,

	.vdisplay = 1240,
	.vsync_start = 1240 + 16,
	.vsync_end = 1240 + 16 + 4,
	.vtotal = 1240 + 16 + 4 + 8,

	.width_mm = 65,
	.height_mm = 75,
};

static int visionox_rm692c9_panel_get_modes(struct drm_panel *panel,
					    struct drm_connector *connector)
{
	struct drm_display_mode *mode;

	mode = drm_mode_duplicate(connector->dev, &panel_mode);
	if (!mode) {
		return -ENOMEM;
	}

	drm_mode_set_name(mode);
	mode->type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED;

	connector->display_info.width_mm = mode->width_mm;
	connector->display_info.height_mm = mode->height_mm;

	drm_mode_probed_add(connector, mode);

	return 1;
}

static const struct drm_panel_funcs visionox_rm692c9_panel_funcs = {
	.prepare = visionox_rm692c9_panel_prepare,
	.unprepare = visionox_rm692c9_panel_unprepare,
	.get_modes = visionox_rm692c9_panel_get_modes,
};

static int visionox_rm692c9_panel_bl_update_status(struct backlight_device *bl)
{
	struct mipi_dsi_device *dsi = bl_get_data(bl);
	u16 brightness = bl->props.brightness;

	u8 payload[2] = {
		brightness >> 8,
		brightness & 0xff,
	};

	return mipi_dsi_dcs_write(dsi, MIPI_DCS_SET_DISPLAY_BRIGHTNESS, payload,
				  sizeof(payload));
}

static int visionox_rm692c9_panel_bl_get_brightness(struct backlight_device *bl)
{
	struct mipi_dsi_device *dsi = bl_get_data(bl);
	u16 brightness;
	int ret;

	ret = mipi_dsi_dcs_get_display_brightness(dsi, &brightness);
	if (ret < 0) {
		return ret;
	}

	return brightness;
}

static const struct backlight_ops visionox_rm692c9_panel_bl_ops = {
	.update_status = visionox_rm692c9_panel_bl_update_status,
	.get_brightness = visionox_rm692c9_panel_bl_get_brightness,
};

static struct backlight_device *
visionox_rm692c9_panel_create_backlight(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	const struct backlight_properties props = {
		.type = BACKLIGHT_RAW,
		.brightness = 2047,
		.max_brightness = 2047,
	};

	return devm_backlight_device_register(dev, dev_name(dev), dev, dsi,
					      &visionox_rm692c9_panel_bl_ops,
					      &props);
}

static int visionox_rm692c9_panel_probe(struct mipi_dsi_device *dsi)
{
	struct visionox_rm692c9_panel *ctx;
	int ret;

	dev_info(&dsi->dev, "dsi panel: %s\n",
		 (char *)of_get_property(dsi->dev.of_node, "compatible", NULL));

	ctx = devm_kzalloc(&dsi->dev, sizeof(*ctx), GFP_KERNEL);
	if (!ctx) {
		return -ENOMEM;
	}
	mipi_dsi_set_drvdata(dsi, ctx);
	ctx->dsi = dsi;

	ctx->panel.prepare_prev_first = true;
	drm_panel_init(&ctx->panel, &dsi->dev, &visionox_rm692c9_panel_funcs,
		       DRM_MODE_CONNECTOR_DSI);

	ctx->reset_gpio =
		devm_gpiod_get_optional(&dsi->dev, "reset", GPIOD_OUT_LOW);
	if (IS_ERR(ctx->reset_gpio)) {
		return dev_err_probe(&dsi->dev, PTR_ERR(ctx->reset_gpio),
				     "Couldn't get our reset GPIO\n");
	}

	ctx->panel.backlight = visionox_rm692c9_panel_create_backlight(dsi);
	if (IS_ERR(ctx->panel.backlight)) {
		ret = PTR_ERR(ctx->panel.backlight);
		dev_err(&dsi->dev, "Failed to create backlight: %d\n", ret);
		return ret;
	}

	drm_panel_add(&ctx->panel);

	dsi->mode_flags = MIPI_DSI_MODE_VIDEO_HSE | MIPI_DSI_MODE_VIDEO |
			  MIPI_DSI_MODE_LPM | MIPI_DSI_CLOCK_NON_CONTINUOUS;
	dsi->format = MIPI_DSI_FMT_RGB888;
	dsi->lanes = 4;
	dev_info(&dsi->dev, "lanes: %d\n", dsi->lanes);

	ret = mipi_dsi_attach(dsi);
	if (ret) {
		drm_panel_remove(&ctx->panel);
	}

	return ret;
}

static void visionox_rm692c9_panel_remove(struct mipi_dsi_device *dsi)
{
	struct visionox_rm692c9_panel *ctx = mipi_dsi_get_drvdata(dsi);

	mipi_dsi_detach(dsi);
	drm_panel_remove(&ctx->panel);
}

static const struct of_device_id visionox_rm692c9_of_match[] = {
	{ .compatible = "visionox,rm692c9" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, visionox_rm692c9_of_match);

static struct mipi_dsi_driver visionox_rm692c9_panel_driver = {
    .driver =
        {
            .name = "panel-visionox-rm692c9",
            .of_match_table = visionox_rm692c9_of_match,
        },
    .probe = visionox_rm692c9_panel_probe,
    .remove = visionox_rm692c9_panel_remove,
};
module_mipi_dsi_driver(visionox_rm692c9_panel_driver);

MODULE_AUTHOR("Yeely");
MODULE_DESCRIPTION(
	"Visionox RM692C9 DSI Panel Driver (LG Wing 3.92 1080x1240 G-OLED)");
MODULE_LICENSE("GPL");