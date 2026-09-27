# Part 5: Framebuffer + Scanout

## Concept

Deep dive into the DRM framebuffer and scanout pipeline.  While Part 3
introduced basic modesetting and Part 4 explored GEM buffers, this part
focuses on the **framebuffer lifecycle** and **scanout operations**:

- Creating framebuffers from GEM buffers (`drmModeAddFB`, `drmModeAddFB2`)
- Setting a framebuffer on a CRTC for scanout
- Page flipping between two framebuffers
- Double-buffering workflow (front/back buffer alternation)
- Framebuffer removal and cleanup

## What You Build

- **vgpu_fb.ko** -- DRM driver (same pipeline as Part 4)
- **test_scanout** -- Comprehensive test exercising 6 framebuffer/scanout scenarios

## Key APIs (Userspace)

| API | Purpose |
|-----|---------|
| `drmModeAddFB()` | Create framebuffer from GEM buffer (legacy) |
| `drmModeAddFB2()` | Create framebuffer with explicit pixel format |
| `drmModeRmFB()` | Remove a framebuffer |
| `drmModeSetCrtc()` | Set mode + framebuffer on CRTC (synchronous) |
| `drmModePageFlip()` | Asynchronous page flip to new framebuffer |

## Key APIs (Kernel)

| API | Purpose |
|-----|---------|
| `drm_gem_fb_create_with_dirty()` | mode_config fb_create callback |
| `drm_crtc_send_vblank_event()` | Signal page-flip completion |
| `drm_framebuffer_init()` | Initialize a framebuffer object (internal) |
| `drm_framebuffer_cleanup()` | Clean up a framebuffer (internal) |

## Scanout Flow

```
  1. CREATE_DUMB  ──> GEM shmem buffer (kernel pages)
  2. AddFB        ──> drm_framebuffer wrapping the GEM object
  3. SetCrtc      ──> atomic commit: enable pipe, program mode regs
                      pipe_update: blit shadow buffer to hw
  4. PageFlip     ──> atomic commit: swap to new FB
                      pipe_update: blit new buffer, signal event
  5. RmFB         ──> detach from CRTC, release reference
```

## Test Scenarios

| # | Test | What It Verifies |
|---|------|-----------------|
| 1 | Create FB | Dumb buffer + AddFB + mmap |
| 2 | Scanout | SetCrtc with red-filled FB, verify active |
| 3 | Page flip | Two FBs, flip red→blue |
| 4 | Double-buffer | 6-frame alternation with color changes |
| 5 | RmFB | Framebuffer removal + double-remove rejection |
| 6 | AddFB2 | Explicit format (XRGB8888, ARGB8888) |

## Files

| File | Description |
|------|-------------|
| `vgpu_fb.c` | DRM driver with framebuffer + scanout |
| `test_scanout.c` | Framebuffer/scanout test (6 scenarios) |
| `Makefile` | Builds vgpu_fb.ko + test_scanout |
| `run_test.sh` | Automated build, load, test, feature demo, cleanup |

## Build & Run

```bash
make -C ../hw
make
sudo ./run_test.sh
```

## What's New vs Part 4

| Feature | Part 4 | Part 5 |
|---------|--------|--------|
| GEM buffers | Comprehensive test | Used as FB backing |
| Framebuffer create | Not tested | AddFB + AddFB2 |
| Scanout | Not tested | SetCrtc + pixel fill |
| Page flip | Not tested | PageFlip between 2 FBs |
| Double-buffering | Not tested | 6-frame alternation |
| FB removal | Not tested | RmFB + double-remove |

## Presentation Reference

Slides 33-40 of the DRM Subsystem Training deck.
