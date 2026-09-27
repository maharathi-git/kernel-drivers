// SPDX-License-Identifier: GPL-2.0
/*
 * VGPU-2000 Part 3: Simple Display Pipe (CRTC + Primary Plane)
 *
 * Builds on Part 2 (mode_config + connector) by adding a simple display
 * pipe that combines CRTC, primary plane, and encoder into one entity.
 * This is the first part that can actually perform modesetting.
 *
 * New in this part:
 *   - drm_simple_display_pipe_init() for CRTC+plane+encoder
 *   - Vblank support via drm_vblank_init() + IRQ handler
 *   - GEM shmem helpers for dumb buffer allocation
 *   - fbdev emulation via DRM client setup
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

#include "../hw/vgpu_hw_interface.h"

/* ---- Private device structure ---- */

struct vgpu_device {
	struct drm_device drm;
	struct platform_device *pdev;
	void __iomem *regs;			/* mapped hw registers */
	int vblank_irq;				/* vblank IRQ number */
	struct drm_connector connector;
	struct drm_simple_display_pipe pipe;	/* CRTC + plane + encoder */
};

/* Container-of accessor */
static inline struct vgpu_device *to_vgpu(struct drm_device *drm)
{
	return container_of(drm, struct vgpu_device, drm);
}

/* ================================================================
 * Connector (same as Part 2)
 * ================================================================ */

static int vgpu_conn_get_modes(struct drm_connector *conn)
{
	int count = 0;

	/* Default mode: 1024x768@60Hz */
	struct drm_display_mode *mode;

	mode = drm_cvt_mode(conn->dev, VGPU_HW_DEF_WIDTH,
			    VGPU_HW_DEF_HEIGHT, 60, false, false, false);
	if (mode) {
		mode->type = DRM_MODE_TYPE_PREFERRED | DRM_MODE_TYPE_DRIVER;
		drm_mode_probed_add(conn, mode);
		count++;
	}

	/* Additional modes */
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
 * Simple Display Pipe -- CRTC + Primary Plane + Encoder
 * ================================================================ */

static const u32 vgpu_pipe_formats[] = {
	DRM_FORMAT_XRGB8888,
	DRM_FORMAT_ARGB8888,
	DRM_FORMAT_RGB888,
};

/* Forward declaration -- enable calls update for initial plane setup */
static void vgpu_pipe_update(struct drm_simple_display_pipe *pipe,
			     struct drm_plane_state *old_state);

/*
 * vgpu_pipe_enable - Power on the display pipeline
 *
 * Programs mode registers (width, height, refresh), enables the display
 * controller and vblank interrupt generation, then kicks off the initial
 * plane update to display the first framebuffer.
 */
static void vgpu_pipe_enable(struct drm_simple_display_pipe *pipe,
			     struct drm_crtc_state *crtc_state,
			     struct drm_plane_state *plane_state)
{
	struct vgpu_device *vgpu = to_vgpu(pipe->crtc.dev);
	struct drm_display_mode *mode = &crtc_state->adjusted_mode;

	/* Program mode registers in hw */
	iowrite32(mode->hdisplay, vgpu->regs + VGPU_MODE_HDISPLAY);
	iowrite32(mode->vdisplay, vgpu->regs + VGPU_MODE_VDISPLAY);
	iowrite32(drm_mode_vrefresh(mode) * 1000,
		  vgpu->regs + VGPU_MODE_VREFRESH);

	/* Enable display controller + vblank interrupt */
	iowrite32(VGPU_CTRL_ENABLE | VGPU_CTRL_VBLANK_EN,
		  vgpu->regs + VGPU_CTRL);

	dev_info(vgpu->drm.dev, "display enabled: %dx%d@%dHz\n",
		 mode->hdisplay, mode->vdisplay, drm_mode_vrefresh(mode));

	/* Handle initial plane update */
	vgpu_pipe_update(pipe, NULL);
}

/*
 * vgpu_pipe_disable - Power off the display pipeline
 *
 * Stops vblank generation and disables the display controller.
 */
static void vgpu_pipe_disable(struct drm_simple_display_pipe *pipe)
{
	struct vgpu_device *vgpu = to_vgpu(pipe->crtc.dev);
	struct drm_crtc *crtc = &pipe->crtc;

	/* Disable display + vblank */
	iowrite32(0, vgpu->regs + VGPU_CTRL);

	if (crtc->state->event) {
		spin_lock_irq(&crtc->dev->event_lock);
		drm_crtc_send_vblank_event(crtc, crtc->state->event);
		crtc->state->event = NULL;
		spin_unlock_irq(&crtc->dev->event_lock);
	}

	dev_info(vgpu->drm.dev, "display disabled\n");
}

/*
 * vgpu_pipe_update - Handle plane update / page flip
 *
 * Called whenever the primary plane state changes.  Gets the new
 * framebuffer address from the shadow plane state, programs the hw
 * scanout registers, and signals page-flip completion.
 */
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

	/* Program framebuffer registers */
	iowrite32(fb->width, vgpu->regs + VGPU_FB_WIDTH);
	iowrite32(fb->height, vgpu->regs + VGPU_FB_HEIGHT);
	iowrite32(fb->pitches[0], vgpu->regs + VGPU_FB_STRIDE);
	iowrite32(fb->format->format, vgpu->regs + VGPU_FB_FORMAT);

	/*
	 * For a real HW driver you'd program VGPU_FB_ADDR_LO/HI with
	 * the DMA address.  With shadow planes the CPU-mapped vaddr is
	 * available in shadow_state->data[0].vaddr -- we pass it to the
	 * hw module to blit into its internal framebuffer.
	 */
	if (shadow_state->data[0].vaddr) {
		vgpu_hw_page_flip(shadow_state->data[0].vaddr);
	}

	/* Signal page-flip completion if event was requested */
	if (state->crtc && state->crtc->state->event) {
		spin_lock_irq(&state->crtc->dev->event_lock);
		drm_crtc_send_vblank_event(state->crtc,
					   state->crtc->state->event);
		state->crtc->state->event = NULL;
		spin_unlock_irq(&state->crtc->dev->event_lock);
	}
}

/* ---- Vblank callbacks (routed through simple display pipe) ---- */

static int vgpu_pipe_enable_vblank(struct drm_simple_display_pipe *pipe)
{
	struct vgpu_device *vgpu = to_vgpu(pipe->crtc.dev);

	vgpu_hw_enable_vblank(true);

	/* Unmask vblank interrupt */
	iowrite32(~VGPU_INT_VBLANK & VGPU_INT_ALL,
		  vgpu->regs + VGPU_INT_MASK);

	return 0;
}

static void vgpu_pipe_disable_vblank(struct drm_simple_display_pipe *pipe)
{
	struct vgpu_device *vgpu = to_vgpu(pipe->crtc.dev);

	vgpu_hw_enable_vblank(false);

	/* Mask all interrupts */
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

	/* Acknowledge by writing back the status bits (write-1-to-clear) */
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
 * File Operations & DRM Driver
 * ================================================================ */

DEFINE_DRM_GEM_FOPS(vgpu_fops);

static const struct drm_driver vgpu_driver = {
	.driver_features = DRIVER_MODESET | DRIVER_GEM | DRIVER_ATOMIC,
	.fops            = &vgpu_fops,
	.name            = "vgpu",
	.desc            = "VGPU-2000 Virtual Display Controller",
	.major           = 1,
	.minor           = 2,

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

	/* Allocate DRM device with devm lifecycle */
	vgpu = devm_drm_dev_alloc(&pdev->dev, &vgpu_driver,
				  struct vgpu_device, drm);
	if (IS_ERR(vgpu))
		return PTR_ERR(vgpu);

	vgpu->pdev = pdev;
	drm = &vgpu->drm;
	platform_set_drvdata(pdev, vgpu);

	/* Map hw registers */
	vgpu->regs = vgpu_hw_map_regs();
	if (!vgpu->regs) {
		dev_err(&pdev->dev, "failed to map hw registers\n");
		return -ENOMEM;
	}

	/* Get vblank IRQ */
	vgpu->vblank_irq = vgpu_hw_get_vblank_irq();

	/* Initialize mode configuration */
	ret = vgpu_mode_config_init(drm);
	if (ret) {
		dev_err(&pdev->dev, "mode_config_init failed: %d\n", ret);
		goto err_unmap;
	}

	/* Initialize connector */
	ret = drm_connector_init(drm, &vgpu->connector,
				 &vgpu_conn_funcs, DRM_MODE_CONNECTOR_VIRTUAL);
	if (ret) {
		dev_err(&pdev->dev, "connector_init failed: %d\n", ret);
		goto err_unmap;
	}
	drm_connector_helper_add(&vgpu->connector, &vgpu_conn_helper_funcs);

	/* Initialize simple display pipe (CRTC + plane + encoder) */
	ret = drm_simple_display_pipe_init(drm, &vgpu->pipe,
					   &vgpu_pipe_funcs,
					   vgpu_pipe_formats,
					   ARRAY_SIZE(vgpu_pipe_formats),
					   NULL,  /* no format modifiers */
					   &vgpu->connector);
	if (ret) {
		dev_err(&pdev->dev, "simple_display_pipe_init failed: %d\n", ret);
		goto err_unmap;
	}

	/* Initialize vblank support */
	ret = drm_vblank_init(drm, 1);
	if (ret) {
		dev_err(&pdev->dev, "vblank_init failed: %d\n", ret);
		goto err_unmap;
	}

	/* Request vblank IRQ */
	if (vgpu->vblank_irq > 0) {
		ret = request_irq(vgpu->vblank_irq, vgpu_vblank_isr,
				  IRQF_SHARED, "vgpu-vblank", vgpu);
		if (ret) {
			dev_warn(&pdev->dev,
				 "failed to request vblank IRQ %d: %d (continuing without hw vblank)\n",
				 vgpu->vblank_irq, ret);
			vgpu->vblank_irq = 0;
		}
	}

	/* Reset all modesetting state */
	drm_mode_config_reset(drm);

	/* Register DRM device */
	ret = drm_dev_register(drm, 0);
	if (ret) {
		dev_err(&pdev->dev, "drm_dev_register failed: %d\n", ret);
		goto err_irq;
	}

	dev_info(&pdev->dev,
		 "VGPU-2000 Part 3: Simple Display Pipe registered\n");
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

/* ---- Platform driver ---- */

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
MODULE_DESCRIPTION("VGPU-2000 Part 3: Simple Display Pipe (CRTC + Primary Plane)");
