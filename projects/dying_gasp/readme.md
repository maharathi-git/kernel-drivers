- dg_holdup measures how much time the device is surviving on power loss
- dg_kmod detects the power loss and sends a sysfs notification to userspace
- dgd a userspace daemon recieves the notification from dg_kmod and sends the msg to server

# The polling version wasn't just inefficient — **it was silently broken**.

It polled a hardcoded global GPIO number, `498`, which was out of range on that board's gpiochip. `gpio_get_value()` returns `0` for an invalid descriptor without erroring, so it compared `0` against `0` a hundred times a second and never fired. Moving to an interrupt forced the pin to come from the device tree as a bank-relative offset, which is stable across probe order.

Polling at `10 ms` means up to **10 ms of latency** before you even know power is going. We measured hold-up on the PoE variant — `3300 µF`, trip at `50 V` — and the budget is around `150 ms`. Burning up to **7% of it** waiting for the next poll tick, when the notification path is the thing racing a collapsing rail, isn't a trade I'd make. The interrupt gets it to **microseconds**.

There's a second-order cost too. The timer wakes the CPU 100 times a second forever to detect an event that happens maybe twice a year. On a 4-core MIPS box that's measurable idle-power waste for zero benefit.

The polling code was broken on the board I had, and the fix happened to also be the right architecture. If it had worked correctly I'd still have changed it for the latency, but that's a secondary argument.

## What you'd do differently

The honest answer is that the **global GPIO number** was the root cause of a lot of wasted time, and the lesson is that `<&gpio 18>` in DT is the only stable way to name a pin — global numbers shift with probe order between boards.

## Why threaded IRQ and not pure hardirq

You have a genuinely good answer here: `sysfs_notify()` takes a mutex and the value read was written to tolerate an I²C expander, so both can sleep. Hardirq is **illegal for either**. That shows you understand the constraint rather than picking a mechanism by reflex.



# IRQ deferral: dg\_holdup vs dg\_kmod

## Short answer

`dg_holdup` defers nothing. Everything happens in the hardirq handler, and `IRQF_NO_THREAD` guarantees that stays true even if the kernel is built with forced IRQ threading.

That is deliberate, and the reason is the opposite of the usual one.

## Why no deferral in dg\_holdup

This module is not doing work in response to an event — it is a stopwatch. The measurement starts the instant the edge arrives, and anything between the edge and the first character is error in the result.

A threaded handler inserts a scheduler wakeup: tens of microseconds, and unbounded if the CPU is busy. That is noise added to the number being measured, and worse, it is variable noise, so repeated runs would not agree.

It gets worse than that. The board is dying. A threaded handler needs the scheduler to run the thread — but if the rails collapse before that wakeup completes, the result is zero characters, with no way to distinguish "no hold-up at all" from "the thread never got scheduled". The measurement would be unable to report its own failure.

So: hardirq, interrupts disabled, no scheduler in the loop. The code either runs or the board is already dead, and the character count means exactly one thing.

## Why dg\_kmod does use request\_threaded\_irq

The production driver uses `request_threaded_irq`, and for the usual reason — both things it needs to do can sleep:

- `gpiod_get_value_cansleep()` — written to also work if the line were on the I²C expander
- `sysfs_notify()` — takes `kernfs_rwsem`, a mutex

Neither is legal in hardirq. So `dg_kmod` splits it: a primary handler that only timestamps and debounces, returning `IRQ_WAKE_THREAD`, and a threaded half that does the sleeping work.

## Why the thread costs nothing there

`dg_kmod` can afford the wakeup because its job is not measuring time — it is starting a chain that ends in a UDP packet over a radio. Against 150 ms of hold-up, a 30 µs thread wakeup is 0.02%.

## The two constraints side by side

The same pin gets two different IRQ strategies because the modules have genuinely different jobs.

|  | dg\_holdup | dg\_kmod |
| --- | --- | --- |
| Goal | measure elapsed time | notify userspace |
| Can it sleep? | must not | must |
| Latency budget | the measurement itself | 150 ms |
| Mechanism | hardirq, `IRQF_NO_THREAD` | threaded, `IRQF_ONESHOT` |

## A second reason dg\_holdup would break

`local_irq_save()` in thread context does not give the same guarantee, so the UART spin loop would be preemptible. Another task could schedule in the middle of the character stream and silently inflate the count.
