# **U-Boot + full boot flow (power-on → userspace)**

## 1. Power-on / SoC BootROM
- Hardware reset vector jumps to on-chip BootROM (immutable code in the SoC).
- BootROM does minimal bring-up:
  - Configures clocks, power domains, and the chosen boot media (eMMC, SD, SPI-NOR, USB, UART, etc. according to boot pins / fuses / OTP).
  - Loads the first-stage bootloader (usually U-Boot SPL / TPL) from the selected media into SRAM (or tightly-coupled memory).
  - Jumps to the SPL entry point.

## 2. U-Boot SPL (Secondary Program Loader)
- Runs from SRAM (no DRAM yet).
- Responsibilities:
  - Further clock / PLL / power-domain setup.
  - Pinmux / GPIO configuration needed for DRAM.
  - DRAM controller initialization + training (DDR PHY, timing parameters, etc.).
  - Optionally loads firmware for other cores / security (ATF, OP-TEE, etc.).
  - Loads U-Boot proper (and sometimes the DTB / FIT image) from the boot media into DRAM.
  - Jumps to U-Boot proper entry point in DRAM.

## 3. U-Boot proper
- Full-featured bootloader running from DRAM.
- Typical sequence:
  - Relocates itself if needed.
  - Initializes remaining peripherals (UART console, I2C, SPI, network, storage controllers, etc.).
  - Loads the device tree blob (DTB) – either from FIT image, separate file, or appended.
  - Loads the Linux kernel image (zImage / Image / uImage / FIT).
  - Optionally loads initramfs / ramdisk.
  - Sets up boot arguments (`bootargs` → `cmdline`).
  - Performs any board-specific late init (display, regulators, etc.).
  - Calls `bootm` / `booti` / `bootz` which:
    - Verifies images (if signed).
    - Prepares the register state / ATAGs or DTB pointer that the kernel expects.
    - Jumps to the kernel entry point (with DTB address in a register, usually `r2`/`x0` on ARM).

## 4. Kernel bootstrap (very early)
- Kernel entry point is in architecture-specific assembly (`head.S` / `head.S` + `head64.S` on ARM64, `head_64.S` on x86_64, etc.).
- Sequence (simplified, architecture-dependent):
  1. CPU is still in physical / identity-mapped mode (MMU off or identity-mapped).
  2. Early assembly sets up a temporary page tables / identity mapping.
  3. Enables MMU → CPU switches to virtual address mode.
  4. Clears BSS, sets up initial stack, calls into C code (`start_kernel()`).
  5. `start_kernel()` does the rest of early init:
     - Architecture setup, memory management (memblock → buddy allocator).
     - Sets up interrupt controllers, timers, early console.
     - Unpacks / mounts initramfs (if present) as the initial rootfs.
     - Calls `rest_init()` → spawns the first userspace process (`init` / `systemd` / whatever is in `/sbin/init` or specified by `init=`).
  6. From this point the kernel is fully running; device drivers (including platform drivers) start probing via the driver model.