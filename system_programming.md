
# System Programming


### IPC quick comparison
| Mechanism | Key calls | Notes |
|---|---|---|
| Pipe | `pipe(fd)` | Unidirectional, related processes |
| FIFO | `mkfifo`, `open` | Named pipe, unrelated processes |
| POSIX message queue | `mq_open/send/receive` | Priorities, message boundaries kept |
| POSIX shared memory | `shm_open`, `ftruncate`, `mmap` | Fastest; needs synchronization |
| POSIX semaphore | `sem_open/init`, `sem_wait/post` | Named or unnamed |
| Sockets | `socket/bind/listen/accept` | Also across machines; UNIX domain locally |
| Signals | `kill`, `sigaction` | Async notification only |


- **Deadlock:** four conditions: 
    - mutual exclusion,
    - hold and wait,
    - no preemption,
    - circular wait.
  Avoid it with a consistent lock ordering.
- **Priority inversion:** fixed with priority inheritance.
- **Race condition, reentrancy, thread safety, and atomic operations.**

## `fork()`

- The child's PID is returned in the parent process, and `0` is returned in the child. On error, `-1` is returned in the parent and no child process is created.
- Initially both processes' memory is the same except for non-inheritable items (pending signals, memory locks, timers, file descriptor table, …).
- The child process isn't fully shared: physical pages are shared and marked read-only. A write triggers a permission fault, then the kernel allocates a new page frame, copies the page, updates the PTE, marks it writable, and replays the instruction.

## Copy-on-Write (CoW)

Physical pages are shared between parent and child initially. A copy of a page is made when either process writes to a shared page.

- **Demand paging** — *(incomplete in original notes)*

## Signals

All signals can be caught, blocked, or ignored **except** `SIGKILL` (9) and `SIGSTOP` (19). These two cannot be caught, blocked, or ignored — the kernel handles them directly without ever returning control to the process.

## Async-Signal-Safe Functions

A function is **async-signal-safe** if it can be called from a signal handler at any moment without corrupting the program's state. Examples: `write()`, `_exit()`, `signal()`, `sigaction()`, `sigprocmask()`, etc.

> **Thread-safe ≠ async-signal-safe.** `printf` is thread-safe but is **not** async-signal-safe.

### Why can't you `printf` in a sighandler handler?

- Signal arrives while `printf` is mid-execution (buffer in inconsistent state) → handler calls `printf` again
  - The handler's `printf` tries to acquire the same internal mutex that the interrupted `printf` already holds → **deadlock** (same thread, non-reentrant lock)
- Signal arrives between buffer operations
  - The handler's `printf` corrupts the buffer state that the outer `printf` expects → **data corruption / undefined behaviour**

## Reentrant Functions

A function is **reentrant** if it can be interrupted mid-execution and safely called again (re-entered) before its first invocation finishes — without corrupting state.

Violations:

- Uses global or static mutable variables
- Returns a pointer to static storage
- Calls a non-reentrant function internally

# Kernel Threads

- Every CPU has a dedicated **idle thread** (`swapper/N`), which runs when no other thread wants to.
- The main thread's `current->mm` is a pointer to type `mm_struct` and represents the entire userspace mapping. For a **kernel thread**, this has to be `NULL`.   








## DMA: `dma_map_single` vs `dma_alloc_coherent`

**DMA** lets a device move data to or from memory without the CPU copying it. The CPU sets up the transfer, and the device interrupts when done. The device sees **bus/DMA addresses**, not CPU virtual addresses.

### Coherent (consistent) DMA
```c
void *cpu_addr = dma_alloc_coherent(dev, size, &dma_handle, GFP_KERNEL);
...
dma_free_coherent(dev, size, cpu_addr, dma_handle);
```
- The kernel allocates the buffer *for* DMA, and it is **cache-coherent** (typically uncached or hardware-coherent).
- The CPU and device always see the same data with no manual cache handling.
- It's **long-lived**, so use it for descriptor rings and control structures that both sides access frequently.
- It's slower for CPU access (uncached) and a limited resource.

### Streaming DMA (`dma_map_single`)
```c
dma_addr_t dma = dma_map_single(dev, buf, len, DMA_TO_DEVICE);   // or DMA_FROM_DEVICE / DMA_BIDIRECTIONAL
if (dma_mapping_error(dev, dma)) return -ENOMEM;
/* start the transfer */
dma_unmap_single(dev, dma, len, DMA_TO_DEVICE);
```
- You **map an existing buffer** (for example an skb or a `kmalloc` buffer) for **one transfer**.
- The kernel does the cache flush/invalidate so the data is coherent for that direction.
- Ownership passes to the device while mapped, so the CPU must not touch the buffer until unmapped, or until `dma_sync_single_for_cpu()` / `dma_sync_single_for_device()`.
- The buffer must be physically contiguous (kmalloc, not vmalloc). Use `dma_map_sg` for scatter-gather lists.
- Direction matters for cache behaviour: `TO_DEVICE` means write back (flush), `FROM_DEVICE` means invalidate.

**One-liner answer:** "Coherent is a long-lived buffer the kernel allocates, visible to both CPU and device without cache maintenance (good for descriptors). Streaming maps an existing buffer for a single transfer and needs explicit ownership transfer and cache sync (good for data buffers)."

**Also mention:** `dma_set_mask`, cache non-coherence on MIPS/ARM, and IOMMU. If asked for experience, tie it to your EIP93 crypto driver work: descriptor rings map naturally to coherent memory and packet buffers to streaming mappings.


## I2C vs SPI

### I2C
- 2 wires: **SDA** (data) and **SCL** (clock). Both are **open-drain with pull-up resistors**.
- Multi-master, multi-slave, half duplex, synchronous.
- Addressing: 7-bit (or 10-bit) address, then an R/W bit.
- Speeds: 100 kHz standard, 400 kHz fast, 1 MHz fast-plus, 3.4 MHz high-speed.
- **Frame:** START (SDA falls while SCL is high) → address + R/W → slave ACK (pulls SDA low) → data bytes, each ACKed → STOP (SDA rises while SCL is high).
- **Repeated START** switches from write to read without releasing the bus. This is how a register read works: write the register address, repeated start, read data.
- **Clock stretching:** the slave holds SCL low to slow the master.
- **Arbitration:** if two masters collide, the one sending a 1 while the line reads 0 loses.
- **Linux:** `i2c_driver`, `i2c_client`, `i2c_smbus_read_byte_data()`, `i2c_transfer()` with `struct i2c_msg`. Tools: `i2cdetect`, `i2cget`, `i2cset`. The slave address goes in the device tree under the I2C controller node.

### SPI
- 4 wires: **MOSI, MISO, SCLK, CS/SS**. Push-pull, full duplex, synchronous.
- Single master, with one CS line per slave. There is no addressing and no ACK.
- Much faster than I2C (tens of MHz).
- **Modes** are set by CPOL (clock idle level) and CPHA (sample on the first or second edge):
  - Mode 0 (0,0)
  - Mode 1 (0,1)
  - Mode 2 (1,0)
  - Mode 3 (1,1)
- Master and slave must use the same mode.
- Variants: daisy-chain, Dual/Quad SPI for NOR/NAND flash (relevant to your SPI-NAND work).
- **Linux:** `spi_driver`, `spi_message` + `spi_transfer` + `spi_sync()`, `spidev` for userspace, and the `spi-max-frequency` device tree property.

| | I2C | SPI |
|---|---|---|
| Wires | 2 | 4+ (CS per slave) |
| Speed | Slower | Faster |
| Duplex | Half | Full |
| Addressing | Software address | Chip select |
| Acknowledge | Yes | No |
| Multi-master | Yes | Usually no |
| Best for | Sensors, EEPROM, RTC | Flash, displays, ADC |

---

## USB

### Descriptor hierarchy
**Device descriptor** → **Configuration descriptor(s)** → **Interface descriptor(s)** → **Endpoint descriptor(s)**

- **Device descriptor:** VID/PID, USB version, device class, number of configurations.
- **Configuration descriptor:** power info (`bMaxPower` in 2 mA units, and the `bmAttributes` flag for self-powered or bus-powered/remote wakeup), and the number of interfaces. Only one configuration is active at a time.
- **Interface descriptor:** class/subclass/protocol (HID, mass storage, CDC), alternate settings, and the number of endpoints. One function of the device = one interface, so a composite device has multiple interfaces.
- **Endpoint descriptor:** address and direction (IN = device→host, OUT = host→device), transfer type, `wMaxPacketSize`, and `bInterval`.
- **Endpoint 0** is the control endpoint, always present and bidirectional.

### Transfer types
- Control (enumeration and config),
- Bulk (large, reliable, no timing guarantee: storage/printers),
- Interrupt (small, periodic, guaranteed latency: keyboard/mouse),
- Isochronous (real-time, no retries: audio/video).

### One correction to your understanding
The **URB is a host-side software structure**, not something the device sends. **The host is always the master.** The device never speaks unless polled:

1. The host's device driver allocates a URB (`usb_alloc_urb`), fills it (`usb_fill_bulk_urb`, `usb_fill_int_urb`, `usb_fill_control_urb`) with the endpoint, buffer, length, and a completion callback.
2. It submits it with `usb_submit_urb()` to the USB core, which hands it to the host controller driver.
3. The host controller schedules the transactions on the bus (token packet → data packet → handshake ACK/NAK/STALL).
4. When the transfer finishes, the **completion handler** runs (in interrupt context, so it can't sleep), and the driver checks `urb->status`.
5. Free with `usb_free_urb`.

**Enumeration:** attach → reset → host reads the device descriptor → assigns an address (SET_ADDRESS) → reads the config descriptors → SET_CONFIGURATION → the driver binds by class or VID/PID.

---


---