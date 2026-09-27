# VGPU-2000 Virtual Display Controller -- Hardware Platform

This module (`vgpu_hw_platform.ko`) simulates a virtual display controller
that DRM driver modules interact with through a register file and software
interrupts, exactly as they would with real hardware.

## Architecture

```
vgpu_hw_platform.ko   <-- this module (virtual hardware)
vgpu_*.ko             <-- DRM driver modules (use ioread32/iowrite32)
```

## What it provides

| Resource             | Description                              |
|----------------------|------------------------------------------|
| Register file        | 320 x 32-bit MMIO-style registers        |
| Software IRQ         | Vblank and page-flip-done interrupts      |
| Platform device      | `vgpu` -- for driver modules to match     |
| EDID block           | 128-byte EDID 1.3 for "VGPU-2000 Monitor"|
| Vblank simulation    | ~60 Hz via delayed_work                   |
| Scanout CRC          | XOR-based CRC of first scanline           |

## Build and Load

```bash
make
sudo insmod vgpu_hw_platform.ko
```

## Verify

```bash
dmesg | grep vgpu
# vgpu_hw_platform: VGPU-2000 virtual display loaded (IRQ NN)
```

## Load Order

Always load this module first, before any DRM driver modules:

```bash
sudo insmod hw/vgpu_hw_platform.ko
sudo insmod partN/vgpu_*.ko
```

## Unload

```bash
sudo rmmod vgpu_hw_platform
```
