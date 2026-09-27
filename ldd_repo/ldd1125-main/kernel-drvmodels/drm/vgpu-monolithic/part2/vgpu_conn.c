// SPDX-License-Identifier: GPL-2.0
/*
 * VGPU-2000 Part 2: Mode Configuration + Connector
 *
 * Builds on Part 1 by adding the mode configuration subsystem and a
 * virtual display connector with simulated display modes.  Userspace
 * can now enumerate connectors and their supported modes via
 * drmModeGetResources() / drmModeGetConnector().
 *
 * What's new over Part 1:
 *   - drmm_mode_config_init() initialises the mode config subsystem
 *   - drmm_connector_init() creates a VIRTUAL connector
 *   - .get_modes callback advertises 1024x768, 1920x1080, 640x480
 *   - .detect callback always returns connected
 *   - drm_mode_config_funcs provides atomic_check / atomic_commit
 *   - drm_mode_config_reset() initialises atomic state
 *
 * Copyright (c) 2024 TECH VEDA
 * Author: Raghu Bharadwaj
 */

#include <linux/module.h>
#include <linux/mod_devicetable.h>
#include <linux/platform_device.h>

#include <drm/drm_drv.h>
#include <drm/drm_file.h>
#include <drm/drm_ioctl.h>
#include <drm/drm_gem.h>
#include <drm/drm_mode_config.h>
#include <drm/drm_connector.h>
#include <drm/drm_modeset_helper_vtables.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_atomic_state_helper.h>
#include <drm/drm_gem_framebuffer_helper.h>
#include <drm/drm_modes.h>

#include "../hw/vgpu_hw_interface.h"

/* ---- Private device structure ---- */

struct vgpu_device {
	struct drm_device drm;
	struct platform_device *pdev;
	struct drm_connector connector;		/* NEW in Part 2 */
};

/* Container-of accessors */
static inline struct vgpu_device *to_vgpu(struct drm_device *drm)
{
	return container_of(drm, struct vgpu_device, drm);
}

static inline struct vgpu_device *conn_to_vgpu(struct drm_connector *conn)
{
	return container_of(conn, struct vgpu_device, connector);
}

/* ================================================================
 * Connector
 * ================================================================ */

/*
 * .detect -- always report connected (virtual display is always present)
 */
static enum drm_connector_status
vgpu_connector_detect(struct drm_connector *connector, bool force)
{
	return connector_status_connected;
}

/*
 * .get_modes -- advertise three standard display modes using CVT timings
 *
 * In a real driver this might read EDID from the hardware, but for the
 * virtual display controller we generate modes programmatically.
 */
static int vgpu_connector_get_modes(struct drm_connector *connector)
{
	int count = 0;
	struct drm_display_mode *mode;

	/* 1024x768 @ 60 Hz -- preferred mode */
	mode = drm_cvt_mode(connector->dev, 1024, 768, 60, false, false, false);
	if (mode) {
		mode->type = DRM_MODE_TYPE_PREFERRED | DRM_MODE_TYPE_DRIVER;
		drm_mode_probed_add(connector, mode);
		count++;
	}

	/* 1920x1080 @ 60 Hz */
	mode = drm_cvt_mode(connector->dev, 1920, 1080, 60, false, false, false);
	if (mode) {
		mode->type = DRM_MODE_TYPE_DRIVER;
		drm_mode_probed_add(connector, mode);
		count++;
	}

	/* 640x480 @ 60 Hz */
	mode = drm_cvt_mode(connector->dev, 640, 480, 60, false, false, false);
	if (mode) {
		mode->type = DRM_MODE_TYPE_DRIVER;
		drm_mode_probed_add(connector, mode);
		count++;
	}

	return count;
}

static const struct drm_connector_helper_funcs vgpu_conn_helper_funcs = {
	.get_modes = vgpu_connector_get_modes,
};

static const struct drm_connector_funcs vgpu_conn_funcs = {
	.detect			= vgpu_connector_detect,
	.fill_modes		= drm_helper_probe_single_connector_modes,
	.reset			= drm_atomic_helper_connector_reset,
	.atomic_duplicate_state	= drm_atomic_helper_connector_duplicate_state,
	.atomic_destroy_state	= drm_atomic_helper_connector_destroy_state,
};

/* ================================================================
 * Mode Configuration
 * ================================================================ */

static const struct drm_mode_config_funcs vgpu_mode_config_funcs = {
	.fb_create	= drm_gem_fb_create,
	.atomic_check	= drm_atomic_helper_check,
	.atomic_commit	= drm_atomic_helper_commit,
};

/* ---- File operations ---- */

DEFINE_DRM_GEM_FOPS(vgpu_fops);

/* ---- DRM driver descriptor ---- */

static const struct drm_driver vgpu_driver = {
	.driver_features = DRIVER_GEM | DRIVER_MODESET | DRIVER_ATOMIC,
	.fops            = &vgpu_fops,
	.name            = "vgpu",
	.desc            = "VGPU-2000 Virtual Display Controller",
	.major           = 1,
	.minor           = 1,
};

/* ---- Platform driver callbacks ---- */

static int vgpu_probe(struct platform_device *pdev)
{
	struct vgpu_device *vgpu;
	struct drm_device *drm;
	int ret;

	vgpu = devm_drm_dev_alloc(&pdev->dev, &vgpu_driver,
				  struct vgpu_device, drm);
	if (IS_ERR(vgpu))
		return PTR_ERR(vgpu);

	vgpu->pdev = pdev;
	drm = &vgpu->drm;
	platform_set_drvdata(pdev, vgpu);

	/* --- Mode configuration init (NEW) --- */
	ret = drmm_mode_config_init(drm);
	if (ret) {
		dev_err(&pdev->dev, "drmm_mode_config_init failed: %d\n", ret);
		return ret;
	}

	drm->mode_config.min_width  = VGPU_HW_MIN_WIDTH;
	drm->mode_config.min_height = VGPU_HW_MIN_HEIGHT;
	drm->mode_config.max_width  = VGPU_HW_MAX_WIDTH;
	drm->mode_config.max_height = VGPU_HW_MAX_HEIGHT;
	drm->mode_config.funcs      = &vgpu_mode_config_funcs;

	/* --- Connector init (NEW) --- */
	ret = drmm_connector_init(drm, &vgpu->connector, &vgpu_conn_funcs,
				  DRM_MODE_CONNECTOR_VIRTUAL, NULL);
	if (ret) {
		dev_err(&pdev->dev, "drmm_connector_init failed: %d\n", ret);
		return ret;
	}

	drm_connector_helper_add(&vgpu->connector, &vgpu_conn_helper_funcs);

	/* Initialise atomic state for all objects */
	drm_mode_config_reset(drm);

	/* Register device (creates /dev/dri/cardN) */
	ret = drm_dev_register(drm, 0);
	if (ret) {
		dev_err(&pdev->dev, "drm_dev_register failed: %d\n", ret);
		return ret;
	}

	dev_info(&pdev->dev,
		 "VGPU-2000 DRM device registered (mode config + connector)\n");
	return 0;
}

static void vgpu_remove(struct platform_device *pdev)
{
	struct vgpu_device *vgpu = platform_get_drvdata(pdev);

	drm_dev_unregister(&vgpu->drm);
	dev_info(&pdev->dev, "VGPU-2000 DRM device unregistered\n");
}

/* ---- Platform driver ---- */

static const struct platform_device_id vgpu_id_table[] = {
	{ .name = VGPU_DEV_NAME },
	{ },
};
MODULE_DEVICE_TABLE(platform, vgpu_id_table);

static struct platform_driver vgpu_platform_driver = {
	.probe    = vgpu_probe,
	.remove   = vgpu_remove,
	.id_table = vgpu_id_table,
	.driver   = {
		.name = VGPU_DEV_NAME,
	},
};

module_platform_driver(vgpu_platform_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Raghu Bharadwaj");
MODULE_DESCRIPTION("VGPU-2000 Part 2: Mode Configuration + Connector");
