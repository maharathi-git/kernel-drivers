# Part 9: Color Management (Gamma LUT)

## Overview

Part 9 adds **gamma LUT color management** to the VGPU-2000 driver.
Building on Part 8's explicit CRTC/plane/encoder architecture (with cursor
plane), this part introduces the kernel's color management subsystem --
specifically the GAMMA_LUT property on the CRTC.

## What's New vs Part 8

| Feature | Part 8 | Part 9 |
|---------|--------|--------|
| CRTC structure | Explicit CRTC/plane/encoder | Same |
| Cursor plane | Yes | Yes |
| Gamma LUT | -- | 256-entry GAMMA_LUT property |
| CRTC atomic_check | Basic | Validates gamma LUT size |
| CRTC atomic_flush | Event only | Programs gamma LUT registers |
| Color management header | -- | `<drm/drm_color_mgmt.h>` |
| Module version | 1.7 | 1.8 |

## Concept: Gamma Correction

Gamma correction adjusts the nonlinear relationship between pixel values
and displayed luminance.  A gamma LUT (Look-Up Table) maps each input
intensity level to an output level, allowing per-channel correction.

### Gamma Correction Flow

```
  Userspace                   Kernel                     Hardware
  =========                   ======                     ========

  1. Create drm_color_lut     2. Validate in             4. Display
     array (256 entries)         atomic_check               reads LUT
         |                           |                        ^
         v                           v                        |
  3. Create property blob     5. Program registers       VGPU_GAMMA_LUT
     + atomic commit             in atomic_flush          (0x300..0x6FC)
```

### drm_color_lut Structure

```c
struct drm_color_lut {
    __u16 red;       /* 16-bit red channel value */
    __u16 green;     /* 16-bit green channel value */
    __u16 blue;      /* 16-bit blue channel value */
    __u16 reserved;
};
```

Each entry uses 16-bit values.  The hardware register packs the top 8 bits
of each channel into a single 32-bit word:

```
  Register: [31:24] unused | [23:16] red | [15:8] green | [7:0] blue
  Entry[i] at offset VGPU_GAMMA_LUT + i * 4
```

## Key APIs

| API | Purpose |
|-----|---------|
| `drm_crtc_enable_color_mgmt()` | Adds GAMMA_LUT, GAMMA_LUT_SIZE (and optionally DEGAMMA_LUT, CTM) properties to CRTC |
| `drm_mode_crtc_set_gamma_size()` | Sets legacy gamma table size for backward compatibility |
| `drm_atomic_get_new_crtc_state()` | Access new CRTC state in atomic_check |
| `crtc_state->color_mgmt_changed` | Flag indicating color properties changed |
| `crtc_state->gamma_lut` | Pointer to the gamma LUT blob |
| `drmModeCreatePropertyBlob()` | Userspace: create a blob containing gamma LUT data |
| `drmModeDestroyPropertyBlob()` | Userspace: destroy a property blob |
| `drmModeAtomicAddProperty()` | Userspace: set GAMMA_LUT property on CRTC |

## Driver Implementation

### Probe Sequence (new steps)

```c
/* After drm_crtc_init_with_planes(): */
drm_mode_crtc_set_gamma_size(&vgpu->crtc, 256);
drm_crtc_enable_color_mgmt(&vgpu->crtc, 0, false, 256);
/*                           degamma=0  ctm=no  gamma=256 */
```

### atomic_check: Validate Gamma LUT

```c
if (crtc_state->color_mgmt_changed && crtc_state->gamma_lut) {
    size_t count = crtc_state->gamma_lut->length / sizeof(struct drm_color_lut);
    if (count != 256)
        return -EINVAL;
}
```

### atomic_flush: Program Gamma LUT Registers

```c
if (crtc->state->color_mgmt_changed && crtc->state->gamma_lut) {
    struct drm_color_lut *lut = (struct drm_color_lut *)crtc->state->gamma_lut->data;
    for (i = 0; i < 256; i++) {
        u32 entry = ((lut[i].red >> 8) << 16) |
                    ((lut[i].green >> 8) << 8) |
                    (lut[i].blue >> 8);
        iowrite32(entry, vgpu->regs + VGPU_GAMMA_LUT + i * 4);
    }
}
```

## Hardware Register

| Register | Offset | Description |
|----------|--------|-------------|
| VGPU_GAMMA_LUT | 0x300 | 256-entry gamma LUT, each entry 32 bits (R[23:16] G[15:8] B[7:0]) |

## Test Scenarios

| Test | Description | Expected Result |
|------|-------------|-----------------|
| 1. Gamma LUT Property | Check CRTC has GAMMA_LUT | Property exists |
| 2. Gamma LUT Size | Check GAMMA_LUT_SIZE value | == 256 |
| 3. Set Linear Gamma | Identity LUT (entry[i] = i<<8) | Commit succeeds |
| 4. Set Custom Gamma | Inverted LUT ((255-i)<<8) | Commit succeeds |
| 5. Set Mode + Gamma | Modesetting + gamma in one commit | Combined commit succeeds |
| 6. Remove Gamma | Set GAMMA_LUT = 0 (null blob) | Commit succeeds |
| 7. Readback Gamma | Read back blob, compare contents | All 256 entries match |

## Files

| File | Description |
|------|-------------|
| `vgpu_color.c` | Kernel driver with gamma LUT support |
| `test_color.c` | Userspace test exercising gamma LUT API |
| `Makefile` | Build kernel module + test binary |
| `run_test.sh` | Automated load/test/unload script |
| `README.md` | This file |

## Build & Run

```bash
# Build hw platform + part 9
make -C ../hw
make

# Run automated test
sudo ./run_test.sh
```
