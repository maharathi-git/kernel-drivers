Both run in **process context** and can sleep, but they differ in several important ways:

| | **Threaded IRQ** | **Workqueue** |
|---|---|---|
| **Thread** | One dedicated kernel thread per IRQ (`irq/N-name`) | Shared pool of worker threads (`kworker`) |
| **Scheduling class** | **SCHED_FIFO** (real-time) | **SCHED_NORMAL** (ordinary) |
| **Purpose** | Specifically the bottom half of a hardware interrupt | General-purpose deferred work |
| **Registration** | `request_threaded_irq()` — kernel auto-creates/destroys the thread with the IRQ | `queue_work()` on a `workqueue_struct` — you manage work items explicitly |
| **Blocking behavior** | One IRQ's handler **cannot** block another IRQ's handler (each has its own thread) | One busy worker can delay other queued work items on the same queue |
| **Affinity control** | Hard-IRQ affinity and thread affinity can be set **independently** (top half on CPU 0, bottom half on CPU 1) | Worker threads follow the generic workqueue affinity rules |

**When to pick which:**

- **Threaded IRQ** – when the deferred work is the *bottom half of an interrupt* and you want the kernel to manage the thread for you, get real-time priority automatically, and avoid the locking/synchronization complexity of manually pairing a hardirq handler with a tasklet or workqueue.
- **Workqueue** – for general deferred work that isn't tied to a specific IRQ line, or when you need to batch/queue multiple independent tasks.

In short: a threaded IRQ is a **purpose-built, higher-priority, per-IRQ thread** that the kernel wires up for you; a workqueue is a **generic, lower-priority, shared worker pool** you use for any deferred work.

