# Part 6: Atomic Modesetting

## Concept

The **atomic modesetting** API replaces the legacy per-object ioctls
(`drmModeSetCrtc`, `drmModePageFlip`, `drmModeSetPlane`) with a single
transactional commit that updates CRTCs, connectors, and planes together.

**Legacy approach** (Part 5):
- Set CRTC mode and framebuffer with `drmModeSetCrtc()`
- Page flip with `drmModePageFlip()`
- Each call is independent -- partial failures leave hardware in inconsistent state

**Atomic approach** (Part 6):
- Build a request with property changes across all objects
- Validate with `TEST_ONLY` before committing
- Commit atomically -- all changes apply or none do
- Properties replace magic ioctl parameters (ACTIVE, MODE_ID, FB_ID, etc.)

The kernel driver is functionally identical to Part 5 (it already uses
`drm_atomic_helper_*` internally).  The learning happens in the **test
program** which exercises the atomic userspace API.

## What You Build

- **vgpu_atomic.ko** -- DRM driver (same pipeline as Part 5, no fbdev)
- **test_atomic** -- Comprehensive atomic modesetting test (6 scenarios)

## Key APIs (Userspace)

| API | Purpose |
|-----|---------|
| `drmSetClientCap(DRM_CLIENT_CAP_ATOMIC)` | Enable atomic API on the fd |
| `drmSetClientCap(DRM_CLIENT_CAP_UNIVERSAL_PLANES)` | Required for atomic (exposes all planes) |
| `drmModeObjectGetProperties()` | Enumerate properties on any DRM object |
| `drmModeGetProperty()` | Get property metadata (name, type, values) |
| `drmModeCreatePropertyBlob()` | Create a blob for MODE_ID (mode timing data) |
| `drmModeAtomicAlloc()` | Allocate an atomic request |
| `drmModeAtomicAddProperty()` | Add a property change to the request |
| `drmModeAtomicCommit()` | Commit (with flags: TEST_ONLY, ALLOW_MODESET) |
| `drmModeAtomicFree()` | Free the atomic request |

## Key APIs (Kernel)

| API | Purpose |
|-----|---------|
| `DRIVER_ATOMIC` | Driver feature flag enabling atomic ioctls |
| `drm_atomic_helper_check()` | mode_config.atomic_check -- validate state |
| `drm_atomic_helper_commit()` | mode_config.atomic_commit -- apply state |
| `drm_atomic_helper_connector_reset()` | Initialize connector atomic state |
| `drm_atomic_helper_connector_duplicate_state()` | Clone connector state for check |
| `drm_mode_config_reset()` | Initialize all atomic states at probe time |

## Atomic Commit Flow

```
  Userspace                              Kernel
  ────────                              ──────
  drmSetClientCap(ATOMIC)  ───────>     enables atomic ioctls on fd

  drmModeObjectGetProperties() ──>      returns property list per object
  drmModeGetProperty()         ──>      returns name, type, values

  drmModeCreatePropertyBlob(mode) ──>   stores mode as blob, returns ID

  req = drmModeAtomicAlloc()            (userspace allocation)

  drmModeAtomicAddProperty(req,         (builds property list)
    crtc, ACTIVE, 1)
  drmModeAtomicAddProperty(req,
    crtc, MODE_ID, blob)
  drmModeAtomicAddProperty(req,
    conn, CRTC_ID, crtc_id)
  drmModeAtomicAddProperty(req,
    plane, FB_ID, fb)
  drmModeAtomicAddProperty(req,
    plane, SRC_*, CRTC_*)

  drmModeAtomicCommit(TEST_ONLY) ──>    drm_atomic_helper_check()
                                          validates all state
                                          returns 0 or -errno

  drmModeAtomicCommit(ALLOW_MODESET) ─> drm_atomic_helper_commit()
                                          calls .enable/.disable/.update
                                          programs hardware atomically
```

## Key Atomic Properties

| Object | Property | Type | Purpose |
|--------|----------|------|---------|
| CRTC | ACTIVE | bool | Enable/disable the CRTC |
| CRTC | MODE_ID | blob | Display mode timing (created via blob API) |
| Connector | CRTC_ID | object | Which CRTC drives this connector |
| Plane | FB_ID | object | Framebuffer to scan out |
| Plane | CRTC_ID | object | Which CRTC this plane belongs to |
| Plane | SRC_X/Y/W/H | fixed 16.16 | Source rectangle in FB (subpixel) |
| Plane | CRTC_X/Y/W/H | int | Destination rectangle on screen |
| Plane | type | enum | PRIMARY, OVERLAY, or CURSOR |

## Test Scenarios

| # | Test | What It Verifies |
|---|------|-----------------|
| 1 | Atomic Capability | DRM_CLIENT_CAP_ATOMIC + UNIVERSAL_PLANES accepted |
| 2 | Property Discovery | CRTC/connector/plane properties enumerated, key props exist |
| 3 | Atomic TEST_ONLY | Valid config passes TEST_ONLY without side effects |
| 4 | Atomic Commit | Real modeset: ACTIVE=1, MODE_ID, FB_ID, SRC/CRTC rects |
| 5 | Atomic Disable | ACTIVE=0 disables display, mode_valid becomes false |
| 6 | Invalid Atomic | Bad FB_ID (0xDEAD) rejected by TEST_ONLY |

## Files

| File | Description |
|------|-------------|
| `vgpu_atomic.c` | DRM driver with atomic support (same pipeline as Part 5, no fbdev) |
| `test_atomic.c` | Comprehensive atomic modesetting test (6 scenarios) |
| `Makefile` | Builds vgpu_atomic.ko + test_atomic |
| `run_test.sh` | Automated build, load, test, cleanup |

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
sudo insmod vgpu_atomic.ko
sudo ./test_atomic
sudo rmmod vgpu_atomic
sudo rmmod vgpu_hw_platform
```

## What's New vs Part 5

| Feature | Part 5 (Legacy) | Part 6 (Atomic) |
|---------|-----------------|-----------------|
| Modeset API | `drmModeSetCrtc()` | `drmModeAtomicCommit()` |
| Page flip | `drmModePageFlip()` | Atomic commit with new FB_ID |
| Validation | Fails at commit time | `TEST_ONLY` pre-validation |
| Multi-object | One object per ioctl | All objects in single commit |
| Configuration | Positional ioctl args | Named properties (ACTIVE, MODE_ID, ...) |
| Capability | Always available | `DRM_CLIENT_CAP_ATOMIC` required |
| Fbdev emulation | Included | Removed (cleaner module lifecycle) |
| Driver version | 1.4 | 1.5 |

## Architecture

```
Userspace (test_atomic)
        |
        | DRM_CLIENT_CAP_ATOMIC
        | drmModeAtomicCommit()
        | drmModeObjectGetProperties()
        v
+-----------------------------------------------+
|              DRM Core (Atomic)                |
|  drm_atomic_helper_check()                   |
|  drm_atomic_helper_commit()                  |
|  drm_mode_object properties                  |
+-----------------------------------------------+
        |
        v
+-----------------------------------------------+
| drm_simple_display_pipe                       |
|   .enable()  -- program mode registers        |
|   .disable() -- clear control register         |
|   .update()  -- flip framebuffer               |
+-----------------------------------------------+
        |
        v
+-----------------------------------------------+
| vgpu_hw_platform (virtual hardware)           |
|   MMIO registers + vblank IRQ                  |
+-----------------------------------------------+
```

## Presentation Reference

Slides 33-40 of the DRM Subsystem Training deck.
