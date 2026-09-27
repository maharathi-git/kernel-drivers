# Part 4: GEM Buffer Management (shmem)

## Concept

Deep dive into the DRM GEM (Graphics Execution Manager) buffer subsystem
using shmem-backed objects.  While Part 3 introduced dumb buffers for
modesetting, this part focuses on the **full GEM lifecycle**: creation with
various parameters, mmap-based CPU access, write/readback verification,
concurrent allocation, and handle cleanup.

The driver is functionally identical to Part 3 -- the learning happens in
the comprehensive test that exercises every facet of the GEM shmem API.

## What You Build

- **vgpu_gem.ko** -- DRM driver (same pipeline as Part 3)
- **test_gem** -- Comprehensive GEM test exercising 8 scenarios:
  create, map, mmap patterns, bpp variants, concurrent buffers,
  handle close, and large allocations

## Key APIs (Userspace)

| API / Ioctl | Purpose |
|-------------|---------|
| `DRM_IOCTL_MODE_CREATE_DUMB` | Allocate a GEM shmem buffer (width, height, bpp) |
| `DRM_IOCTL_MODE_MAP_DUMB` | Get the mmap offset for a dumb buffer handle |
| `mmap(fd, offset)` | Map GEM buffer into userspace address space |
| `DRM_IOCTL_GEM_CLOSE` | Release a GEM handle (decrement refcount) |
| `DRM_IOCTL_MODE_DESTROY_DUMB` | Destroy a dumb buffer |

## Key APIs (Kernel)

| API | Purpose |
|-----|---------|
| `DRM_GEM_SHMEM_DRIVER_OPS` | Macro providing create/mmap/prime GEM ops |
| `drm_gem_shmem_create()` | Create a shmem-backed GEM object |
| `drm_gem_shmem_mmap()` | mmap handler for shmem GEM objects |
| `drm_gem_shmem_dumb_create()` | dumb_create callback for shmem |

## GEM Buffer Lifecycle

```
  Userspace                          Kernel
  ────────                          ──────
  CREATE_DUMB(w,h,bpp)  ───────>   drm_gem_shmem_dumb_create()
      returns handle, pitch, size       allocates shmem pages

  MAP_DUMB(handle)       ───────>   drm_gem_shmem_mmap()
      returns offset                    creates VMA mapping

  mmap(fd, offset)       ───────>   fault handler
      returns ptr                       maps pages on demand

  <write/read pixels via ptr>       <CPU accesses shmem pages>

  GEM_CLOSE(handle)      ───────>   drm_gem_object_put()
      releases handle                   decrements refcount

  DESTROY_DUMB(handle)   ───────>   drm_gem_shmem_free()
      frees buffer                      releases shmem pages
```

## Test Scenarios

| # | Test | What It Verifies |
|---|------|-----------------|
| 1 | Basic create | 640x480@32bpp, pitch/size sanity |
| 2 | Map dumb | MAP_DUMB ioctl returns valid offset |
| 3 | mmap + write | Checkerboard pattern write via CPU |
| 4 | Readback | Pattern verification after write |
| 5 | Different bpp | 8, 16, 24, 32 bpp buffer creation |
| 6 | Multiple concurrent | 8 buffers alive simultaneously |
| 7 | GEM close | Handle release + double-close rejection |
| 8 | Large buffer | 1920x1080@32bpp (~8MB) alloc + mmap |

## Files

| File | Description |
|------|-------------|
| `vgpu_gem.c` | DRM driver with GEM shmem (same pipeline as Part 3) |
| `test_gem.c` | Comprehensive GEM buffer test (8 scenarios) |
| `Makefile` | Builds vgpu_gem.ko + test_gem |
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
sudo insmod vgpu_gem.ko
sudo ./test_gem
sudo rmmod vgpu_gem
sudo rmmod vgpu_hw_platform
```

## Expected Output

```
=== VGPU-2000 Part 4: GEM Buffer Management Test ===
[*] Found VGPU at /dev/dri/card1

--- Test 1: Basic Dumb Buffer Creation ---
  Created: 640x480@32bpp, handle=1, pitch=2560, size=1228800
  PASS: pitch >= width*4 (2560 >= 2560)
  PASS: size >= pitch*height (1228800 >= 1228800)

--- Test 2: Map Dumb Buffer (DRM_IOCTL_MODE_MAP_DUMB) ---
  Map offset: 0x10000000
  PASS: MAP_DUMB returned valid offset

--- Test 3 & 4: mmap Write/Readback Pattern ---
  PASS: mmap succeeded, ptr=0x7f..., size=262144
  PASS: Checkerboard pattern written (256x256, 8x8 tiles)
  PASS: Readback verified: all 65536 pixels correct

--- Test 5: Different BPP Values ---
   8 bpp: handle=3, pitch=100, size=10000
  PASS: 8 bpp: pitch OK (100 >= 100)
  16 bpp: handle=4, pitch=200, size=20000
  PASS: 16 bpp: pitch OK (200 >= 200)
  24 bpp: handle=5, pitch=300, size=30000
  PASS: 24 bpp: pitch OK (300 >= 300)
  32 bpp: handle=6, pitch=400, size=40000
  PASS: 32 bpp: pitch OK (400 >= 400)

--- Test 6: Multiple Concurrent Buffers (8) ---
  PASS: All 8 buffers created successfully
  PASS: All handles are unique
  PASS: All 8 buffers freed

--- Test 7: GEM Handle Close ---
  PASS: GEM_CLOSE succeeded for handle 7
  PASS: Double GEM_CLOSE correctly failed

--- Test 8: Large Buffer (1920x1080@32bpp) ---
  Created: 1920x1080@32bpp, pitch=7680, size=8294400 (~7.9 MB)
  PASS: Size OK: 8294400 >= 8294400
  PASS: Large buffer mmap write/read OK

=== Results: 16 passed, 0 failed ===
=== PASS ===
```

## What's New vs Part 3

| Feature | Part 3 | Part 4 |
|---------|--------|--------|
| Dumb buffer create | Basic (for modesetting) | Comprehensive (sizes, bpp) |
| MAP_DUMB ioctl | Not tested | Tested explicitly |
| mmap CPU access | Not tested | Write + readback pattern |
| Multiple buffers | Not tested | 8 concurrent buffers |
| GEM_CLOSE | Implicit (via DESTROY_DUMB) | Explicit + double-close |
| Large buffers | Not tested | 1920x1080 (~8MB) |

## Architecture

```
Userspace (test_gem)
        |
        | CREATE_DUMB / MAP_DUMB / GEM_CLOSE / mmap
        v
+-----------------------------------------------+
|              DRM Core (GEM shmem)              |
|  drm_gem_shmem_dumb_create()                  |
|  drm_gem_shmem_mmap()                         |
|  drm_gem_object_put()                         |
+-----------------------------------------------+
        |
        v
+-----------------------------------------------+
| Linux shmem (tmpfs)                           |
|   Page allocation on fault                    |
|   Refcounted, swappable                       |
+-----------------------------------------------+
```

## Presentation Reference

Slides 25-32 of the DRM Subsystem Training deck.
