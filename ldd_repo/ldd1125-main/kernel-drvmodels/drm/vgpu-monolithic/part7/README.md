# Part 7: EDID & Connector Detection

## Concept

Parts 1-6 hardcoded display modes using `drm_cvt_mode()`.  Real display
hardware reads a 128-byte EDID (Extended Display Identification Data)
block from the monitor to discover supported resolutions, refresh rates,
and monitor identity.  This part teaches:

- Reading EDID data from hardware (`vgpu_hw_get_edid()`)
- Publishing EDID to userspace via `drm_connector_update_edid_property()`
- Parsing EDID into DRM modes with `drm_add_edid_modes()`
- Implementing a connector `.detect` callback that reads hardware status
- Using `DRM_MODE_CONNECTOR_VGA` instead of `VIRTUAL` for a realistic connector type

## What You Build

- **vgpu_edid.ko** -- DRM driver with EDID-based mode enumeration and connector detection
- **test_edid** -- Test program exercising 7 EDID and connector scenarios

## Key APIs (Kernel)

| API | Purpose |
|-----|---------|
| `drm_connector_update_edid_property()` | Publish EDID blob to userspace |
| `drm_add_edid_modes()` | Parse EDID and add modes to connector |
| `connector_funcs.detect` | Callback to poll connector status |
| `drm_connector_init()` | Initialize with `DRM_MODE_CONNECTOR_VGA` |

## Key APIs (Userspace)

| API | Purpose |
|-----|---------|
| `drmModeGetConnector()` | Get connector info including modes |
| `drmModeObjectGetProperties()` | Access connector properties (EDID blob) |
| `drmModeGetPropertyBlob()` | Read EDID blob data |

## EDID Parsing Flow

```
  1. get_modes() called by DRM core
  2. vgpu_hw_get_edid()       ──> 128-byte raw EDID from hw platform
  3. kmalloc + memcpy          ──> local copy for DRM helpers
  4. drm_connector_update_edid_property()  ──> publish blob to userspace
  5. drm_add_edid_modes()      ──> parse detailed timings, standard timings
                                   add drm_display_mode for each
  6. Userspace reads modes via drmModeGetConnector()
```

## Connector Detection Flow

```
  1. .detect callback invoked (poll or forced)
  2. ioread32(regs + VGPU_CONN_STATUS)
  3. Return connector_status_connected or _disconnected
```

## Test Scenarios

| # | Test | What It Verifies |
|---|------|-----------------|
| 1 | Connector Type | Type is VGA (not Virtual) |
| 2 | Connector Status | Status is "connected" |
| 3 | EDID Present | Connector has modes from EDID |
| 4 | EDID Property | Blob header matches 00 FF FF FF FF FF FF 00 |
| 5 | Mode from EDID | At least one mode is 1024x768 |
| 6 | Monitor Name | EDID descriptor contains "VGPU-2000" |
| 7 | SetCrtc with EDID mode | Modeset using EDID-provided mode succeeds |

## Files

| File | Description |
|------|-------------|
| `vgpu_edid.c` | DRM driver with EDID parsing and connector detection |
| `test_edid.c` | EDID & connector detection test (7 scenarios) |
| `Makefile` | Builds vgpu_edid.ko + test_edid |
| `run_test.sh` | Automated build, load, test, feature demo, cleanup |

## Build & Run

```bash
make -C ../hw
make
sudo ./run_test.sh
```

## What's New vs Part 6

| Feature | Part 6 | Part 7 |
|---------|--------|--------|
| Mode source | `drm_cvt_mode()` hardcoded | EDID from hardware |
| Connector type | `VIRTUAL` | `VGA` |
| Connector detect | Always connected (implicit) | `.detect` reads VGPU_CONN_STATUS |
| EDID property | Not set | Published via `drm_connector_update_edid_property()` |
| Mode enumeration | Manual mode list | `drm_add_edid_modes()` parses EDID |
| Monitor identity | None | "VGPU-2000" from EDID descriptor |

## Presentation Reference

Slides 45-50 of the DRM Subsystem Training deck.
