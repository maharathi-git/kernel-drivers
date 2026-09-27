// SPDX-License-Identifier: GPL-2.0
/*
 * VGPU-2000 Part 9: Color Management (Gamma LUT)
 *
 * Builds on Part 8's explicit CRTC/plane/encoder structure by adding
 * gamma LUT support to the CRTC for color management.
 *
 * Key concepts:
 *   - drm_crtc_enable_color_mgmt() -- adds GAMMA_LUT property to CRTC
 *   - drm_mode_crtc_set_gamma_size() -- legacy gamma table size
 *   - atomic_check validation of gamma LUT size
 *   - Programming gamma LUT registers in atomic_flush
 *   - Explicit CRTC, primary plane, cursor plane, encoder (not simple pipe)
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
#include <drm/drm_atomic.h>
#include <drm/drm_gem_shmem_helper.h>
#include <drm/drm_gem_framebuffer_helper.h>
#include <drm/drm_gem_atomic_helper.h>
#include <drm/drm_damage_helper.h>
#include <drm/drm_vblank.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_framebuffer.h>
#include <drm/drm_mode_config.h>
#include <drm/drm_edid.h>
#include <drm/drm_encoder.h>
#include <drm/drm_crtc.h>
#include <drm/drm_plane.h>
#include <drm/drm_color_mgmt.h>
#include <drm/drm_blend.h>

#include "../hw/vgpu_hw_interface.h"

#define VGPU_GAMMA_SIZE		256
#define VGPU_CURSOR_W		64
#define VGPU_CURSOR_H		64

struct vgpu_device {
	struct drm_device drm;
	struct platform_device *pdev;
	void __iomem *regs;
	int vblank_irq;

	struct drm_crtc crtc;
	struct drm_plane primary;
	struct drm_plane cursor;
	struct drm_encoder encoder;
	struct drm_connector connector;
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
 * Encoder
 * ================================================================ */

static const struct drm_encoder_funcs vgpu_encoder_funcs = {
	.destroy = drm_encoder_cleanup,
};

/* ================================================================
 * Primary Plane
 * ================================================================ */

static const u32 vgpu_primary_formats[] = {
	DRM_FORMAT_XRGB8888,
	DRM_FORMAT_ARGB8888,
	DRM_FORMAT_RGB888,
};

static int vgpu_primary_atomic_check(struct drm_plane *plane,
				     struct drm_atomic_state *state)
{
	struct drm_plane_state *new_state =
		drm_atomic_get_new_plane_state(state, plane);
	struct drm_crtc_state *crtc_state;

	if (!new_state->crtc)
		return 0;

	crtc_state = drm_atomic_get_new_crtc_state(state, new_state->crtc);
	if (!crtc_state)
		return -EINVAL;

	return drm_atomic_helper_check_plane_state(new_state, crtc_state,
						   DRM_PLANE_NO_SCALING,
						   DRM_PLANE_NO_SCALING,
						   false, true);
}

static void vgpu_primary_atomic_update(struct drm_plane *plane,
				       struct drm_atomic_state *state)
{
	struct drm_plane_state *new_state =
		drm_atomic_get_new_plane_state(state, plane);
	struct vgpu_device *vgpu = to_vgpu(plane->dev);
	struct drm_shadow_plane_state *shadow_state;
	struct drm_framebuffer *fb;

	if (!new_state || !new_state->fb)
		return;

	fb = new_state->fb;
	shadow_state = to_drm_shadow_plane_state(new_state);

	iowrite32(fb->width, vgpu->regs + VGPU_FB_WIDTH);
	iowrite32(fb->height, vgpu->regs + VGPU_FB_HEIGHT);
	iowrite32(fb->pitches[0], vgpu->regs + VGPU_FB_STRIDE);
	iowrite32(fb->format->format, vgpu->regs + VGPU_FB_FORMAT);

	if (shadow_state->data[0].vaddr)
		vgpu_hw_page_flip(shadow_state->data[0].vaddr);
}

static void vgpu_primary_atomic_disable(struct drm_plane *plane,
					struct drm_atomic_state *state)
{
	struct vgpu_device *vgpu = to_vgpu(plane->dev);

	iowrite32(0, vgpu->regs + VGPU_FB_WIDTH);
	iowrite32(0, vgpu->regs + VGPU_FB_HEIGHT);
}

static const struct drm_plane_helper_funcs vgpu_primary_helper_funcs = {
	.atomic_check   = vgpu_primary_atomic_check,
	.atomic_update  = vgpu_primary_atomic_update,
	.atomic_disable = vgpu_primary_atomic_disable,
	DRM_GEM_SHADOW_PLANE_HELPER_FUNCS,
};

static const struct drm_plane_funcs vgpu_primary_funcs = {
	.update_plane   = drm_atomic_helper_update_plane,
	.disable_plane  = drm_atomic_helper_disable_plane,
	.reset          = drm_atomic_helper_plane_reset,
	.destroy        = drm_plane_cleanup,
	.atomic_duplicate_state = drm_atomic_helper_plane_duplicate_state,
	.atomic_destroy_state   = drm_atomic_helper_plane_destroy_state,
};

/* ================================================================
 * Cursor Plane
 * ================================================================ */

static const u32 vgpu_cursor_formats[] = {
	DRM_FORMAT_ARGB8888,
};

static int vgpu_cursor_atomic_check(struct drm_plane *plane,
				    struct drm_atomic_state *state)
{
	struct drm_plane_state *new_state =
		drm_atomic_get_new_plane_state(state, plane);
	struct drm_crtc_state *crtc_state;

	if (!new_state->crtc)
		return 0;

	crtc_state = drm_atomic_get_new_crtc_state(state, new_state->crtc);
	if (!crtc_state)
		return -EINVAL;

	/* Cursor must be 64x64 */
	if (new_state->fb) {
		if (new_state->fb->width != VGPU_CURSOR_W ||
		    new_state->fb->height != VGPU_CURSOR_H)
			return -EINVAL;
	}

	return drm_atomic_helper_check_plane_state(new_state, crtc_state,
						   DRM_PLANE_NO_SCALING,
						   DRM_PLANE_NO_SCALING,
						   true, true);
}

static void vgpu_cursor_atomic_update(struct drm_plane *plane,
				      struct drm_atomic_state *state)
{
	struct drm_plane_state *new_state =
		drm_atomic_get_new_plane_state(state, plane);
	struct vgpu_device *vgpu = to_vgpu(plane->dev);
	u32 pos;

	if (!new_state || !new_state->fb || !new_state->crtc)
		return;

	pos = ((new_state->crtc_y & 0xFFFF) << 16) |
	      (new_state->crtc_x & 0xFFFF);

	iowrite32(1, vgpu->regs + VGPU_CURSOR_CTRL);
	iowrite32(pos, vgpu->regs + VGPU_CURSOR_POS);
	iowrite32((VGPU_CURSOR_H << 16) | VGPU_CURSOR_W,
		  vgpu->regs + VGPU_CURSOR_SIZE);
}

static void vgpu_cursor_atomic_disable(struct drm_plane *plane,
				       struct drm_atomic_state *state)
{
	struct vgpu_device *vgpu = to_vgpu(plane->dev);

	iowrite32(0, vgpu->regs + VGPU_CURSOR_CTRL);
}

static const struct drm_plane_helper_funcs vgpu_cursor_helper_funcs = {
	.atomic_check   = vgpu_cursor_atomic_check,
	.atomic_update  = vgpu_cursor_atomic_update,
	.atomic_disable = vgpu_cursor_atomic_disable,
	DRM_GEM_SHADOW_PLANE_HELPER_FUNCS,
};

static const struct drm_plane_funcs vgpu_cursor_funcs = {
	.update_plane   = drm_atomic_helper_update_plane,
	.disable_plane  = drm_atomic_helper_disable_plane,
	.reset          = drm_atomic_helper_plane_reset,
	.destroy        = drm_plane_cleanup,
	.atomic_duplicate_state = drm_atomic_helper_plane_duplicate_state,
	.atomic_destroy_state   = drm_atomic_helper_plane_destroy_state,
};

/* ================================================================
 * CRTC -- with Color Management (Gamma LUT)
 * ================================================================ */

static int vgpu_crtc_atomic_check(struct drm_crtc *crtc,
				  struct drm_atomic_state *state)
{
	struct drm_crtc_state *crtc_state =
		drm_atomic_get_new_crtc_state(state, crtc);

	if (crtc_state->color_mgmt_changed) {
		/* Validate gamma LUT size if present */
		if (crtc_state->gamma_lut) {
			size_t count = crtc_state->gamma_lut->length /
				       sizeof(struct drm_color_lut);
			if (count != VGPU_GAMMA_SIZE)
				return -EINVAL;
		}
	}

	return 0;
}

static void vgpu_crtc_atomic_enable(struct drm_crtc *crtc,
				    struct drm_atomic_state *state)
{
	struct vgpu_device *vgpu = to_vgpu(crtc->dev);
	struct drm_display_mode *mode = &crtc->state->adjusted_mode;

	iowrite32(mode->hdisplay, vgpu->regs + VGPU_MODE_HDISPLAY);
	iowrite32(mode->vdisplay, vgpu->regs + VGPU_MODE_VDISPLAY);
	iowrite32(drm_mode_vrefresh(mode) * 1000,
		  vgpu->regs + VGPU_MODE_VREFRESH);

	iowrite32(VGPU_CTRL_ENABLE | VGPU_CTRL_VBLANK_EN,
		  vgpu->regs + VGPU_CTRL);

	dev_info(vgpu->drm.dev, "display enabled: %dx%d@%dHz\n",
		 mode->hdisplay, mode->vdisplay, drm_mode_vrefresh(mode));
}

static void vgpu_crtc_atomic_disable(struct drm_crtc *crtc,
				     struct drm_atomic_state *state)
{
	struct vgpu_device *vgpu = to_vgpu(crtc->dev);

	iowrite32(0, vgpu->regs + VGPU_CTRL);

	if (crtc->state->event) {
		spin_lock_irq(&crtc->dev->event_lock);
		drm_crtc_send_vblank_event(crtc, crtc->state->event);
		crtc->state->event = NULL;
		spin_unlock_irq(&crtc->dev->event_lock);
	}

	dev_info(vgpu->drm.dev, "display disabled\n");
}

static void vgpu_crtc_atomic_flush(struct drm_crtc *crtc,
				   struct drm_atomic_state *state)
{
	struct vgpu_device *vgpu = to_vgpu(crtc->dev);

	/* Program gamma LUT if changed */
	if (crtc->state->color_mgmt_changed && crtc->state->gamma_lut) {
		struct drm_color_lut *lut =
			(struct drm_color_lut *)crtc->state->gamma_lut->data;
		int i;

		for (i = 0; i < VGPU_GAMMA_SIZE; i++) {
			u32 entry = ((lut[i].red >> 8) << 16) |
				    ((lut[i].green >> 8) << 8) |
				    (lut[i].blue >> 8);
			iowrite32(entry, vgpu->regs + VGPU_GAMMA_LUT + i * 4);
		}

		dev_dbg(vgpu->drm.dev, "gamma LUT programmed (%d entries)\n",
			VGPU_GAMMA_SIZE);
	}

	/* Send completion event */
	if (crtc->state->event) {
		spin_lock_irq(&crtc->dev->event_lock);
		drm_crtc_send_vblank_event(crtc, crtc->state->event);
		crtc->state->event = NULL;
		spin_unlock_irq(&crtc->dev->event_lock);
	}
}

static const struct drm_crtc_helper_funcs vgpu_crtc_helper_funcs = {
	.atomic_check   = vgpu_crtc_atomic_check,
	.atomic_enable  = vgpu_crtc_atomic_enable,
	.atomic_disable = vgpu_crtc_atomic_disable,
	.atomic_flush   = vgpu_crtc_atomic_flush,
};

static int vgpu_crtc_enable_vblank(struct drm_crtc *crtc)
{
	struct vgpu_device *vgpu = to_vgpu(crtc->dev);

	vgpu_hw_enable_vblank(true);
	iowrite32(~VGPU_INT_VBLANK & VGPU_INT_ALL,
		  vgpu->regs + VGPU_INT_MASK);
	return 0;
}

static void vgpu_crtc_disable_vblank(struct drm_crtc *crtc)
{
	struct vgpu_device *vgpu = to_vgpu(crtc->dev);

	vgpu_hw_enable_vblank(false);
	iowrite32(VGPU_INT_ALL, vgpu->regs + VGPU_INT_MASK);
}

static const struct drm_crtc_funcs vgpu_crtc_funcs = {
	.reset                  = drm_atomic_helper_crtc_reset,
	.destroy                = drm_crtc_cleanup,
	.set_config             = drm_atomic_helper_set_config,
	.page_flip              = drm_atomic_helper_page_flip,
	.atomic_duplicate_state = drm_atomic_helper_crtc_duplicate_state,
	.atomic_destroy_state   = drm_atomic_helper_crtc_destroy_state,
	.enable_vblank          = vgpu_crtc_enable_vblank,
	.disable_vblank         = vgpu_crtc_disable_vblank,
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
		drm_crtc_handle_vblank(&vgpu->crtc);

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
	.minor           = 8,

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

	/* --- Primary plane --- */
	ret = drm_universal_plane_init(drm, &vgpu->primary, 0,
				       &vgpu_primary_funcs,
				       vgpu_primary_formats,
				       ARRAY_SIZE(vgpu_primary_formats),
				       NULL, DRM_PLANE_TYPE_PRIMARY, NULL);
	if (ret)
		goto err_unmap;
	drm_plane_helper_add(&vgpu->primary, &vgpu_primary_helper_funcs);

	/* --- Cursor plane --- */
	ret = drm_universal_plane_init(drm, &vgpu->cursor, 0,
				       &vgpu_cursor_funcs,
				       vgpu_cursor_formats,
				       ARRAY_SIZE(vgpu_cursor_formats),
				       NULL, DRM_PLANE_TYPE_CURSOR, NULL);
	if (ret)
		goto err_unmap;
	drm_plane_helper_add(&vgpu->cursor, &vgpu_cursor_helper_funcs);

	/* --- CRTC --- */
	ret = drm_crtc_init_with_planes(drm, &vgpu->crtc,
					&vgpu->primary, &vgpu->cursor,
					&vgpu_crtc_funcs, NULL);
	if (ret)
		goto err_unmap;
	drm_crtc_helper_add(&vgpu->crtc, &vgpu_crtc_helper_funcs);

	/* Gamma LUT: set legacy gamma size and enable color management */
	drm_mode_crtc_set_gamma_size(&vgpu->crtc, VGPU_GAMMA_SIZE);
	drm_crtc_enable_color_mgmt(&vgpu->crtc, 0, false, VGPU_GAMMA_SIZE);

	/* --- Encoder --- */
	ret = drm_encoder_init(drm, &vgpu->encoder, &vgpu_encoder_funcs,
			       DRM_MODE_ENCODER_DAC, NULL);
	if (ret)
		goto err_unmap;
	vgpu->encoder.possible_crtcs = drm_crtc_mask(&vgpu->crtc);

	/* --- Connector --- */
	ret = drm_connector_init(drm, &vgpu->connector,
				 &vgpu_conn_funcs, DRM_MODE_CONNECTOR_VGA);
	if (ret)
		goto err_unmap;
	drm_connector_helper_add(&vgpu->connector, &vgpu_conn_helper_funcs);

	ret = drm_connector_attach_encoder(&vgpu->connector, &vgpu->encoder);
	if (ret)
		goto err_unmap;

	/* --- Vblank --- */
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
		 "VGPU-2000 Part 9: Color Management (Gamma LUT) registered\n");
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
MODULE_DESCRIPTION("VGPU-2000 Part 9: Color Management (Gamma LUT)");
