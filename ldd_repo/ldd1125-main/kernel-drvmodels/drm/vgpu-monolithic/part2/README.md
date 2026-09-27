# Part 2: Mode Configuration + Connector

## Concept

Mode configuration subsystem and display connector with simulated
EDID/modes.  Builds on Part 1's minimal DRM device by adding the KMS
(Kernel Mode Setting) infrastructure that lets userspace discover what
display outputs exist and which resolutions they support.

This is the DRM equivalent of adding a video input to a V4L2 driver:
userspace can now enumerate connectors and query supported display modes
via `drmModeGetResources()` and `drmModeGetConnector()`.

## What You Build

- **vgpu_conn.ko** -- DRM driver with mode config + virtual connector
  advertising three display modes (1024x768, 1920x1080, 640x480)
- **test_modes** -- Opens the DRM device, queries resources, enumerates
  connectors and their modes, reports PASS if >= 3 modes found

## Key APIs

| API | Purpose |
|-----|---------|
| `drmm_mode_config_init()` | Managed init of mode configuration subsystem |
| `drmm_connector_init()` | Create a managed connector (type VIRTUAL) |
| `drm_connector_helper_add()` | Attach connector helper vtable (.get_modes) |
| `drm_cvt_mode()` | Generate CVT timing for a given resolution/refresh |
| `drm_mode_probed_add()` | Add a probed mode to a connector's mode list |
| `drm_helper_probe_single_connector_modes()` | Standard .fill_modes implementation |
| `drm_mode_config_reset()` | Initialize atomic state for all KMS objects |
| `drm_atomic_helper_check()` | Standard atomic state validation |
| `drm_atomic_helper_commit()` | Standard atomic commit path |

## Files

| File | Description |
|------|-------------|
| `vgpu_conn.c` | DRM driver with mode config + connector |
| `test_modes.c` | Enumerates connectors and display modes via libdrm |
| `Makefile` | Builds vgpu_conn.ko + test_modes |
| `run_test.sh` | Automated build, load, test, and cleanup |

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
sudo insmod vgpu_conn.ko
sudo ./test_modes
sudo rmmod vgpu_conn
sudo rmmod vgpu_hw_platform
```

## Expected Output

```
=== VGPU-2000 Part 2: Mode Configuration + Connector Test ===

Found VGPU-2000 at /dev/dri/card1
  Driver:  vgpu  v1.1.0

DRM Resources:
  CRTCs:      0
  Encoders:   0
  Connectors: 1
  FBs:        0

Connector 33:
  Type:       Virtual (15)
  Status:     connected
  Modes:      3
    [0] 1024x768        1024x768  @ 60Hz  type=0x48 (preferred)
    [1] 1920x1080       1920x1080 @ 60Hz  type=0x40
    [2] 640x480          640x480  @ 60Hz  type=0x40

Connector found with 3 modes (>= 3 required)

=== Result: PASS ===
```

## What's New Over Part 1

1. **Mode config init** -- `drmm_mode_config_init()` sets up the KMS
   subsystem: mode objects, property lists, and the connector/encoder/CRTC
   framework.  Min/max width/height come from the hardware constants.

2. **Connector** -- `drmm_connector_init()` creates a `VIRTUAL` connector.
   The `.get_modes` callback uses `drm_cvt_mode()` to generate standard
   CVT timings for three resolutions.  `.detect` always returns connected.

3. **Mode config funcs** -- `.atomic_check` and `.atomic_commit` use the
   standard DRM atomic helpers.  `.fb_create` uses `drm_gem_fb_create()`
   (will matter once we add planes in a later part).

4. **Atomic state** -- `drm_mode_config_reset()` initialises the atomic
   state for every KMS object, required before any atomic operation.

5. **Driver features** -- `DRIVER_MODESET | DRIVER_ATOMIC` added to
   `drm_driver.driver_features` to advertise KMS + atomic support.

## Presentation Reference

Slides 9-16 of the DRM Subsystem Training deck.
