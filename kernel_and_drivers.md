# Device Drivers

A **platform bus** is a pseudo-bus for devices that have no standard enumeration mechanism. This is the most common abstraction for SoC peripherals.

- A **platform driver** is the software that manages a platform device, and is matched by `compatible` string from the device tree.
- A **platform device** represents a hardware block that isn't self-discoverable. It describes the hardware resources like I/O memory, IRQ, DMA channels, etc.

```c
struct platform_device {
    const char *name;
    int id;
    struct device *dev;
    u32 num_resources;
    struct resource *resource;
};
```

A **device driver** is the interface between the OS and peripheral hardware. Driver code runs at OS privilege in kernel space.

## I/O Mechanism (Userspace ↔ Kernel)

For a userspace app to gain access to an underlying driver in the kernel, an I/O mechanism is employed:

- The driver sets up a special file (a **device file/node**) in `/dev`. This device file serves as an entry point into the driver.
- The kernel distinguishes device files (char/block) using the `file type` attribute and a **major:minor** pair in the device file's inode structure.
- The major:minor number pair is an unsigned 32-bit field in the inode: a bitmask where the **MSB 12 bits** represent the major and the **remaining 20 bits** represent the minor.
- **Major number** represents a class of device (keyboard, mouse, joystick, SCSI disk, …).
- **Minor** is interpreted by the driver and is entirely left to the driver author — whether to represent a physical or logical instance of a device, or a functionality (e.g., SCSI, major 8, uses minor as partition number).
- The kernel **does** interpret minors in the `misc` driver (major 10) case as 2nd-level majors.
- The kernel can support **4K majors** and **1M minors** per major.

Unlike char devices, **block devices** have the capability to be mounted and thus provide a user-accessible filesystem.

---

# Memory Management Essentials

## Virtual Memory Split

Virtual memory is split into userspace and kernel space for:

- Fast context switching
- To avoid expensive TLB flushing

The typical split is **user:kernel = 3:1 GB** on 32-bit systems, **2:2 GB** on 64-bit systems. This can be configured at build time.

- The `PAGE_OFFSET` macro represents the Kernel Virtual Address Space beginning: `0xC000_0000` for a 3:1 split on 32-bit arch.

> A virtual address is **not** an absolute value (offset from 0). It's a bit mask that's designed for and interpreted by the MMU.

## Address Translation

On a **32-bit arch**, the available bits are divided into Page Global Directory (PGD), Page Table Entry (PTE), and offset — these become the indices to physical RAM via the MMU.

On a **64-bit arch**, even with 48-bit addressing, there will be more fields within the virtual address bitmask:

```
  63             48,47           39,38            30,29            21,20            12,11              0
 <--------------><--------------><---------------><---------------><---------------><--------------->
 KVA:111...111  |     PGD       |      PUD       |      PMD       |      PTE       |    Offset       |
 UVA:000...000  |_______________|________________|________________|________________|________________|
  16 bits        9 bits          9 bits           9 bits           9 bits          12 bits
```

*Virtual address breakup of Intel x86_64 with 4 KB pages*

## Page Tables & MMU

- Every process alive has a set of **paging tables** that map virtual pages to physical page frames. Paging tables come into play when a virtual address is accessed.
- The OS creates and manipulates the paging tables of each process as well as the kernel. The toolchain (compiler/linker) generates virtual addresses.
- The **MMU** performs runtime address translation, translating a given virtual address to physical:
  1. First, the code/data being worked upon might already be residing in the on-chip CPU caches (L1/L2/L3/…). This is checked first. If found → **cache hit**.
  2. If not → **cache miss** (expensive). Then check: is the virtual address already translated? Look up the CPU **Translation Lookaside Buffer (TLB)**. If the translation is present → **TLB hit** (physical address is cached in the TLB). If not → **TLB miss** (expensive).

## Page Allocation API

```c
__get_free_page(gfp_mask)   →  __get_free_pages(gfp_mask, 0)
__get_free_pages(gfp_mask, order)
get_zeroed_page(gfp_mask)
alloc_page(gfp_mask)        →  alloc_pages(gfp_mask, 0)
alloc_pages(gfp_mask, order)
```

## Linux Kernel Memory Model (LKMM):
  - plain accesss: access to memory via 'C' language statements
  - marked access: these are special access, designed to implicitlu guarantee atomicity
      - loads via READ_ONCE()
      - stores via WRITE_ONCE()
      - atomic, refcount, ...
---

# Filesystem

## Why Not Just a "Block Driver"?

A block driver only knows how to read/write to a block. It has **no concept** of files, names, directories, or permissions. The filesystem is the layer that adds all of that on top of the raw block driver.

## Why a Filesystem Is Needed to Run a System

1. To load its own modules → read from disk (e.g., ext4)
2. To expose kernel state to userspace → procfs / sysfs
3. To provide `/tmp`, `/dev/shm`, `/run` → tmpfs (backed by RAM)

## VFS Architecture

```
read(fd, buf, 4096)
        │
        ▼
  ┌───────────┐
  │    VFS    │  ← the CONTRACT (abstract interface)
  └─────┬─────┘
        │  dispatches to whoever is mounted here
  ┌─────┼──────────┬─────────────┐
  ▼     ▼          ▼             ▼
ext4  tmpfs      procfs      overlayfs
(disk)(RAM)   (generated)  (stacks others)
  │     │          │
  ▼     │          │
block   │          │
layer   │          │
  │     │          │
  ▼     ▼          ▼
SSD/NVMe  RAM pages  kernel structs
```

- A **filesystem** is a kernel plugin that knows how to organize named data on some backing store (or no store at all). It's not a driver — it's a **policy layer** that sits above the block driver.
- A filesystem is a kernel module that implements the **VFS interface** — it defines how named data is organized and retrieved from a backing store. The backing store can be disk (ext4), RAM (tmpfs), other filesystems stacked (overlayfs), or no store at all.
- **VFS** is the abstraction that makes them all look the same to userspace via `open`/`read`/`write`.

## VFS Function Pointer Tables

| Table | Purpose |
|-------|---------|
| `file_operations` | What you can do with an open file (read, write, mmap, ioctl) |
| `inode_operations` | What you can do to a path (lookup, create, unlink, rename) |
| `address_space_operations` | How to map/dirty/writeback pages (readpage, writepage, bmap) |
| `super_operations` | How to mount/unmount/statfs the filesystem |

## POSIX Shared Memory

For the userspace syscall `shm_open()`, a POSIX shared memory object is created in the kernel, which then appears as a file in the dedicated tmpfs at `/dev/shm`.

- The file appears as `/dev/shm/<filename>`, with kernel persistence.

---

# Modules & Compilation

```bash
K=/opt/openwrt25/build_dir/target-mipsel_24kc_glibc/linux-ramips_mt7621/linux-6.12.94

PATH="/opt/openwrt25/staging_dir/toolchain-mipsel_24kc_gcc-14.3.0_glibc/bin:$PATH" \
STAGING_DIR=/opt/openwrt25/staging_dir \
make -C $K ARCH=mips CROSS_COMPILE=mipsel-openwrt-linux-gnu- M=$PWD modules
```   

**insmod** is a low level loader that inserts a single module file directly into the kernel by its full path, with no dependency resolution

**modprobe** is a higher level wrapper that loads module by name from /lib/modules/$(unam -r)/, automatically resolving(via modules.dep by depmod) and loading all dependencies first


# readl writel
`readl()` and `writel()` are the **bus-independent MMIO accessors** in the Linux kernel for reading and writing **32-bit values** to/from memory-mapped device registers. They are defined in `<linux/io.h>` and are the recommended way to access hardware registers in portable drivers.

Key behaviors:

- **Endianness**: They perform a little-endian ↔ CPU byte-order conversion (e.g. `cpu_to_le32` / `le32_to_cpu`), since PCI and most on-chip peripherals are little-endian.
- **Memory barriers**: `readl()` inserts an `rmb()` (read memory barrier) and `writel()` inserts a `wmb()` (write memory barrier) so the compiler/CPU cannot reorder the MMIO access relative to other memory operations.
- **Cache bypass**: On architectures that require it, they ensure the access bypasses the CPU cache (e.g. non-temporal stores on x86).

They operate on a `void __iomem *` pointer, which you obtain by calling `ioremap()` on a physical device address. Direct pointer dereferencing of such a region is not allowed.

**Variants you'll also see:**

| Function | Barriers | Endian swap | Use case |
|---|---|---|---|
| `readl()` / `writel()` | Yes | Yes (LE) | Standard MMIO register access |
| `readl_relaxed()` / `writel_relaxed()` | No | Yes (LE) | When ordering is guaranteed by other means |
| `__raw_readl()` / `__raw_writel()` | No | No | RAM behind an MMIO bus; no ordering or endianness guarantees |

A typical driver usage pattern:

```c
void __iomem *regs = ioremap(phys_base, size);
writel(value, regs + CONTROL_REG);
u32 status = readl(regs + STATUS_REG);
iounmap(regs);
```


**critical section** is the code path that is possibly concurrent i.e.,
  - there exists a possibility that it can run in parallel,
  - that it works upon shared writable data
  if two or more threads can execute a critical sections code concurrently then it is a bug or a defect often referred to as race condition/data race.

==> Linux Kernel Memory Model (LKMM):
  *) plain accesss: access to memory via 'C' language statements
  *) marked access: these are special access, designed to implicitlu guarantee atomicity
    --> loads via READ_ONCE()
    --> stores via WRITE_ONCE()
    --> atomic, refcount, ...
