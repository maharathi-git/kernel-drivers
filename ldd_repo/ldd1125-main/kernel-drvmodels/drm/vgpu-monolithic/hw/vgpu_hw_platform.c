// SPDX-License-Identifier: GPL-2.0
/*
 * VGPU-2000 Virtual Display Controller -- Hardware Platform
 *
 * Copyright (c) 2024 TECH VEDA
 * Author: Raghu Bharadwaj
 *
 * This module creates a virtual display controller that DRM driver
 * modules interact with through a register file and software interrupts,
 * exactly as they would with real hardware.
 *
 * Architecture:
 *   vgpu_hw_platform.ko   <- this module (virtual hardware)
 *   vgpu_*.ko             <- DRM driver modules (use ioread32/iowrite32)
 *
 * The vblank simulation engine runs inside this module.  Driver modules
 * never generate pixel data -- they only configure modes, manage
 * framebuffers, program registers, and handle interrupts.
 *
 * LOAD ORDER:
 *   sudo insmod hw/vgpu_hw_platform.ko
 *   sudo insmod partN/vgpu_*.ko
 */

#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/io.h>
#include <linux/slab.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/workqueue.h>
#include <linux/delay.h>

#include "vgpu_hw_interface.h"

#define DRV_NAME "vgpu_hw_platform"

/* ====================================================================
 * SECTION 1: Hardware Internal State
 * ==================================================================== */

struct vgpu_hw_device {
	/* Register file: VGPU_HW_REG_COUNT x 32-bit registers */
	u32 regs[VGPU_HW_REG_COUNT];

	/* EDID block (128 bytes) */
	u8 edid[VGPU_HW_EDID_SIZE];

	/* Platform device for driver binding */
	struct platform_device *pdev;

	/* Software IRQ for vblank */
	int vblank_irq;

	/* Vblank simulation engine */
	struct delayed_work vblank_work;
	bool vblank_enabled;

	/* Scanout state */
	void *scanout_fb;	/* kernel VA of current framebuffer */
	u32 scanout_width;
	u32 scanout_height;
	u32 scanout_stride;
	u32 scanout_format;
};

static struct vgpu_hw_device *hw_dev;

/* ====================================================================
 * SECTION 2: EDID Generation
 *
 * Generate a minimal valid EDID 1.3 block for a virtual monitor.
 * Vendor: "VGP", Product: VGPU-2000, preferred timing: 1024x768@60Hz.
 * ==================================================================== */

/*
 * Encode a 3-letter PNPID into the 2-byte EDID manufacturer field.
 * Each letter is 5 bits (A=1, B=2, ..., Z=26), packed big-endian.
 */
static void vgpu_hw_encode_manufacturer(u8 *dest, const char *id)
{
	u16 val;

	val  = (u16)(id[0] - '@') << 10;
	val |= (u16)(id[1] - '@') << 5;
	val |= (u16)(id[2] - '@');
	dest[0] = (val >> 8) & 0xFF;
	dest[1] = val & 0xFF;
}

static void vgpu_hw_generate_edid(struct vgpu_hw_device *dev)
{
	u8 *e = dev->edid;
	u8 sum;
	int i;

	memset(e, 0, VGPU_HW_EDID_SIZE);

	/* Bytes 0-7: Header */
	e[0] = 0x00; e[1] = 0xFF; e[2] = 0xFF; e[3] = 0xFF;
	e[4] = 0xFF; e[5] = 0xFF; e[6] = 0xFF; e[7] = 0x00;

	/* Bytes 8-9: Manufacturer ID -- "VGP" */
	vgpu_hw_encode_manufacturer(&e[8], "VGP");

	/* Bytes 10-11: Product code (little-endian) -- 0x2000 */
	e[10] = 0x00;
	e[11] = 0x20;

	/* Bytes 12-15: Serial number (little-endian) -- 1 */
	e[12] = 0x01; e[13] = 0x00; e[14] = 0x00; e[15] = 0x00;

	/* Byte 16: Manufacture week */
	e[16] = 1;

	/* Byte 17: Manufacture year (year - 1990) -- 2024 => 34 */
	e[17] = 34;

	/* Bytes 18-19: EDID version 1.3 */
	e[18] = 1;
	e[19] = 3;

	/* Byte 20: Video input -- digital (bit 7) */
	e[20] = 0x80;

	/* Bytes 21-22: Max image size in cm -- 34cm x 27cm (~17") */
	e[21] = 34;
	e[22] = 27;

	/* Byte 23: Gamma (2.2 = (gamma * 100) - 100 = 120) */
	e[23] = 120;

	/* Byte 24: Feature support -- RGB, preferred timing in DTD1 */
	e[24] = 0x0A;

	/* Bytes 25-34: Chromaticity coordinates (sRGB-ish) */
	e[25] = 0xEE; e[26] = 0x91; e[27] = 0xA3; e[28] = 0x54;
	e[29] = 0x4C; e[30] = 0x99; e[31] = 0x26; e[32] = 0x0F;
	e[33] = 0x50; e[34] = 0x54;

	/* Bytes 35-37: Established timings -- 640x480@60, 1024x768@60 */
	e[35] = 0x21;	/* 720x400@70, 640x480@60 */
	e[36] = 0x08;	/* 1024x768@60 */
	e[37] = 0x00;

	/*
	 * Bytes 38-53: Standard timings (8 entries, 2 bytes each)
	 *
	 * Format: byte0 = (hpixels / 8) - 31
	 *         byte1 = [7:6] aspect ratio, [5:0] vfreq - 60
	 *
	 * Aspect ratios: 00=16:10, 01=4:3, 10=5:4, 11=16:9
	 */

	/* 1920x1080 @ 60Hz (16:9): (1920/8)-31=209, aspect=11, vfreq=0 */
	e[38] = 209;
	e[39] = 0xC0;

	/* 1024x768 @ 60Hz (4:3): (1024/8)-31=97, aspect=01, vfreq=0 */
	e[40] = 97;
	e[41] = 0x40;

	/* 640x480 @ 60Hz (4:3): (640/8)-31=49, aspect=01, vfreq=0 */
	e[42] = 49;
	e[43] = 0x40;

	/* Unused standard timings: fill with 0x01, 0x01 */
	for (i = 44; i < 54; i += 2) {
		e[i]     = 0x01;
		e[i + 1] = 0x01;
	}

	/*
	 * Bytes 54-71: Detailed Timing Descriptor #1 -- 1024x768 @ 60Hz
	 *
	 * Pixel clock: 65000 kHz => 65000/10 = 6500 = 0x1964 (LE)
	 * H active: 1024, H blank: 320, H total: 1344
	 * V active: 768, V blank: 38, V total: 806
	 * H sync offset: 24, H sync width: 136
	 * V sync offset: 3, V sync width: 6
	 * H image size: 340mm, V image size: 270mm
	 */
	/* Pixel clock in 10 kHz units: 6500 = 0x1964 */
	e[54] = 0x64;	/* low byte */
	e[55] = 0x19;	/* high byte */

	/* H active low 8 bits */
	e[56] = 0x00;	/* 1024 & 0xFF = 0x00 */
	/* H blanking low 8 bits */
	e[57] = 0x40;	/* 320 & 0xFF = 0x40 */
	/* H active[11:8] | H blanking[11:8] */
	e[58] = 0x41;	/* (1024>>8)<<4 | (320>>8) = 0x40 | 0x01 = 0x41 */

	/* V active low 8 bits */
	e[59] = 0x00;	/* 768 & 0xFF = 0x00 */
	/* V blanking low 8 bits */
	e[60] = 0x26;	/* 38 & 0xFF = 0x26 */
	/* V active[11:8] | V blanking[11:8] */
	e[61] = 0x30;	/* (768>>8)<<4 | (38>>8) = 0x30 | 0x00 = 0x30 */

	/* H sync offset low 8 bits */
	e[62] = 0x18;	/* 24 */
	/* H sync width low 8 bits */
	e[63] = 0x88;	/* 136 */
	/* V sync offset[3:0] | V sync width[3:0] */
	e[64] = 0x36;	/* (3 << 4) | 6 = 0x36 */
	/* H sync offset[9:8] | H sync width[9:8] | V sync offset[5:4] | V sync width[5:4] */
	e[65] = 0x00;

	/* H image size low 8 bits: 340mm */
	e[66] = 0x54;	/* 340 & 0xFF = 0x54 */
	/* V image size low 8 bits: 270mm */
	e[67] = 0x0E;	/* 270 & 0xFF = 0x0E */
	/* H image size[11:8] | V image size[11:8] */
	e[68] = 0x11;	/* (340>>8)<<4 | (270>>8) = 0x10 | 0x01 = 0x11 */

	/* H border, V border */
	e[69] = 0x00;
	e[70] = 0x00;

	/* Flags: non-interlaced, no stereo, digital separate sync */
	e[71] = 0x1E;

	/*
	 * Bytes 72-89: Descriptor #2 -- Monitor Name
	 */
	e[72] = 0x00; e[73] = 0x00; e[74] = 0x00;
	e[75] = 0xFC;	/* Monitor name tag */
	e[76] = 0x00;
	/* "VGPU-2000\n" padded with spaces to 13 chars */
	e[77]  = 'V'; e[78]  = 'G'; e[79]  = 'P'; e[80]  = 'U';
	e[81]  = '-'; e[82]  = '2'; e[83]  = '0'; e[84]  = '0';
	e[85]  = '0'; e[86]  = '\n'; e[87]  = ' '; e[88]  = ' ';
	e[89]  = ' ';

	/*
	 * Bytes 90-107: Descriptor #3 -- Monitor Range Limits
	 */
	e[90] = 0x00; e[91] = 0x00; e[92] = 0x00;
	e[93] = 0xFD;	/* Range limits tag */
	e[94] = 0x00;
	e[95] = 56;	/* Min V rate (Hz) */
	e[96] = 75;	/* Max V rate (Hz) */
	e[97] = 30;	/* Min H rate (kHz) */
	e[98] = 80;	/* Max H rate (kHz) */
	e[99] = 17;	/* Max pixel clock / 10 MHz = 170 MHz */
	e[100] = 0x00;	/* No GTF secondary curve */
	e[101] = 0x0A; e[102] = 0x20; e[103] = 0x20; e[104] = 0x20;
	e[105] = 0x20; e[106] = 0x20; e[107] = 0x20;

	/*
	 * Bytes 108-125: Descriptor #4 -- Dummy (unused)
	 */
	e[108] = 0x00; e[109] = 0x00; e[110] = 0x00;
	e[111] = 0x10;	/* Dummy descriptor tag */
	e[112] = 0x00;
	/* Rest is zeros (already memset) */

	/* Byte 126: Extension flag (no extensions) */
	e[126] = 0x00;

	/* Byte 127: Checksum -- make sum of all 128 bytes == 0 mod 256 */
	sum = 0;
	for (i = 0; i < 127; i++)
		sum += e[i];
	e[127] = (u8)(256 - sum);
}

/* ====================================================================
 * SECTION 3: Register File Initialization
 * ==================================================================== */

static void vgpu_hw_init_regs(struct vgpu_hw_device *dev)
{
	int i;

	memset(dev->regs, 0, sizeof(dev->regs));

	/* Controller ready after power-on */
	dev->regs[VGPU_STATUS / 4] = VGPU_STATUS_READY;

	/* All interrupts masked (disabled) by default */
	dev->regs[VGPU_INT_MASK / 4] = 0xFFFFFFFF;

	/* Default mode: 1024x768 @ 60Hz */
	dev->regs[VGPU_MODE_HDISPLAY / 4] = VGPU_HW_DEF_WIDTH;
	dev->regs[VGPU_MODE_VDISPLAY / 4] = VGPU_HW_DEF_HEIGHT;
	dev->regs[VGPU_MODE_VREFRESH / 4] = VGPU_HW_DEF_REFRESH;
	dev->regs[VGPU_MODE_CLOCK / 4]    = 65000;	/* 65 MHz pixel clock */

	/* Default framebuffer: 1024x768 XRGB8888 */
	dev->regs[VGPU_FB_WIDTH / 4]  = VGPU_HW_DEF_WIDTH;
	dev->regs[VGPU_FB_HEIGHT / 4] = VGPU_HW_DEF_HEIGHT;
	dev->regs[VGPU_FB_STRIDE / 4] = VGPU_HW_DEF_WIDTH * 4;
	dev->regs[VGPU_FB_FORMAT / 4] = VGPU_HW_FMT_XRGB8888;

	/* Connector: connected by default */
	dev->regs[VGPU_CONN_STATUS / 4] = VGPU_CONN_CONNECTED;
	dev->regs[VGPU_CONN_HPD / 4]    = 1;

	/* Copy EDID into register space (32 words = 128 bytes) */
	for (i = 0; i < VGPU_HW_EDID_SIZE / 4; i++)
		dev->regs[(VGPU_EDID_DATA / 4) + i] =
			((u32 *)dev->edid)[i];

	/* Frame counter starts at zero */
	dev->regs[VGPU_SCANOUT_COUNT / 4] = 0;
	dev->regs[VGPU_SCANOUT_CRC / 4]   = 0;
}

/* ====================================================================
 * SECTION 4: Interrupt Controller
 *
 * INT_MASK:   1 = disabled, 0 = enabled
 * INT_STATUS: pending bits, write-1-to-clear
 *
 * Interrupt fires when: INT_STATUS & ~INT_MASK != 0
 * ==================================================================== */

static void vgpu_hw_fire_interrupt(struct vgpu_hw_device *dev, u32 bits)
{
	u32 mask, status;

	dev->regs[VGPU_INT_STATUS / 4] |= bits;

	mask   = dev->regs[VGPU_INT_MASK / 4];
	status = dev->regs[VGPU_INT_STATUS / 4];

	/* Fire only if at least one unmasked bit is pending */
	if (status & ~mask) {
		generic_handle_irq_safe(dev->vblank_irq);
		/*
		 * W1C emulation: clear the fired bits after the ISR runs.
		 * Since iowrite32 to a plain array is just a store (no W1C
		 * logic), we handle it here.
		 */
		dev->regs[VGPU_INT_STATUS / 4] &= ~bits;
	}
}

/* ====================================================================
 * SECTION 5: Scanout CRC Computation
 *
 * Compute a simple CRC by XOR-ing all u32 words in the first scanline.
 * Fast and sufficient for frame verification in tests.
 * ==================================================================== */

static u32 vgpu_hw_compute_crc(struct vgpu_hw_device *dev)
{
	u32 *fb;
	u32 crc = 0;
	u32 words;
	u32 i;

	if (!dev->scanout_fb || !dev->scanout_stride)
		return 0;

	fb = (u32 *)dev->scanout_fb;
	words = dev->scanout_stride / 4;

	for (i = 0; i < words; i++)
		crc ^= fb[i];

	return crc;
}

/* ====================================================================
 * SECTION 6: Vblank Simulation Engine
 *
 * Runs as a delayed_work at ~60 fps.  Increments the frame counter,
 * computes scanout CRC if active, and fires vblank interrupt.
 * ==================================================================== */

static void vgpu_hw_vblank_work(struct work_struct *work)
{
	struct vgpu_hw_device *dev =
		container_of(work, struct vgpu_hw_device, vblank_work.work);

	if (!dev->vblank_enabled)
		return;

	/* Increment frame counter */
	dev->regs[VGPU_SCANOUT_COUNT / 4]++;

	/* If scanout is active, compute CRC of framebuffer contents */
	if (dev->scanout_fb) {
		dev->regs[VGPU_STATUS / 4] |= VGPU_STATUS_SCANOUT_ACTIVE;
		dev->regs[VGPU_SCANOUT_CRC / 4] = vgpu_hw_compute_crc(dev);
	}

	/* Fire VBLANK interrupt */
	vgpu_hw_fire_interrupt(dev, VGPU_INT_VBLANK);

	/* Rearm for next vblank */
	if (dev->vblank_enabled)
		schedule_delayed_work(&dev->vblank_work,
				      msecs_to_jiffies(VGPU_HW_VBLANK_MS));
}

/* ====================================================================
 * SECTION 7: Exported Platform Functions
 * ==================================================================== */

/*
 * vgpu_hw_map_regs -- Return an __iomem pointer to the register file
 *
 * In a real driver this would be the result of pci_iomap() or
 * devm_ioremap().  Here it is a direct cast of our u32 array.
 */
void __iomem *vgpu_hw_map_regs(void)
{
	if (!hw_dev)
		return NULL;
	return (void __iomem *)hw_dev->regs;
}
EXPORT_SYMBOL_GPL(vgpu_hw_map_regs);

void vgpu_hw_unmap_regs(void)
{
	/* Nothing to free -- register file lives in hw_dev */
}
EXPORT_SYMBOL_GPL(vgpu_hw_unmap_regs);

/*
 * vgpu_hw_get_vblank_irq -- Return the software IRQ number
 *
 * The DRM driver calls request_irq(vgpu_hw_get_vblank_irq(), handler, ...).
 */
int vgpu_hw_get_vblank_irq(void)
{
	if (!hw_dev)
		return -ENODEV;
	return hw_dev->vblank_irq;
}
EXPORT_SYMBOL_GPL(vgpu_hw_get_vblank_irq);

/*
 * vgpu_hw_enable_vblank -- Enable or disable vblank interrupt generation
 *
 * Called by the DRM vblank machinery (drm_crtc_funcs.enable_vblank /
 * disable_vblank).
 */
void vgpu_hw_enable_vblank(bool enable)
{
	if (!hw_dev)
		return;

	if (enable && !hw_dev->vblank_enabled) {
		hw_dev->vblank_enabled = true;
		/* Unmask VBLANK interrupt */
		hw_dev->regs[VGPU_INT_MASK / 4] &= ~VGPU_INT_VBLANK;
		schedule_delayed_work(&hw_dev->vblank_work,
				      msecs_to_jiffies(VGPU_HW_VBLANK_MS));
		pr_info(DRV_NAME ": vblank enabled\n");
	} else if (!enable && hw_dev->vblank_enabled) {
		hw_dev->vblank_enabled = false;
		cancel_delayed_work_sync(&hw_dev->vblank_work);
		/* Mask VBLANK interrupt */
		hw_dev->regs[VGPU_INT_MASK / 4] |= VGPU_INT_VBLANK;
		pr_info(DRV_NAME ": vblank disabled\n");
	}
}
EXPORT_SYMBOL_GPL(vgpu_hw_enable_vblank);

/*
 * vgpu_hw_set_scanout -- Configure the scanout engine
 *
 * @fb_vaddr: kernel virtual address of the framebuffer (from GEM shmem vmap)
 * @width:    framebuffer width in pixels
 * @height:   framebuffer height in pixels
 * @stride:   framebuffer pitch in bytes
 * @format:   DRM_FORMAT_* fourcc code
 */
void vgpu_hw_set_scanout(void *fb_vaddr, u32 width, u32 height,
			 u32 stride, u32 format)
{
	if (!hw_dev)
		return;

	hw_dev->scanout_fb     = fb_vaddr;
	hw_dev->scanout_width  = width;
	hw_dev->scanout_height = height;
	hw_dev->scanout_stride = stride;
	hw_dev->scanout_format = format;

	/* Update registers to reflect scanout configuration */
	hw_dev->regs[VGPU_FB_ADDR_LO / 4] = lower_32_bits((unsigned long)fb_vaddr);
	hw_dev->regs[VGPU_FB_ADDR_HI / 4] = upper_32_bits((unsigned long)fb_vaddr);
	hw_dev->regs[VGPU_FB_WIDTH / 4]   = width;
	hw_dev->regs[VGPU_FB_HEIGHT / 4]  = height;
	hw_dev->regs[VGPU_FB_STRIDE / 4]  = stride;
	hw_dev->regs[VGPU_FB_FORMAT / 4]  = format;

	if (fb_vaddr)
		hw_dev->regs[VGPU_STATUS / 4] |= VGPU_STATUS_SCANOUT_ACTIVE;
	else
		hw_dev->regs[VGPU_STATUS / 4] &= ~VGPU_STATUS_SCANOUT_ACTIVE;

	pr_info(DRV_NAME ": scanout set %ux%u stride=%u fmt=0x%08x\n",
		width, height, stride, format);
}
EXPORT_SYMBOL_GPL(vgpu_hw_set_scanout);

/*
 * vgpu_hw_page_flip -- Update framebuffer pointer and fire PAGE_FLIP_DONE
 *
 * @fb_vaddr: kernel virtual address of the new framebuffer
 */
void vgpu_hw_page_flip(void *fb_vaddr)
{
	if (!hw_dev)
		return;

	hw_dev->scanout_fb = fb_vaddr;

	/* Update address registers */
	hw_dev->regs[VGPU_FB_ADDR_LO / 4] = lower_32_bits((unsigned long)fb_vaddr);
	hw_dev->regs[VGPU_FB_ADDR_HI / 4] = upper_32_bits((unsigned long)fb_vaddr);

	/* Fire PAGE_FLIP_DONE interrupt */
	vgpu_hw_fire_interrupt(hw_dev, VGPU_INT_PAGE_FLIP_DONE);
}
EXPORT_SYMBOL_GPL(vgpu_hw_page_flip);

/*
 * vgpu_hw_get_edid -- Return pointer to the 128-byte EDID block
 */
const u8 *vgpu_hw_get_edid(void)
{
	if (!hw_dev)
		return NULL;
	return hw_dev->edid;
}
EXPORT_SYMBOL_GPL(vgpu_hw_get_edid);

/*
 * vgpu_hw_get_scanout_crc -- Return the CRC of the last scanned-out frame
 */
u32 vgpu_hw_get_scanout_crc(void)
{
	if (!hw_dev)
		return 0;
	return hw_dev->regs[VGPU_SCANOUT_CRC / 4];
}
EXPORT_SYMBOL_GPL(vgpu_hw_get_scanout_crc);

/*
 * vgpu_hw_get_pdev -- Return the platform device
 *
 * Useful for dev_err/dev_info logging in driver modules.
 */
struct platform_device *vgpu_hw_get_pdev(void)
{
	if (!hw_dev)
		return NULL;
	return hw_dev->pdev;
}
EXPORT_SYMBOL_GPL(vgpu_hw_get_pdev);

/* ====================================================================
 * SECTION 8: Module Init / Exit
 * ==================================================================== */

static int __init vgpu_hw_platform_init(void)
{
	int ret;

	hw_dev = kzalloc(sizeof(*hw_dev), GFP_KERNEL);
	if (!hw_dev)
		return -ENOMEM;

	/* Generate EDID block first (before register init copies it) */
	vgpu_hw_generate_edid(hw_dev);

	/* Create platform device for DRM driver binding */
	hw_dev->pdev = platform_device_register_simple(VGPU_DEV_NAME,
						       -1, NULL, 0);
	if (IS_ERR(hw_dev->pdev)) {
		ret = PTR_ERR(hw_dev->pdev);
		goto err_free;
	}

	/* Allocate a software IRQ for vblank */
	hw_dev->vblank_irq = irq_alloc_desc(0);
	if (hw_dev->vblank_irq < 0) {
		ret = hw_dev->vblank_irq;
		pr_err(DRV_NAME ": failed to allocate IRQ: %d\n", ret);
		goto err_pdev;
	}
	irq_set_chip_and_handler(hw_dev->vblank_irq, &dummy_irq_chip,
				 handle_simple_irq);

	/* Initialize register file with defaults */
	vgpu_hw_init_regs(hw_dev);

	/* Initialize vblank simulation work */
	INIT_DELAYED_WORK(&hw_dev->vblank_work, vgpu_hw_vblank_work);

	pr_info(DRV_NAME ": VGPU-2000 virtual display loaded (IRQ %d)\n",
		hw_dev->vblank_irq);
	return 0;

err_pdev:
	platform_device_unregister(hw_dev->pdev);
err_free:
	kfree(hw_dev);
	hw_dev = NULL;
	return ret;
}

static void __exit vgpu_hw_platform_exit(void)
{
	if (!hw_dev)
		return;

	/* Stop vblank generation */
	hw_dev->vblank_enabled = false;
	cancel_delayed_work_sync(&hw_dev->vblank_work);

	/* Free IRQ descriptor */
	if (hw_dev->vblank_irq >= 0)
		irq_free_desc(hw_dev->vblank_irq);

	/* Remove platform device */
	platform_device_unregister(hw_dev->pdev);

	kfree(hw_dev);
	hw_dev = NULL;

	pr_info(DRV_NAME ": unloaded\n");
}

module_init(vgpu_hw_platform_init);
module_exit(vgpu_hw_platform_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Raghu Bharadwaj");
MODULE_DESCRIPTION("VGPU-2000 Virtual Display Controller Platform");
MODULE_VERSION("1.0.0");
