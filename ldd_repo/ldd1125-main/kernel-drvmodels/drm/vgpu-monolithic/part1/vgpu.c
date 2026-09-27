// SPDX-License-Identifier: GPL-2.0
/*
 * VGPU-2000 Part 1: Minimal DRM Device Registration
 *
 * The simplest possible DRM driver -- registers a platform device as a
 * DRM device, creating /dev/dri/cardN.  No KMS, no GEM, no connectors.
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

#include "../hw/vgpu_hw_interface.h"

/* ---- Private device structure ---- */

struct vgpu_device {
	struct drm_device drm;
	struct platform_device *pdev;
};

/* Container-of accessor */
static inline struct vgpu_device *to_vgpu(struct drm_device *drm)
{
	return container_of(drm, struct vgpu_device, drm);
}

/* ---- File operations ---- */

DEFINE_DRM_GEM_FOPS(vgpu_fops);

/* ---- DRM driver descriptor ---- */

static const struct drm_driver vgpu_driver = {
	.driver_features = DRIVER_GEM,
	.fops            = &vgpu_fops,
	.name            = "vgpu",
	.desc            = "VGPU-2000 Virtual Display Controller",
	.major           = 1,
	.minor           = 0,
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

	ret = drm_dev_register(drm, 0);
	if (ret) {
		dev_err(&pdev->dev, "drm_dev_register failed: %d\n", ret);
		return ret;
	}

	dev_info(&pdev->dev, "VGPU-2000 DRM device registered\n");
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
	.probe  = vgpu_probe,
	.remove = vgpu_remove,
	.id_table = vgpu_id_table,
	.driver = {
		.name = VGPU_DEV_NAME,
	},
};

module_platform_driver(vgpu_platform_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Raghu Bharadwaj");
MODULE_DESCRIPTION("VGPU-2000 Part 1: Minimal DRM Device Registration");
