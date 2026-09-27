# Part 8: Cursor Plane

## Concept

Parts 1-7 used `drm_simple_display_pipe` which bundles CRTC, primary plane,
and encoder into a single opaque object.  Part 8 switches to **explicit DRM
objects** -- separate primary plane, cursor plane, CRTC, and encoder -- to
teach plane management as real hardware drivers do it.

The key architectural change:

- `drm_universal_plane_init()` creates each plane individually with its own
  format list, type, and helper callbacks
- `drm_crtc_init_with_planes()` binds the primary and cursor planes to the CRTC
- `drm_simple_encoder_init()` creates a minimal encoder
- `drm_connector_attach_encoder()` wires the encoder to the connector

This gives full control over the plane pipeline and enables the cursor plane,
which is a hardware-accelerated overlay for the mouse pointer.

## Architecture

```
  Userspace (atomic commit)
       |
       v
  +-----------+    +-----------+
  |  Primary  |    |  Cursor   |
  |  Plane    |    |  Plane    |
  | XRGB8888  |    | ARGB8888  |
  | ARGB8888  |    | max 64x64 |
  | RGB888    |    |           |
  +-----+-----+    +-----+-----+
        |                |
        v                v
  +-----------------------------+
  |           CRTC              |
  |  atomic_enable/disable/flush|
  |  vblank management          |
  +-------------+---------------+
                |
                v
  +-------------+---------------+
  |         Encoder             |
  |   (DRM_MODE_ENCODER_VIRTUAL)|
  +-------------+---------------+
                |
                v
  +-------------+---------------+
  |        Connector            |
  |    (VGA, EDID from hw)      |
  +-----------------------------+
```

The CRTC composites the primary and cursor planes together.  The cursor
plane sits on top of the primary, using ARGB8888 alpha blending.

## Key APIs (Kernel)

| API | Purpose |
|-----|---------|
| `drm_universal_plane_init()` | Initialize a plane with type, formats, helpers |
| `drm_crtc_init_with_planes()` | Create CRTC bound to primary + cursor planes |
| `drm_simple_encoder_init()` | Create minimal encoder |
| `drm_connector_attach_encoder()` | Wire encoder to connector |
| `drm_plane_helper_add()` | Attach plane helper funcs |
| `drm_crtc_helper_add()` | Attach CRTC helper funcs |
| `drm_crtc_vblank_on/off()` | Enable/disable vblank for CRTC |
| `drm_crtc_arm_vblank_event()` | Arm event delivery at next vblank |
| `DRM_GEM_SHADOW_PLANE_HELPER_FUNCS` | begin/end_fb_access for shadow planes |

## Key APIs (Userspace)

| API | Purpose |
|-----|---------|
| `drmSetClientCap(UNIVERSAL_PLANES)` | Expose all plane types |
| `drmSetClientCap(ATOMIC)` | Enable atomic modesetting |
| `drmModeGetPlaneResources()` | Enumerate all planes |
| `drmModeAtomicCommit()` | Atomic commit for plane updates |

## Cursor Plane Registers

| Register | Offset | Description |
|----------|--------|-------------|
| `VGPU_CURSOR_CTRL` | 0x040 | Enable cursor, hot_x, hot_y (packed) |
| `VGPU_CURSOR_POS` | 0x044 | Cursor position [31:16]=Y [15:0]=X |
| `VGPU_CURSOR_SIZE` | 0x048 | Cursor dimensions (packed) |
| `VGPU_CURSOR_ADDR_LO` | 0x04C | Cursor buffer address (low 32 bits) |
| `VGPU_CURSOR_ADDR_HI` | 0x050 | Cursor buffer address (high 32 bits) |

## Test Scenarios

| # | Test | What It Verifies |
|---|------|-----------------|
| 1 | Plane Discovery | Enumerate planes, find PRIMARY + CURSOR types |
| 2 | Primary Plane Properties | FB_ID, CRTC_ID, SRC_*, CRTC_* properties exist |
| 3 | Cursor Plane Properties | Same property check for cursor plane |
| 4 | Set Mode | Create dumb buffer, SetCrtc modeset |
| 5 | Enable Cursor | 64x64 ARGB8888 cursor at (100,100) via atomic |
| 6 | Move Cursor | Update CRTC_X/Y to (300,200) via atomic |
| 7 | Disable Cursor | Set FB_ID=0 to turn off cursor |

## Files

| File | Description |
|------|-------------|
| `vgpu_planes.c` | DRM driver with explicit planes + cursor |
| `test_planes.c` | Cursor plane test (7 scenarios) |
| `Makefile` | Builds vgpu_planes.ko + test_planes |
| `run_test.sh` | Automated build, load, test, feature demo, cleanup |

## Build & Run

```bash
make -C ../hw
make
sudo ./run_test.sh
```

## What's New vs Part 7

| Feature | Part 7 (Atomic) | Part 8 (Cursor Plane) |
|---------|-----------------|----------------------|
| Display pipeline | `drm_simple_display_pipe` | Explicit CRTC + planes + encoder |
| Plane init | Implicit (inside simple pipe) | `drm_universal_plane_init()` |
| CRTC init | Implicit (inside simple pipe) | `drm_crtc_init_with_planes()` |
| Plane types | Primary only | Primary + Cursor |
| Cursor support | None | 64x64 ARGB8888 cursor plane |
| CRTC helpers | pipe enable/disable/update | atomic_enable/disable/flush |
| Plane helpers | pipe update only | atomic_check/update/disable per plane |
| Encoder | Implicit | `drm_simple_encoder_init()` |

## Presentation Reference

Slides 53-60 of the DRM Subsystem Training deck.
