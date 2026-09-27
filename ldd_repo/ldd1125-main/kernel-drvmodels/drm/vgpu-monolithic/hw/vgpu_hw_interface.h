/* SPDX-License-Identifier: GPL-2.0 */
/*
 * VGPU-2000 Virtual Display Controller -- Hardware Interface
 *
 * Copyright (c) 2024 TECH VEDA
 * Author: Raghu Bharadwaj
 *
 * This header defines the register map, bit fields, and platform module
 * interface for the VGPU-2000 virtual display controller.  It is the
 * "datasheet in code" -- every DRM driver module includes this file.
 */
#ifndef VGPU_HW_INTERFACE_H
#define VGPU_HW_INTERFACE_H

#include <linux/types.h>
#include <linux/bitops.h>
#include <linux/platform_device.h>

/* ---- Section 1: Display Controller Registers ---- */

#define VGPU_CTRL		0x000	/* Enable bit, vblank_enable bit */
#define VGPU_STATUS		0x004	/* Ready, vblank_pending, scanout_active */
#define VGPU_INT_MASK		0x008	/* Interrupt mask (VBLANK, PAGE_FLIP_DONE, ERROR) */
#define VGPU_INT_STATUS		0x00C	/* Interrupt status (write-1-to-clear) */

/* ---- Section 2: Mode Configuration Registers ---- */

#define VGPU_MODE_HDISPLAY	0x010	/* Active display width (pixels) */
#define VGPU_MODE_VDISPLAY	0x014	/* Active display height (pixels) */
#define VGPU_MODE_VREFRESH	0x018	/* Refresh rate in milliHz */
#define VGPU_MODE_CLOCK		0x01C	/* Pixel clock in kHz */

/* ---- Section 3: Primary Plane (Framebuffer) Registers ---- */

#define VGPU_FB_ADDR_LO		0x020	/* Framebuffer base address (low 32 bits) */
#define VGPU_FB_ADDR_HI		0x024	/* Framebuffer base address (high 32 bits) */
#define VGPU_FB_STRIDE		0x028	/* Framebuffer pitch in bytes */
#define VGPU_FB_FORMAT		0x02C	/* Pixel format (DRM_FORMAT_* fourcc) */
#define VGPU_FB_WIDTH		0x030	/* FB source width */
#define VGPU_FB_HEIGHT		0x034	/* FB source height */

/* ---- Section 4: Cursor Plane Registers ---- */

#define VGPU_CURSOR_CTRL	0x040	/* Cursor enable, hot_x, hot_y (packed) */
#define VGPU_CURSOR_POS		0x044	/* Cursor X/Y position [31:16]=Y [15:0]=X */
#define VGPU_CURSOR_SIZE	0x048	/* Cursor width/height (packed) */
#define VGPU_CURSOR_ADDR_LO	0x04C	/* Cursor buffer address (low) */
#define VGPU_CURSOR_ADDR_HI	0x050	/* Cursor buffer address (high) */

/* ---- Section 5: Connector / EDID Registers ---- */

#define VGPU_CONN_STATUS	0x060	/* Connection status (connected/disconnected) */
#define VGPU_CONN_HPD		0x064	/* Hot-plug detect status */
#define VGPU_EDID_DATA		0x100	/* 128-byte EDID block (32 x 32-bit words) */

/* ---- Section 6: Scanout Engine Registers ---- */

#define VGPU_SCANOUT_CRC	0x200	/* CRC of last scanned-out frame */
#define VGPU_SCANOUT_COUNT	0x204	/* Frame counter (increments per vblank) */

/* ---- Section 7: Color Management Registers (for later parts) ---- */

#define VGPU_GAMMA_LUT		0x300	/* 256-entry gamma LUT */

/* ==================================================================
 * Control Register Bits (0x000)
 * ================================================================== */

#define VGPU_CTRL_ENABLE	BIT(0)	/* Power on display controller */
#define VGPU_CTRL_VBLANK_EN	BIT(1)	/* Enable vblank interrupt generation */

/* ==================================================================
 * Status Register Bits (0x004)
 * ================================================================== */

#define VGPU_STATUS_READY		BIT(0)	/* Controller initialized and ready */
#define VGPU_STATUS_VBLANK_PENDING	BIT(1)	/* Vblank interrupt pending */
#define VGPU_STATUS_SCANOUT_ACTIVE	BIT(2)	/* Scanout engine active */

/* ==================================================================
 * Interrupt Bits (0x008, 0x00C)
 * Mask convention: 1 = disabled, 0 = enabled
 * ================================================================== */

#define VGPU_INT_VBLANK		BIT(0)	/* Vertical blanking interrupt */
#define VGPU_INT_PAGE_FLIP_DONE	BIT(1)	/* Page flip completed */
#define VGPU_INT_ERROR		BIT(2)	/* Error condition */

#define VGPU_INT_ALL		(VGPU_INT_VBLANK | VGPU_INT_PAGE_FLIP_DONE | \
				 VGPU_INT_ERROR)

/* ==================================================================
 * Connector Status Values (0x060)
 * ================================================================== */

#define VGPU_CONN_CONNECTED	1
#define VGPU_CONN_DISCONNECTED	0

/* ==================================================================
 * Hardware Constants
 * ================================================================== */

#define VGPU_HW_MAX_WIDTH	3840
#define VGPU_HW_MAX_HEIGHT	2160
#define VGPU_HW_MIN_WIDTH	640
#define VGPU_HW_MIN_HEIGHT	480
#define VGPU_HW_DEF_WIDTH	1024
#define VGPU_HW_DEF_HEIGHT	768
#define VGPU_HW_DEF_REFRESH	60000	/* 60 Hz in milliHz */
#define VGPU_HW_VBLANK_MS	16	/* ~60 fps */
#define VGPU_HW_EDID_SIZE	128
#define VGPU_HW_REG_COUNT	320	/* total register words */
#define VGPU_DEV_NAME		"vgpu"

/* Hardware pixel format: XRGB8888 fourcc = 'X','R','2','4' */
#define VGPU_HW_FMT_XRGB8888	0x34325258

/* ==================================================================
 * Platform Module Interface
 *
 * Exported by vgpu_hw_platform.ko for use by DRM driver modules.
 *
 * Typical probe():
 *   regs = vgpu_hw_map_regs();
 *   irq  = vgpu_hw_get_vblank_irq();
 *
 * Typical modeset:
 *   vgpu_hw_set_scanout(fb_vaddr, w, h, stride, format);
 *   iowrite32(VGPU_CTRL_ENABLE | VGPU_CTRL_VBLANK_EN, regs + VGPU_CTRL);
 *
 * Page flip:
 *   vgpu_hw_page_flip(new_fb_vaddr);
 * ================================================================== */

extern void __iomem *vgpu_hw_map_regs(void);
extern void          vgpu_hw_unmap_regs(void);
extern int           vgpu_hw_get_vblank_irq(void);
extern void          vgpu_hw_enable_vblank(bool enable);
extern void          vgpu_hw_set_scanout(void *fb_vaddr, u32 width,
					 u32 height, u32 stride, u32 format);
extern void          vgpu_hw_page_flip(void *fb_vaddr);
extern const u8     *vgpu_hw_get_edid(void);
extern u32           vgpu_hw_get_scanout_crc(void);
extern struct platform_device *vgpu_hw_get_pdev(void);

#endif /* VGPU_HW_INTERFACE_H */
