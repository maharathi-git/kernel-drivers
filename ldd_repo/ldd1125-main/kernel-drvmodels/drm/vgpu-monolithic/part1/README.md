# Part 1: DRM Device Registration

## Concept

Minimal DRM driver registration using `devm_drm_dev_alloc()` and
`drm_dev_register()`.  Creates `/dev/dri/cardN` without any display
functionality -- no KMS, no GEM allocations, no connectors.

This is the DRM equivalent of `video_register_device()` in V4L2: the
absolute minimum to make a device node appear so userspace can open it
and query the driver.

## What You Build

- **vgpu.ko** -- Minimal DRM platform driver (private struct wrapping
  `drm_device`, `drm_driver` descriptor, `DEFINE_DRM_GEM_FOPS`)
- **test_drm_open** -- Opens `/dev/dri/cardN`, queries version info via
  `drmGetVersion()`, matches driver name "vgpu"

## Key APIs

| API | Purpose |
|-----|---------|
| `devm_drm_dev_alloc()` | Allocate DRM device with devm lifecycle management |
| `drm_dev_register()` | Register device, creates `/dev/dri/cardN` and `/dev/dri/renderDN` |
| `drm_dev_unregister()` | Remove device nodes on module unload |
| `DEFINE_DRM_GEM_FOPS()` | Declare standard DRM file operations (open/close/ioctl/mmap) |
| `struct drm_driver` | Driver descriptor: name, desc, version, fops |

## Files

| File | Description |
|------|-------------|
| `vgpu.c` | Minimal DRM platform driver |
| `test_drm_open.c` | Opens DRM device, prints version info via libdrm |
| `Makefile` | Builds vgpu.ko + test_drm_open |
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
sudo insmod vgpu.ko
sudo ./test_drm_open
ls -la /dev/dri/
sudo rmmod vgpu
sudo rmmod vgpu_hw_platform
```

## Expected Output

```
=== VGPU-2000 Part 1: DRM Device Registration Test ===

Found VGPU-2000 at /dev/dri/card1

  Driver:      vgpu
  Description: VGPU-2000 Virtual Display Controller
  Version:     1.0.0

=== Result: PASS ===
```

## What's New

This is Part 1 -- the starting point.  Introduces the DRM device lifecycle:

1. `devm_drm_dev_alloc()` allocates `struct drm_device` embedded in a
   private struct, tied to the platform device's devm lifetime.
2. `drm_dev_register()` creates the `/dev/dri/cardN` character device node
   and makes the driver visible to userspace.
3. `drm_dev_unregister()` tears it down on module removal.

The `struct drm_driver` tells the DRM core the driver's identity (name,
description, version) and which file operations to use.  `DEFINE_DRM_GEM_FOPS`
generates a standard `struct file_operations` that routes open/close/ioctl/mmap
through the DRM subsystem.

## Presentation Reference

Slides 1-8 of the DRM Subsystem Training deck.
