# Part 3: Simple Display Pipe (CRTC + Primary Plane)

## Concept

Simple display pipe combining CRTC + primary plane + encoder into a single
entity via `drm_simple_display_pipe_init()`.  This is the first part that
can actually do modesetting -- userspace can create dumb buffers, attach
them as framebuffers, and set a mode on the CRTC.

Builds on Part 2 (mode_config + connector) by adding the display pipeline,
vblank support, GEM shmem allocation, and fbdev emulation.

## What You Build

- **vgpu_pipe.ko** -- DRM driver with simple display pipe, vblank IRQ,
  GEM shmem dumb buffers, and fbdev emulation
- **test_modeset** -- Userspace test that performs a full modesetting
  cycle: enumerate resources, create dumb buffer, add FB, set CRTC,
  verify, and clean up

## Key APIs

| API | Purpose |
|-----|---------|
| `drm_simple_display_pipe_init()` | Create combined CRTC + primary plane + encoder |
| `drm_vblank_init()` | Initialize vblank tracking for N CRTCs |
| `request_irq()` / `drm_crtc_handle_vblank()` | Hardware vblank IRQ handling |
| `DRM_GEM_SHMEM_DRIVER_OPS` | Dumb buffer create/destroy via shmem GEM |
| `DRM_GEM_SIMPLE_DISPLAY_PIPE_SHADOW_PLANE_FUNCS` | Shadow-buffered plane helpers |
| `DRM_FBDEV_SHMEM_DRIVER_OPS` / `drm_client_setup()` | Legacy fbdev console emulation |
| `drm_gem_fb_create_with_dirty()` | Framebuffer creation with dirty tracking |
| `drm_crtc_send_vblank_event()` | Signal page-flip completion to userspace |

## Pipe Callbacks

| Callback | What It Does |
|----------|-------------|
| `.enable` | Program mode registers (WxH, refresh), enable display + vblank, initial plane update |
| `.disable` | Stop vblank, disable display controller |
| `.update` | Handle page flip: program FB registers, blit shadow buffer, signal flip done |
| `.enable_vblank` | Unmask vblank interrupt via hw module |
| `.disable_vblank` | Mask all interrupts |

## Supported Pixel Formats

- `DRM_FORMAT_XRGB8888` (32-bit, no alpha)
- `DRM_FORMAT_ARGB8888` (32-bit with alpha)
- `DRM_FORMAT_RGB888` (24-bit packed)

## Files

| File | Description |
|------|-------------|
| `vgpu_pipe.c` | DRM driver with simple display pipe, vblank, GEM shmem |
| `test_modeset.c` | Full modesetting test using libdrm |
| `Makefile` | Builds vgpu_pipe.ko + test_modeset |
| `run_test.sh` | Automated build, load, test, feature demo, cleanup |

## Build & Run

```bash
# Build the hw platform module first
make -C ../hw

# Build this part
make

# Load and test (requires root)
sudo ./run_test.sh
```

Or manually:

```bash
sudo insmod ../hw/vgpu_hw_platform.ko
sudo insmod vgpu_pipe.ko
sudo ./test_modeset
# Explore with modetest if available:
#   modetest -M vgpu -c    # connectors
#   modetest -M vgpu -p    # planes
#   modetest -M vgpu -r    # CRTCs
sudo rmmod vgpu_pipe
sudo rmmod vgpu_hw_platform
```

## Expected Output

```
=== VGPU-2000 Part 3: Simple Display Pipe Test ===

[1] Found VGPU at /dev/dri/card1
[2] Resources: 1 CRTCs, 1 connectors, 1 encoders
[3] Connector 33: connected, 4 modes
[4] Available modes:
    0: 1024x768 1024x768@60Hz (preferred)
    1: 1920x1080 1920x1080@60Hz
    2: 800x600 800x600@60Hz
    3: 640x480 640x480@60Hz
    Selected: 1024x768 1024x768@60Hz
[5] Dumb buffer: 1024x768, pitch=4096, size=3145728, handle=1
[6] Framebuffer ID: 38
[7] CRTC set successfully
[8] CRTC verification:
    Active mode: 1024x768 1024x768@60Hz
    FB ID: 38
[8] CRTC active and mode matches -- OK
[9] CRTC disabled
[9] Dumb buffer destroyed

=== Result: PASS ===
```

## What's New vs Part 2

| Feature | Part 2 | Part 3 |
|---------|--------|--------|
| Connector + modes | Yes | Yes |
| CRTC | No | Yes (via simple display pipe) |
| Primary plane | No | Yes (via simple display pipe) |
| Encoder | No | Yes (via simple display pipe) |
| Dumb buffers | No | Yes (GEM shmem) |
| Modesetting | No | Yes |
| Vblank | No | Yes (IRQ + drm_vblank_init) |
| fbdev emulation | No | Yes (DRM client setup) |
| Driver flags | DRIVER_MODESET \| DRIVER_ATOMIC | + DRIVER_GEM |

## Architecture

```
Userspace (test_modeset / modetest)
        |
        | DRM ioctls (SetCrtc, CreateDumb, AddFB, ...)
        v
+-----------------------------------------------+
|              DRM Core (atomic)                 |
+-----------------------------------------------+
        |
        v
+-----------------------------------------------+
| vgpu_pipe.ko                                  |
|   struct drm_simple_display_pipe               |
|     .enable  -> program mode regs, start vblank |
|     .disable -> stop vblank                     |
|     .update  -> page flip, signal completion    |
|   struct drm_connector (Virtual, 4 modes)       |
|   GEM shmem (dumb buffer alloc/free)            |
+-----------------------------------------------+
        |
        v
+-----------------------------------------------+
| vgpu_hw_platform.ko (hw register emulation)   |
+-----------------------------------------------+
```

## Presentation Reference

Slides 15-24 of the DRM Subsystem Training deck.
