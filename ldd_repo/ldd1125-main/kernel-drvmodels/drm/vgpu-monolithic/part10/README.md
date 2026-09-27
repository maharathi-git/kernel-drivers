# Part 10: Full Integration (Capstone)

## Concept

Capstone module combining ALL nine previous concepts into a single
comprehensive DRM driver.  This is the "production-ready" VGPU-2000
driver that exercises every subsystem taught in the monolithic series.

Unlike parts 1-9 which used `drm_simple_display_pipe`, this part uses
an explicit pipeline with separate CRTC, encoder, primary plane, and
cursor plane objects -- the architecture used by real-world DRM drivers.

## What's Covered

| Part | Feature | How It Appears in Part 10 |
|------|---------|---------------------------|
| 1 | Device Registration | `devm_drm_dev_alloc()` + `drm_dev_register()` |
| 2 | Connector & Modes | VGA connector with `drm_add_edid_modes()` |
| 3 | Mode Setting | `drm_atomic_helper_set_config` in CRTC funcs |
| 4 | GEM / Buffer Mgmt | `DRM_GEM_SHMEM_DRIVER_OPS`, dumb buffer ioctls |
| 5 | Framebuffer + Scanout | Shadow plane helpers, `vgpu_hw_page_flip()` |
| 6 | Atomic Modesetting | Full atomic CRTC/plane/connector properties |
| 7 | EDID & Detection | `vgpu_hw_get_edid()`, connector `.detect` callback |
| 8 | Cursor Plane | Separate `DRM_PLANE_TYPE_CURSOR` with 64x64 max |
| 9 | Gamma / Color Mgmt | `drm_crtc_enable_color_mgmt()`, 256-entry LUT |
| 10 | Fbdev Emulation | `DRM_FBDEV_SHMEM_DRIVER_OPS` + `drm_client_setup()` |

## Architecture

```
  +-------------------+
  |   Userspace       |
  |  (test_integration)|
  +--------+----------+
           |  DRM ioctls (atomic)
  +--------v----------+
  |   DRM Core        |
  +--------+----------+
           |
  +--------v-------------------------------------------+
  |  vgpu_full.ko                                      |
  |                                                    |
  |  Connector (VGA)  <-- EDID from HW                |
  |       |                                            |
  |  Encoder (DAC, pass-through)                       |
  |       |                                            |
  |  CRTC (atomic enable/disable/check/flush)          |
  |   |          |                                     |
  |   Primary    Cursor     Gamma LUT (256)            |
  |   Plane      Plane      programmed in flush        |
  |   (shadow)   (64x64)                               |
  |                                                    |
  |  GEM shmem    Vblank IRQ    Fbdev emulation        |
  +--------+-------------------------------------------+
           |
  +--------v----------+
  | vgpu_hw_platform  |
  | (register I/O)    |
  +-------------------+
```

## Test Scenarios

| # | Test | What It Verifies |
|---|------|------------------|
| 1 | Device Discovery | Driver name "vgpu", version 2.0 |
| 2 | Connector | VGA type, connected status, EDID property |
| 3 | EDID Modes | Mode list from EDID, 1024x768 present |
| 4 | Resources | 1 CRTC, 1 encoder, 1 connector, 2+ planes |
| 5 | Plane Types | PRIMARY and CURSOR plane types exist |
| 6 | Atomic Modeset | Full atomic commit with ACTIVE, MODE_ID, FB |
| 7 | Cursor | Enable at (100,100), move to (200,200), disable |
| 8 | Gamma LUT | 256-entry gamma blob via atomic commit |
| 9 | Page Flip | Swap framebuffers (red -> blue -> red) |
| 10 | Fbdev | Verify vgpudrmfb in /proc/fb |
| 11 | Cleanup | Disable display (ACTIVE=0), release resources |

## Files

| File | Description |
|------|-------------|
| `vgpu_full.c` | Complete DRM driver with all features |
| `test_integration.c` | 11-scenario integration test using libdrm atomic API |
| `Makefile` | Builds vgpu_full.ko + test_integration |
| `run_test.sh` | Automated build, load, test, demo, and cleanup |

## Key APIs

| API | Purpose |
|-----|---------|
| `drm_universal_plane_init()` | Initialize primary and cursor planes |
| `drm_crtc_init_with_planes()` | Create CRTC with explicit plane bindings |
| `drm_encoder_init()` | Create DAC encoder |
| `drm_connector_attach_encoder()` | Link encoder to connector |
| `drm_crtc_enable_color_mgmt()` | Enable gamma LUT property on CRTC |
| `drm_crtc_arm_vblank_event()` | Arm flip completion event for vblank |
| `drm_client_setup()` | Initialize fbdev emulation client |
| `DRM_FBDEV_SHMEM_DRIVER_OPS` | Fbdev callbacks for shmem-backed driver |
| `DRM_GEM_SHADOW_PLANE_HELPER_FUNCS` | Shadow-buffered plane begin/end FB access |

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
sudo insmod vgpu_full.ko
sudo ./test_integration
cat /proc/fb
sudo rmmod vgpu_full
sudo rmmod vgpu_hw_platform
```

## Expected Output

```
=== VGPU-2000 Part 10: Full Integration Test ===

[*] Found VGPU at /dev/dri/card1

--- Test 1: Device Discovery ---
  PASS: Driver name is 'vgpu'
  PASS: Driver version is 2.0

--- Test 2: Connector ---
  PASS: Connector type is VGA
  PASS: Connector status: connected
  PASS: EDID property present

... (11 test sections) ...

=== Results: NN passed, 0 failed ===
=== ALL TESTS PASSED ===
```

## What's New in Part 10

This capstone replaces `drm_simple_display_pipe` with an explicit
pipeline (`drm_crtc` + `drm_encoder` + `drm_plane` objects) and adds
fbdev emulation.  Key differences from earlier parts:

1. **Explicit pipeline** -- separate `drm_crtc_funcs`, `drm_plane_funcs`,
   and `drm_encoder_funcs` instead of a single `drm_simple_display_pipe_funcs`
2. **Cursor plane** -- second plane with `DRM_PLANE_TYPE_CURSOR`, 64x64 max,
   cursor register programming
3. **Gamma LUT** -- `drm_crtc_enable_color_mgmt()` + programming in
   `atomic_flush` when `color_mgmt_changed`
4. **Fbdev emulation** -- `DRM_FBDEV_SHMEM_DRIVER_OPS` in drm_driver +
   `drm_client_setup()` after registration creates `/dev/fb*`
5. **Version bump** -- driver version 2.0 signals feature-complete status

## Presentation Reference

Slides 35-40 of the DRM Subsystem Training deck.
