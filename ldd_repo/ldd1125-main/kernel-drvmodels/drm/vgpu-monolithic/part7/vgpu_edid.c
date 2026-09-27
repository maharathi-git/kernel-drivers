// SPDX-License-Identifier: GPL-2.0
/*
 * VGPU-2000 Part 7: EDID & Connector Detection
 *
 * Builds on Part 5/6 by replacing hardcoded drm_cvt_mode() modes with
 * proper EDID parsing from the hardware platform module.  New concepts:
 *
 *   - Reading EDID data from hardware (vgpu_hw_get_edid)
 *   - drm_connector_update_edid_property() -- publish EDID to userspace
 *   - drm_add_edid_modes() -- parse EDID and add modes to connector
 *   - Connector .detect callback -- read VGPU_CONN_STATUS register
 *   - DRM_MODE_CONNECTOR_VGA -- real connector type instead of VIRTUAL
 *
 * Copyright (c) 2024 TECH VEDA
 * Author: Raghu Bharadwaj
 */

#include <linux/module.h>
#include <linux/mod_devicetable.h>
#include <linux/platform_device.h>
#include <linux/interrupt.h>

#include <drm/drm_drv.h>
#include <drm/drm_file.h>
#include <drm/drm_ioctl.h>
#include <drm/drm_connector.h>
#include <drm/drm_modeset_helper_vtables.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_atomic_helper.h>
#include <drm/drm_simple_kms_helper.h>
#include <drm/drm_gem_shmem_helper.h>
#include <drm/drm_gem_framebuffer_helper.h>
#include <drm/drm_gem_atomic_helper.h>
#include <drm/drm_damage_helper.h>
#include <drm/drm_vblank.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_framebuffer.h>
#include <drm/drm_mode_config.h>
#include <drm/drm_edid.h>

#include "../hw/vgpu_hw_interface.h"

struct vgpu_device {
	struct drm_device drm;
	struct platform_device *pdev;
	void __iomem *regs;
	int vblank_irq;
	struct drm_connector connector;
	struct drm_simple_display_pipe pipe;
};

static inline struct vgpu_device *to_vgpu(struct drm_device *drm)
{
	return container_of(drm, struct vgpu_device, drm);
}

/* ================================================================
 * Connector -- EDID & Detection
 * ================================================================ */

static enum drm_connector_status
vgpu_connector_detect(struct drm_connector *conn, bool force)
{
	struct vgpu_device *vgpu = to_vgpu(conn->dev);
	u32 status;

	status = ioread32(vgpu->regs + VGPU_CONN_STATUS);

	dev_dbg(conn->dev->dev, "connector detect: status=%u\n", status);

	if (status == VGPU_CONN_CONNECTED)
		return connector_status_connected;

	return connector_status_disconnected;
}

static int vgpu_conn_get_modes(struct drm_connector *conn)
{
	const u8 *edid_raw = vgpu_hw_get_edid();
	struct edid *edid;
	int count;

	if (!edid_raw)
		return 0;

	edid = kmalloc(VGPU_HW_EDID_SIZE, GFP_KERNEL);
	if (!edid)
		return 0;
	memcpy(edid, edid_raw, VGPU_HW_EDID_SIZE);

	drm_connector_update_edid_property(conn, edid);
	count = drm_add_edid_modes(conn, edid);
	kfree(edid);
	return count;
}

static const struct drm_connector_helper_funcs vgpu_conn_helper_funcs = {
	.get_modes = vgpu_conn_get_modes,
};

static const struct drm_connector_funcs vgpu_conn_funcs = {
	.detect                 = vgpu_connector_detect,
	.reset                  = drm_atomic_helper_connector_reset,
	.fill_modes             = drm_helper_probe_single_connector_modes,
	.destroy                = drm_connector_cleanup,
	.atomic_duplicate_state = drm_atomic_helper_connector_duplicate_state,
	.atomic_destroy_state   = drm_atomic_helper_connector_destroy_state,
};

/* ================================================================
 * Simple Display Pipe
 * ================================================================ */

static const u32 vgpu_pipe_formats[] = {
	DRM_FORMAT_XRGB8888,
	DRM_FORMAT_ARGB8888,
	DRM_FORMAT_RGB888,
};

static void vgpu_pipe_update(struct drm_simple_display_pipe *pipe,
			     struct drm_plane_state *old_state);

static void vgpu_pipe_enable(struct drm_simple_display_pipe *pipe,
			     struct drm_crtc_state *crtc_state,
			     struct drm_plane_state *plane_state)
{
	struct vgpu_device *vgpu = to_vgpu(pipe->crtc.dev);
	struct drm_display_mode *mode = &crtc_state->adjusted_mode;

	iowrite32(mode->hdisplay, vgpu->regs + VGPU_MODE_HDISPLAY);
	iowrite32(mode->vdisplay, vgpu->regs + VGPU_MODE_VDISPLAY);
	iowrite32(drm_mode_vrefresh(mode) * 1000,
		  vgpu->regs + VGPU_MODE_VREFRESH);

	iowrite32(VGPU_CTRL_ENABLE | VGPU_CTRL_VBLANK_EN,
		  vgpu->regs + VGPU_CTRL);

	dev_info(vgpu->drm.dev, "display enabled: %dx%d@%dHz\n",
		 mode->hdisplay, mode->vdisplay, drm_mode_vrefresh(mode));

	vgpu_pipe_update(pipe, NULL);
}

static void vgpu_pipe_disable(struct drm_simple_display_pipe *pipe)
{
	struct vgpu_device *vgpu = to_vgpu(pipe->crtc.dev);
	struct drm_crtc *crtc = &pipe->crtc;

	iowrite32(0, vgpu->regs + VGPU_CTRL);

	if (crtc->state->event) {
		spin_lock_irq(&crtc->dev->event_lock);
		drm_crtc_send_vblank_event(crtc, crtc->state->event);
		crtc->state->event = NULL;
		spin_unlock_irq(&crtc->dev->event_lock);
	}

	dev_info(vgpu->drm.dev, "display disabled\n");
}

static void vgpu_pipe_update(struct drm_simple_display_pipe *pipe,
			     struct drm_plane_state *old_state)
{
	struct vgpu_device *vgpu = to_vgpu(pipe->crtc.dev);
	struct drm_plane_state *state = pipe->plane.state;
	struct drm_shadow_plane_state *shadow_state;
	struct drm_framebuffer *fb;

	if (!state || !state->fb)
		return;

	fb = state->fb;
	shadow_state = to_drm_shadow_plane_state(state);

	iowrite32(fb->width, vgpu->regs + VGPU_FB_WIDTH);
	iowrite32(fb->height, vgpu->regs + VGPU_FB_HEIGHT);
	iowrite32(fb->pitches[0], vgpu->regs + VGPU_FB_STRIDE);
	iowrite32(fb->format->format, vgpu->regs + VGPU_FB_FORMAT);

	if (shadow_state->data[0].vaddr)
		vgpu_hw_page_flip(shadow_state->data[0].vaddr);

	if (state->crtc && state->crtc->state->event) {
		spin_lock_irq(&state->crtc->dev->event_lock);
		drm_crtc_send_vblank_event(state->crtc,
					   state->crtc->state->event);
		state->crtc->state->event = NULL;
		spin_unlock_irq(&state->crtc->dev->event_lock);
	}
}

static int vgpu_pipe_enable_vblank(struct drm_simple_display_pipe *pipe)
{
	struct vgpu_device *vgpu = to_vgpu(pipe->crtc.dev);

	vgpu_hw_enable_vblank(true);
	iowrite32(~VGPU_INT_VBLANK & VGPU_INT_ALL,
		  vgpu->regs + VGPU_INT_MASK);
	return 0;
}

static void vgpu_pipe_disable_vblank(struct drm_simple_display_pipe *pipe)
{
	struct vgpu_device *vgpu = to_vgpu(pipe->crtc.dev);

	vgpu_hw_enable_vblank(false);
	iowrite32(VGPU_INT_ALL, vgpu->regs + VGPU_INT_MASK);
}

static const struct drm_simple_display_pipe_funcs vgpu_pipe_funcs = {
	.enable         = vgpu_pipe_enable,
	.disable        = vgpu_pipe_disable,
	.update         = vgpu_pipe_update,
	.enable_vblank  = vgpu_pipe_enable_vblank,
	.disable_vblank = vgpu_pipe_disable_vblank,
	DRM_GEM_SIMPLE_DISPLAY_PIPE_SHADOW_PLANE_FUNCS,
};

/* ================================================================
 * Vblank IRQ Handler
 * ================================================================ */

static irqreturn_t vgpu_vblank_isr(int irq, void *data)
{
	struct vgpu_device *vgpu = data;
	u32 status;

	status = ioread32(vgpu->regs + VGPU_INT_STATUS);
	if (!status)
		return IRQ_NONE;

	iowrite32(status, vgpu->regs + VGPU_INT_STATUS);

	if (status & VGPU_INT_VBLANK)
		drm_crtc_handle_vblank(&vgpu->pipe.crtc);

	return IRQ_HANDLED;
}

/* ================================================================
 * Mode Config
 * ================================================================ */

static const struct drm_mode_config_funcs vgpu_mode_config_funcs = {
	.fb_create     = drm_gem_fb_create_with_dirty,
	.atomic_check  = drm_atomic_helper_check,
	.atomic_commit = drm_atomic_helper_commit,
};

static int vgpu_mode_config_init(struct drm_device *drm)
{
	int ret;

	ret = drmm_mode_config_init(drm);
	if (ret)
		return ret;

	drm->mode_config.min_width  = VGPU_HW_MIN_WIDTH;
	drm->mode_config.min_height = VGPU_HW_MIN_HEIGHT;
	drm->mode_config.max_width  = VGPU_HW_MAX_WIDTH;
	drm->mode_config.max_height = VGPU_HW_MAX_HEIGHT;
	drm->mode_config.preferred_depth = 24;
	drm->mode_config.funcs = &vgpu_mode_config_funcs;

	return 0;
}

/* ================================================================
 * DRM Driver
 * ================================================================ */

DEFINE_DRM_GEM_FOPS(vgpu_fops);

static const struct drm_driver vgpu_driver = {
	.driver_features = DRIVER_MODESET | DRIVER_GEM | DRIVER_ATOMIC,
	.fops            = &vgpu_fops,
	.name            = "vgpu",
	.desc            = "VGPU-2000 Virtual Display Controller",
	.major           = 1,
	.minor           = 6,

	DRM_GEM_SHMEM_DRIVER_OPS,
};

/* ================================================================
 * Platform Driver
 * ================================================================ */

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

	vgpu->regs = vgpu_hw_map_regs();
	if (!vgpu->regs) {
		dev_err(&pdev->dev, "failed to map hw registers\n");
		return -ENOMEM;
	}

	vgpu->vblank_irq = vgpu_hw_get_vblank_irq();

	ret = vgpu_mode_config_init(drm);
	if (ret)
		goto err_unmap;

	ret = drm_connector_init(drm, &vgpu->connector,
				 &vgpu_conn_funcs, DRM_MODE_CONNECTOR_VGA);
	if (ret)
		goto err_unmap;
	drm_connector_helper_add(&vgpu->connector, &vgpu_conn_helper_funcs);

	ret = drm_simple_display_pipe_init(drm, &vgpu->pipe,
					   &vgpu_pipe_funcs,
					   vgpu_pipe_formats,
					   ARRAY_SIZE(vgpu_pipe_formats),
					   NULL, &vgpu->connector);
	if (ret)
		goto err_unmap;

	ret = drm_vblank_init(drm, 1);
	if (ret)
		goto err_unmap;

	if (vgpu->vblank_irq > 0) {
		ret = request_irq(vgpu->vblank_irq, vgpu_vblank_isr,
				  IRQF_SHARED, "vgpu-vblank", vgpu);
		if (ret) {
			dev_warn(&pdev->dev, "vblank IRQ %d failed: %d\n",
				 vgpu->vblank_irq, ret);
			vgpu->vblank_irq = 0;
		}
	}

	drm_mode_config_reset(drm);

	ret = drm_dev_register(drm, 0);
	if (ret)
		goto err_irq;

	dev_info(&pdev->dev,
		 "VGPU-2000 Part 7: EDID & Connector Detection registered\n");
	return 0;

err_irq:
	if (vgpu->vblank_irq > 0)
		free_irq(vgpu->vblank_irq, vgpu);
err_unmap:
	vgpu_hw_unmap_regs();
	return ret;
}

static void vgpu_remove(struct platform_device *pdev)
{
	struct vgpu_device *vgpu = platform_get_drvdata(pdev);

	drm_atomic_helper_shutdown(&vgpu->drm);
	drm_dev_unregister(&vgpu->drm);

	if (vgpu->vblank_irq > 0)
		free_irq(vgpu->vblank_irq, vgpu);

	vgpu_hw_unmap_regs();
	dev_info(&pdev->dev, "VGPU-2000 DRM device unregistered\n");
}

static void vgpu_shutdown(struct platform_device *pdev)
{
	drm_atomic_helper_shutdown(platform_get_drvdata(pdev));
}

static const struct platform_device_id vgpu_id_table[] = {
	{ .name = VGPU_DEV_NAME },
	{ },
};
MODULE_DEVICE_TABLE(platform, vgpu_id_table);

static struct platform_driver vgpu_platform_driver = {
	.probe    = vgpu_probe,
	.remove   = vgpu_remove,
	.shutdown = vgpu_shutdown,
	.id_table = vgpu_id_table,
	.driver   = {
		.name = VGPU_DEV_NAME,
	},
};

module_platform_driver(vgpu_platform_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Raghu Bharadwaj");
MODULE_DESCRIPTION("VGPU-2000 Part 7: EDID & Connector Detection");
