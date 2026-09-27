// SPDX-License-Identifier: GPL-2.0
/*
 * VGPU-2000 Part 8: Cursor Plane
 *
 * Switches from drm_simple_display_pipe (combined CRTC+plane+encoder)
 * to explicit drm_crtc_init_with_planes() + drm_universal_plane_init()
 * for plane management.  Adds a cursor plane on top of the primary.
 *
 * New concepts:
 *   - drm_universal_plane_init() for primary and cursor planes
 *   - drm_crtc_init_with_planes() binding planes to a CRTC
 *   - struct drm_crtc_helper_funcs (atomic_enable/disable/flush)
 *   - struct drm_plane_helper_funcs (atomic_check/update/disable)
 *   - Cursor plane programming (position, size, enable/disable)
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
#include <drm/drm_crtc.h>
#include <drm/drm_encoder.h>
#include <drm/drm_plane.h>
#include <drm/drm_modeset_helper_vtables.h>
#include <drm/drm_probe_helper.h>
#include <drm/drm_atomic.h>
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
#include <drm/drm_blend.h>

#include "../hw/vgpu_hw_interface.h"

/* ================================================================
 * Device Structure
 * ================================================================ */

struct vgpu_device {
	struct drm_device drm;
	struct platform_device *pdev;
	void __iomem *regs;
	int vblank_irq;
	struct drm_connector connector;
	struct drm_crtc crtc;
	struct drm_encoder encoder;
	struct drm_plane primary;
	struct drm_plane cursor;
};

static inline struct vgpu_device *to_vgpu(struct drm_device *drm)
{
	return container_of(drm, struct vgpu_device, drm);
}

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

	crtc_state = drm_atomic_get_crtc_state(state, new_state->crtc);
	if (IS_ERR(crtc_state))
		return PTR_ERR(crtc_state);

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

	if (!new_state->fb)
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
	.update_plane           = drm_atomic_helper_update_plane,
	.disable_plane          = drm_atomic_helper_disable_plane,
	.reset                  = drm_atomic_helper_plane_reset,
	.destroy                = drm_plane_cleanup,
	.atomic_duplicate_state = drm_atomic_helper_plane_duplicate_state,
	.atomic_destroy_state   = drm_atomic_helper_plane_destroy_state,
};

/* ================================================================
 * Cursor Plane
 * ================================================================ */

#define VGPU_CURSOR_MAX_W	64
#define VGPU_CURSOR_MAX_H	64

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

	crtc_state = drm_atomic_get_crtc_state(state, new_state->crtc);
	if (IS_ERR(crtc_state))
		return PTR_ERR(crtc_state);

	/* Cursor must be <= 64x64 */
	if (new_state->fb) {
		if (new_state->fb->width > VGPU_CURSOR_MAX_W ||
		    new_state->fb->height > VGPU_CURSOR_MAX_H) {
			drm_dbg_kms(plane->dev,
				    "cursor too large: %ux%u (max %ux%u)\n",
				    new_state->fb->width, new_state->fb->height,
				    VGPU_CURSOR_MAX_W, VGPU_CURSOR_MAX_H);
			return -EINVAL;
		}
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
	struct drm_shadow_plane_state *shadow_state;
	struct drm_framebuffer *fb;
	u32 x, y, w, h;
	u64 addr;

	if (!new_state->fb)
		return;

	fb = new_state->fb;
	shadow_state = to_drm_shadow_plane_state(new_state);

	x = new_state->crtc_x;
	y = new_state->crtc_y;
	w = fb->width;
	h = fb->height;

	/* Program cursor address */
	if (shadow_state->data[0].vaddr) {
		addr = (u64)(uintptr_t)shadow_state->data[0].vaddr;
		iowrite32(lower_32_bits(addr),
			  vgpu->regs + VGPU_CURSOR_ADDR_LO);
		iowrite32(upper_32_bits(addr),
			  vgpu->regs + VGPU_CURSOR_ADDR_HI);
	}

	/* Program cursor size: [31:16]=height [15:0]=width */
	iowrite32((h << 16) | w, vgpu->regs + VGPU_CURSOR_SIZE);

	/* Program cursor position: [31:16]=Y [15:0]=X */
	iowrite32((y << 16) | (x & 0xFFFF), vgpu->regs + VGPU_CURSOR_POS);

	/* Enable cursor */
	iowrite32(1, vgpu->regs + VGPU_CURSOR_CTRL);
}

static void vgpu_cursor_atomic_disable(struct drm_plane *plane,
					struct drm_atomic_state *state)
{
	struct vgpu_device *vgpu = to_vgpu(plane->dev);

	/* Disable cursor */
	iowrite32(0, vgpu->regs + VGPU_CURSOR_CTRL);
}

static const struct drm_plane_helper_funcs vgpu_cursor_helper_funcs = {
	.atomic_check   = vgpu_cursor_atomic_check,
	.atomic_update  = vgpu_cursor_atomic_update,
	.atomic_disable = vgpu_cursor_atomic_disable,
	DRM_GEM_SHADOW_PLANE_HELPER_FUNCS,
};

static const struct drm_plane_funcs vgpu_cursor_funcs = {
	.update_plane           = drm_atomic_helper_update_plane,
	.disable_plane          = drm_atomic_helper_disable_plane,
	.reset                  = drm_atomic_helper_plane_reset,
	.destroy                = drm_plane_cleanup,
	.atomic_duplicate_state = drm_atomic_helper_plane_duplicate_state,
	.atomic_destroy_state   = drm_atomic_helper_plane_destroy_state,
};

/* ================================================================
 * CRTC
 * ================================================================ */

static void vgpu_crtc_atomic_enable(struct drm_crtc *crtc,
				     struct drm_atomic_state *state)
{
	struct vgpu_device *vgpu = to_vgpu(crtc->dev);
	struct drm_crtc_state *crtc_state =
		drm_atomic_get_new_crtc_state(state, crtc);
	struct drm_display_mode *mode = &crtc_state->adjusted_mode;

	/* Program mode registers */
	iowrite32(mode->hdisplay, vgpu->regs + VGPU_MODE_HDISPLAY);
	iowrite32(mode->vdisplay, vgpu->regs + VGPU_MODE_VDISPLAY);
	iowrite32(drm_mode_vrefresh(mode) * 1000,
		  vgpu->regs + VGPU_MODE_VREFRESH);

	/* Enable controller */
	iowrite32(VGPU_CTRL_ENABLE | VGPU_CTRL_VBLANK_EN,
		  vgpu->regs + VGPU_CTRL);

	drm_crtc_vblank_on(crtc);

	dev_info(vgpu->drm.dev, "CRTC enabled: %dx%d@%dHz\n",
		 mode->hdisplay, mode->vdisplay, drm_mode_vrefresh(mode));
}

static void vgpu_crtc_atomic_disable(struct drm_crtc *crtc,
				      struct drm_atomic_state *state)
{
	struct vgpu_device *vgpu = to_vgpu(crtc->dev);

	drm_crtc_vblank_off(crtc);

	/* Disable controller */
	iowrite32(0, vgpu->regs + VGPU_CTRL);

	/* Send any pending flip_done event */
	if (crtc->state->event) {
		spin_lock_irq(&crtc->dev->event_lock);
		drm_crtc_send_vblank_event(crtc, crtc->state->event);
		crtc->state->event = NULL;
		spin_unlock_irq(&crtc->dev->event_lock);
	}

	dev_info(vgpu->drm.dev, "CRTC disabled\n");
}

static void vgpu_crtc_atomic_flush(struct drm_crtc *crtc,
				    struct drm_atomic_state *state)
{
	/* Send pending vblank event */
	if (crtc->state->event) {
		spin_lock_irq(&crtc->dev->event_lock);
		if (drm_crtc_vblank_get(crtc) == 0)
			drm_crtc_arm_vblank_event(crtc, crtc->state->event);
		else
			drm_crtc_send_vblank_event(crtc, crtc->state->event);
		crtc->state->event = NULL;
		spin_unlock_irq(&crtc->dev->event_lock);
	}
}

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

static const struct drm_crtc_helper_funcs vgpu_crtc_helper_funcs = {
	.atomic_enable  = vgpu_crtc_atomic_enable,
	.atomic_disable = vgpu_crtc_atomic_disable,
	.atomic_flush   = vgpu_crtc_atomic_flush,
};

static const struct drm_crtc_funcs vgpu_crtc_funcs = {
	.set_config             = drm_atomic_helper_set_config,
	.page_flip              = drm_atomic_helper_page_flip,
	.reset                  = drm_atomic_helper_crtc_reset,
	.destroy                = drm_crtc_cleanup,
	.atomic_duplicate_state = drm_atomic_helper_crtc_duplicate_state,
	.atomic_destroy_state   = drm_atomic_helper_crtc_destroy_state,
	.enable_vblank          = vgpu_crtc_enable_vblank,
	.disable_vblank         = vgpu_crtc_disable_vblank,
};

/* ================================================================
 * Connector
 * ================================================================ */

static int vgpu_conn_get_modes(struct drm_connector *conn)
{
	int count = 0;
	struct drm_display_mode *mode;

	mode = drm_cvt_mode(conn->dev, VGPU_HW_DEF_WIDTH,
			    VGPU_HW_DEF_HEIGHT, 60, false, false, false);
	if (mode) {
		mode->type = DRM_MODE_TYPE_PREFERRED | DRM_MODE_TYPE_DRIVER;
		drm_mode_probed_add(conn, mode);
		count++;
	}

	mode = drm_cvt_mode(conn->dev, 1920, 1080, 60, false, false, false);
	if (mode) {
		mode->type = DRM_MODE_TYPE_DRIVER;
		drm_mode_probed_add(conn, mode);
		count++;
	}

	mode = drm_cvt_mode(conn->dev, 800, 600, 60, false, false, false);
	if (mode) {
		mode->type = DRM_MODE_TYPE_DRIVER;
		drm_mode_probed_add(conn, mode);
		count++;
	}

	mode = drm_cvt_mode(conn->dev, 640, 480, 60, false, false, false);
	if (mode) {
		mode->type = DRM_MODE_TYPE_DRIVER;
		drm_mode_probed_add(conn, mode);
		count++;
	}

	return count;
}

static const struct drm_connector_helper_funcs vgpu_conn_helper_funcs = {
	.get_modes = vgpu_conn_get_modes,
};

static const struct drm_connector_funcs vgpu_conn_funcs = {
	.reset                  = drm_atomic_helper_connector_reset,
	.fill_modes             = drm_helper_probe_single_connector_modes,
	.destroy                = drm_connector_cleanup,
	.atomic_duplicate_state = drm_atomic_helper_connector_duplicate_state,
	.atomic_destroy_state   = drm_atomic_helper_connector_destroy_state,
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
	drm->mode_config.cursor_width  = VGPU_CURSOR_MAX_W;
	drm->mode_config.cursor_height = VGPU_CURSOR_MAX_H;
	drm->mode_config.funcs = &vgpu_mode_config_funcs;

	return 0;
}

/* ================================================================
 * Display Pipeline Init
 * ================================================================ */

static int vgpu_display_init(struct vgpu_device *vgpu)
{
	struct drm_device *drm = &vgpu->drm;
	int ret;

	/* Primary Plane */
	ret = drm_universal_plane_init(drm, &vgpu->primary, BIT(0),
				       &vgpu_primary_funcs,
				       vgpu_primary_formats,
				       ARRAY_SIZE(vgpu_primary_formats),
				       NULL, DRM_PLANE_TYPE_PRIMARY, NULL);
	if (ret)
		return ret;
	drm_plane_helper_add(&vgpu->primary, &vgpu_primary_helper_funcs);

	/* Cursor Plane */
	ret = drm_universal_plane_init(drm, &vgpu->cursor, BIT(0),
				       &vgpu_cursor_funcs,
				       vgpu_cursor_formats,
				       ARRAY_SIZE(vgpu_cursor_formats),
				       NULL, DRM_PLANE_TYPE_CURSOR, NULL);
	if (ret)
		return ret;
	drm_plane_helper_add(&vgpu->cursor, &vgpu_cursor_helper_funcs);

	/* CRTC */
	ret = drm_crtc_init_with_planes(drm, &vgpu->crtc,
					&vgpu->primary, &vgpu->cursor,
					&vgpu_crtc_funcs, NULL);
	if (ret)
		return ret;
	drm_crtc_helper_add(&vgpu->crtc, &vgpu_crtc_helper_funcs);

	/* Encoder */
	ret = drm_simple_encoder_init(drm, &vgpu->encoder,
				      DRM_MODE_ENCODER_VIRTUAL);
	if (ret)
		return ret;
	vgpu->encoder.possible_crtcs = BIT(0);

	/* Connector */
	ret = drm_connector_init(drm, &vgpu->connector,
				 &vgpu_conn_funcs, DRM_MODE_CONNECTOR_VGA);
	if (ret)
		return ret;
	drm_connector_helper_add(&vgpu->connector, &vgpu_conn_helper_funcs);

	/* Attach encoder to connector */
	ret = drm_connector_attach_encoder(&vgpu->connector, &vgpu->encoder);
	if (ret)
		return ret;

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
	.minor           = 7,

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

	ret = vgpu_display_init(vgpu);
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
		 "VGPU-2000 Part 8: Cursor Plane registered\n");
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
MODULE_DESCRIPTION("VGPU-2000 Part 8: Cursor Plane");
