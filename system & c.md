# C Programming

## Generic/Void Pointer

A typeless pointer that can hold the address of any data type. It must be explicitly cast to the appropriate type before dereferencing.

## Dangling Pointer

A pointer that still holds an address whose target is **no longer valid**.  Three classic causes:

- **Memory freed** — `free(ptr)` called but `ptr` not reset to `NULL`.
- **Variable goes out of scope** — pointer to a local variable that no longer exists. 
- **Function returns address of a local variable** — the local is destroyed on return.

## Type Qualifiers

These affect how the compiler treats the object in expressions. They don't change the type's size or range:

- `const`
- `restrict`
- `volatile`
- `_Atomic` (C11)
- `constexpr` (C23)

---

# System Programming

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

## Kernel Threads

- Every CPU has a dedicated **idle thread** (`swapper/N`), which runs when no other thread wants to.
- The main thread's `current->mm` is a pointer to type `mm_struct` and represents the entire userspace mapping. For a **kernel thread**, this has to be `NULL`.   