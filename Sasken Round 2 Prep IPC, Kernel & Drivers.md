# Sasken Round 2 Prep: IPC, Kernel & Drivers

Nov 19, 2026 · @Akhil

## IPC mechanisms

Use pipes or sockets for streams, message queues or `SOCK_SEQPACKET` for messages, shared memory for bulk data, and signals only for simple events.

| Mechanism | Definition | Notes |
| --- | --- | --- |
| Anonymous pipe | One-way byte stream in a kernel buffer, created with `pipe()`. | Related processes only (parent/child). Default capacity is 64 KiB. Writes up to `PIPE_BUF` (4096 bytes) are atomic. |
| FIFO (named pipe) | A pipe with a name in the filesystem, created with `mkfifo`. | Works between unrelated processes. |
| Signals | Asynchronous notification sent to a process (`kill`, `sigaction`). | Carries no data (real-time signals can carry an int). Handlers may call only async-signal-safe functions. |
| Message queue | Kernel-held queue of discrete messages (POSIX `mq_open`, SysV `msgget`). | Preserves message boundaries and supports priorities. |
| Shared memory | Same physical pages mapped into several processes (`shm_open` + `mmap`, or `shmget`). | Fastest, since there is no copy. You must add your own synchronization. |
| Semaphore / mutex | Synchronization primitives, not data transfer. | Built on futexes in userspace. Usually paired with shared memory. |
| Unix domain socket | Local socket (`AF_UNIX`) with `SOCK_STREAM`, `SOCK_DGRAM` or `SOCK_SEQPACKET`. | Bidirectional. Can pass file descriptors and credentials. |
| Network socket | `AF_INET` sockets, usable locally or across machines. | Slower than Unix sockets locally. |
| mmap'd file | A file mapped into memory by several processes. | Shared and persistent. |
| Netlink | Socket family for kernel to userspace messaging (`AF_NETLINK`). | Used by `ip`, `nl80211`/hostapd and uevents. |
| ubus | OpenWrt's message bus over a Unix socket. | Likely to come up since you work on OpenWrt. |

## Your privilege-separation work

Your root helper opens a file and hands access to the unprivileged web tier over a Unix socket, without giving that tier any file permissions.

- **`SCM_RIGHTS`:** ancillary data on `sendmsg()` that passes an open file descriptor to another process over a Unix socket. The receiver gets a new fd pointing at the same open file description.
- **`SO_PEERCRED`:** `getsockopt` returns `struct ucred` (pid, uid, gid) of the peer, filled in by the kernel when the connection was made. The peer can't forge it, so the helper can check who is asking. The pid can be stale if the process exits and the number is reused, so authorize on uid/gid.
- **`SOCK_SEQPACKET`:** connection-oriented, reliable, ordered, and it preserves message boundaries. That makes request/response framing simple.

**Likely follow-ups:** fd vs open file description, why use the `CMSG_*` macros, `MSG_CMSG_CLOEXEC` to avoid leaking fds, and what happens if the sender closes an fd it passed (the receiver's copy stays valid).

## Kernel topics

- **User space vs kernel space:** user code runs unprivileged with its own virtual address space. Kernel code runs privileged with direct hardware access. A bug in the kernel can crash the whole system.
- **System call:** a controlled entry into the kernel. The libc wrapper executes a trap instruction (`syscall` on MIPS, `svc` on ARM), the kernel dispatches through the syscall table, and it returns a result. Data crosses the boundary with `copy_from_user()` and `copy_to_user()`.
- **Process vs thread:** both are `task_struct` in Linux. A thread is a task created with `clone()` that shares the address space, files and so on.
- **Zombie vs orphan:** a zombie has exited but its parent hasn't called `wait()`. An orphan's parent died first, so init adopts it.
- **Context switch:** saving one task's CPU state and loading another's, including the address space.
- **Virtual memory:** each process sees its own address space, translated to physical pages by the MMU through page tables, with the TLB caching translations. A page fault occurs when a mapping is missing.
- **kmalloc vs vmalloc:** `kmalloc` returns physically contiguous memory, is fast, and is suitable for DMA. `vmalloc` returns virtually contiguous memory that may be scattered physically, is slower, and is not suitable for DMA.
- **GFP flags:** `GFP_KERNEL` may sleep. `GFP_ATOMIC` never sleeps, so use it in interrupt or spinlock context.
- **Spinlock vs mutex:** a spinlock busy-waits, can't sleep, and is for short critical sections and atomic context. A mutex sleeps, so it is for process context only. Use `spin_lock_irqsave` when an interrupt handler takes the same lock.
- **RCU:** a lock-free read side for read-mostly data, where writers copy and wait for readers to finish.
- **Atomic ops, completions, wait queues:** atomics for counters, completions for "wait until done", wait queues for sleeping until a condition.
- **Scheduler:** normal tasks use a fair scheduler (CFS, replaced by EEVDF in kernel 6.6). Real-time tasks use `SCHED_FIFO` or `SCHED_RR`, which always preempt normal tasks.
- **Preemption:** whether the kernel itself can be preempted. `PREEMPT_RT` makes most of it preemptible for low latency.
- **Interrupt handling:** the top half (hard IRQ) is minimal. The bottom half is deferred work: softirq, tasklet, workqueue, or threaded IRQ.
- **Kernel modules:** loadable code (`insmod`, `modprobe`, `rmmod`) with `module_init` and `module_exit`. `EXPORT_SYMBOL` shares symbols, and `modinfo` shows metadata. Built-in code is linked into the image.
- **Oops vs panic:** an oops is a detected kernel error (for example a NULL dereference) that usually kills the offending task. A panic is unrecoverable and halts or reboots.
- **Debugging:** `printk`/`dmesg` log levels, `ftrace`, `kprobes`, `kdb`/`gdb`, and decoding an oops (`addr2line`, `objdump`).
- **Boot flow:** boot ROM, bootloader (U-Boot), kernel plus device tree blob, rootfs, init. Describe your SAMA5D2 path from NAND this way.
- **Useful macros:** `container_of`, `list_head`, `BIT`, `GENMASK`.
