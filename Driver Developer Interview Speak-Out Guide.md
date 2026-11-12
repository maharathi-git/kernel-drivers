# Driver Developer Interview: Speak-Out Guide (Cadence/Invecas)

Nov 11, 2026 · @Akhil

## 1. How to speak in the room

Answer every technical question in four beats: definition, how it works, an example from your own work, and the catch. This is how you avoid losing 60% of what you know.

1. **Definition:** one sentence. "A device tree is a data structure that describes hardware the kernel cannot discover on its own."
2. **How it works:** two or three sentences, in the order things happen. Use "first, then, finally".
3. **Your example:** one line from a real project. "On the MT7621 I enabled the crypto engine node in the DTS."
4. **The catch:** a limit, trade-off or common bug. This is what a 20-year engineer listens for.

Rules for the room:

- Keep each answer to about 90 seconds. Stop, then let the panel ask the follow-up.
- Use a whiteboard or paper for flows (boot, interrupt path, memory layout). Drawing buys you thinking time.
- Say "we" for team work and "I" for what you personally did. They will probe every "I".
- If you don't know: "I haven't used that directly. Here is what I know next to it, and here is how I would find out." Never bluff; a senior panel always finds the edge.
- Buy time with: "Let me think about the order" or "I'll start from the hardware side".

### Fixes to carry over from your earlier answers

| Topic | Say this | Not this |
| --- | --- | --- |
| `volatile` | Tells the compiler not to optimize away, merge or reorder accesses. No atomicity, no barriers. | "Avoids reading from cache" |
| Struct padding | Compiler inserts bytes so each member is naturally aligned; total size rounds up to the largest member's alignment. | "Rounds to a power of 2 or cache line" |
| Macro vs inline | Inline evaluates each argument exactly once and is type-checked. Macro can evaluate an argument many times. | "Evaluates at least once" |
| Reverse list | Loop `while (curr)`, advance `curr = next`. | `while (curr->next)` with no advance |
| Loop start | After the meeting, reset one pointer to head, move both one step at a time. | Meeting point is the loop start |
| Delete node, no head | Copy next node's data into this node, then unlink next. | Compare with every node |
| Endianness | `uint32_t v = 1; return *(uint8_t *)&v == 1;` | Casting the value to `char *` |
| Device tree | `of_match_table` inside `struct device_driver`; OF core unflattens the DTB and creates platform devices. | "of\_id\_match\_table"; platform bus converts nodes |
| EIP93 numbers | About 37 Mbit/s software, about 155 Mbit/s (AES-CBC + HMAC-SHA1), about 228 Mbit/s (AES-CTR + HMAC-SHA1) | 35 to 220 |

## 2. Introduction and responsibilities (speak this)

The intro is your only fully scripted answer. Learn it as five beats, not word for word, and keep it under 90 seconds.

### Introduction script

> "Hi, I'm Nikhileshwar Reddy, you can call me Nikhil. I'm an embedded Linux engineer with over three years of experience, working as an R&D engineer at Nomus Comm-Systems in Hyderabad. My background is Electronics and Communication: a diploma, then a B.Tech at Anurag University. I'm also doing an M.Tech at BITS alongside work.
>
> My work sits at the hardware and software boundary: board bring-up, bootloader customization, and Linux kernel drivers, on two platforms, a MediaTek MT7621A which is MIPS, and a Microchip SAMA5D2 which is ARM Cortex-A5.
>
> The project I'm most proud of is bringing up the EIP93 hardware crypto engine for IPsec offload. I'll be happy to walk you through it."

### Responsibilities (say "my role covers four things")

1. **Board bring-up:** I take a new board from power-on to a Linux shell. That means U-Boot customization, DDR and flash configuration, device tree, and working with the hardware team using an oscilloscope, multimeter and schematics.
2. **Driver development:** kernel drivers and driver integration. Examples: the EIP93 crypto driver, a GPIO interrupt for power-fail detection, an I2C GPIO expander behind the LED subsystem, and vendor and product IDs for 5G modules in the USB serial `option` driver.
3. **BSP maintenance and porting:** I migrated our router BSP from OpenWrt 19.07 to 25.12 on both MIPS and ARM, managing vendor patches with quilt and fixing build and runtime regressions.
4. **Integration with applications:** I write system software in C that sits on top of the drivers: an IPsec configuration tool that talks to strongSwan over the VICI protocol, a privilege-separated web management tier using `SCM_RIGHTS` and `SO_PEERCRED`, and an eBPF XDP filter inside hostapd for 802.1X.

### One-line pitches (use as bridges when they ask "what else did you do?")

| Project | One-line pitch |
| --- | --- |
| EIP93 crypto | Ported the mainline 6.15 driver, fixed two bugs, and took IPsec from about 37 to about 155 and 228 Mbit/s. |
| MT7621 bring-up | Customized and flashed U-Boot, configured flash and memory in the DTS, and validated boot to userspace. |
| SAMA5D2 boot chain | Built U-Boot, zImage and UBIFS, programmed NAND through SAM-BA, and interfaced a SPI-NAND. |
| GPIO expander and LEDs | Extended LED capacity beyond SoC GPIOs through an I2C expander mapped to the Linux LED subsystem. |
| 5G module control | Power-on and reset sequencing from userspace, plus VID/PID binding in the USB serial `option` driver. |
| Power-fail interrupt | GPIO interrupt on a power-fail line: DTS IRQ config, edge trigger, handler. |
| IPsec VICI tool | C library and CLI that replaced `swanctl` and its shell scripts. |
| Privilege separation | Unprivileged web tier with a root helper that passes file descriptors over a Unix socket. |

### Likely follow-up: "Why are you looking to move?"

Keep it positive and about growth, not about your current employer. A safe structure: "I have grown from bring-up into kernel drivers. I want to work on driver development at larger scale, with deeper silicon exposure and more senior engineers to learn from." Adjust the words to your real reason, but keep the shape: what you have done, what you want next.

### Likely follow-up: "Why this role?"

"I enjoy the work where software meets silicon: reading a datasheet, finding why a register behaves a certain way, and making the driver correct. A driver role is exactly that."

## 3. Function pointers, callbacks, dispatch vs switch-case

**Definition (say this):** A function pointer is a variable that holds the address of a function. Calling through it runs whichever function it currently points to, so the caller does not need to know the callee at compile time.

### Syntax

```c
int add(int a, int b) { return a + b; }

int (*op)(int, int);        /* op is a pointer to a function taking (int,int) returning int */
op = add;                   /* or &add, both are the same */
int r = op(2, 3);           /* or (*op)(2, 3) */

typedef int (*binop_t)(int, int);   /* typedef makes it readable */
binop_t table[] = { add, sub, mul };
```

Reading trick: start at the name and go outward. `int (*op)(int,int)` is "op is a pointer to a function that takes two ints and returns int". Without the parentheses, `int *op(int,int)` is a function that returns `int *`. This is a classic trap.

### Callbacks

**Definition:** a callback is a function you hand to someone else's code so they call it back when an event happens.

```c
typedef void (*rx_cb_t)(const uint8_t *buf, size_t len, void *ctx);

struct uart { rx_cb_t on_rx; void *ctx; };

void uart_register_cb(struct uart *u, rx_cb_t cb, void *ctx)
{
    u->on_rx = cb;
    u->ctx   = ctx;       /* ctx lets one callback serve many devices */
}

/* inside the ISR or rx path */
if (u->on_rx)
    u->on_rx(buf, n, u->ctx);
```

Say: "The `void *ctx` argument is important. It carries the caller's private data, so the callback does not need globals."

### Where you see them in drivers (name at least four)

- `struct file_operations`: `.open`, `.read`, `.write`, `.unlocked_ioctl`, `.poll`, `.release`.
- `struct platform_driver`: `.probe`, `.remove`.
- `request_irq(irq, handler, flags, name, dev_id)`: the handler is a function pointer.
- `struct net_device_ops`, `struct i2c_algorithm`, `struct gpio_chip` (`.get`, `.set`, `.direction_output`).
- Timers, workqueues (`INIT_WORK(&w, fn)`), and `struct crypto_alg` callbacks in your EIP93 driver (setkey, encrypt, decrypt).

This is polymorphism in C: the core subsystem calls the same function pointer, and each driver fills it with its own implementation.

### Switch-case versus function-pointer table

```c
/* switch-case */
switch (cmd) {
case CMD_START: do_start(); break;
case CMD_STOP:  do_stop();  break;
default:        return -EINVAL;
}

/* table dispatch */
static void (*const handlers[])(void) = { [CMD_START] = do_start, [CMD_STOP] = do_stop };
if (cmd < ARRAY_SIZE(handlers) && handlers[cmd])
    handlers[cmd]();
```

| Point | switch-case | Function-pointer table |
| --- | --- | --- |
| Speed | Compiler may build a jump table or if-chain | One indexed load plus an indirect call |
| Adding cases | Edit the switch in one place | Add a table entry, can live in another file or module |
| Runtime change | No | Yes, pointers can be swapped (state machines, drivers) |
| Safety | Compiler checks missing enum cases | You must bounds-check and NULL-check the index |
| Best for | Small fixed sets, state decode | Large sets, plug-in style, per-device behaviour |

### Traps to mention

- Always check for `NULL` before calling.
- Indirect calls cannot be inlined, and they are a target for security attacks, so kernels use `const` tables and retpoline or CFI.
- A callback runs in the caller's context. If the caller is an ISR, your callback must not sleep.

## 4. Compilation stages, full flow

**Say first:** "Compilation is four stages, preprocess, compile, assemble, link, and then the loader or bootloader puts the program in memory." Then walk the stages with one command each.

```
main.c --[cpp]--> main.i --[cc1]--> main.s --[as]--> main.o --[ld]--> a.out / firmware.elf --> .bin
```

1. **Preprocessing** (`gcc -E main.c -o main.i`). Handles `#include` (pastes headers), `#define` (macro text substitution), `#if/#ifdef` (conditional compile), and strips comments. Output is still C. No syntax checking happens here, which is why macro bugs show up later.
2. **Compilation** (`gcc -S main.i -o main.s`). Parses C, checks syntax and types, builds an intermediate representation, optimizes (`-O0`, `-O2`, `-Os`), and emits assembly for the target CPU. This is where `volatile`, `inline` and attributes take effect.
3. **Assembly** (`gcc -c main.s -o main.o`). The assembler turns assembly into machine code in a relocatable object file (ELF). Symbols from other files are left as unresolved references, and the file has sections: `.text`, `.data`, `.bss`, `.rodata`, symbol table, relocation entries.
4. **Linking** (`ld` or `gcc main.o util.o -o app`). The linker merges the object files and libraries, resolves symbols, applies relocations, and assigns final addresses using a **linker script**. Output is an executable ELF.
5. **Loading or flashing.** On Linux the kernel's loader maps the ELF and the dynamic linker resolves shared libraries. On a bare-metal MCU or bootloader, you convert the ELF to a raw binary (`objcopy -O binary`) and flash it.

### Embedded specifics (the part a driver interviewer wants)

- **Cross-compiler:** `arm-linux-gnueabihf-gcc` or `mipsel-openwrt-linux-musl-gcc`. Host is x86, target is ARM or MIPS, so you cannot run the output on your PC.
- **Linker script:** places `.text` in flash, `.data` load address in flash but run address in RAM, `.bss` in RAM, and defines symbols such as `_stext`, `_sdata`, `_sbss`, `_ebss`, and the stack top.
- **Startup code (`crt0` or `start.S`):** sets the stack pointer, copies `.data` from flash to RAM, zeroes `.bss`, then calls `main()`. This is why uninitialized globals are zero.
- **Static vs dynamic linking:** static copies library code into the binary (bigger, no dependencies); dynamic uses `.so` at run time (smaller, shared).
- **Useful tools:** `objdump -d` (disassemble), `readelf -S` (sections), `nm` (symbols), `size` (text, data, bss sizes), `-Wl,-Map=out.map` (link map).

### Common questions in this area

- *Where do undefined-reference errors come from?* The linker, when a symbol is declared but no object file defines it.
- *Why is `.bss` not stored in the image?* It is all zeros, so only its size is recorded, and the startup code clears it.
- *Header vs library:* the header gives the compiler the declaration; the library gives the linker the definition.

## 5. Attributes in C (GCC `__attribute__`)

**Definition:** an attribute is a GCC extension that gives the compiler extra information about a variable, type or function: its layout, placement, linkage or behaviour.

```c
struct __attribute__((packed)) hdr { uint8_t type; uint32_t len; };   /* no padding, 5 bytes */
uint32_t buf[64] __attribute__((aligned(32)));                         /* 32-byte aligned */
int tbl[8] __attribute__((section(".mydata")));                        /* put in a named section */
void __attribute__((weak)) board_init(void) { }                        /* overridable default */
void __attribute__((noreturn)) panic(const char *s);                   /* never returns */
static int __attribute__((unused)) dbg;                                /* silence unused warning */
void __attribute__((constructor)) early(void);                         /* runs before main */
int log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));   /* printf-style checks */
static inline __attribute__((always_inline)) int f(int x);
```

| Attribute | What it does | Where you use it |
| --- | --- | --- |
| `packed` | Removes padding between members | Register maps, wire formats |
| `aligned(n)` | Forces address alignment | DMA buffers, cache-line alignment |
| `section("x")` | Places the object in section x | `__init`, `__exit`, vectors, linker-script tables |
| `weak` | Symbol can be overridden by a strong definition | Default hooks in BSP code |
| `used` / `unused` | Keep or silence an object | Linker tables, debug variables |
| `noreturn` | Function never returns | `panic`, `abort`, reset handler |
| `constructor` / `destructor` | Run before `main` / after `exit` | Init in user space |
| `format(printf,a,b)` | Compiler checks format strings | Logging macros |
| `always_inline` / `noinline` | Controls inlining | Timing-critical or debug code |
| `interrupt` | Marks a function as an ISR (some compilers and MCUs) | Bare-metal vector handlers |

### Kernel examples to name

- `__init` and `__exit` use `section(".init.text")`. Init code is freed from memory after boot.
- `__packed`, `__aligned(x)`, `__weak`, `__maybe_unused`, `__must_check`, `__user` (sparse annotation for user pointers, which is why you use `copy_to_user`).
- `____cacheline_aligned` for per-CPU hot data.

### Traps

- `packed` can create unaligned members. On MIPS and some ARM cores, an unaligned load can fault or be slow. Access with `get_unaligned()` or copy with `memcpy`.
- Taking the address of a packed member and passing it as a normal pointer is a bug.
- Attributes are GCC and Clang extensions, not standard C. C11 `_Alignas` and C23 `[[...]]` attributes are the standard forms.

## 6. Tricky small C programs (the ones you were missing)

These are the "what does this print" and "write this in five minutes" questions. For each: say the answer, then say the rule behind it.

### Part A: what does this print, and why

| Snippet | Answer | Rule to say |
| --- | --- | --- |
| `void f(int a[10]) { printf("%zu", sizeof(a)); }` | 8 on 64-bit, 4 on 32-bit | An array parameter decays to a pointer, so `sizeof` gives pointer size |
| `char *s = "abc"; s[0] = 'x';` | Crash (segfault) | String literal lives in `.rodata`. Use `char s[] = "abc";` for a writable copy |
| `char s[] = "abc"; sizeof(s)` and `strlen(s)` | 4 and 3 | `sizeof` counts the NUL, `strlen` does not |
| `int i = 5; i = i++ + ++i;` | Undefined behaviour | Modifying a variable twice between sequence points |
| `unsigned u = 1; int i = -1; if (i < u) ...` | False | `i` converts to unsigned, so -1 becomes 4294967295 |
| `char c = 200; if (c == 200)` | Usually false | `char` is often signed, so `c` is -56 after integer promotion |
| `int a[]={1,2,3}; int *p=a; printf("%d", *p++);` | 1, then `p` points to 2 | Postfix `++` binds to `p`, not `*p` |
| `*p++` vs `(*p)++` vs `*++p` | Use value then move pointer; increment the value; move pointer then use value | Precedence of `++` and `*` |
| `printf("%d", sizeof(int) > -1);` | 0 | `sizeof` returns unsigned, `-1` converts to a huge number |
| `int x = 10; if (x = 5) ...` | Always true; x becomes 5 | Assignment, not comparison |
| `#define SQ(x) x*x` and `SQ(2+3)` | 11 | Macro expands to `2+3*2+3`. Parenthesize every argument |
| `int *f(void){ int x=5; return &x; }` | Undefined behaviour | Returns the address of a dead stack variable |
| `union { int i; char c[4]; } u = { 0x01020304 }; u.c[0]` | 4 on little-endian | Lowest address holds the least significant byte |
| `struct { char a; int b; char c; }` size | 12 | Padding for alignment (see Q6) |
| `struct { unsigned a:3; unsigned b:5; }` size | 4 | Bit-fields pack into an `unsigned`, layout is compiler-defined, never use for registers in portable code |
| `float f = 0.1; if (f == 0.1)` | False | `0.1` is double, `f` is rounded float. Never compare floats with `==` |
| `void *p; p++;` | Not standard C (GCC allows, step 1) | Arithmetic on `void *` is a GNU extension |

### Part B: write these without thinking

**Power of two**

```c
int is_pow2(unsigned n) { return n && !(n & (n - 1)); }
```

**Swap without a temporary, and why it can fail**

```c
a ^= b; b ^= a; a ^= b;   /* fails if a and b are the same variable: result 0 */
```

**Byte swap a 32-bit value (endian conversion)**

```c
uint32_t bswap32(uint32_t x)
{
    return (x >> 24) | ((x >> 8) & 0x0000FF00) |
           ((x << 8) & 0x00FF0000) | (x << 24);
}
```

**`offsetof` and `container_of`**

```c
#define offsetof(T, m)  ((size_t)&((T *)0)->m)
#define container_of(ptr, T, m) ((T *)((char *)(ptr) - offsetof(T, m)))
```

Say: "We never dereference the null pointer. We only take the address of a member, which the compiler resolves to a constant offset."

**`strlen`, `strcpy`, and why `memmove` exists**

```c
size_t my_strlen(const char *s) { const char *p = s; while (*p) p++; return p - s; }

void *my_memmove(void *d, const void *s, size_t n)
{
    unsigned char *dp = d; const unsigned char *sp = s;
    if (dp < sp) { while (n--) *dp++ = *sp++; }          /* copy forward */
    else         { dp += n; sp += n; while (n--) *--dp = *--sp; }   /* copy backward on overlap */
    return d;
}
```

`memcpy` has undefined behaviour when buffers overlap. `memmove` handles overlap.

**`atoi` with sign and overflow awareness**

```c
int my_atoi(const char *s)
{
    int sign = 1, v = 0;
    while (*s == ' ') s++;
    if (*s == '-' || *s == '+') sign = (*s++ == '-') ? -1 : 1;
    while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0');
    return sign * v;
}
```

**Reverse a string in place, and check a palindrome**

```c
void rev(char *s) { for (char *e = s + strlen(s) - 1; s < e; s++, e--) { char t = *s; *s = *e; *e = t; } }
```

**Find the single non-repeated number in an array where all others appear twice**

```c
int single(int *a, int n) { int x = 0; while (n--) x ^= a[n]; return x; }
```

**Register-field helpers (very likely in a driver interview)**

```c
#define MASK(w)            ((1U << (w)) - 1)
#define GET_FIELD(r, s, w) (((r) >> (s)) & MASK(w))
#define SET_FIELD(r, s, w, v) (((r) & ~(MASK(w) << (s))) | (((v) & MASK(w)) << (s)))
```

**Stack growth direction**

```c
static int callee(const char *caller_local)
{
    char x;
    return &x < caller_local;   /* callee frame at a lower address means the stack grows down */
}
int stack_grows_down(void) { char y; return callee(&y); }
```

This works in practice, but comparing unrelated pointers is not strictly portable C. Say that if asked.

### Part C: one-liners to remember

- Multiply by 8: `x << 3`. Divide by 4 (unsigned): `x >> 2`. Odd test: `x & 1`.
- Clear the lowest set bit: `x & (x - 1)`. Isolate it: `x & -x`.
- Round up to a multiple of 8: `(x + 7) & ~7`.
- Swap nibbles: `(x << 4) | (x >> 4)` on a `uint8_t`.
- `sizeof` is an operator evaluated at compile time. It does not evaluate its operand.
- `NULL` is not guaranteed to be all-bits-zero in theory, but it is on every platform you will use.

## 7. Sorting, searching, ring buffer (model answers for Q16 to Q18)

### Q16: sorting comparison

| Algorithm | Best | Average | Worst | Extra space | Stable |
| --- | --- | --- | --- | --- | --- |
| Bubble (with early exit) | O(n) | O(n²) | O(n²) | O(1) | Yes |
| Insertion | O(n) | O(n²) | O(n²) | O(1) | Yes |
| Selection | O(n²) | O(n²) | O(n²) | O(1) | No |
| Merge | O(n log n) | O(n log n) | O(n log n) | O(n) | Yes |
| Quick | O(n log n) | O(n log n) | O(n²) | O(log n) stack | No |
| Heap | O(n log n) | O(n log n) | O(n log n) | O(1) | No |

**Definition of stable:** equal keys keep their original relative order. It matters when you sort records by one field after another.

**(a) Nearly sorted small array on a memory-constrained MCU: insertion sort.** On nearly sorted input it runs close to O(n), it is in place, stable, and the code is tiny. For a small n the O(n²) worst case does not matter.

**(b) Large dataset where the worst case matters: merge sort or heap sort.** Quick sort can degrade to O(n²) on bad pivots. Merge sort guarantees O(n log n) and is stable but needs O(n) extra memory. Heap sort guarantees O(n log n) with O(1) extra memory. Real libraries use introsort: quick sort that switches to heap sort when recursion gets too deep. The Linux kernel's `sort()` uses heap sort for exactly this reason: no recursion, bounded stack, predictable time.

### Q17: binary search

```c
int bsearch_i(const int *a, int n, int key)
{
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;      /* not (lo + hi) / 2: that can overflow */
        if (a[mid] == key) return mid;
        if (a[mid] < key)  lo = mid + 1;
        else               hi = mid - 1;
    }
    return -1;
}
```

**Say:** "The array must be sorted. Each step halves the range, so it is O(log n) time and O(1) space."

**Common bugs (name three):**

- `(lo + hi) / 2` overflows for large indices. Use `lo + (hi - lo) / 2`.
- Off-by-one: using `hi = n` with `lo <= hi`, or `lo < hi` and missing the last element.
- Not moving past `mid` (`lo = mid`), which loops forever.
- With duplicates, you find some match, not the first or last. For the first match, keep searching left after a hit.

**Rotated sorted array** (for example `4 5 6 7 0 1 2`). At every step one half is sorted. Find which half, then check whether the key lies in it.

```c
int search_rotated(const int *a, int n, int key)
{
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        if (a[mid] == key) return mid;
        if (a[lo] <= a[mid]) {                       /* left half is sorted */
            if (a[lo] <= key && key < a[mid]) hi = mid - 1;
            else                               lo = mid + 1;
        } else {                                     /* right half is sorted */
            if (a[mid] < key && key <= a[hi]) lo = mid + 1;
            else                               hi = mid - 1;
        }
    }
    return -1;
}
```

Still O(log n) for distinct elements. With many duplicates it can degrade to O(n).

### Q18: ring buffer for a UART receive path (ISR produces, main loop consumes)

**Definition:** a ring buffer is a fixed-size array used as a FIFO. Two indices wrap around: the producer writes at `head`, the consumer reads at `tail`.

```c
#define RB_SIZE 256                    /* must be a power of two */
#define RB_MASK (RB_SIZE - 1)

struct ringbuf {
    uint8_t           buf[RB_SIZE];
    volatile uint32_t head;            /* written only by the ISR   */
    volatile uint32_t tail;            /* written only by main loop */
};

static inline int rb_empty(const struct ringbuf *r) { return r->head == r->tail; }
static inline int rb_full (const struct ringbuf *r) { return (r->head - r->tail) == RB_SIZE; }

int rb_put(struct ringbuf *r, uint8_t c)       /* called from the ISR */
{
    if (rb_full(r)) return -1;                 /* overrun: drop and count it */
    r->buf[r->head & RB_MASK] = c;
    __sync_synchronize();                      /* data visible before the index moves */
    r->head++;
    return 0;
}

int rb_get(struct ringbuf *r, uint8_t *c)      /* called from main */
{
    if (rb_empty(r)) return -1;
    *c = r->buf[r->tail & RB_MASK];
    __sync_synchronize();                      /* finish the read before freeing the slot */
    r->tail++;
    return 0;
}
```

**Full versus empty:**

- Free-running indices (above): the indices count up forever and wrap naturally in unsigned arithmetic. Empty is `head == tail`. Full is `head - tail == RB_SIZE`. This uses every slot and needs a power-of-two size.
- Keep-one-slot-empty: indices stay in `0..N-1`. Empty is `head == tail`. Full is `(head + 1) % N == tail`. It wastes one slot but works for any size.

**Do you need locking?** Not for one producer and one consumer, if each index has exactly one writer and the index update is a single aligned word write. The ISR only writes `head`, and main only writes `tail`. You do need:

- `volatile` on the indices so the compiler re-reads them.
- Memory barriers on SMP or weakly ordered CPUs (`smp_store_release` and `smp_load_acquire` in the kernel) so the data is visible before the index.
- A lock, or interrupt disable around the access, if you have more than one producer or more than one consumer.

In the Linux kernel you would use `kfifo`, which is lock-free for a single reader and single writer.

## 8. ARM architecture basics

**Definition (say this):** ARM is a RISC, load/store architecture. Arm Ltd licenses the design, and vendors such as Microchip build the SoC around it. "Load/store" means only `LDR` and `STR` instructions touch memory; all arithmetic works on registers.

### Profiles

| Profile | Example | Use | Key feature |
| --- | --- | --- | --- |
| A (Application) | Cortex-A5 in SAMA5D2 | Runs Linux | MMU, caches, virtual memory |
| R (Real-time) | Cortex-R5 | Safety, storage controllers | Low latency, MPU |
| M (Microcontroller) | Cortex-M4 | MCUs | Fixed memory map, NVIC, Thumb only |

The SAMA5D2 is ARMv7-A, 32-bit (AArch32). It has L1 caches, an MMU, and TrustZone support.

### Registers (AArch32, ARMv7-A)

- **R0 to R12:** general purpose. **R13 (SP):** stack pointer. **R14 (LR):** link register, holds the return address. **R15 (PC):** program counter.
- **CPSR:** current program status register. Holds flags N, Z, C, V, the interrupt mask bits (I for IRQ, F for FIQ), the Thumb bit (T), and the current mode bits.
- **SPSR:** saved program status register, one per exception mode. It stores the CPSR of the interrupted code.
- **Banked registers:** each exception mode has its own SP and LR (FIQ has more, R8 to R12 too). That lets an exception handler start without saving user registers first.

### Modes and privilege

| Mode | Entered by | Privilege |
| --- | --- | --- |
| User | Normal application code | Unprivileged (PL0) |
| SVC (Supervisor) | Reset, `SVC` instruction (system call) | Privileged (PL1) |
| IRQ | Normal interrupt | Privileged |
| FIQ | Fast interrupt (own banked R8 to R12) | Privileged |
| Abort | Data abort or prefetch abort | Privileged |
| Undefined | Undefined instruction | Privileged |
| System | Privileged mode sharing User registers | Privileged |

Linux uses User for applications and SVC for the kernel. IRQ, abort and undefined are entered briefly and the kernel switches back to SVC.

### Exceptions

**Seven vectors:** Reset, Undefined instruction, SVC, Prefetch abort, Data abort, IRQ, FIQ. The vector table sits at `0x00000000` or at the high address `0xFFFF0000` (selected by a bit in SCTLR).

**What the hardware does on an exception (say these in order):**

1. Copies CPSR into the SPSR of the new mode.
2. Switches to the new mode, so the banked SP and LR become active.
3. Writes the return address into the new mode's LR.
4. Sets the I bit (and for FIQ, the F bit) to mask further interrupts.
5. Loads PC with the vector address.

**Return:** restore CPSR from SPSR and PC from LR in one instruction, such as `SUBS PC, LR, #4` for IRQ. LR points past the interrupted instruction by an offset, which is why IRQ returns subtract 4.

**Why FIQ is "fast":** it has its own banked R8 to R12, so the handler needs no register saves, and it sits last in the vector table so the handler can run in place with no branch.

### Instruction set and calling convention

- **ARM state:** 32-bit instructions. **Thumb / Thumb-2:** 16 and 32-bit mixed, better code density. `BX` switches state (interworking).
- Most ARM-state instructions can be conditional (`ADDEQ`), and many can apply a barrel shift for free.
- **AAPCS (procedure call standard):** arguments and return in `R0` to `R3`; `R4` to `R11` are callee-saved; `R12` is scratch; SP must be 8-byte aligned at function calls; return with `BX LR`.
- **System call on Linux ARM EABI:** syscall number in `R7`, arguments in `R0` to `R6`, then `SVC #0`.

### MMU, caches and CP15

- The MMU translates virtual addresses to physical using page tables. `TTBR0` and `TTBR1` hold the table base addresses, and a TLB caches translations.
- Control comes from **CP15** (system control coprocessor), accessed with `MRC` and `MCR`. Examples: SCTLR (MMU, caches, vector location), TTBR, DACR (domain access control).
- Separate L1 instruction and data caches. After writing code to memory (a loader, self-modifying code), clean the D-cache and invalidate the I-cache.

### Memory model

ARMv7 is **weakly ordered**: the CPU and the memory system may reorder accesses. Use barriers: `DMB` (data memory barrier), `DSB` (data synchronization barrier), `ISB` (instruction synchronization barrier). See section 9.

### Compare with your MIPS platform (they may ask)

| Point | ARM Cortex-A5 | MIPS 1004Kc (MT7621) |
| --- | --- | --- |
| Type | RISC, load/store | RISC, load/store |
| Interrupt controller | AIC (SAMA5D2), GIC on bigger parts | MIPS GIC |
| Exception state | CPSR, SPSR, banked LR | CP0 `Status`, `Cause`, `EPC` registers |
| Branches | Conditional execution, no delay slot | Branch delay slot |
| Threads | Single thread per core | Two hardware threads per core, two cores |
| Endianness | Bi-endian, little in practice | Bi-endian, little on MT7621 |

### Questions to expect

- *Difference between IRQ and FIQ?* FIQ has more banked registers, higher priority, and a vector that allows running in place.
- *What does the CPU do when an interrupt arrives?* The five steps above.
- *What is the link register for?* Return address for `BL` calls and for exception returns.
- *Why Thumb?* Better code density, fewer instruction fetches from flash.
- *How does a user program enter the kernel?* `SVC` instruction raises a supervisor exception.

## 9. Memory barriers, unaligned access, cache, CPU reordering

### 9.1 Reordering: two different sources

**Say first:** "Reordering happens at two levels. The compiler reorders for optimization, and the CPU and memory system reorder for performance. Both can break code that assumes program order."

- **Compiler reordering:** the optimizer moves, merges or deletes loads and stores if single-threaded behaviour is unchanged. `volatile` and `barrier()` limit this.
- **CPU reordering:** out-of-order execution, store buffers, speculative loads, and write combining mean another CPU or a device may see your writes in a different order than you wrote them.
- **Which CPUs reorder:** ARM and MIPS are weakly ordered. x86 is stronger (loads are not reordered with loads, stores not with stores), only a store followed by a load may reorder. So code that "works on x86" can break on ARM or MIPS.

**Classic example:**

```c
/* CPU 0 (producer) */          /* CPU 1 (consumer) */
data = 42;                       while (!flag) ;
flag = 1;                        use(data);        /* may see old data! */
```

CPU 1 can see `flag == 1` before it sees `data == 42`. The fix is a pair of barriers or acquire and release operations:

```c
data = 42;                       while (!smp_load_acquire(&flag)) ;
smp_store_release(&flag, 1);     use(data);        /* now guaranteed to see 42 */
```

### 9.2 Memory barriers

**Definition:** a memory barrier is an instruction or macro that forces accesses before it to be observed before accesses after it.

| Linux macro | Meaning | Use |
| --- | --- | --- |
| `barrier()` | Compiler barrier only. No CPU instruction. | Stop compiler reordering |
| `READ_ONCE()` / `WRITE_ONCE()` | Force a single, non-torn access the compiler cannot cache or split | Shared flags and counters |
| `smp_mb()`, `smp_rmb()`, `smp_wmb()` | Full, read and write barriers between CPUs. Become nothing on a uniprocessor build. | Data shared between CPUs |
| `mb()`, `rmb()`, `wmb()` | Mandatory barriers that also order against devices | Driver code |
| `dma_wmb()`, `dma_rmb()` | Lighter barriers for coherent DMA memory | Descriptor rings |
| `smp_store_release()` / `smp_load_acquire()` | One-way barriers. Release: earlier accesses complete first. Acquire: later accesses start after. | Lock-free flags, ring buffers |

**Hardware instructions:**

- **ARM:** `DMB` (data memory barrier: orders memory accesses), `DSB` (data synchronization barrier: waits until all earlier accesses and cache or TLB maintenance finish), `ISB` (instruction synchronization barrier: flushes the pipeline, needed after changing system registers or loading code).
- **MIPS:** `sync`.
- **x86:** `mfence`, `sfence`, `lfence`.

**Driver example: descriptor then doorbell**

```c
desc->addr = dma_addr;
desc->len  = len;
desc->flags = DESC_OWN_HW;      /* hand ownership to the device */
wmb();                          /* descriptor must be visible before the doorbell */
writel(1, regs + DOORBELL);     /* tell the device to start */
```

`writel()` and `readl()` already include the needed barriers for device access. The `_relaxed` versions (`writel_relaxed`) do not, so you add barriers yourself. If the device could fetch a stale descriptor, you get random data corruption that is very hard to reproduce. That is why you mention it.

**Device memory:** `ioremap()` maps registers as device memory: uncached, no speculative reads, no merging. Accesses to the same device keep order, but ordering against normal RAM (such as a DMA buffer) is still not guaranteed. That is why the barrier before the doorbell exists.

### 9.3 Unaligned access

**Definition:** an N-byte access at an address that is not a multiple of N, for example a 4-byte read at address `0x1002`.

| Platform | What happens |
| --- | --- |
| ARMv7-A | Single `LDR` and `STR` of words and halfwords are allowed if the alignment-check bit in SCTLR is off, but slower. `LDM`, `STM`, `LDRD` and `STRD` still fault. Any unaligned access to device memory faults. |
| MIPS (MT7621) | Unaligned `LW` and `SW` raise an address error exception. The kernel can emulate it (slow) or send SIGBUS. The compiler uses `LWL`/`LWR` pairs for packed structures. |
| x86 | Allowed, small penalty. |

**Why it matters in your work:**

- A `packed` struct used on a wire format creates unaligned members. Reading them through a normal pointer can fault on MIPS.
- Use `get_unaligned()` and `put_unaligned()`, or `memcpy` into a local variable.
- **Network stack trick:** the Ethernet header is 14 bytes, so the IP header would start at offset 14, which is not 4-byte aligned. The kernel adds `NET_IP_ALIGN` (2 bytes of padding) in front of the packet so the IP header is aligned. This is a good example to mention for a router product.
- Atomic operations and exclusive loads (`LDREX`) require alignment.

### 9.4 Cache

**Definition:** a cache is a small fast memory between the CPU and RAM that holds recently used lines (typically 32 or 64 bytes each).

- **Levels:** L1 (split instruction and data, per core), L2 (larger, often shared), sometimes L3.
- **Write policy:** write-through (write to cache and memory) versus write-back (write to cache, mark dirty, write memory later). Embedded Linux normally uses write-back.
- **Three operations:** clean (write dirty lines to memory), invalidate (discard lines), clean and invalidate (both).

**The problems you must name:**

1. **DMA coherency.** A device reads RAM directly. If the CPU's data is still dirty in cache, the device reads old data, so clean before the device reads. After a device writes RAM, the CPU cache may hold stale data, so invalidate before the CPU reads. The streaming DMA API (`dma_map_single`, `dma_sync_*`) does this for you.
2. **Neighbour corruption.** If a DMA buffer shares a cache line with other variables, an invalidate throws away the neighbour's dirty data. So DMA buffers must be cache-line aligned and sized.
3. **Code and data caches are separate.** After writing code to memory (a bootloader loading a kernel, a module loader), clean the data cache and invalidate the instruction cache (`flush_icache_range`).
4. **Device registers must not be cached.** A cached read of a status register returns stale data, so registers are mapped uncached or as device memory.
5. **Aliasing.** On virtually indexed caches, two virtual addresses for one physical address can sit in two cache lines. Kernels handle this with colouring or flushing.
6. **U-Boot:** when you load an image over DMA (for example Ethernet or NAND) with the data cache on, use `flush_dcache_range` and `invalidate_dcache_range`, or run with the cache off.

### 9.5 Quick answers

- *Is `volatile` a barrier?* No. It stops the compiler from removing or caching an access. It does not stop CPU reordering.
- *Does a spinlock include barriers?* Yes. Lock is acquire, unlock is release.
- *Why does `-O2` break my polling loop but `-O0` works?* The compiler hoisted the load out of the loop because the variable was not `volatile` or accessed with `READ_ONCE`.
- *DMB versus DSB?* DMB orders accesses. DSB also waits for them to complete, and for cache and TLB operations to finish.

## 10. Interrupts in full

**Definition (say this):** an interrupt is a hardware signal that makes the CPU pause the current code, run a handler for the event, and then resume. It replaces polling, so the CPU does useful work until the device actually needs attention.

### 10.1 Vocabulary

| Term | Meaning |
| --- | --- |
| Interrupt | Asynchronous event from a device or timer. Not caused by the current instruction. |
| Exception, trap, fault | Synchronous event caused by the current instruction: abort, undefined instruction, page fault, system call. |
| Maskable / NMI | Maskable can be disabled by the CPU. NMI (non-maskable) cannot, used for watchdog and fatal hardware errors. |
| Edge-triggered | Fires on a transition (rising or falling). One event, can be lost if not latched. |
| Level-triggered | Stays asserted until the source is cleared. Keeps firing if you do not clear it. |
| Vectored | Controller gives the CPU the interrupt number, which selects the handler directly. |
| IPI | Inter-processor interrupt: one CPU interrupts another (reschedule, TLB shootdown). |
| Latency | Time from the signal being asserted to the first handler instruction running. |

### 10.2 End-to-end path (draw this)

1. **Device** asserts its interrupt line.
2. **Interrupt controller** (AIC on SAMA5D2, GIC on bigger ARM, MIPS GIC on MT7621) checks the mask, picks the highest priority pending source, and signals the CPU.
3. **CPU** finishes the current instruction, saves the return state (on ARM: CPSR to SPSR\_irq, return address to LR\_irq), switches mode, masks IRQs, and jumps to the vector.
4. **Architecture entry code** saves the registers on the kernel stack and calls the generic IRQ entry (`handle_arch_irq`).
5. **Controller driver** reads which interrupt fired (on GIC, the acknowledge register) and maps the hardware number to a Linux IRQ number through the **irq domain**.
6. **Flow handler** (`handle_level_irq`, `handle_edge_irq`, `handle_fasteoi_irq`) masks or acknowledges the line as appropriate, then calls the driver handlers registered on that IRQ.
7. **Your handler** runs. It returns `IRQ_HANDLED`, `IRQ_NONE` or `IRQ_WAKE_THREAD`.
8. **End of interrupt:** the controller is told the interrupt is done, state is restored, the kernel checks pending softirqs and `need_resched`, and execution returns to the interrupted code.

### 10.3 Linux API

```c
irqreturn_t my_isr(int irq, void *dev_id)
{
    struct my_dev *d = dev_id;
    u32 st = readl(d->regs + STATUS);

    if (!(st & MY_IRQ_PENDING))
        return IRQ_NONE;                 /* shared line, not ours */

    writel(st, d->regs + STATUS_CLR);    /* acknowledge the device: stops a level IRQ */
    d->last = readl(d->regs + DATA);     /* grab the data */
    schedule_work(&d->work);             /* defer the heavy part */
    return IRQ_HANDLED;
}

ret = devm_request_irq(&pdev->dev, irq, my_isr, IRQF_SHARED, "mydev", d);
```

- `request_irq`, `devm_request_irq` (auto-freed), `request_threaded_irq`, `free_irq`.
- `enable_irq`, `disable_irq` (waits for running handlers), `disable_irq_nosync`, `synchronize_irq`.
- `local_irq_disable/enable`, `local_irq_save/restore` (this CPU only).
- Flags: `IRQF_SHARED`, `IRQF_TRIGGER_RISING/FALLING/HIGH/LOW`, `IRQF_ONESHOT`, `IRQF_NO_THREAD`.
- **Shared line rule:** `dev_id` must be unique and non-NULL, and the handler must check whether its own device raised the interrupt.

### 10.4 Top half and bottom half

**Why split:** the top half runs with the line masked and often with interrupts disabled on this CPU. If it takes long, you raise latency for everything. So the top half does the minimum: acknowledge, copy the data, schedule the rest. The bottom half does the rest later.

| Mechanism | Context | Can sleep? | Notes |
| --- | --- | --- | --- |
| Softirq | Interrupt (softirq) | No | Fixed set (network RX/TX, timer, tasklet). Same softirq can run on many CPUs at once, so code must be re-entrant. |
| Tasklet | Softirq | No | Built on softirq. One instance runs on only one CPU at a time. Being phased out. |
| Workqueue | Kernel thread (process context) | Yes | Use when you need mutexes, I2C or SPI, `GFP_KERNEL`, or long work. |
| Threaded IRQ | Dedicated kernel thread per IRQ | Yes | `request_threaded_irq(irq, quick_check, thread_fn, ...)`. Best for slow buses (I2C GPIO expanders). Real-time friendly. |

**Choosing:** very fast and atomic: tasklet or softirq. Needs to sleep: workqueue or threaded IRQ. Chip on I2C or SPI: threaded IRQ, because you cannot talk to it in hard-IRQ context.

### 10.5 What you cannot do in an interrupt handler (and why)

There is no process context. The handler runs on top of whatever task was interrupted, so there is nothing the scheduler can put to sleep and later resume.

- **No sleeping:** `mutex_lock`, `msleep`, `wait_event`, `down()` on a semaphore, `kmalloc(GFP_KERNEL)`, `copy_to_user`, `i2c_transfer` (it sleeps). Doing so gives `BUG: scheduling while atomic`.
- **No long loops or `udelay` of milliseconds:** it adds directly to latency for every other interrupt.
- **Use instead:** `GFP_ATOMIC`, spinlocks with `spin_lock_irqsave` (in case the same lock is taken in process context), and defer to a bottom half.
- **No `printk` flood:** it is slow on a serial console and can stall the system.

### 10.6 Latency and tuning

- **Latency contributors:** code that disables interrupts (`local_irq_disable`, `spin_lock_irqsave`), higher priority interrupts, slow top halves, and controller delay.
- **Reduce it:** keep top halves short, hold irqsave locks briefly, use threaded IRQs, set CPU affinity (`/proc/irq/<n>/smp_affinity`), or use PREEMPT\_RT.
- Linux runs hard-IRQ handlers with local interrupts disabled. The same IRQ is not re-entered on the same CPU because it is masked in the controller during handling.

### 10.7 Debug and failure modes

- `cat /proc/interrupts` shows counts per CPU, the controller, and the name. Counts not rising means the interrupt never arrives (check DTS, pin mux, trigger type, controller mask).
- **"irq N: nobody cared":** the handler returned `IRQ_NONE` too many times, so the kernel disabled the line. Usual cause: a level interrupt not cleared, or a wrong trigger type.
- **Interrupt storm:** a level interrupt that is never acknowledged keeps firing. A stuck GPIO line causes this.
- **Lost edge interrupt:** an edge arrived while the line was masked and the controller did not latch it, or the handler cleared the source too late.
- **Tools:** `ftrace` (`irq:irq_handler_entry`), the `irqsoff` tracer for the longest interrupt-disabled section, `/sys/kernel/irq/`, `/sys/kernel/debug/irq/`.

### 10.8 Bare-metal ISR rules

1. Keep it short: acknowledge the source, set a `volatile` flag or push into a ring buffer, return.
2. No blocking calls, no `printf`, no heavy math.
3. Clear the interrupt source, otherwise a level interrupt fires again at once.
4. Share data with the main loop through `volatile` variables or a ring buffer, and protect multi-word data (see section 7, Q18).
5. Save and restore any registers the compiler does not handle for you.

### 10.9 Interrupt versus polling versus DMA

| Method | Best when | Cost |
| --- | --- | --- |
| Polling | Very high event rate, or very short waits | Burns CPU |
| Interrupt | Sparse or unpredictable events | Entry and exit overhead per event |
| DMA + interrupt on completion | Large block transfers | Setup and cache handling (section 15) |
| NAPI (network) | High packet rate | Starts as an interrupt, then switches to polling under load |

## 11. Interrupts in the device tree, and mapping a GPIO to an interrupt

**The one idea that unlocks all of it:** a device never decides what its `interrupts` cells mean. The **interrupt controller** that the interrupt goes to defines how many cells there are and what they mean. So to read any `interrupts = <...>` line you do three steps: find the parent controller, read its `#interrupt-cells`, then read that controller's binding.

### 11.1 The properties

| Property | Where | Meaning |
| --- | --- | --- |
| `interrupt-controller;` | Controller node | Empty flag: this node receives interrupts |
| `#interrupt-cells = <N>` | Controller node | Number of cells in one interrupt specifier sent to this controller |
| `interrupts = <...>` | Device node | The specifier(s), in the format the parent controller defines |
| `interrupt-parent = <&ctrl>` | Device or any ancestor | Which controller to send to. If missing, inherited from the parent node, up to the root |
| `interrupts-extended = <&ctrl1 ... &ctrl2 ...>` | Device node | Phandle plus specifier pairs, when one device uses several different controllers |
| `interrupt-names` | Device node | Names for lookup with `platform_get_irq_byname()` |
| `interrupt-map`, `interrupt-map-mask` | Nexus node (PCI host) | Translates child interrupts (INTA to INTD) to parent controller specifiers |

Flag values from `dt-bindings/interrupt-controller/irq.h`:

| Macro | Value |
| --- | --- |
| `IRQ_TYPE_EDGE_RISING` | 1 |
| `IRQ_TYPE_EDGE_FALLING` | 2 |
| `IRQ_TYPE_EDGE_BOTH` | 3 |
| `IRQ_TYPE_LEVEL_HIGH` | 4 |
| `IRQ_TYPE_LEVEL_LOW` | 8 |

### 11.2 Direct interrupts: the controller is the GIC or AIC

**ARM GIC (three cells).** `interrupts = <GIC_SPI 29 IRQ_TYPE_LEVEL_HIGH>;`

- **Cell 1, type:** `GIC_SPI` (0) shared peripheral interrupt, goes to any CPU; `GIC_PPI` (1) private peripheral interrupt, per CPU (timers).
- **Cell 2, number:** the SPI or PPI number, **not** the hardware ID. The GIC driver adds 32 for SPI and 16 for PPI. So SPI 29 is hardware interrupt 61. This is the classic trap: the datasheet lists 61, the DTS says 29.
- **Cell 3, flags:** trigger type in bits 3:0. For PPIs on GICv2, bits 15:8 are a CPU mask. SPIs only support rising edge or active-high level. Falling edge or active-low needs an inverter in hardware or a GPIO controller in between.
- The GIC's own ID space: 0 to 15 SGI (software-generated, used for IPIs), 16 to 31 PPI, 32 and up SPI.

**SAMA5D2 AIC (Advanced Interrupt Controller, three cells).** The SAMA5D2 uses an AIC, not a GIC. Cells are: peripheral ID, trigger type, and **priority** (0 to 7).

```dts
interrupts = <35 IRQ_TYPE_LEVEL_HIGH 7>;   /* peripheral ID 35, level high, priority 7 */
```

Say: "The same word `interrupts` means different cells on different platforms, which is why I always open the controller's binding document first."

**MT7621 MIPS GIC (three cells).** The MT7621's MIPS cores take interrupts through the MIPS GIC, with cells in the form `<type number flags>`, where type is `GIC_SHARED` or `GIC_LOCAL`. Example shape: `interrupts = <GIC_SHARED 12 IRQ_TYPE_LEVEL_HIGH>;`. The core also has a small CPU interrupt controller (`mti,cpu-interrupt-controller`, one cell) for the CPU's eight interrupt lines. Check the numbers in your own `mt7621.dtsi`; what you need to say is the shape and the rule.

### 11.3 Indirect interrupts: a GPIO or another chip is the controller

This is the part most people miss. A GPIO controller can itself be an **interrupt controller**. It is the parent of devices whose interrupt pin is wired to a GPIO, and it is the child of the GIC or AIC.

```dts
gpio0: gpio@600 {
    gpio-controller;
    #gpio-cells = <2>;
    interrupt-controller;                 /* it receives interrupts from pins */
    #interrupt-cells = <2>;               /* cell 1: pin number, cell 2: trigger flags */
    interrupt-parent = <&gic>;
    interrupts = <GIC_SHARED 12 IRQ_TYPE_LEVEL_HIGH>;   /* its OWN line toward the GIC */
};

sensor@48 {                               /* a device whose INT pin goes to GPIO pin 5 */
    compatible = "vendor,sensor";
    reg = <0x48>;
    interrupt-parent = <&gpio0>;
    interrupts = <5 IRQ_TYPE_EDGE_FALLING>;
};
```

**Two-level chain:** device pin, then GPIO controller, then GIC, then CPU.

- The GPIO controller has **one** line to the GIC for a whole bank of pins. Its driver (a chained or hierarchical handler) reads the pending-pin register, finds which pin fired, and calls that pin's handler. Your device handler runs at the end.
- That is how the GPIO controller can offer falling-edge or low-level triggering even when the GIC cannot: the GPIO block detects the edge, then raises a plain high level toward the GIC.
- **Three-level chain:** an I2C GPIO expander (such as a PCA9555) can also be an interrupt controller. Its INT output goes to an SoC GPIO, which goes to the GIC. The expander node has `interrupt-controller; #interrupt-cells = <2>;` and its own `interrupts` pointing at the SoC GPIO.

**Other non-GIC cases to name:**

- **PCIe legacy INTx:** `interrupt-map` translates INTA to INTD of each slot to GIC specifiers. **MSI:** `msi-parent` points to the MSI controller.
- **Interrupt through a mux or nexus:** `interrupt-map` rewrites the specifier from the child's space to the parent's.
- **Style 2, GPIO described as a GPIO, not an interrupt:** the device node uses a `gpios` style property and the driver converts it to an IRQ in code (next section). Many bindings use this form (`gpio-keys`).

### 11.4 How to decode any line (worked example)

```dts
&i2c0 {
    pca9555: gpio@20 {
        compatible = "nxp,pca9555";
        reg = <0x20>;
        interrupt-parent = <&gpio0>;
        interrupts = <9 IRQ_TYPE_LEVEL_LOW>;
        interrupt-controller;
        #interrupt-cells = <2>;
        gpio-controller;
        #gpio-cells = <2>;
    };
};
```

1. `interrupt-parent = <&gpio0>`: the expander's INT output goes to the SoC GPIO controller `gpio0`.
2. `gpio0` has `#interrupt-cells = <2>`, so the specifier is `<pin flags>`: pin 9, active-low level.
3. The expander is itself an interrupt controller with 2 cells, so a child device can say `interrupt-parent = <&pca9555>; interrupts = <3 IRQ_TYPE_EDGE_FALLING>;` meaning expander pin 3.
4. `gpio0` in turn sends its own line to the GIC, which finally reaches the CPU.

### 11.5 What the kernel does with it

- The OF core parses `interrupts` and calls `irq_create_of_mapping()`, which asks the controller's **irq domain** to translate hardware interrupt number plus type into a Linux virtual IRQ number (virq).
- A driver gets that number with `platform_get_irq(pdev, 0)` (or `of_irq_get`, `platform_get_irq_byname`). If the controller driver has not probed yet, you get `-EPROBE_DEFER`, and the kernel retries your probe later. Never ignore that return.
- You then call `request_irq` or `request_threaded_irq` with that virq.

### 11.6 Mapping a GPIO to an interrupt in driver code

DT side:

```dts
power-fail {
    compatible = "nomus,pwrfail";
    pwrfail-gpios = <&gpio0 7 GPIO_ACTIVE_LOW>;     /* "pwrfail" is the connection ID */
};
```

Driver side (descriptor API, current):

```c
struct gpio_desc *g;
int irq, ret;

g = devm_gpiod_get(&pdev->dev, "pwrfail", GPIOD_IN);   /* requests the line, sets as input */
if (IS_ERR(g))
    return dev_err_probe(&pdev->dev, PTR_ERR(g), "no pwrfail gpio\n");

irq = gpiod_to_irq(g);                                  /* ask the GPIO chip for its virq */
if (irq < 0)
    return irq;

ret = devm_request_threaded_irq(&pdev->dev, irq, NULL, pf_thread_fn,
                                IRQF_TRIGGER_FALLING | IRQF_ONESHOT,
                                "pwrfail", priv);
```

**Steps to say, in order:**

1. **Pin mux:** make sure the pin function is GPIO, not UART or another alternate function (pinctrl, `pinctrl-0` in the DTS).
2. **Direction:** configure as input, add pull-up or pull-down as the board needs.
3. **Get the virq:** `gpiod_to_irq()` (older code: `gpio_request()`, `gpio_direction_input()`, `gpio_to_irq()`).
4. **Request:** `request_irq` with trigger flags that match the signal. Use `IRQF_ONESHOT` with threaded handlers and level interrupts.
5. **Handler:** acknowledge, read the state, and defer anything slow.
6. **Optional debounce:** `gpiod_set_debounce()` or a timer, for mechanical buttons.

**Gotchas that sound senior:**

- `GPIO_ACTIVE_LOW` flips the **logical** value, but the interrupt trigger refers to the **physical** electrical edge. A falling edge on the pin is `IRQF_TRIGGER_FALLING` regardless of active-low.
- Specify the trigger either in the DTS `interrupts` flags or in `request_irq`, and keep them consistent. If both are given, the request flags win.
- If the GPIO sits behind I2C or SPI (an expander), `gpiod_to_irq()` still works, but the handler must be threaded because the controller must be read over a slow bus.
- Verify with `cat /proc/interrupts` (look for the GPIO irq chip and your name) and `cat /sys/kernel/debug/gpio`.
- For a long-press button, take timestamps on both edges, or start a delayed work on press and cancel it on release.

### 11.7 Questions to expect

- *In the DTS, what does `<GIC_SPI 29 4>` mean?* Shared peripheral number 29 (hardware ID 61), active-high level.
- *Why does the GPIO controller node have both `gpio-controller` and `interrupt-controller`?* One line of properties each: one provides pins, the other receives interrupts from pins.
- *What if the interrupt never fires?* Check pin mux, trigger type, parent controller enabled, `/proc/interrupts`, then measure the pin with a scope.
- *What is an irq domain?* The mapping between hardware interrupt numbers inside one controller and Linux virtual IRQ numbers.

## 12. ioctl: `unlocked_ioctl`, magic number, direction

**Definition (say this):** `ioctl` is a system call for device-specific control operations that do not fit `read` and `write`: configuring a device, reading status, or triggering an action. Examples: set a baud rate, set a GPIO direction, reset a chip.

### 12.1 Syntax

**User space:**

```c
int ioctl(int fd, unsigned long request, ...);   /* third argument: an int, or a pointer to a struct */
```

**Kernel space (in `struct file_operations`):**

```c
long (*unlocked_ioctl)(struct file *filp, unsigned int cmd, unsigned long arg);
long (*compat_ioctl)(struct file *filp, unsigned int cmd, unsigned long arg);
```

**Why "unlocked":** the original `.ioctl` was called with the Big Kernel Lock held. `unlocked_ioctl` is called without it, so the driver does its own locking. The old `.ioctl` was removed. `compat_ioctl` handles a 32-bit user program on a 64-bit kernel. If the commands only pass pointers and have identical layouts, use the helper `compat_ptr_ioctl`.

**Return value:** 0 or a positive value on success. A negative errno on failure, which the user sees as `-1` with `errno` set. For an unknown command return `-ENOTTY`.

### 12.2 How the command number is built (the magic number and direction)

The `cmd` is a 32-bit number with four fields:

| Bits | Field | Meaning |
| --- | --- | --- |
| 31 to 30 | Direction | `_IOC_NONE` (0), `_IOC_WRITE` (1), `_IOC_READ` (2) |
| 29 to 16 | Size | Size of the argument type, 14 bits |
| 15 to 8 | Type (the **magic number**) | One 8-bit character that identifies your driver |
| 7 to 0 | Number | Command index within your driver |

**Magic number:** a unique 8-bit code per driver, so that a command sent to the wrong device is rejected instead of doing something harmful. Choose one that is not already used (see `Documentation/userspace-api/ioctl/ioctl-number.rst`). The driver checks it first and returns `-ENOTTY` if it does not match.

**Macros that build a command:**

| Macro | Direction (from the **user's** view) | Kernel does |
| --- | --- | --- |
| `_IO(type, nr)` | None, no data | Just acts |
| `_IOR(type, nr, datatype)` | User **reads** from the driver | `copy_to_user` |
| `_IOW(type, nr, datatype)` | User **writes** to the driver | `copy_from_user` |
| `_IOWR(type, nr, datatype)` | Both | `copy_from_user`, then `copy_to_user` |

A frequent mistake is reading R and W from the kernel's point of view. It is always from the user's point of view.

**Decode macros:** `_IOC_DIR(cmd)`, `_IOC_TYPE(cmd)`, `_IOC_NR(cmd)`, `_IOC_SIZE(cmd)`.

### 12.3 Complete example: set a pin's direction and read its value

Shared header, used by both the driver and the application:

```c
/* mydev_ioctl.h */
#include <linux/ioctl.h>
#include <linux/types.h>

#define MYDEV_MAGIC 'k'

struct mydev_pin {
    __u32 pin;      /* pin index */
    __u32 dir;      /* 0 = input, 1 = output */
    __u32 val;      /* 0 or 1 */
};

#define MYDEV_SET_DIR  _IOW (MYDEV_MAGIC, 1, struct mydev_pin)   /* user writes config */
#define MYDEV_GET_VAL  _IOWR(MYDEV_MAGIC, 2, struct mydev_pin)   /* user sends pin, gets val */
#define MYDEV_SET_VAL  _IOW (MYDEV_MAGIC, 3, struct mydev_pin)
#define MYDEV_RESET    _IO  (MYDEV_MAGIC, 4)                      /* no data */
#define MYDEV_MAXNR    4
```

Driver:

```c
static long mydev_ioctl(struct file *f, unsigned int cmd, unsigned long arg)
{
    struct mydev *d = f->private_data;
    struct mydev_pin p;
    long ret = 0;

    if (_IOC_TYPE(cmd) != MYDEV_MAGIC) return -ENOTTY;    /* not our magic */
    if (_IOC_NR(cmd)   >  MYDEV_MAXNR) return -ENOTTY;    /* unknown number */

    switch (cmd) {
    case MYDEV_SET_DIR:
        if (copy_from_user(&p, (void __user *)arg, sizeof(p))) return -EFAULT;
        if (p.pin >= d->npins) return -EINVAL;
        mutex_lock(&d->lock);
        ret = p.dir ? gpiod_direction_output(d->pin[p.pin], 0)
                    : gpiod_direction_input(d->pin[p.pin]);
        mutex_unlock(&d->lock);
        break;

    case MYDEV_GET_VAL:
        if (copy_from_user(&p, (void __user *)arg, sizeof(p))) return -EFAULT;
        if (p.pin >= d->npins) return -EINVAL;
        p.val = gpiod_get_value_cansleep(d->pin[p.pin]);
        if (copy_to_user((void __user *)arg, &p, sizeof(p))) return -EFAULT;
        break;

    case MYDEV_SET_VAL:
        if (copy_from_user(&p, (void __user *)arg, sizeof(p))) return -EFAULT;
        if (p.pin >= d->npins) return -EINVAL;
        gpiod_set_value_cansleep(d->pin[p.pin], !!p.val);
        break;

    case MYDEV_RESET:
        ret = mydev_hw_reset(d);
        break;

    default:
        return -ENOTTY;
    }
    return ret;
}

static const struct file_operations mydev_fops = {
    .owner          = THIS_MODULE,
    .open           = mydev_open,
    .release        = mydev_release,
    .unlocked_ioctl = mydev_ioctl,
    .compat_ioctl   = compat_ptr_ioctl,
};
```

User application:

```c
int fd = open("/dev/mydev", O_RDWR);
struct mydev_pin p = { .pin = 3, .dir = 1 };

if (ioctl(fd, MYDEV_SET_DIR, &p) < 0)  perror("set dir");
p.val = 1;
ioctl(fd, MYDEV_SET_VAL, &p);
ioctl(fd, MYDEV_RESET);                 /* _IO: no third argument */
```

### 12.4 Rules and traps (what a 20-year engineer looks for)

- **Never trust `arg`.** For commands with data, `arg` is a **user pointer**. Always use `copy_from_user` and `copy_to_user`, and check their return values (non-zero means `-EFAULT`).
- **Validate every field** (pin index, length) before using it as an array index. This is a classic security bug.
- **Use fixed-size types** (`__u32`, `__u64`) in the shared struct, not `int` or `long`, and avoid padding. Otherwise a 32-bit app on a 64-bit kernel disagrees with the driver on layout.
- **Never reuse or renumber a command.** The number is part of the user-space ABI.
- **Locking:** because it is `unlocked_ioctl`, two processes can call it at once. Protect shared state with a mutex, and note that an ioctl runs in process context, so it can sleep.
- **Prefer other interfaces when they fit:** `sysfs` for simple attributes, `read`/`write` for data streams, `netlink` for network configuration, `configfs` or `debugfs` for configuration and debug. Use ioctl for control operations that need structured arguments.

## 13. Char driver and platform driver skeletons (Q26 to Q28)

### 13.1 Types of drivers and how `open()` reaches your code (Q26)

| Type | What it handles | User view | Example |
| --- | --- | --- | --- |
| Character | Byte-stream devices, no fixed block size | `/dev` node, `open/read/write/ioctl` | Serial port, GPIO, LED, custom device |
| Block | Fixed-size blocks, random access, buffered by the kernel | `/dev` node, mounted as a filesystem | eMMC, SD, NAND through MTD/UBI |
| Network | Packets, not files | Interface (`eth0`), sockets | Ethernet, Wi-Fi |

Also name: bus drivers (I2C, SPI, USB, PCI) which host client drivers, and subsystem frameworks (input, LED, GPIO, crypto, tty) which give you ready-made structures.

**Path of a user `open()` and `read()` to a char driver (say in order):**

1. The app calls `open("/dev/mychar", O_RDWR)`, which enters the kernel through the system call.
2. The VFS resolves the path to an **inode**. A device node's inode holds the device number (major and minor) in `i_rdev`.
3. Because it is a char device, the VFS calls `chrdev_open()`, which looks up the `struct cdev` registered for that major and minor.
4. The kernel sets `file->f_op = cdev->ops` (your `file_operations`) and calls your `.open`.
5. It returns a file descriptor. A later `read(fd, ...)` goes to `vfs_read()`, which calls `file->f_op->read()`, which is your function.

**Major and minor:** the major number selects the driver, the minor number selects the device instance. `alloc_chrdev_region()` gets them dynamically. `device_create()` makes udev or devtmpfs create the `/dev` node.

### 13.2 Minimal character driver (Q27)

```c
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>

#define DEV_NAME "mychar"
#define BUF_SZ   256

static dev_t devno;
static struct cdev my_cdev;
static struct class *my_class;
static char kbuf[BUF_SZ];
static size_t klen;
static DEFINE_MUTEX(my_lock);

static int my_open(struct inode *i, struct file *f)    { return 0; }
static int my_release(struct inode *i, struct file *f) { return 0; }

static ssize_t my_read(struct file *f, char __user *ubuf, size_t n, loff_t *pos)
{
    ssize_t ret;

    mutex_lock(&my_lock);
    if (*pos >= klen) { ret = 0; goto out; }                 /* 0 means end of file */
    if (n > klen - *pos) n = klen - *pos;
    if (copy_to_user(ubuf, kbuf + *pos, n)) { ret = -EFAULT; goto out; }
    *pos += n;
    ret = n;
out:
    mutex_unlock(&my_lock);
    return ret;
}

static ssize_t my_write(struct file *f, const char __user *ubuf, size_t n, loff_t *pos)
{
    ssize_t ret;

    if (n > BUF_SZ) n = BUF_SZ;
    mutex_lock(&my_lock);
    if (copy_from_user(kbuf, ubuf, n)) { ret = -EFAULT; goto out; }
    klen = n;
    ret = n;
out:
    mutex_unlock(&my_lock);
    return ret;
}

static const struct file_operations fops = {
    .owner   = THIS_MODULE,
    .open    = my_open,
    .release = my_release,
    .read    = my_read,
    .write   = my_write,
};

static int __init my_init(void)
{
    struct device *dev;
    int ret;

    ret = alloc_chrdev_region(&devno, 0, 1, DEV_NAME);       /* 1. device number */
    if (ret) return ret;

    cdev_init(&my_cdev, &fops);                               /* 2. bind fops */
    my_cdev.owner = THIS_MODULE;
    ret = cdev_add(&my_cdev, devno, 1);                       /* 3. live: callable from now on */
    if (ret) goto err_region;

    my_class = class_create(DEV_NAME);                        /* 4. class (pass THIS_MODULE first before 6.4) */
    if (IS_ERR(my_class)) { ret = PTR_ERR(my_class); goto err_cdev; }

    dev = device_create(my_class, NULL, devno, NULL, DEV_NAME);   /* 5. /dev/mychar */
    if (IS_ERR(dev)) { ret = PTR_ERR(dev); goto err_class; }
    return 0;

err_class:  class_destroy(my_class);
err_cdev:   cdev_del(&my_cdev);
err_region: unregister_chrdev_region(devno, 1);
    return ret;
}

static void __exit my_exit(void)                              /* undo in reverse order */
{
    device_destroy(my_class, devno);
    class_destroy(my_class);
    cdev_del(&my_cdev);
    unregister_chrdev_region(devno, 1);
}

module_init(my_init);
module_exit(my_exit);
MODULE_LICENSE("GPL");
```

**Points to speak:**

- `read` returns the number of bytes copied, `0` at end of file, or a negative errno. `*pos` is the file offset the VFS gives you.
- Register the cdev **last** among the things the device needs, because once `cdev_add` returns, user space can call you.
- Error handling uses `goto` labels that undo steps in reverse order.
- `__user` marks a pointer into user space. The tool `sparse` warns if you dereference it directly.

**Why `copy_to_user` and `copy_from_user`, not `memcpy` (Q27):**

1. The user pointer may be invalid, or the page may not be present (swapped out, not yet faulted in). `memcpy` would take a fault inside the kernel and oops. The copy functions are written to handle the fault and return the number of bytes **not** copied.
2. They check that the address range really belongs to user space, so a malicious program cannot trick the kernel into reading or overwriting kernel memory.
3. On ARM and x86 with PAN or SMAP, the kernel is blocked from touching user memory by accident. These functions open that access in a controlled window.
4. They may sleep to fault a page in, so you cannot use them while holding a spinlock.

### 13.3 Platform driver (Q28)

**Definition:** a platform driver drives a device that the hardware cannot enumerate: a memory-mapped SoC peripheral described in the device tree. Unlike USB or PCI there is no discovery protocol, so firmware (the DTB) tells the kernel the device exists.

**How a driver gets its probe called (say in order):**

1. U-Boot passes the DTB. At boot the OF core calls `of_platform_populate()`, which creates a `platform_device` for each node that has a `compatible` property.
2. The driver registers with `platform_driver_register()` (the macro `module_platform_driver()` does this).
3. The platform bus **matches** a device to a driver by comparing the node's `compatible` strings against the driver's `of_match_table`.
4. On a match the bus calls `probe(pdev)`.
5. When the device is removed or the driver unloads, `remove()` runs.

```c
struct mydrv {
    void __iomem *regs;
    int irq;
    struct clk *clk;
};

static irqreturn_t mydrv_isr(int irq, void *data)
{
    struct mydrv *d = data;
    u32 st = readl(d->regs + REG_STATUS);

    if (!st) return IRQ_NONE;
    writel(st, d->regs + REG_STATUS);                 /* acknowledge */
    return IRQ_HANDLED;
}

static int mydrv_probe(struct platform_device *pdev)
{
    struct device *dev = &pdev->dev;
    struct mydrv *d;
    u32 delay = 0;
    int ret;

    d = devm_kzalloc(dev, sizeof(*d), GFP_KERNEL);
    if (!d) return -ENOMEM;

    d->regs = devm_platform_ioremap_resource(pdev, 0);   /* the "reg" property */
    if (IS_ERR(d->regs)) return PTR_ERR(d->regs);

    d->irq = platform_get_irq(pdev, 0);                  /* the "interrupts" property */
    if (d->irq < 0) return d->irq;                       /* may be -EPROBE_DEFER */

    d->clk = devm_clk_get_enabled(dev, NULL);            /* the "clocks" property */
    if (IS_ERR(d->clk)) return dev_err_probe(dev, PTR_ERR(d->clk), "clock\n");

    of_property_read_u32(dev->of_node, "vendor,delay-ms", &delay);   /* custom property */

    ret = devm_request_irq(dev, d->irq, mydrv_isr, 0, dev_name(dev), d);
    if (ret) return ret;

    platform_set_drvdata(pdev, d);
    dev_info(dev, "probed\n");
    return 0;
}

static void mydrv_remove(struct platform_device *pdev)   /* returns int before kernel 6.11 */
{
    /* devm_* resources are released automatically */
}

static const struct of_device_id mydrv_of_match[] = {
    { .compatible = "vendor,mydev-v1" },
    { /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, mydrv_of_match);

static struct platform_driver mydrv = {
    .probe  = mydrv_probe,
    .remove = mydrv_remove,
    .driver = {
        .name = "mydrv",
        .of_match_table = mydrv_of_match,
    },
};
module_platform_driver(mydrv);
MODULE_LICENSE("GPL");
```

Matching device tree node:

```dts
mydev@1e100000 {
    compatible = "vendor,mydev-v1";
    reg = <0x1e100000 0x100>;                         /* base address, size */
    interrupt-parent = <&gic>;
    interrupts = <GIC_SHARED 20 IRQ_TYPE_LEVEL_HIGH>;
    clocks = <&clk 3>;
    vendor,delay-ms = <10>;
    status = "okay";
};
```

**How resources come from the DT:**

| Resource | DT property | Kernel call |
| --- | --- | --- |
| Registers | `reg` | `devm_platform_ioremap_resource(pdev, n)` |
| Interrupt | `interrupts` | `platform_get_irq(pdev, n)` |
| Clock | `clocks` | `devm_clk_get()` |
| GPIO | `xxx-gpios` | `devm_gpiod_get()` |
| Regulator, reset | `xxx-supply`, `resets` | `devm_regulator_get()`, `devm_reset_control_get()` |
| Custom value | any `vendor,name` | `of_property_read_u32()` or `device_property_read_u32()` |

**Points to speak:**

- **`probe` versus `init`:** `module_init` runs once when the module loads. `probe` runs once **per matching device**, so one driver can handle several instances.
- **`devm_*` (managed) functions:** resources are freed automatically if `probe` fails or the device is removed. That removes most error-path cleanup bugs.
- **`-EPROBE_DEFER`:** if a clock, GPIO or regulator the driver needs is not ready yet, return this and the kernel retries later. `dev_err_probe()` handles the logging.
- **`compatible` is listed most specific first**, for example `"vendor,chip-v2", "vendor,chip-v1"`, so a driver for v1 can still bind to v2 hardware as a fallback.
- **`status = "disabled"`** means no platform device is created.
- **`MODULE_DEVICE_TABLE(of, ...)`** exports the match table so udev can auto-load the module.

## 14. Kernel memory management: allocators, SLAB/SLUB/SLOB, out-of-memory

### 14.1 The layers (draw this bottom-up)

1. **Physical pages:** RAM is split into pages (4 KB). The kernel tracks each page.
2. **Zones:** pages are grouped by what they can be used for: `ZONE_DMA` and `ZONE_DMA32` (reachable by limited DMA devices), `ZONE_NORMAL` (directly mapped), `ZONE_HIGHMEM` (32-bit systems with more RAM than the kernel can map directly).
3. **Buddy (page) allocator:** hands out blocks of 2^order pages (order 0 to 10, so 4 KB to 4 MB). It splits larger blocks to satisfy a request and merges a freed block with its "buddy" when both are free. APIs: `alloc_pages`, `__get_free_pages`. It is fast but too coarse for small objects.
4. **Slab layer (SLUB):** sits on top of the buddy allocator and carves pages into small same-size objects. `kmalloc` and `kmem_cache_*` use it.
5. **`vmalloc`:** builds a virtually contiguous range from scattered physical pages by editing page tables.

On MIPS32 (MT7621) the kernel also sees the fixed windows `kseg0` (cached, unmapped) and `kseg1` (uncached, unmapped) at `0x80000000` and `0xA0000000`. On 32-bit ARM, the usual split gives user space 0 to 3 GB and the kernel 3 to 4 GB, of which about 896 MB is directly mapped lowmem.

### 14.2 Which allocator, when

| API | Memory is | Context | Use for |
| --- | --- | --- | --- |
| `kmalloc(size, flags)` / `kzalloc` | **Physically** contiguous, from slab | Depends on flags | Small and medium buffers, anything a device DMAs to |
| `vmalloc(size)` | **Virtually** contiguous only | Process context, may sleep | Large buffers that need no DMA, module memory |
| `kvmalloc` | Tries `kmalloc`, falls back to `vmalloc` | Process context | Large arrays whose size varies |
| `__get_free_pages(flags, order)` | Whole physical pages | Depends on flags | Page-aligned or page-sized buffers |
| `kmem_cache_alloc` | One object from your own cache | Depends on flags | Many objects of one type (descriptors, packets) |
| `dma_alloc_coherent` | Physically contiguous, cache-coherent | Process context | Descriptor rings (section 15) |
| `devm_kzalloc` | Same as `kzalloc`, freed automatically on driver detach | Probe | Driver private data |

**Say:** "`kmalloc` is physically contiguous and fast but limited in size, because a large contiguous block may not exist after the system has been running a while. `vmalloc` can give a big buffer but is slower, uses more TLB entries, and the memory is not physically contiguous, so a device cannot DMA into it directly."

**GFP flags (say "gfp" as "get free pages"):**

| Flag | Meaning | Use when |
| --- | --- | --- |
| `GFP_KERNEL` | May sleep, may reclaim memory, may start I/O | Process context with no spinlock held |
| `GFP_ATOMIC` | Never sleeps, uses the emergency reserve, fails more easily | Interrupt context, or while holding a spinlock |
| `GFP_NOWAIT` | Never sleeps, no reserve | Optional allocations where failure is fine |
| `GFP_NOIO`, `GFP_NOFS` | Do not start I/O or filesystem calls during reclaim | Inside block or filesystem code, to avoid recursion |
| `GFP_DMA`, `GFP_DMA32` | Allocate from the low zone | Devices with limited address bits |
| `__GFP_ZERO` | Zero the memory | Same as using `kzalloc` |

**Rules:**

- If you are in an interrupt handler or hold a spinlock, you must use `GFP_ATOMIC`. `GFP_KERNEL` could sleep, which gives "scheduling while atomic".
- Always check for `NULL` and return `-ENOMEM`. `kfree(NULL)` is safe.
- Use `kmalloc_array(n, size, ...)` so a multiplication overflow is caught.
- Do not free memory you did not allocate, and never `kfree` a `vmalloc` pointer (use `vfree`).

### 14.3 SLAB, SLUB, SLOB

**Why a slab allocator:** the buddy allocator gives pages. Kernel code constantly allocates small objects of the same few sizes (an inode, a socket buffer, a task struct). Taking a page for each would waste memory, and initializing the object every time wastes time. A slab cache keeps pools of ready-made objects. `kmalloc` uses general caches such as `kmalloc-32`, `kmalloc-64` up to a few KB.

```c
struct kmem_cache *c = kmem_cache_create("my_desc", sizeof(struct my_desc), 0, SLAB_HWCACHE_ALIGN, NULL);
struct my_desc *x = kmem_cache_alloc(c, GFP_KERNEL);
kmem_cache_free(c, x);
kmem_cache_destroy(c);
```

All three allocators below provide this same API. They differ inside.

| Allocator | Idea | Strengths | Weaknesses | Status |
| --- | --- | --- | --- | --- |
| **SLAB** | Original design (Bonwick). Each cache keeps full, partial and empty slabs, plus per-CPU object arrays and NUMA queues. Uses "colouring" to spread objects over cache lines. | Good cache behaviour, mature | Complex, large metadata overhead, high memory use on many-CPU systems | Removed in kernel 6.8 |
| **SLUB** | "Unqueued" slab. No per-slab queues. Metadata stored in the page structure. Per-CPU freelist and partial slabs, lock-free fast path. | Simple, scales well, low overhead, strong debugging (`slub_debug`), merges similar caches | Slightly more fragmentation in some loads | Default since 2.6.23, the only one now |
| **SLOB** | Simple list-based allocator (like K&R malloc) with almost no metadata | Very small code and memory footprint for tiny systems | Slow, fragments badly, no scaling | Removed in kernel 6.4 |

**Say:** "SLAB was the original and carried a lot of per-CPU and per-node queues. SLUB simplified it and became the default. SLOB targeted very small embedded systems. In current kernels, only SLUB remains, and since the three shared the same API, drivers did not change."

**Debug and inspect:**

- `cat /proc/slabinfo` or `slabtop` shows active objects per cache.
- `/sys/kernel/slab/<cache>/` has per-cache statistics.
- Boot parameter `slub_debug=FZPU`: F sanity checks, Z red zones (detect overflows), P poisoning (detect use-after-free), U track who allocated and freed.
- Also `KASAN`, `kmemleak` (finds leaks), `CONFIG_DEBUG_SLAB` style checks.

### 14.4 Out-of-memory (OOM) handling

**What happens when the allocator cannot find free pages:**

1. **Reclaim:** the kernel wakes `kswapd` and may do **direct reclaim** in the allocating task. It drops clean page cache, writes back dirty pages, shrinks slab caches, and swaps out anonymous pages if swap exists (most embedded systems have none).
2. **Compaction:** for high-order requests it moves pages to create contiguous space.
3. **OOM killer:** if reclaim still fails, the kernel chooses a victim. The score (`/proc/<pid>/oom_score`) is based mainly on how much memory the process uses, adjusted by `oom_score_adj` (-1000 means never kill, +1000 means kill first). It sends `SIGKILL` and logs `Out of memory: Killed process <pid> (<name>)`.
4. Optionally `vm.panic_on_oom` panics instead.

**Read an OOM log:** in `dmesg`, find the invoking process and gfp mask, the per-zone free and min watermarks, the memory summary (active, inactive, slab), the table of tasks with their RSS, and the final kill line.

**Driver view (what interviewers want to hear):**

- **Never assume an allocation succeeds.** Return `-ENOMEM` and unwind.
- `GFP_KERNEL` of small size tries hard (it can reclaim and even trigger the OOM killer) before failing. `GFP_ATOMIC` cannot reclaim, so it fails readily. In a network RX path, drop the packet and count it.
- **Allocate early:** do big allocations in `probe` or `open`, not in the interrupt or data path.
- **Memory pools:** `mempool_create()` keeps a reserve so that an I/O path can always make progress.
- **Fragmentation:** a high-order contiguous allocation can fail although plenty of memory is free. Check `/proc/buddyinfo`. Use smaller pieces with scatter-gather, `vmalloc` when DMA is not needed, or reserve memory at boot (CMA, `memblock`, reserved-memory in the DTS).
- **Leaks** are the usual root cause on long-running routers: find them with `kmemleak` and watch `Slab` and `MemFree` in `/proc/meminfo`.

**User-space notes:**

- With default overcommit (`vm.overcommit_memory=0`), `malloc` rarely returns NULL, because pages are allocated lazily on first touch. The OOM killer acts later. Still check for NULL.
- Protect a critical daemon with `echo -1000 > /proc/<pid>/oom_score_adj`.
- Embedded mitigations: static or pooled allocation, `ulimit`, cgroup memory limits, a watchdog that restarts the service, and monitoring.

### 14.5 Quick answers

- *Why does `kmalloc` not return highmem or `vmalloc` memory?* `kmalloc` comes from directly mapped lowmem so its physical and virtual addresses are linked by a fixed offset.
- *What is internal fragmentation?* Wasted space inside an allocated block, such as asking for 33 bytes and getting a 64-byte object.
- *Can `vmalloc` be used in an interrupt?* No, it may sleep and takes page table locks.
- *What does the buddy allocator buy you?* Fast merge and split, and a way to find contiguous blocks.

## 15. DMA: streaming (`dma_map_single`) vs coherent (`dma_alloc_coherent`)

**Definition (say this):** DMA (direct memory access) lets a device read or write system RAM on its own, without the CPU copying each word. The driver sets up the addresses and starts the transfer, the device moves the data, and an interrupt tells the driver it finished. It frees the CPU for large transfers such as Ethernet frames, flash, audio, and a crypto engine.

### 15.1 Three kinds of address (a classic trap)

| Address | Who uses it |
| --- | --- |
| Virtual | The CPU, through the MMU |
| Physical | The memory system |
| **Bus or DMA address** (`dma_addr_t`) | The **device**. It can differ from the physical address because of an offset, a bridge, or an IOMMU. |

Never hand a device `virt_to_phys(ptr)`. Always use the `dma_addr_t` returned by the DMA API. Set the device's addressing limit first: `dma_set_mask_and_coherent(dev, DMA_BIT_MASK(32))`.

### 15.2 The two mapping types

| Point | Coherent (consistent) | Streaming |
| --- | --- | --- |
| API | `dma_alloc_coherent()`, `dma_free_coherent()` | `dma_map_single()`, `dma_unmap_single()`, `dma_map_sg()` |
| Memory | Allocated for you, physically contiguous, **both CPU and device see the same data at all times** | A buffer you already have (`kmalloc`, an skb), mapped for **one transfer** |
| Cache handling | None needed. On non-coherent systems the memory is mapped uncached or write-combined. | Mapping and sync calls clean or invalidate the cache for you |
| Lifetime | Long (the whole time the driver is open) | Short (per transfer) |
| Performance | CPU access can be slow if uncached | Fast CPU access, with a cost at map and unmap |
| Use for | Descriptor rings, command and status blocks that both sides read and write constantly | Packet payloads, file or flash data, anything big |

**One-line answer:** "Coherent memory is for small shared control structures that both sides touch, like descriptor rings. Streaming mappings are for bulk data buffers that the CPU and the device take turns owning."

### 15.3 Coherent example

```c
struct my_desc *ring;
dma_addr_t ring_dma;

ring = dma_alloc_coherent(dev, N * sizeof(*ring), &ring_dma, GFP_KERNEL);
if (!ring) return -ENOMEM;

writel(lower_32_bits(ring_dma), regs + RING_BASE_LO);    /* give the DEVICE the dma address */
writel(upper_32_bits(ring_dma), regs + RING_BASE_HI);
ring[0].len = cpu_to_le32(len);                          /* the CPU uses the virtual pointer */

dma_free_coherent(dev, N * sizeof(*ring), ring, ring_dma);
```

### 15.4 Streaming example (transmit and receive)

```c
/* TX: CPU filled the buffer, device will read it */
dma_addr_t dma = dma_map_single(dev, buf, len, DMA_TO_DEVICE);
if (dma_mapping_error(dev, dma)) return -ENOMEM;
desc->addr = cpu_to_le32(dma);
desc->len  = cpu_to_le32(len);
wmb();                                       /* descriptor visible before the doorbell */
writel(1, regs + KICK);
/* ... later, in the completion interrupt ... */
dma_unmap_single(dev, dma, len, DMA_TO_DEVICE);

/* RX: device writes the buffer, CPU reads it afterwards */
buf = kmalloc(SZ, GFP_KERNEL);               /* not stack, not vmalloc, not a global const */
dma = dma_map_single(dev, buf, SZ, DMA_FROM_DEVICE);
/* ... device fills it, interrupt fires ... */
dma_sync_single_for_cpu(dev, dma, len, DMA_FROM_DEVICE);   /* CPU may read now */
process(buf);
dma_sync_single_for_device(dev, dma, SZ, DMA_FROM_DEVICE); /* hand it back to the device to reuse */
/* finally: dma_unmap_single(dev, dma, SZ, DMA_FROM_DEVICE); */
```

**Direction flags:** `DMA_TO_DEVICE` (CPU wrote, device reads), `DMA_FROM_DEVICE` (device writes, CPU reads), `DMA_BIDIRECTIONAL` (both, costs more), and `DMA_NONE` (debug).

**Scatter-gather:** for data spread over several buffers, `dma_map_sg()` maps a list and returns the number of segments. The device walks the list with its own descriptors, so you avoid copying into one contiguous buffer.

### 15.5 Ownership and cache (the part to explain well)

A streaming buffer has an **owner**. After `dma_map_single`, the **device** owns it, and the CPU must not touch it. After `dma_unmap_single` or `dma_sync_single_for_cpu`, the **CPU** owns it. The cache operations happen at the ownership changes:

| Direction | At map or `sync_for_device` | At unmap or `sync_for_cpu` |
| --- | --- | --- |
| `DMA_TO_DEVICE` | **Clean** the cache: write dirty lines to RAM so the device reads current data | Nothing |
| `DMA_FROM_DEVICE` | **Invalidate** (or clean and invalidate to protect neighbours) so old lines do not hide the new data | **Invalidate** again, in case the CPU prefetched during the transfer |
| `DMA_BIDIRECTIONAL` | Clean and invalidate | Invalidate |

**Problems this prevents:**

- The device reads stale RAM because the CPU's data is still dirty in the cache (fixed by clean).
- The CPU reads stale cache lines instead of what the device just wrote (fixed by invalidate).
- A dirty line written back **after** the device wrote the same line overwrites the device's data.

On a cache-coherent system these calls do almost nothing, but write the driver for the non-coherent case. A device can be marked coherent in the DTS with the `dma-coherent;` property.

### 15.6 Pitfalls

- **Only map memory from `kmalloc` or the page allocator.** Not the stack (with virtually mapped stacks it breaks), not `vmalloc` memory, not module static data.
- **Alignment and size:** the buffer should be cache-line aligned and sized, otherwise an invalidate can destroy a neighbouring variable. `kmalloc` already respects `ARCH_DMA_MINALIGN`.
- **Always check** `dma_mapping_error()`.
- **Unmap on every path**, including error paths, or you leak mappings (and bounce buffers).
- **Do not touch the buffer** while the device owns it.
- **Endianness:** descriptors are read by the device, so use `cpu_to_le32()` if the device is little-endian, as the example does.
- **Barrier before the doorbell** (section 9).
- **Bounce buffers:** if the device cannot address the buffer (a 32-bit device with high memory), the kernel silently copies through a bounce buffer, which is slow.

### 15.7 Related ideas

- **DMA engine framework** (`dmaengine`): for a separate system DMA controller. A driver requests a channel with `dma_request_chan()`, prepares a transaction (`dmaengine_prep_slave_sg`), submits it, and calls `dma_async_issue_pending()`. A device with its own built-in DMA (a bus master like Ethernet or your crypto engine) uses the mapping API directly.
- **Link to your project:** the EIP93 engine works from command and result descriptor rings in memory, with the packet data referenced by DMA addresses. If asked, say you worked with that model: rings in coherent memory, payload buffers mapped per request, and completion by interrupt.

## 16. Locking: spinlock, mutex, semaphore, deadlock, CPU threads vs devices

### 16.1 Why locking is needed

**Definition:** a race condition is a bug where the result depends on the timing of two or more execution contexts that touch the same data. The code that touches the shared data is the **critical section**, and a lock makes sure only one context is inside at a time.

**Sources of concurrency in a driver (name all of them):** another CPU (SMP), kernel preemption, an interrupt handler or softirq on the same CPU, a process sleeping and another running, several user threads calling the same `ioctl`, and **the device itself** writing registers or RAM.

### 16.2 Which lock, when

| Primitive | Waits by | Can sleep while held? | Usable in interrupt context? | Use for |
| --- | --- | --- | --- | --- |
| `spinlock_t` | **Busy-waiting** (spinning) | **No** | Yes (with `irqsave` if the ISR also takes it) | Short critical sections, data shared with an ISR |
| `struct mutex` | **Sleeping** | Yes | **No** | Longer sections, anything that may sleep (I2C, `kmalloc(GFP_KERNEL)`, `copy_to_user`) |
| `struct semaphore` | Sleeping | Yes | `up()` yes, `down()` no | Counting resources, signalling between contexts |
| `rwlock_t`, `rw_semaphore` | Spin or sleep | Depends | Depends | Many readers, rare writers |
| `seqlock_t` | Readers retry | No | Yes | Small data read often, written rarely (time) |
| `atomic_t`, bit operations | Never wait | n/a | Yes | Counters and flags |
| RCU | Readers never wait | Readers: no | Readers: yes | Read-mostly lists |
| `struct completion` | Sleeping | Yes | `complete()` yes | "Wait until this event happens" |

### 16.3 Spinlock details

```c
spinlock_t lock;
unsigned long flags;

spin_lock_init(&lock);
spin_lock_irqsave(&lock, flags);      /* disable local interrupts, save state, take the lock */
/* very short critical section, no sleeping */
spin_unlock_irqrestore(&lock, flags);
```

- **Why `irqsave`:** suppose process context takes the lock, and an interrupt then fires on the **same CPU** and its handler tries to take the same lock. The handler spins forever because the lock holder cannot run until the handler returns. That is a self-deadlock. Disabling local interrupts while holding the lock prevents it.
- **Variants:** `spin_lock` (just the lock, for data never touched from interrupts), `spin_lock_irq` (disable, no save), `spin_lock_irqsave`, `spin_lock_bh` (block softirqs).
- **Never sleep while holding a spinlock.** Another task that wants the lock would spin on its CPU while the holder is switched out. Also never call `copy_to_user`, `mutex_lock` or a blocking I2C call inside.
- On a single-CPU kernel build a spinlock reduces to disabling preemption (and interrupts for the irq variants).

### 16.4 Mutex details

- **Owner rule:** the task that locked it must unlock it. It cannot be recursive (locking twice deadlocks you).
- Process context only. It may sleep, so it cannot be used in an interrupt handler.
- `mutex_lock_interruptible()` lets a signal wake the sleeper (return `-EINTR` or `-ERESTARTSYS`).
- Debug support: lockdep tracks it.

### 16.5 Semaphore in full

**Definition (Dijkstra):** a semaphore is a counter plus a wait queue. `wait` (also `P`, `down`) decrements the counter and blocks if it would go below zero. `signal` (also `V`, `up`, `post`) increments it and wakes a waiter.

- **Binary semaphore:** count is 0 or 1, used like a lock or a flag.
- **Counting semaphore:** count is N, for a pool of N identical resources (N DMA channels, N buffers).

**Kernel API:**

```c
struct semaphore sem;
sema_init(&sem, 1);                  /* initial count */

down(&sem);                          /* may sleep, not interruptible */
if (down_interruptible(&sem))        /* returns non-zero if a signal arrived */
    return -ERESTARTSYS;
if (down_trylock(&sem)) { /* returns 0 if acquired, non-zero if not */ }
up(&sem);                            /* safe from interrupt context */
```

**Three uses:**

1. **Mutual exclusion** (binary, count 1). Today a mutex is preferred for this.
2. **Resource counting** (count N).
3. **Signalling or ordering:** one context waits (`down`) for another to say "done" (`up`). For this, a `completion` is the modern kernel tool.

**Semaphore versus mutex (a frequent question):**

| Point | Mutex | Semaphore |
| --- | --- | --- |
| Purpose | Mutual exclusion only | Exclusion, counting, signalling |
| Ownership | The locker must unlock | Any context can `up` |
| Count | 0 or 1 | 0 to N |
| Priority inheritance | Possible (real-time mutexes) | None, so **priority inversion** can happen |
| Debugging | lockdep, owner tracking | Limited |

**Priority inversion:** a low-priority task holds a lock, a high-priority task waits for it, and a medium-priority task runs and starves the low one. The high task is effectively blocked by the medium one. Fix with priority inheritance (mutex on PREEMPT\_RT, POSIX `PTHREAD_PRIO_INHERIT`).

**Complete example: producer and consumer with a bounded buffer** (user space, POSIX threads; build with `gcc -pthread`).

```c
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>

#define N 5
static int buf[N];
static int in, out;
static sem_t empty;     /* counts free slots, starts at N   */
static sem_t full;      /* counts filled slots, starts at 0 */
static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;   /* protects buf, in, out */

static void *producer(void *arg)
{
    for (int i = 1; i <= 10; i++) {
        sem_wait(&empty);                 /* wait for a free slot, BEFORE taking the mutex */
        pthread_mutex_lock(&m);
        buf[in] = i;
        in = (in + 1) % N;
        pthread_mutex_unlock(&m);
        sem_post(&full);                  /* announce one filled slot */
    }
    return NULL;
}

static void *consumer(void *arg)
{
    for (int i = 1; i <= 10; i++) {
        int v;
        sem_wait(&full);                  /* wait for data */
        pthread_mutex_lock(&m);
        v = buf[out];
        out = (out + 1) % N;
        pthread_mutex_unlock(&m);
        sem_post(&empty);                 /* announce one free slot */
        printf("consumed %d\n", v);
    }
    return NULL;
}

int main(void)
{
    pthread_t p, c;
    sem_init(&empty, 0, N);
    sem_init(&full, 0, 0);
    pthread_create(&p, NULL, producer, NULL);
    pthread_create(&c, NULL, consumer, NULL);
    pthread_join(p, NULL);
    pthread_join(c, NULL);
    sem_destroy(&empty);
    sem_destroy(&full);
    return 0;
}
```

**Explain it:** two counting semaphores do the signalling (slots free, items available), and one mutex protects the indices. **Order matters:** wait on the semaphore first, then take the mutex. If you took the mutex first and then blocked on `sem_wait`, the other thread could never get the mutex to release a slot, and you would deadlock.

### 16.6 Deadlock

**Definition:** two or more contexts each hold a resource and wait for one held by another, so none can proceed.

**Four conditions (all must hold):** mutual exclusion, hold and wait, no preemption (a lock cannot be taken away), circular wait. Break any one and deadlock cannot happen.

**Code that deadlocks (AB-BA):**

```c
pthread_mutex_t A = PTHREAD_MUTEX_INITIALIZER, B = PTHREAD_MUTEX_INITIALIZER;

void *t1(void *x) { pthread_mutex_lock(&A); usleep(1000); pthread_mutex_lock(&B);
                    /* work */ pthread_mutex_unlock(&B); pthread_mutex_unlock(&A); return NULL; }

void *t2(void *x) { pthread_mutex_lock(&B); usleep(1000); pthread_mutex_lock(&A);
                    /* work */ pthread_mutex_unlock(&A); pthread_mutex_unlock(&B); return NULL; }
```

Thread 1 holds A and waits for B. Thread 2 holds B and waits for A. Neither moves.

**Other kernel deadlock patterns:**

- **Recursive lock:** taking the same non-recursive lock twice in one context.
- **ISR and process context sharing a lock without `irqsave`** (section 16.3).
- **Lock held across a call that takes it again** (a callback that calls back into your driver).
- **Waiting for an event that needs the lock you hold.**

**Solving strategies:**

1. **Global lock ordering:** always take locks in the same order everywhere (always A then B). Write the order in a comment. The fixed code swaps `t2` to lock A first.
2. **Fewer and shorter locks:** hold a lock only around the data access. Avoid nesting.
3. **`trylock` with back-off, or timeouts:** `pthread_mutex_trylock`, `pthread_mutex_timedlock`, `mutex_trylock`. If the second lock is busy, release the first and retry.
4. **Do not call out while holding a lock:** no callbacks, no `copy_to_user`, no waiting for hardware with a spinlock held.
5. **Use the right irq variant** for locks shared with interrupt handlers.
6. **Avoid locks:** atomics, per-CPU data, RCU, or a ring buffer with one writer per index.
7. **Detect:** `CONFIG_PROVE_LOCKING` (lockdep) prints "possible circular locking dependency detected" with the chain. The hung-task detector prints "blocked for more than 120 seconds". The soft-lockup detector and NMI watchdog catch spinning CPUs. In user space use `gdb` with `thread apply all bt`, or `valgrind --tool=helgrind` for lock-order errors.

### 16.7 Locking between CPU threads and devices

**Say first:** "A lock only coordinates software contexts that agree to use it. A device is another agent that ignores my mutex, so with a device I need hardware handshakes, ordering and cache management on top of locks."

| Between | Tool | Example |
| --- | --- | --- |
| CPU and CPU (threads, SMP) | Spinlock, mutex, atomics, RCU | Two `ioctl` callers updating driver state |
| Process context and ISR (same CPU) | `spin_lock_irqsave` in process context, plain `spin_lock` in the ISR. Or a threaded IRQ and a mutex. | Ring buffer shared with the handler |
| CPU and device | **Ownership bit** in a descriptor, **doorbell** and **status** registers, memory barriers, DMA cache sync | TX descriptor with an OWN bit, `wmb()`, then `writel()` to the doorbell |
| Two CPUs and one device | A lock around the **whole register sequence**, plus device handshakes | Index and data register pair, or read-modify-write of a control register |

**Specific hazards:**

- **Read-modify-write on a register is not atomic.** `v = readl(r); v |= X; writel(v, r);` can lose an update if another CPU or the device changes the register between the read and write. Protect with a spinlock, or use hardware set and clear registers (W1S, W1C) where they exist.
- **Index and data pairs:** if one register selects an internal address and another reads it, two threads can interleave. Hold a lock across both accesses.
- **Ordering:** write the descriptor, `wmb()`, then ring the doorbell. After reading a status flag, `rmb()`, then read the data it announces. See section 9.
- **Cache:** use the DMA API so the device and CPU see the same data (section 15).
- **Interrupt masking in the device:** mask the device's interrupt source while you process, to avoid re-entry, and unmask when done.
- **Single-writer-per-index rings:** the CPU owns the producer index of a TX ring and the device owns the consumer index. No lock is needed, only ordering.
- **Hardware busy and timeouts:** never spin forever on a status bit. Use `readl_poll_timeout()`, which bounds the wait and returns `-ETIMEDOUT`.
- **`local_irq_disable()` protects only against this CPU's interrupts.** It does not stop another CPU or a device.

### 16.8 Decision shortcut

1. Can the code sleep? If **no** (interrupt context, or already holding a spinlock): spinlock.
2. Is the data shared with an interrupt handler? Use `spin_lock_irqsave`.
3. Is the section long, or does it call something that sleeps? Use a mutex.
4. Counting a resource, or signalling an event? Semaphore or completion.
5. Just a counter or a flag? Atomic operation.

## 17. Boot, U-Boot and bring-up (Q19 to Q24, commands, your customizations)

### 17.1 Bring-up on a new board (Q19): four phases

**Say:** "I split bring-up into four phases: paper, power, first signs of life, then software. I do not touch software until the hardware basics are proven."

1. **Paper:** read the SoC datasheet and reference manual (boot ROM behaviour, boot-mode pins, memory map), the board schematic, the DDR and flash datasheets, the errata, and the vendor reference design. Compare the schematic against the reference design and list every difference.
2. **Power, with no chip stress:**
   - Visual check and a short-circuit test between each rail and ground.
   - Power up from a **current-limited bench supply**. Watch the current.
   - Measure every rail, its **sequencing**, the reset line and power-good with a multimeter and a scope.
3. **First signs of life:**
   - **Clock:** is the crystal oscillating at the right frequency?
   - **Boot straps:** are the boot-mode pins at the right levels at reset release?
   - **Boot media:** is flash reachable, and is it wired in the mode the ROM expects (SPI, number of data lines)? Scope the chip select and clock to see whether the ROM tries to read it.
   - **UART TX:** does anything toggle? Check the voltage level (3.3 V or 1.8 V), pin mux, and the adapter.
   - **JTAG:** can you connect with OpenOCD, halt the core, and read registers? That separates "chip dead" from "nothing to boot".
4. **Software, smallest step first:**
   - Load a tiny program into internal SRAM (blink an LED or print one character).
   - Then DDR initialization, which is the hardest step.
   - Then flash, Ethernet, U-Boot, and finally the kernel with `earlycon`.

**If there is no serial output at all, the usual reasons are:** the boot ROM found no valid image and is waiting in recovery mode, the boot strap is wrong, the clock is missing, the flash is wired in a different mode than the ROM expects, or the chip is damaged.

### 17.2 Prerequisites (Q20): what and why

| Item | Why you need it |
| --- | --- |
| SoC datasheet and technical reference manual | Memory map, boot ROM behaviour, registers, boot-mode straps |
| Schematics and PCB layout | Trace signals, find test points, verify pin mux |
| DDR and flash datasheets | Timing parameters, commands, modes |
| Errata sheet | Known silicon bugs that look like your bug |
| Vendor BSP or reference design | Known-good DDR settings, U-Boot and kernel baseline |
| Bench power supply with current limit | Protects the board on a short |
| Multimeter, oscilloscope or logic analyzer | Rails, clocks, SPI and UART waveforms |
| USB-UART adapter (check voltage level) | Console |
| JTAG probe plus OpenOCD | Halt, inspect and load code without any bootloader |
| SPI flash programmer and SOIC clip (`flashrom`) | Program flash directly, independent of the SoC |
| Cross-toolchain, TFTP server, SAM-BA or vendor flashing tool | Build and deliver images |
| Soldering and rework station | Fix wiring and strap errors |
| The hardware engineer | Always. Bring-up is a joint job. |

### 17.3 Boot flow, power-on to shell (Q21)

**SAMA5D2 (ARM Cortex-A5):**

1. **ROM code** (on-chip, fixed). Reads the boot configuration (the boot configuration register or fuses, which select the media order), then tries each boot medium in that order. For NAND boot it reads a small header that describes the ECC configuration, loads the first-stage bootloader into **internal SRAM**, and jumps to it. If nothing valid is found, it falls back to the **SAM-BA monitor** (over USB or serial) so you can program the board.
2. **First-stage bootloader** (AT91Bootstrap, or U-Boot SPL). Runs from SRAM. Sets up the clocks and PLL, **initializes DDR**, and loads U-Boot proper into DDR.
3. **U-Boot proper.** Runs from DDR. Initializes the console, network and storage, reads its environment, and executes `bootcmd`: loads the `zImage` and DTB from NAND, UBI or TFTP into RAM.
4. **Linux kernel.** `bootz` jumps to it with the DTB address and `bootargs`. The kernel decompresses, parses the DTB, initializes drivers, mounts the root filesystem (UBIFS), and starts `init`, which starts the shell.

**MT7621 (MIPS):** the CPU starts at the reset vector in kseg1 (`0xBFC00000`), which is mapped to the boot SPI-NOR flash. The first code runs **in place from flash**, sets up CPU, caches, clocks and **DDR**, then copies U-Boot into DDR and jumps to it. U-Boot loads the kernel image (and DTB) from flash or TFTP, and starts it with `bootargs`. OpenWrt then mounts the squashfs root and overlay.

**Questions to expect:** where does each stage run from (ROM, SRAM, DDR)? Why is DDR initialized by the first stage and not by the ROM? Why do you need a first stage at all (SRAM is too small for U-Boot, so the ROM loads a small stage that can bring up DDR)?

### 17.4 No serial output: debug in order (Q22)

1. **Power and reset:** rails, sequencing, power-good, reset line (scope).
2. **Clock:** crystal oscillating.
3. **Straps and boot mode:** correct levels at reset.
4. **Is the chip alive?** JTAG connects, or the ROM enumerates over USB in recovery mode (SAM-BA). This is a fast liveness test.
5. **UART path:** scope TX; right voltage level; ground connected; TX and RX not swapped; baud rate; pin mux; the correct UART (some SoCs have a debug UART and others).
6. **Is any code running?** Toggle a GPIO or LED from the first stage, or check flash activity with a scope.
7. **Only then reflash** a known-good bootloader.
8. **Output stops partway** (bootloader prints, kernel silent): `console=` in `bootargs`, `earlycon`, wrong DTB or load address, wrong UART in the DTB.

### 17.5 U-Boot hangs randomly on DDR-heavy work (Q23)

**Suspect, in this order:** DDR timing or configuration (CAS latency, tRFC, tRAS, drive strength, ODT, clock frequency), DDR power quality (VDDQ, VREF noise, decoupling), PCB signal integrity (trace length matching, termination), PLL or clock instability, temperature, and software causes (U-Boot relocating over its own stack or heap, a wrong memory size, cache and MMU misconfiguration).

**Narrow it down:**

1. Run a **memory test** over the whole range: `mtest` in U-Boot, or a pattern test with walking ones and zeros, address-in-address, and random data.
2. **Read the failure pattern:** the same bit always wrong means a stuck or shorted data line. Errors that depend on address mean an address-line problem or wrong size detection (aliasing).
3. **Change one variable:** lower the DDR clock, relax the timings, turn caches off, change temperature or supply voltage. If the failure rate changes, you know the domain.
4. **Measure:** scope VREF and VDDQ under load, and check clock quality. Ask the hardware team for signal integrity or eye-diagram checks.
5. **Compare** with the reference design's DDR settings and with a second board (board-specific points to hardware, board-independent points to software).

### 17.6 All the ways to get a bootloader onto a blank board (Q24)

1. **Vendor ROM recovery mode:** SAM-BA over USB or serial on the SAMA5D2, and the equivalent boot-from-UART or USB mode on other chips. The ROM runs with no flash, and you send a small stage that initializes DDR and then write flash through it.
2. **JTAG or SWD with OpenOCD:** halt the CPU, load a flash stub or the bootloader into RAM, and program the flash. Works even if the ROM finds nothing.
3. **External programmer:** SOIC clip and `flashrom` or a dedicated programmer on the flash's SPI lines, with the SoC held in reset. The method you used on the MT7621 board belongs here. Say it as: "I wrote the image to the flash directly through its SPI lines using another device as the programmer."
4. **Pre-programmed flash:** a chip programmed in a socket and then soldered, or programmed by the supplier.
5. **Chain-loading:** boot a minimal image from SD, USB or network, then flash from there.

### 17.7 U-Boot commands you must know

| Group | Commands |
| --- | --- |
| Help and info | `help`, `version`, `bdinfo` (board info, memory map), `printenv`, `setenv`, `saveenv`, `env default -a` |
| Memory | `md` (display), `mw` (write), `mm` (modify), `cp` (copy), `cmp`, `mtest`, `base`, `crc32`, `md5sum` |
| Network | `setenv ipaddr`, `setenv serverip`, `ping`, `tftpboot <addr> <file>`, `dhcp`, `nfs` |
| SPI NOR | `sf probe`, `sf read`, `sf write`, `sf erase`, `sf update <ram> <offset> <len>` (erase then write) |
| NAND | `nand info`, `nand erase`, `nand write`, `nand read`, `nand bad`, `mtdparts` |
| UBI | `ubi part <mtd>`, `ubi create`, `ubi writevol`, `ubi readvol`, `ubifsmount`, `ubifsload` |
| Storage | `mmc dev`, `mmc read`, `fatload`, `ext4load`, `ls`, `usb start` |
| Boot | `bootm` (uImage or FIT), `bootz` (zImage), `booti` (arm64 Image), `go`, `bootd`, `run <var>`, `source`, `boot`, `reset` |
| Device tree | `fdt addr`, `fdt print`, `fdt set`, `fdt resize` |
| Hardware | `gpio`, `i2c probe`, `i2c md`, `dm tree` |
| Variables | `bootcmd`, `bootargs`, `bootdelay`, `ipaddr`, `serverip`, `loadaddr`, `ethaddr`, `baudrate`, `filesize` (set after each load) |

**Manual flashing sequence (what `firm` automates):**

```
# SPI NOR on a MIPS board
setenv ipaddr 192.168.1.10
setenv serverip 192.168.1.2
tftpboot ${loadaddr} firmware.bin      # image goes to RAM, $filesize is set
sf probe 0
sf update ${loadaddr} 0x0 ${filesize}  # erase and write in one step

# NAND on the SAMA5D2
tftpboot ${loadaddr} firmware.ubi
nand erase 0x200000 0x1000000
nand write ${loadaddr} 0x200000 ${filesize}
```

### 17.8 Your U-Boot customization: the `firm` command (SAMA5D2 and MT7621)

**Say (one breath):** "On both platforms, I added a `firm` command to U-Boot that pulls a firmware image from a TFTP server and flashes it to the boot media in one step. I also set the default IP address, the console, and the boot arguments through menuconfig, so a freshly built U-Boot is ready for production flashing and recovery."

**Why it was useful:** one command replaces five (`tftpboot`, probe, erase, write, verify), so a technician can recover or update a board without knowing U-Boot, and the flow is repeatable and less error-prone.

**How a U-Boot command is added:**

1. Write `cmd/firm.c` with a handler and register it with the `U_BOOT_CMD` macro.
2. Add a Kconfig entry (`config CMD_FIRM`) in `cmd/Kconfig`, and `obj-$(CONFIG_CMD_FIRM) += firm.o` in `cmd/Makefile`.
3. Enable it with `make menuconfig` (or add it to the board defconfig), and rebuild.

```c
#include <command.h>
#include <env.h>
#include <net.h>
#include <vsprintf.h>

static int do_firm(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
    const char *file = (argc > 1) ? argv[1] : "firmware.bin";
    char cmd[128];
    ulong size;

    if (!env_get("ipaddr") || !env_get("serverip")) {
        printf("firm: set ipaddr and serverip first\n");
        return CMD_RET_FAILURE;
    }

    snprintf(cmd, sizeof(cmd), "tftpboot 0x%lx %s", (ulong)CONFIG_SYS_LOAD_ADDR, file);
    if (run_command(cmd, 0))                       /* 1. pull the image into RAM */
        return CMD_RET_FAILURE;
    size = env_get_hex("filesize", 0);
    if (!size)
        return CMD_RET_FAILURE;

    /* 2. (optional) verify size, checksum or signature here, before touching flash */

    snprintf(cmd, sizeof(cmd), "sf probe 0; sf update 0x%lx 0x%x 0x%lx",   /* NOR; use nand erase/write on NAND */
             (ulong)CONFIG_SYS_LOAD_ADDR, FIRM_FLASH_OFFSET, size);
    if (run_command(cmd, 0))                       /* 3. erase and write */
        return CMD_RET_FAILURE;

    printf("firm: %lu bytes written\n", size);
    return CMD_RET_SUCCESS;
}

U_BOOT_CMD(firm, 2, 0, do_firm,
           "download firmware over TFTP and flash it",
           "[filename] - fetch from serverip and write to the boot media");
```

**Menuconfig and Kconfig settings (name these):**

| Setting | Meaning |
| --- | --- |
| `CONFIG_IPADDR`, `CONFIG_SERVERIP`, `CONFIG_NETMASK` | Default network settings, so TFTP works without typing them |
| `CONFIG_BOOTARGS` | Kernel command line: console device and baud, root filesystem, MTD or UBI layout |
| `CONFIG_BOOTCOMMAND` | Command run automatically at boot |
| `CONFIG_BAUDRATE`, `CONFIG_BOOTDELAY` | Console speed, autoboot delay |
| `CONFIG_ENV_IS_IN_*` | Where the environment lives (SPI flash, NAND, UBI) |
| Console selection | Which UART is the console. Also `stdout-path` in the DTS `chosen` node. |
| Command options | `CONFIG_CMD_TFTPBOOT`, `CONFIG_CMD_SF`, `CONFIG_CMD_NAND`, `CONFIG_CMD_UBI` |

**Platform differences to speak about:**

| Point | SAMA5D2 | MT7621 |
| --- | --- | --- |
| Boot media | NAND (through the NAND controller with PMECC error correction), or SPI-NAND | SPI-NOR |
| Flash commands used by `firm` | `nand erase`, `nand write`, or UBI commands | `sf probe`, `sf update` |
| RAM load address | Inside DDR at `0x20000000` and above | Inside DDR, in the kseg0 window |
| Root filesystem in `bootargs` | UBIFS: `ubi.mtd=...  root=ubi0:rootfs rootfstype=ubifs` | SquashFS plus overlay (OpenWrt style) |
| Image format | `zImage` and DTB | uImage or FIT image |

Adjust the table cells to match exactly what you built. If asked something you did not do (for example secure boot on these two), say so and describe how you would do it.

## 18. Debugging in depth

### 18.1 "How does a GDB breakpoint stop the program?" (the question you were asked)

**Model answer (speak this):**

> "When I set a breakpoint, GDB does not stop the CPU by itself. It reads the instruction at that address and saves it, then overwrites it with a special **trap instruction** that raises an exception. On x86 that is `int3`, a single byte, `0xCC`. On ARM it is a `BKPT` instruction (or an undefined-instruction encoding the kernel recognizes), and on MIPS it is the `break` instruction. Then it lets the program run.
>
> When the CPU reaches that address it executes the trap, which raises a synchronous exception. The kernel's exception handler sees it came from a traced process and sends it a `SIGTRAP`. Because the process is being traced through `ptrace`, it stops, and the kernel notifies GDB, which was waiting in `waitpid`. GDB then reads the registers and memory through `ptrace` and shows me the stop.
>
> When I continue, GDB cannot just run on, because the trap instruction is still there. So it puts the **original instruction back**, backs up the program counter if needed (on x86 the PC is one byte past the `int3`), **single-steps** one instruction, **re-inserts the breakpoint**, and resumes."

**Fill-in details if they probe:**

| Question | Answer |
| --- | --- |
| Which system call does GDB use? | `ptrace`: `PTRACE_ATTACH` or `PTRACE_TRACEME`, `PTRACE_POKETEXT` (write the trap instruction), `PTRACE_PEEKTEXT`, `PTRACE_GETREGS` and `SETREGS`, `PTRACE_SINGLESTEP`, `PTRACE_CONT`. |
| Why is `int3` one byte on x86? | So it can overwrite the first byte of any instruction without damaging the next one. |
| Does it modify the file on disk? | No. Only the process's in-memory copy of the code page. The kernel uses copy-on-write so other processes sharing the page are not affected. |
| How does single-step work? | x86: the trap flag in EFLAGS makes the CPU trap after every instruction. ARM: debug hardware or an emulated step with a temporary breakpoint at the next instruction. |
| Why can't it work in flash? | Flash or ROM cannot be overwritten from the debugger. Use a **hardware breakpoint**. |

**Hardware breakpoints and watchpoints:**

- The CPU's debug unit has a few **comparator registers** (x86 `DR0` to `DR3`, ARM CoreSight breakpoint and watchpoint registers). You load an address, and the CPU halts or raises a debug exception when an instruction fetch (breakpoint) or a data access (watchpoint) matches. No code is modified.
- **Limits:** only a few (often 2 to 6). Use `hbreak` for a hardware breakpoint and `watch var` for a data watchpoint. If no hardware watchpoint is available, GDB falls back to single-stepping, which is very slow.
- **Use cases:** code in flash or ROM, early boot, and catching "who corrupted this variable".

### 18.2 User-space debugging on a target

- Build with `-g` and `-O0` (or `-Og`). Optimization reorders and removes code, so lines and variables do not match.
- **Remote debugging:** on the target run `gdbserver :2345 ./app`. On the host run `gdb-multiarch ./app`, then `target remote <ip>:2345`. Keep the unstripped binary on the host and the stripped one on the target. Set `set sysroot` so GDB finds the target's libraries.
- **Core dumps:** `ulimit -c unlimited`, then `gdb ./app core` and `bt` to see where it crashed. `bt full` adds local variables.
- Handy GDB commands: `break file.c:42`, `tbreak`, `condition 1 i==5`, `watch`, `info registers`, `x/16xw &buf`, `bt`, `frame 2`, `info locals`, `thread apply all bt`, `finish`, `until`, `display`.
- Other tools: `strace` (system calls), `ltrace` (library calls), `valgrind` (memory errors, `helgrind` for lock order), `AddressSanitizer`, `perf`.

### 18.3 Kernel and driver debugging

| Technique | What it gives you | Notes |
| --- | --- | --- |
| `printk`, `dev_dbg`, `pr_debug` | Messages in `dmesg` | Control with the console log level. Use **dynamic debug** to turn `dev_dbg` on at runtime: `echo 'file my_drv.c +p' > /sys/kernel/debug/dynamic_debug/control`. |
| Oops analysis | The exact faulting line | See 18.4. |
| `ftrace` (`/sys/kernel/tracing`) | Function calls, call graphs, event traces, interrupt and preemption latency (`irqsoff`) | `trace-cmd` is the friendly front end. |
| `kprobes` | A dynamic breakpoint inside the kernel that runs your handler | Works like GDB: the kernel replaces an instruction with a breakpoint, runs the handler, single-steps the original instruction out of line, and continues. No rebuild needed. |
| `kgdb` | GDB against the running kernel over serial | The whole kernel stops at a breakpoint. Enter with `echo g > /proc/sysrq-trigger`, then `target remote /dev/ttyUSB0` from the host. |
| JTAG with OpenOCD and GDB | Halts the CPU, hardware breakpoints, works before the kernel runs | Best for early boot, U-Boot, and hangs with no console. |
| Magic SysRq | `t` task states, `w` blocked tasks, `l` backtrace of all CPUs, `m` memory | `echo w > /proc/sysrq-trigger`. Great for hangs. |
| `/proc` and `/sys` | `/proc/interrupts`, `/proc/iomem`, `/proc/crypto`, `/proc/slabinfo`, `/sys/kernel/debug/gpio`, `/sys/class/...` | First stop for "is the device registered". |
| `devmem` or `devmem2` | Read and write a physical register from user space | Quick check that a register behaves as the datasheet says. |
| Hardware tools | Oscilloscope, logic analyzer (SPI, I2C, UART decode), multimeter | Settles "is it software or hardware". |
| Kernel debug options | `KASAN` (memory errors), `kmemleak`, `KCSAN` (data races), `lockdep` (locking errors), `slub_debug`, `DEBUG_ATOMIC_SLEEP` | Turn them on in a debug build. |
| `pstore` or `ramoops` | Keeps the panic log across a reboot | Useful for field failures with no console. |

### 18.4 Reading a kernel Oops (Q33)

**Definition:** an Oops is the kernel's report of an exception in kernel code, such as a bad pointer. It prints the CPU state and kills the offending task. A **panic** is fatal: the system halts or reboots (`panic=` boot option).

**Parts of the log (read in this order):**

1. **The reason line:** for example `Unable to handle kernel NULL pointer dereference at virtual address 00000010`. This tells you the type of fault and the bad address. A small address like `0x10` means a NULL pointer plus a structure offset.
2. **Where:** `PC is at my_func+0x24/0x80 [my_mod]` on ARM, or `epc` on MIPS. This is the faulting address as symbol plus offset and function size. `LR` or `ra` is the caller.
3. **Registers:** which register held the bad pointer.
4. **Call trace:** the chain of calls that led here.
5. **Taint flags and modules list:** whether an out-of-tree module was loaded.

**Turn the address into a source line:**

```
addr2line -e vmlinux -f -i 0x<address>             # built-in code
gdb vmlinux  ->  list *(my_func+0x24)              # exact line
objdump -dS my_mod.ko | less                       # source mixed with disassembly, for a module
scripts/decode_stacktrace.sh vmlinux < oops.txt    # decode a whole trace
```

For a module you need `CONFIG_DEBUG_INFO`, and the offset is relative to the module's load address (see `/sys/module/<name>/sections/.text`).

**Common causes to recognise:**

- NULL pointer dereference: missing check, or private data not set in `probe`.
- Use after free: a callback or timer still running after `remove`.
- `scheduling while atomic` or `sleeping function called from invalid context`: a sleeping call in an interrupt or under a spinlock.
- Stack overflow: a large local array in a driver.
- Bad `container_of`: wrong member, as in your EIP93 bug.

### 18.5 A general method (the answer when they say "how do you debug?")

1. **Reproduce** reliably, and write down the exact steps.
2. **Observe, do not guess:** logs, `/proc`, `/sys`, the register values.
3. **Localize with bisection:** hardware or software? Driver or application? Which commit (`git bisect`)? Which half of the code path?
4. **Form a hypothesis**, then test it with one experiment that can prove it wrong.
5. **Pick the lightest tool that works:** `printk`, then ftrace and kprobes, then GDB or JTAG.
6. **Fix, then verify** the original reproduction, and add a test or a log message so it is caught next time.

**Tie to your own work:** "On the EIP93, the algorithms registered but IPsec failed with `-EINVAL`. The kernel's crypto self-tests were disabled by default in OpenWrt. Turning them on made the failing call visible, which let me narrow the bug to the exact function. That is the same approach: make the system tell you where it fails, instead of guessing."

## 19. Project material: EIP93 hardware crypto driver (Q1, Q35, Q36)

This is your flagship project. Know it cold, and keep the numbers exactly as on your resume. Where a technical cause below is marked "check", confirm it against your own patch before the interview, because the panel will ask about exact lines.

### 19.1 The 90-second pitch

> "Our MT7621A router has a hardware crypto engine, the Inside Secure EIP93. In software, IPsec on this 880 MHz MIPS core gave only about 37 Mbit/s, so I worked on enabling the engine through the Linux kernel crypto API.
>
> OpenWrt had a backported driver. The algorithms registered, but installing an IPsec security association failed with `-EINVAL` for the AEAD algorithms. OpenWrt disables the kernel crypto self-tests for boot speed, so I enabled them, and they showed exactly which call failed.
>
> I found two defects. One was a `container_of` path error in `mtk_aead_setkey` that returned `-EINVAL`. The other was a wrong `CRYPTO_ALG_ASYNC` mask in `eip93_hmac_setkey` that returned `-ENOENT`. Rather than carry patches on a vendor backport, I replaced it with the mainline Linux 6.15 `inside-secure/eip93` driver and fixed the issues on top. After that, AES-CBC, AES-CTR and HMAC-SHA1 registered and passed the self-tests, and a real IPsec tunnel used the hardware.
>
> With iperf3, throughput went from about 37 Mbit/s in software to about 155 Mbit/s with AES-CBC plus HMAC-SHA1 and about 228 Mbit/s with AES-CTR plus HMAC-SHA1, a 4 to 6 times improvement."

### 19.2 Background you must be able to explain

- **What the EIP93 is:** a security accelerator block inside the SoC. It does AES, DES and 3DES encryption and MD5, SHA-1 and SHA-2 hashing and HMAC in hardware. It works from **descriptor rings in memory** and **DMA**, and raises an **interrupt** when a request finishes.
- **Why offload:** a 880 MHz MIPS core spends most of its time in AES and SHA when encrypting packets. Hardware frees the CPU for routing and applications.
- **Where it fits:** applications and strongSwan configure IPsec, the kernel's XFRM layer builds ESP packets and calls the **kernel crypto API**, and the driver implements that API for the hardware.

### 19.3 The kernel crypto API model (Q35)

| Concept | Meaning |
| --- | --- |
| Algorithm types | `skcipher` (a cipher such as `cbc(aes)`), `ahash` (a hash such as `hmac(sha1)`), `aead` (encrypt and authenticate together, such as `authenc(hmac(sha1),cbc(aes))`) |
| Names | `cra_name` is the generic name ("cbc(aes)"). `cra_driver_name` is the implementation (for example "cbc-aes-eip93"). |
| Priority | `cra_priority`. When several implementations share a `cra_name`, the highest priority is chosen. A hardware driver sets a high value (around 300) so it wins over the software one (100). |
| Async flag | `CRYPTO_ALG_ASYNC` means the call returns `-EINPROGRESS` and the result arrives later through a callback. |
| Registration | `crypto_register_skcipher`, `crypto_register_ahash`, `crypto_register_aead` |
| Lookup | `crypto_alloc_aead(name, type, mask)` |

**Template trick used by drivers:** one template structure holds the algorithm, and the driver finds its template from the transform with `container_of`.

**What `container_of` does:** given a pointer to a member, it computes the address of the whole structure by subtracting the member's offset. A driver uses it to get from the kernel's generic `struct crypto_alg` (or `aead_alg`) back to its own template. If you name the **wrong member or the wrong union arm** in the macro (for example the skcipher arm for an AEAD algorithm), the subtraction uses the wrong offset, the result is a garbage template pointer, and the flags or fields read from it are wrong. The driver then rejects the key or the request, which showed up as `-EINVAL` from `mtk_aead_setkey`. *(Check against your patch: say exactly which member you corrected.)*

**Why the wrong `CRYPTO_ALG_ASYNC` mask gave `-ENOENT`:**

- `crypto_alloc_*(name, type, mask)` matches an algorithm only if `(cra_flags ^ type) & mask == 0`. The bits set in `mask` must be **equal** to the same bits in `type`.
- If a driver passes `CRYPTO_ALG_ASYNC` as the **mask** with `type` 0, it asks for **synchronous only** implementations.
- This driver registers **only async** algorithms, so nothing matches, and the lookup returns `-ENOENT` (no such algorithm). The fix is to pass the correct type and mask so the async implementation is allowed. *(Say precisely which call and which argument you changed.)*

### 19.4 The async request flow (say it in order)

1. IPsec (XFRM) calls `crypto_aead_encrypt(req)`.
2. The driver builds a **command descriptor** with the key and state record, **maps** the source and destination buffers for DMA (`dma_map_sg`), and puts the descriptor in the **command ring**.
3. It writes a register to tell the engine, and returns `-EINPROGRESS`, so the CPU is free.
4. The engine reads the descriptor, runs AES and HMAC, and writes results to the **result ring**.
5. The engine raises an **interrupt**. The handler acknowledges it and defers work to a bottom half.
6. The bottom half unmaps the buffers, checks the result, and calls the request's completion callback (`aead_request_complete`), which lets the network stack continue.
7. If the ring is full, the driver returns `-EBUSY` (backlog) or the request waits. Handling this properly matters for throughput (see 19.6).

This is why the driver is **async only**: the hardware cannot finish inside the calling function.

### 19.5 How you debugged it (Q1)

1. **Symptom:** algorithms listed in `/proc/crypto`, but installing the IPsec SA failed with `-EINVAL` from netlink, for AEAD algorithms.
2. **Enabled the crypto self-tests:** OpenWrt turns them off to save boot time (`CONFIG_CRYPTO_MANAGER_DISABLE_TESTS`). With tests on, registration itself failed, and the log named the failing call.
3. **Isolated:** registered only the cipher algorithms, which worked, but throughput over IPsec was not as expected, so the problem was deeper than one function.
4. **Looked at upstream:** checked the OpenWrt forum (nothing), then the kernel history for the driver, and found it had been reworked in mainline.
5. **Replaced the driver** with the 6.15 version. It did not probe at first, because the `compatible` string had changed, so I updated the DTS node.
6. **Self-tests then caught the remaining AEAD failure**, which led to the mask bug.
7. **Verified:** self-tests passed, a real SA was installed, and traffic flowed. I confirmed the hardware was used by checking `/proc/crypto` (driver name and priority) and `/proc/interrupts` (counts rising during iperf3).

### 19.6 Numbers and the bottleneck (Q36)

| Case | Throughput |
| --- | --- |
| Software crypto baseline | about 37 Mbit/s |
| EIP93, AES-128-CBC with HMAC-SHA1 | about 155 Mbit/s (4 times) |
| EIP93, AES-128-CTR with HMAC-SHA1 | about 228 Mbit/s (6 times) |
| AES-128-GCM | about 58 Mbit/s. Likely not offloaded by this engine, so it ran in software. *(Check `/proc/crypto` for the driver name.)* |

**Why two numbers (155 and 228)?** They are different cipher modes. CBC encryption is chained: each block depends on the previous ciphertext, and ESP must pad to the block size. CTR is a stream mode with no chaining dependency and no padding, so it is cheaper per packet and better suited to a pipelined engine. Say that plainly, and add: "I measured it, and I would validate the cause with a per-mode comparison at the same packet size."

**Where is the bottleneck?** Even with the crypto in hardware, the CPU still does everything else per packet: the IP and ESP processing, copying, DMA mapping and cache maintenance, descriptor setup, interrupts, and iperf3 itself in user space. On a small MIPS core at this speed, **per-packet overhead** limits throughput, not the AES speed. The retransmits I saw suggest the path is not clean (queue full or drops).

**How to improve it (name three or four):**

- **Batch and pipeline:** keep several requests in flight, and use deeper rings so the engine is never idle waiting for the CPU.
- **Interrupt coalescing or polling:** reduce the interrupt rate, as NAPI does for network drivers.
- **Handle ring-full properly:** use the crypto API backlog so requests queue instead of dropping, which also cuts retransmits.
- **IRQ affinity:** put the crypto interrupt on a different core than the network interrupts. MT7621 has multiple threads.
- **Reduce copies and mapping cost:** use scatter-gather rather than linearizing, and avoid extra cache flushes.
- **Use larger MTU or GSO** where the network allows it, to cut per-packet work.
- **Profile first** with `perf` or `top` to see whether the CPU is saturated.

### 19.7 Follow-up questions and honest answers

- *Why did you replace the whole driver instead of patching the backport?* The backport had more than one defect and was out of step with upstream. Moving to the maintained mainline driver means fewer private patches, easier future upgrades, and a path to upstream my fixes.
- *What did you test?* Self-tests, a real IPsec SA with strongSwan, iperf3 throughput against the software baseline, and a check that the hardware path was actually used.
- *What is still open?* Retransmits on the test path, and GCM not accelerated. I plan to submit the work as an OpenWrt patch.
- *What would you do differently?* Turn on the self-tests on day one, and add a throughput regression test to the build.

## 20. Project material: dying gasp / power-fail interrupt (Q37)

### 20.0 Be accurate about what you validated (read first)

Your resume says "in progress" and ends with "validation of interrupt delivery on supply loss". A 20-year engineer will ask: "On what hardware did you validate it, and how long did the supply last?"

- If you proved it on a real hold-up circuit with a real supply drop, say so with the measured numbers.
- If the hold-up circuit is still a proof of concept or not yet on your board, say exactly that: "The driver and interrupt path are implemented and tested with a simulated or bench-driven signal. The hold-up circuit is being finalized with the hardware team." Reword the resume line to match.
- Honest and precise beats impressive and wrong. They will respect "here is what is done, here is what is pending".

### 20.1 Definitions

- **Dying gasp:** a last-moment notification sent by a device when it detects its power is failing, so the operator can tell "power lost" from "link or device fault". The name comes from DSL and telecom equipment.
- **Power-fail detection:** a hardware comparator or voltage supervisor watches the **input** voltage, upstream of the regulators. When it drops below a threshold, it drives a signal to a GPIO on the SoC.
- **Hold-up:** a capacitor (or supercapacitor) stores enough energy to keep the board running for a short time after the input disappears. That time is your **window** to react.

### 20.2 Architecture (draw this)

1. DC input, then a bulk capacitor for hold-up, then the regulators that make the SoC rails.
2. A **voltage supervisor or comparator** watches the input before the regulators and has hysteresis to avoid chatter.
3. Its output goes to an SoC **GPIO pin** configured as an interrupt input.
4. The **kernel driver** takes a GPIO interrupt on the falling edge (or active level), does the minimum in the handler, and wakes a thread.
5. A **user-space daemon** (for example the one that sends SMS or a network alert) is told through the device node, and sends the notification.

### 20.3 How much time do you have? (the question to expect)

The window is set by the stored energy and the load:

```latex
E = \tfrac{1}{2} C \left(V_{start}^{2} - V_{min}^{2}\right), \qquad t_{hold} = \frac{E}{P_{load}}
```

**Illustrative example (use your own numbers):** C = 1000 µF, input falls from 12 V to the regulator's minimum of 8 V. E = 0.5 × 0.001 × (144 − 64) = 0.04 J. At a 4 W load, t = 0.04 / 4 = **10 ms**.

**What this means for the design:**

- The window is typically **milliseconds to tens of milliseconds** with a capacitor, so the interrupt must be handled quickly, and the response must be short and prepared in advance.
- Detection latency (comparator plus interrupt entry) is **microseconds**, which is small against the window. The slow part is the notification itself.
- A cellular SMS takes far longer than a typical hold-up window if it needs registration and several AT commands. Options: keep the modem already registered and the message pre-built, send the minimum AT sequence, **cut other loads** (LEDs, Ethernet PHYs) to stretch the window, give the modem its own hold-up, or use a bigger capacitor or supercapacitor or a battery.
- **Measure it:** scope the input rail and the power-fail GPIO, and toggle a spare GPIO at handler entry to measure interrupt latency. Report the real numbers.

### 20.4 What to do and not do in the handler

**Do (fast, atomic):**

- Confirm the event (read the pin level) and take a timestamp.
- Set a flag, then wake a thread or a waiting reader.
- Reduce load if you can (turn off a non-essential output).
- Use a threaded IRQ, or a very short hard handler that wakes a high-priority thread. Threaded IRQ threads run at real-time priority by default.
- On an AIC platform such as the SAMA5D2, give the interrupt the **highest priority** in the DTS (the third cell).

**Do not:**

- **Sleep** (`mutex_lock`, `msleep`, blocking I2C or AT command I/O) in the hard handler.
- **Write to flash** (NOR or NAND erase and write take milliseconds, and a write cut by power loss can corrupt the filesystem).
- Print on a slow serial console (a long `printk` eats the window).
- Loop waiting on hardware without a timeout.
- Take locks that a sleeping path may hold.

**Glitches:** a brownout can dip and recover. Use comparator hysteresis, a short confirmation read, and handle "power restored" (the rising edge) by cancelling the pending action. Decide in advance whether you trigger on every dip.

### 20.5 Device tree and driver skeleton

```dts
power-fail {
    compatible = "vendor,power-fail";
    pwrfail-gpios = <&gpio0 7 GPIO_ACTIVE_LOW>;     /* supervisor output, low when power is failing */
};
```

```c
struct pf {
    struct gpio_desc *gpio;
    wait_queue_head_t wq;
    atomic_t fired;
    ktime_t ts;
    struct miscdevice misc;
};

static irqreturn_t pf_irq(int irq, void *data)          /* hard handler: very short */
{
    struct pf *p = data;

    p->ts = ktime_get();
    atomic_set(&p->fired, 1);
    wake_up_interruptible(&p->wq);                     /* wake readers and pollers */
    return IRQ_WAKE_THREAD;                            /* optional deferred work */
}

static irqreturn_t pf_thread(int irq, void *data)       /* thread: may sleep */
{
    struct pf *p = data;

    kobject_uevent(&p->misc.this_device->kobj, KOBJ_CHANGE);   /* tell user space */
    return IRQ_HANDLED;
}

static __poll_t pf_poll(struct file *f, poll_table *wait)
{
    struct pf *p = f->private_data;

    poll_wait(f, &p->wq, wait);
    return atomic_read(&p->fired) ? (EPOLLIN | EPOLLRDNORM) : 0;
}

static int pf_probe(struct platform_device *pdev)
{
    struct pf *p = devm_kzalloc(&pdev->dev, sizeof(*p), GFP_KERNEL);
    int irq, ret;

    if (!p) return -ENOMEM;
    init_waitqueue_head(&p->wq);

    p->gpio = devm_gpiod_get(&pdev->dev, "pwrfail", GPIOD_IN);
    if (IS_ERR(p->gpio)) return PTR_ERR(p->gpio);
    irq = gpiod_to_irq(p->gpio);
    if (irq < 0) return irq;

    ret = devm_request_threaded_irq(&pdev->dev, irq, pf_irq, pf_thread,
                                    IRQF_TRIGGER_FALLING | IRQF_ONESHOT, "pwrfail", p);
    /* register the misc device with .poll = pf_poll, then platform_set_drvdata */
    return ret;
}
```

**Sequence to say:** "The edge raises an interrupt through the GPIO controller and the interrupt controller. The hard handler timestamps and wakes the waiters in microseconds. A thread or the user-space daemon does the slow part, sending the notification."

### 20.6 Long-press factory reset (same area)

- **Simple approach:** use the `gpio-keys` driver with `linux,code` for the button, and let user space (OpenWrt's button handler) measure how long it is held.
- **In-driver approach:** on the **press edge**, start a delayed work for N seconds. On the **release edge**, cancel it. If the work runs, the button was held long enough: trigger the reset (for example by notifying user space to run the factory reset).
- **Debounce:** mechanical contacts bounce for a few milliseconds. Use `debounce-interval` in `gpio-keys` or a timer.
- Use both edges (`IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING`) and check the pin level to know which edge it was.

### 20.7 How to test without the final hardware

- **`gpio-sim`** (configfs) or **`gpio-mockup`** simulates GPIO lines, so you can toggle a line from user space and exercise the whole interrupt path, handler and daemon included.
- **Bench supply:** ramp the input down and watch the supervisor output and your GPIO on a scope.
- **Latency test:** toggle a spare output at handler entry, and measure the time from the input edge on the scope.
- **Check** `/proc/interrupts` for the counter, and that `poll()` wakes the daemon.

### 20.8 Questions to expect

- *Level or edge?* Edge (falling) is simple, but a level trigger with a mask in the handler avoids missing a fast pulse. Say which you chose and why.
- *Why a threaded IRQ?* The hard handler stays tiny, and the notification path can sleep.
- *Why not send the SMS directly in the interrupt?* It needs blocking serial I/O and takes far longer than a hard handler may run.
- *What if the power comes back?* Handle the rising edge, cancel the pending notification, and re-arm.

## 21. Project material: PCA9553 and I2C GPIO expander, SAMA5D2 NAND and UBIFS, NOR vs NAND, 5G modules (Q38 to Q41)

### 21.1 PCA9553 and the I2C GPIO expander for LEDs (Q40)

**First, know which chip you used, and say it precisely.** Two families are often mixed up:

| Chip family | What it is | Linux driver |
| --- | --- | --- |
| **PCA9553** (also PCA9550, 51, 52, 54, 55 LED drivers) | I2C LED driver with 4 outputs. Each pin can be off, on, or blinking at one of two programmable rates, or it can be used as a plain input or output. | `drivers/leds/leds-pca955x.c` (`nxp,pca9553`) |
| **PCA9555, PCA9534, PCA9538** and similar | I2C general-purpose I/O expander | `drivers/gpio/gpio-pca953x.c` (`nxp,pca9555`) |

**PCA9553 key facts to say:**

- 4-bit I2C-bus LED driver, two independent blink generators (a prescaler and a duty-cycle register each), a fixed 7-bit I2C address that depends on the variant (check the datasheet: it is `0x62` or `0x63`).
- A selection register sets each pin's mode: off (high impedance), on (driven low, so an LED to the supply lights), blink on generator 0, or blink on generator 1. An input register reads the pin levels.
- Outputs are open-drain style, so LEDs are usually **active low**, which is why the DTS flags matter.

**Device tree for the LED driver:**

```dts
&i2c0 {
    led-controller@62 {
        compatible = "nxp,pca9553";
        reg = <0x62>;
        #address-cells = <1>;
        #size-cells = <0>;

        led@0 { reg = <0>; label = "router:green:wan"; default-state = "off"; };
        led@1 { reg = <1>; label = "router:green:vpn"; };
    };
};
```

**Device tree if it is a true GPIO expander, with LEDs on top:**

```dts
exp: gpio@20 {
    compatible = "nxp,pca9555";
    reg = <0x20>;
    gpio-controller;
    #gpio-cells = <2>;
};

leds {
    compatible = "gpio-leds";
    led-wan  { label = "router:green:wan"; gpios = <&gpio0 5 GPIO_ACTIVE_LOW>; };   /* SoC pin */
    led-lte  { label = "router:green:lte"; gpios = <&exp 3 GPIO_ACTIVE_LOW>; };    /* expander pin */
    led-vpn  { label = "router:green:vpn"; gpios = <&exp 4 GPIO_ACTIVE_LOW>; linux,default-trigger = "heartbeat"; };
};
```

**How to describe your project:** "The SoC did not have enough GPIOs for all the LEDs, so I added an I2C GPIO expander. I described its pins in the device tree and mapped LEDs on both the SoC GPIOs and the expander pins into the kernel LED subsystem, so they can be driven through the standard sysfs interface and LED triggers. I verified every line-to-LED mapping against the schematic and corrected pin assignments together with the hardware team."

**Why expander GPIOs cannot be used from atomic context (Q40):**

- Every read or write is an **I2C transaction**. The I2C core waits for the transfer to complete, which **sleeps** (it waits on an interrupt or a completion). Sleeping is forbidden in interrupt context or while holding a spinlock.
- The driver marks the chip `gpio_chip.can_sleep = true`.
- For such chips you must call `gpiod_set_value_cansleep()` and `gpiod_get_value_cansleep()` from **process context**. Calling the plain `gpiod_set_value()` on one triggers a warning.
- For SoC-native memory-mapped GPIOs, the register access is quick and never sleeps, so the plain calls are fine.
- **LED subsystem consequence:** LED triggers (heartbeat, netdev) fire from timers and softirqs, which are atomic. So the LED core and `gpio-leds` defer the actual write for a sleeping chip to a **workqueue**. In an LED driver you provide `brightness_set_blocking` (may sleep) rather than `brightness_set` (must not sleep).
- **Interrupts from an expander:** its INT pin goes to an SoC GPIO, and the handler must be a **threaded IRQ** because it must read the expander over I2C.

**How you verify (say these):** `i2cdetect -y 0` (is the address ACKed?), `ls /sys/bus/i2c/devices` (did the driver bind?), `echo 1 > /sys/class/leds/<name>/brightness`, `echo heartbeat > /sys/class/leds/<name>/trigger`, `cat /sys/kernel/debug/gpio`, `gpioinfo`.

**If an LED does not light:** wrong polarity (active low), wrong pin number (schematic), I2C address wrong or pull-ups missing on SDA and SCL, the node is `status = "disabled"`, the driver is not bound, or another driver already owns the pin.

**I2C basics (a 20-year engineer may ask):** two wires, SDA and SCL, both open-drain with pull-up resistors. A master starts a transfer with a START condition, sends a 7-bit address plus a read/write bit, the slave pulls SDA low to ACK, then data bytes follow, each ACKed, then STOP. Speeds are 100 kHz, 400 kHz and above. In Linux a client driver uses `i2c_transfer()` or `regmap`, and matches through `of_match_table` or `i2c_device_id`.

### 21.2 SAMA5D2 NAND, UBI and UBIFS (Q38)

**Layers (draw this):** NAND chip, then MTD (raw flash access), then **UBI** (volume management, wear leveling, bad-block handling), then **UBIFS** (the filesystem on a UBI volume).

**Geometry words:**

- **Page:** the smallest unit you can read or program (for example 2048 bytes of data plus a spare area, the OOB, for ECC and markers).
- **PEB (physical eraseblock):** the smallest unit you can erase (for example 128 KiB, which is 64 pages).
- **LEB (logical eraseblock):** what UBI exposes to the filesystem. UBI stores two headers at the start of each PEB (an erase-counter header and a volume-ID header), so **LEB size = PEB size minus the space for those headers**. For 128 KiB PEBs and 2 KiB pages, the LEB is 126976 bytes (126 KiB).

**Why the LEB and PEB sizes must match the NAND (Q38):** the filesystem image is laid out in LEBs. If the image uses the wrong LEB size or minimum I/O size, the volume does not fit the real eraseblocks, UBI fails to attach ("bad VID header offset" style errors), UBIFS cannot mount, or space is wasted, and misaligned writes can fail or corrupt data.

```
mkfs.ubifs -r rootfs/ -m 2048 -e 126976 -c 2048 -o rootfs.ubifs     # -m min I/O (page), -e LEB size, -c max LEBs
ubinize -o rootfs.ubi -m 2048 -p 128KiB -s 2048 ubinize.cfg          # -p PEB size, -s sub-page size
```

**Why UBI and UBIFS, not JFFS2 or ext4, on raw NAND:**

| Filesystem | Problem on raw NAND |
| --- | --- |
| ext4 (on `mtdblock`) | Assumes a reliable block device with random rewrites. NAND must be erased before it is written, has bad blocks, and wears out. No wear leveling, so frequently written blocks die early. |
| JFFS2 | Works on raw flash, but scans the whole device at mount, so mount time and RAM use grow with size. Poor scaling above a few tens of MB. |
| **UBIFS on UBI** | UBI does wear leveling across the whole device and handles bad blocks. UBIFS keeps its index on flash and uses a journal, so mounts quickly and scales to large NAND. It supports write-back caching and compression. It needs more RAM and a minimum size. |

**Bad blocks:** NAND blocks can be bad from the factory (marked in the spare area) or become bad through wear (a failed erase or program). The kernel and U-Boot keep a bad-block table, and they skip those blocks. `nand erase` skips known bad blocks, but a "scrub" erases markers and destroys that information, so never use it on production parts. UBI reserves a small percentage of PEBs to replace bad ones.

**ECC (error-correcting code):** NAND cells flip bits as they age and under read and program disturb. The controller computes a code per data chunk (512 or 1024 bytes) and stores it in the OOB. On reads it corrects up to a number of bits per chunk and reports uncorrectable ones. The SAMA5D2 has a hardware engine, **PMECC**, which uses BCH codes. The required strength comes from the NAND datasheet, and the DTS carries it. **The ROM code, the bootloader and the kernel must all use the same ECC settings and OOB layout**, otherwise reads fail or return corrupted data. That is why the ROM expects a small header describing the ECC configuration for the first-stage image.

### 21.3 NOR vs NAND, and how the kernel learns a SPI-NOR part (Q39)

| Point | NOR | NAND |
| --- | --- | --- |
| Read access | Random, byte-addressable. Supports **execute in place** (XIP). | Page reads (2 to 16 KB). No XIP. |
| Write | Program bits from 1 to 0 within an erased sector. Slow. | Program whole pages, in order. Faster per byte. |
| Erase | Sectors (4 KB to 64 KB). Slow. | Blocks (128 KB to several MB). Fast per byte. |
| Reliability | High. Usually no bad blocks, no ECC needed. | Needs ECC and bad-block management. Bit flips, read and program disturb. |
| Endurance | About 100,000 cycles | SLC about 100,000, MLC far fewer |
| Density and cost | Small (about 1 MB to 256 MB), costlier per byte | Large (hundreds of MB to GB), cheaper per byte |
| Interface | SPI (1, 2 or 4 data lines), or parallel | Parallel (ONFI), or SPI-NAND |
| Typical use | Bootloader, small firmware, configuration | Large root filesystem and data |

**How the kernel identifies a SPI-NOR chip:**

1. The DTS node under the SPI controller has `compatible = "jedec,spi-nor"`, `reg = <0>` (chip select), `spi-max-frequency`, and a `partitions` subnode with `fixed-partitions` giving names, offsets and sizes.
2. The SPI-NOR core reads the **JEDEC ID** (command `0x9F`, which returns manufacturer, device type and capacity bytes).
3. It looks that ID up in its table of known parts in `drivers/mtd/spi-nor/`. The entry gives size, sector size and capability flags (dual or quad read, 4 KB erase, and so on). Newer parts also publish **SFDP** (Serial Flash Discoverable Parameters), so the core can configure an unknown part generically.

**What you did:** "The flash part used on our board was not in the kernel's table. I added its JEDEC ID, size, sector size and flags to the flash layer, carried as a quilt patch in our OpenWrt tree, and validated erase, read and write across the whole partition map." Validate with `cat /proc/mtd`, `flash_erase`, `flashcp`, `nandwrite` and `mtd_debug`. A table entry has this shape (the macros differ between kernel versions, so use your own patch as the reference):

```c
{ "vendor-part", INFO(0xef4017, 0, 64 * 1024, 128) },   /* JEDEC ID, extra ID bytes, sector size, sector count */
```

### 21.4 5G cellular modules: power sequencing and the USB `option` driver (Q41)

**How the `option` driver binds by VID and PID:**

- `drivers/usb/serial/option.c` holds a table of `struct usb_device_id`, each entry built with `USB_DEVICE(vendor, product)`. Some entries also match interface class, subclass and protocol (`USB_DEVICE_AND_INTERFACE_INFO`), and carry `.driver_info = RSVD(n)` to **reserve interface n** for another driver.
- When a device is plugged in, the USB core compares its VID and PID (and interface info) with each driver's ID table. On a match it calls the driver's `probe`, which creates one serial port per bulk endpoint pair: `/dev/ttyUSB0` and up, typically for diagnostics, GPS (NMEA), the AT command port and the modem port.
- A 5G module is a **composite device**. Besides serial ports it exposes a **network interface** (QMI, MBIM or ECM), which must be claimed by `qmi_wwan`, `cdc_mbim` or `cdc_ether`, not by `option`. That is what `RSVD()` is for.
- **Quick test without rebuilding:** `echo "<vid> <pid>" > /sys/bus/usb-serial/drivers/option1/new_id`. Then make it permanent by adding the IDs to the table in a patch.

**What re-enumeration looks like from the kernel (Q41):**

1. The module resets or loses power, so the USB device **disconnects**. The hub reports a port change, and `dmesg` shows `USB disconnect, device number N`.
2. The `option` driver's `disconnect()` runs, its ports go away, and the `ttyUSB` nodes disappear (`... converter now disconnected from ttyUSB0`).
3. When the module boots again, the hub detects it, **resets the port**, assigns a **new device number**, reads the device and configuration descriptors (`new high-speed USB device number N+1`), and matches VID and PID again. `option` probes and creates new `ttyUSB` nodes.
4. User space must **reopen** the port, because the old file descriptor is dead, and port numbering can change.

**The control path you implemented (userspace, from the datasheet):**

- **Power-on:** enable the module supply, wait the datasheet time, drive the **power-key** line to the required level for the required duration, release, then wait for the USB device to enumerate (poll for the `ttyUSB` node or `/sys/bus/usb/devices`).
- **Power-off:** a graceful AT command or a power-key pulse, then wait until the device disappears.
- **Reset line:** hold it for the datasheet minimum time to restart the module.
- Hold the **datasheet timing** exactly. Too short a pulse is ignored. Too long can trigger a different action (for example power-off instead of reset).

**How you recovered a hung module without a board power cycle:** a state machine that escalates: retry the AT command, then a software reset (`AT+CFUN=1,1`), then the hardware **reset line**, then the **power-key** sequence, each time waiting for re-enumeration. Alternatives are unbinding and rebinding the USB port, or toggling VBUS if it is GPIO-controlled. **Detect a hang** by an AT command timeout (no `OK`), a missing `ttyUSB` node, or USB errors in `dmesg` such as `error -71`.

**Validation:** a script that cycles power and reset hundreds of times, records the enumeration time and success rate, and keeps the `dmesg` of any failure.

**Follow-up: why in user space and not in the kernel?** The timing is milliseconds to seconds, not microseconds, so user space with libgpiod is simple and easy to change. In the kernel you could use the pwrseq, regulator or `reset-gpios` frameworks, which is cleaner for a fixed design.

## 22. Gaps closed, one-line definitions, resume fixes, practice plan

### 22.1 Q31: why `ioremap` with `readl` and `writel`, not a plain pointer

- **Address space:** the kernel runs with the MMU on, so it uses virtual addresses. A device register has a **physical** address. `ioremap(phys, size)` creates a kernel virtual mapping for it and returns a `void __iomem *`. You cannot just cast a physical address to a pointer.
- **Mapping attributes:** `ioremap` maps the region as **device memory**: uncached, no speculative reads, no write merging. If you used normal cached memory, a read of a status register could return a stale cached value, and writes could be delayed or merged.
- **Why `readl`/`writel` and not `*ptr`:** they do a single access of exactly the right width, they cannot be removed or merged by the compiler, they convert **endianness** (device registers are often little-endian), and they include the **barriers** needed for device ordering. The `_relaxed` versions drop the barriers for speed.
- **Bulk copies:** use `memcpy_toio` and `memcpy_fromio`, not `memcpy`.
- **Annotations:** `__iomem` lets `sparse` catch a direct dereference.
- **Good practice:** `devm_ioremap_resource()` also checks that nobody else claimed the same region, and unmaps automatically.

```c
void __iomem *base = devm_platform_ioremap_resource(pdev, 0);
u32 v = readl(base + REG_CTRL);
writel(v | CTRL_ENABLE, base + REG_CTRL);
```

### 22.2 Q34: sleeping, waking, `poll`, blocking vs non-blocking

**Definition:** a wait queue is a list of tasks waiting for a condition. A reader sleeps on it, and the interrupt handler or writer wakes it when the condition becomes true.

```c
static DECLARE_WAIT_QUEUE_HEAD(wq);
static bool data_ready;

static ssize_t my_read(struct file *f, char __user *buf, size_t n, loff_t *pos)
{
    if (!READ_ONCE(data_ready)) {
        if (f->f_flags & O_NONBLOCK)
            return -EAGAIN;                                   /* non-blocking: do not wait */
        if (wait_event_interruptible(wq, READ_ONCE(data_ready)))
            return -ERESTARTSYS;                              /* a signal interrupted the sleep */
    }
    /* copy_to_user(...); */
    WRITE_ONCE(data_ready, false);
    return n;
}

static irqreturn_t my_isr(int irq, void *d)
{
    WRITE_ONCE(data_ready, true);
    wake_up_interruptible(&wq);                               /* safe in interrupt context */
    return IRQ_HANDLED;
}

static __poll_t my_poll(struct file *f, poll_table *wait)
{
    poll_wait(f, &wq, wait);                                  /* register on the queue, do not sleep here */
    return READ_ONCE(data_ready) ? (EPOLLIN | EPOLLRDNORM) : 0;
}
```

**How `wait_event_interruptible` works:** it puts the task on the queue and marks it sleeping, **re-checks the condition**, and only then calls `schedule()`. After each wake-up it checks again. Checking after joining the queue is what prevents a **lost wake-up** (the event arriving between the check and the sleep).

**Blocking versus non-blocking I/O:**

| Mode | When no data is ready |
| --- | --- |
| Blocking (default) | The call sleeps until data arrives (or a signal) |
| Non-blocking (`O_NONBLOCK`) | Returns `-EAGAIN` at once |
| `poll`, `select`, `epoll` | The application waits for **many** descriptors at once. The kernel calls your `.poll`, which registers the wait queue and returns a bit mask of what is ready. The same `wake_up` wakes the poller. |

**Variants:** `wait_event_interruptible_timeout`, `wait_event_killable`, exclusive waiters (to avoid waking all sleepers), and `kill_fasync` for `SIGIO`. Do not sleep while holding a spinlock.

### 22.3 One-line definitions (learn these as your "opening sentence")

| Term | Say this |
| --- | --- |
| `volatile` | Tells the compiler the value can change outside the program's view, so it must perform every access in order and not optimize it away. |
| `static` | Gives a variable lifetime of the whole program, and gives a global or function internal linkage, visible only in its file. |
| `const` | A promise that the program will not modify the object through this name. |
| Function pointer | A variable holding the address of a function, so the callee is chosen at run time. |
| Structure padding | Unused bytes the compiler inserts so every member sits at its natural alignment. |
| Endianness | The byte order of multi-byte values in memory: little-endian stores the least significant byte first. |
| Memory leak | Allocated memory that is no longer reachable and never freed. |
| Dangling pointer | A pointer to memory that was freed or went out of scope. |
| Race condition | A bug where the result depends on the timing of concurrent accesses to shared data. |
| Deadlock | Contexts waiting for each other's locks in a cycle, so none can proceed. |
| Spinlock | A lock that busy-waits, for short critical sections in contexts that cannot sleep. |
| Mutex | A sleeping lock with an owner, for longer critical sections in process context. |
| Semaphore | A counter with a wait queue, for counting resources or signalling between contexts. |
| Interrupt | An asynchronous hardware signal that makes the CPU run a handler and then resume. |
| Top half and bottom half | The top half does the minimum inside the interrupt, and the bottom half does the rest later. |
| DMA | A device moves data to or from RAM by itself, without the CPU copying it. |
| Cache coherency | Making sure the CPU, the caches and the devices all see the same latest data. |
| Memory barrier | An instruction or macro that forces earlier memory accesses to be seen before later ones. |
| Device tree | A data structure describing hardware the kernel cannot discover on its own. |
| Platform driver | A driver for a non-discoverable, memory-mapped SoC device, bound by `compatible` string. |
| `probe()` | The function called when a driver matches a device, to initialize that one device. |
| `ioremap` | Maps a device's physical registers into kernel virtual address space as uncached device memory. |
| `copy_to_user` | The safe way to copy data from kernel memory to a user pointer, handling faults and checking the range. |
| `kmalloc` / `vmalloc` | Physically contiguous small allocations from slab, versus virtually contiguous large allocations. |
| `GFP_ATOMIC` | An allocation that never sleeps, for interrupt context or while holding a spinlock. |
| `container_of` | Finds the address of the enclosing structure from a pointer to one of its members. |
| Wait queue | A list of tasks sleeping until a condition becomes true. |
| ROM code | Immutable code in the SoC that runs first and loads the next stage. |
| SPL | A small first-stage bootloader that runs from SRAM and initializes DDR. |
| ECC | Extra code bits stored with data that detect and correct bit errors. |
| UBI | A layer that adds wear leveling, bad-block handling and volumes on top of raw NAND. |

### 22.4 Resume fixes before you send it

- **Typos from missing spaces and line breaks:** "aftertracing", "incorrectCRYPTO\_ALG\_ASYNC", "correctlyand", "interfaceGenerated", "throughstandard", "crosscompilation", "cross-compilation" split across lines.
- **Skills line:** it ends with a dangling "kernel". Finish or delete it.
- **Make the numbers match your answers:** about 37, 155 and 228 Mbit/s.
- **Power-fail bullet:** make the last clause match exactly what you validated (see section 20.0).
- **Match the story:** the resume says you ported the mainline 6.15 driver and fixed the two defects. Tell it in that order in the interview too.
- **Keep the form consistent:** every bullet should be "did X, using Y, result Z".

### 22.5 Practice plan

1. **Write by hand, from memory, without looking:** reverse a linked list, ring buffer, binary search, bit macros, `memmove`, `container_of`, a char driver, a platform driver, and a threaded IRQ with a GPIO.
2. **Speak, do not read:** pick 20 questions, set a 90-second timer, and answer aloud using the four beats (definition, how it works, your example, the catch). Record yourself and listen for rambling.
3. **Draw four pictures until you can do them blind:** the boot flow, the interrupt path, the DMA ownership cycle, and the kernel memory layers.
4. **Rehearse the three project stories** (EIP93, bring-up, power-fail) with their numbers, and say "I did" and "we did" correctly.
5. **Say "I don't know" well:** practice the sentence "I haven't used that directly, here is what I know next to it".

### 22.6 Questions to ask the panel

- What does the team's driver stack look like, and which SoCs and kernel versions do you work with?
- How do you test drivers: hardware-in-the-loop, simulation, continuous integration?
- What would the first three months in this role look like?
- How does the team split work between bring-up, drivers and validation?

## 23. Storage team prep, part 1: stack, flash, boot media, MTD

**How to position yourself:** you have hands-on experience with raw NAND, SPI-NOR and SPI-NAND, U-Boot flashing, MTD partitions and UBIFS. A kernel storage engineer will probe the layers between the flash chip and the filesystem. Own those layers: MTD, UBI, UBIFS and the boot flow. For eMMC and UFS you will not have shipped drivers, so know the concepts and say plainly where your hands-on experience is raw flash.

### 23.1 Two storage stacks (draw this)

| Layer | Raw flash path (what you used) | Managed flash and block path |
| --- | --- | --- |
| Application | `open`, `read`, `write` | Same |
| VFS and page cache | Same | Same |
| Filesystem | UBIFS, JFFS2, SquashFS | ext4, f2fs, erofs, SquashFS, FAT |
| Translation layer | **UBI** (wear leveling, bad blocks, volumes), done by the **host kernel** | **FTL** inside the device controller (eMMC, SD, UFS, SSD) |
| Kernel layer | **MTD** (raw flash read, write, erase) | **Block layer** (bio, request queues, I/O scheduler) |
| Driver | NAND controller, SPI-NOR, SPI-NAND | MMC host (SDHCI), UFS host, NVMe |
| Hardware | Raw NAND or NOR | eMMC, SD, UFS, SSD |

**Say:** "The key difference is who manages the flash. With raw flash, the kernel does wear leveling, bad-block handling and ECC, through MTD and UBI. With managed flash like eMMC or UFS, the device's own controller does it in firmware and presents an ordinary block device."

### 23.2 Flash fundamentals

| Cell type | Bits per cell | Rough endurance (erase cycles) | Notes |
| --- | --- | --- | --- |
| SLC | 1 | tens of thousands | Fast, most reliable, costly |
| MLC | 2 | a few thousand | Cheaper, needs stronger ECC |
| TLC | 3 | about a thousand | Common in phones and SSDs |
| QLC | 4 | hundreds | Densest, slowest writes |

(Numbers are rough. Quote the datasheet if asked.)

**Rules every flash device follows:**

- **Erase before write.** A cell can only go from 1 to 0 by programming. Going back to 1 needs an **erase of a whole block**.
- **Program a page at a time**, in order inside a block, and a page can be programmed only a limited number of times between erases.
- **Wear:** every erase degrades the block. Blocks eventually go bad.
- **Read disturb:** reading a page repeatedly slowly flips bits in neighbouring pages.
- **Program disturb:** programming a page can disturb neighbours.
- **Retention:** stored charge leaks over time, faster on worn blocks and at high temperature.
- **Result:** bit flips are normal, so every NAND needs **ECC**, and the system needs **bad-block management** and **wear leveling**.

**What an FTL (flash translation layer) does in eMMC, UFS and SSDs:** logical-to-physical address mapping, garbage collection (reclaiming blocks with stale pages), wear leveling, bad-block handling, ECC, over-provisioning (hidden spare capacity), `TRIM` or `discard` support, and often power-loss protection. **Write amplification** is the ratio of data physically written to data the host asked to write. Garbage collection raises it, and it shortens life.

### 23.3 Boot flow by boot medium

**Common idea:** the ROM code in the SoC knows how to read the **first** stage from the boot medium. Everything after that is software you control. The ROM's constraints (where it reads, which ECC it assumes) decide how you must lay out the first stage.

| Medium | What the ROM does | Where the bootloader lives | How the kernel gets its rootfs |
| --- | --- | --- | --- |
| SPI-NOR | Starts at the reset vector in flash (execute in place), or copies a first stage into SRAM | At the start of flash, then U-Boot, environment, kernel and rootfs in partitions | SquashFS from an MTD partition plus a writable overlay (JFFS2 or UBIFS) |
| Raw NAND | Reads the first stage from the first good blocks, using a fixed ECC setting that it expects (on the SAMA5D2, a header describes it) | First stage in the first blocks, **stored in several copies** because blocks can go bad. U-Boot and its environment follow. | UBI volumes holding kernel, DTB and a UBIFS root |
| SPI-NAND | Similar to raw NAND, but the chip often has **on-die ECC**, which simplifies the ROM's job | As raw NAND | As raw NAND |
| eMMC | Reads the first stage from a **boot partition** (`boot0` or `boot1`) or from the start of the user area, as configured in the chip's EXT\_CSD register | Boot partition, then GPT partitions in the user area | `root=/dev/mmcblkXpY` with ext4, or an initramfs |
| SD card | Reads from fixed sector offsets, or a named file on a FAT partition | Raw sectors or a FAT boot partition | As eMMC |
| UFS | Reads from a **boot LUN** | Boot LUN and GPT partitions. Typically with A/B slots on phones. | Partition labels, often with verified boot |

**Raw NAND boot, step by step (your SAMA5D2 case):**

1. ROM reads the first-stage image from the first good block(s) using the ECC configuration it expects.
2. The first stage initializes DDR and loads U-Boot, trying the next copy if one is unreadable.
3. U-Boot has its own NAND driver and **must use the same ECC and bad-block conventions** as the ROM and the kernel. Otherwise it reads corrupted data or erases markers.
4. U-Boot reads its environment. The environment is stored redundantly in raw blocks, or inside a UBI volume.
5. U-Boot attaches UBI (`ubi part rootfs_mtd`), then loads the kernel and DTB with `ubi read` or `ubifsload`.
6. The kernel starts with `bootargs` such as `ubi.mtd=3 root=ubi0:rootfs rootfstype=ubifs rw`. It parses the DTB, probes the NAND controller, creates the MTD devices, **attaches UBI**, mounts UBIFS as root, and runs `init`.

**eMMC details to know:**

- **Hardware partitions:** `boot0`, `boot1` (small, often 4 MB, with a separate enable and read-only protection), **RPMB** (replay-protected memory block for secure counters and keys), and the **user area**.
- **Configuration:** the EXT\_CSD register holds which boot partition is enabled, the boot bus width and timing. In U-Boot, `mmc partconf` and `mmc bootbus` change it.
- **Linux view:** `/dev/mmcblk0`, `/dev/mmcblk0boot0` (read-only by default, unlock through sysfs `force_ro`), `/dev/mmcblk0rpmb`.
- **Speed modes:** high speed, HS200 and HS400, selected in the DTS with properties like `mmc-hs200-1_8v` and `bus-width`.

**Kernel command line items to know:** `root=`, `rootfstype=`, `rootwait` (wait for the storage device to appear, essential for MMC and USB which probe asynchronously), `ro` or `rw`, `ubi.mtd=`, `mtdparts=`, `init=`. With an **initramfs**, the kernel first runs a small RAM filesystem, which can find the real root (for example verify and mount it) and switch to it.

**Secure and verified boot (likely at Qualcomm):** each stage verifies the signature of the next (ROM verifies the first stage, and so on to the kernel). The root filesystem can be protected with **dm-verity**, a block-level hash tree that detects any modified block at read time (Android's verified boot builds on it). If you worked on signature verification in U-Boot (checking an RSA-2048 signature over a SHA-256 hash of the image before running it), mention it here.

### 23.4 MTD (Memory Technology Device) in depth

**Definition:** MTD is the kernel's generic layer for raw flash. It exposes read, write and erase in terms of **erase blocks, pages and the OOB (spare) area**, and hides differences between NOR, NAND and SPI flash.

**Core structure `struct mtd_info`:** `type` (NOR or NAND), `size`, `erasesize`, `writesize` (the minimum write unit, the page), `oobsize`, `oobavail` (spare bytes free for use), `ecc_strength`, `ecc_step_size`, and the operations `_read`, `_write`, `_erase`, `_block_isbad`, `_block_markbad`.

**Hierarchy (say in order):**

1. A **chip or controller driver** (a SPI-NOR driver, a raw NAND controller driver such as the Atmel NAND driver with PMECC, or a SPI-NAND driver) probes and registers an MTD device with `mtd_device_register()`.
2. **Partitions** are created as child MTD devices from the DT `fixed-partitions` node or the `mtdparts=` command line.
3. User space gets `/dev/mtdN` (a char device) and `/dev/mtdblockN`. In-kernel users (UBI, JFFS2) attach to the MTD device directly.

**NAND core (`drivers/mtd/nand/raw/`):**

- A `nand_chip` represents the chip, and a controller driver supplies the low-level operations (modern controllers implement `exec_op`).
- **Detection:** read the chip ID or the ONFI or JEDEC parameter page to learn page size, block size, OOB size and ECC needs.
- **ECC engine types:** on-host hardware (the SAMA5D2's PMECC, BCH codes), software ECC (Hamming or BCH computed by the CPU, slower), **on-die** ECC (inside the chip, common in SPI-NAND), or none. In the DTS: `nand-ecc-engine`, `nand-ecc-strength`, `nand-ecc-step-size`.
- **Bad-block marker:** the factory marks a bad block by writing a non-0xFF byte in the OOB of the first or second page. The kernel scans for these at probe and builds a **bad-block table (BBT)** in RAM. It can also keep a BBT on the flash itself (`nand-on-flash-bbt`) to avoid rescanning.
- **Return codes to remember:** `-EUCLEAN` means bit flips were found and corrected (the data is fine, but the block is ageing). `-EBADMSG` means an uncorrectable ECC error.

**SPI-NAND (`drivers/mtd/nand/spi/`):** a NAND chip behind a SPI bus. A read is: `PAGE READ` into the chip's internal cache, poll a status register, then `READ FROM CACHE`. It usually has on-die ECC, and MTD sees it as ordinary NAND. In the DTS it is a SPI child node with `compatible = "spi-nand"` and partitions.

**SPI-NOR (`drivers/mtd/spi-nor/`):** identified by JEDEC ID and SFDP (see 21.3). Things to mention: 4-byte addressing above 16 MB, quad I/O (`spi-rx-bus-width = <4>`), erase opcodes (4 KB, 32 KB, 64 KB), and block-protect locking.

**Partitioning:**

```dts
partitions {
    compatible = "fixed-partitions";
    #address-cells = <1>;
    #size-cells = <1>;
    partition@0       { label = "u-boot"; reg = <0x0 0x100000>; read-only; };
    partition@100000  { label = "ubi";    reg = <0x100000 0x7f00000>; };
};
```

Partitions **must start and end on erase-block boundaries**. The command-line form is `mtdparts=spi0.0:1m(boot),-(rootfs)`. U-Boot has its own `mtdparts`, and keeping U-Boot and kernel layouts identical is a common source of bugs.

**User-space interface and tools:**

| Item | Use |
| --- | --- |
| `/proc/mtd`, `/sys/class/mtd/mtdN/` | Partition list, `erasesize`, `writesize`, `oobsize`, `ecc_strength`, `bitflip_threshold` |
| `/dev/mtdN` | Raw access with ioctls such as `MEMGETINFO`, `MEMERASE`, `MEMGETBADBLOCK` |
| `/dev/mtdblockN` | Block emulation with **no wear leveling or bad-block handling**. Fine for a read-only SquashFS on NOR. Never write to NAND through it. |
| `flash_erase`, `flashcp`, `nandwrite`, `nanddump`, `mtdinfo`, `nandtest`, `flash_speed` | mtd-utils |
| `ubiattach`, `ubiformat`, `ubimkvol`, `ubinfo`, `mkfs.ubifs`, `ubinize` | UBI and UBIFS tools |

**`nandwrite` vs `dd`:** `nandwrite` skips bad blocks and handles page alignment and OOB. `dd` onto a raw NAND device would write into bad blocks and break alignment.

**`nand erase` vs `nand scrub` in U-Boot:** `nand erase` skips bad blocks. `nand scrub` erases everything including bad-block markers, which destroys the factory information. Avoid it on production parts.

**NAND programming rules (say these):** erase before write, program a full page, program pages in order inside a block, a page has a limited number of partial programs (the NOP limit), never write across a known bad block, and use the ECC settings the datasheet requires.

## 24. Storage team prep, part 2: UBI, UBIFS, block layer, eMMC and UFS, power loss, debug, Q&A

### 24.0 What you can honestly claim (map your resume to storage)

- **Raw NAND on the SAMA5D2:** built U-Boot, the kernel and a UBIFS root; generated the UBIFS and UBI images with geometry matched to the NAND (LEB and PEB sizes); programmed the first stage through SAM-BA; booted from NAND to Linux userspace.
- **SPI-NAND:** interfaced a SPI-NAND to the SAMA5D2 by enabling the SPI controller and describing the chip and its partition layout in the device tree.
- **SPI-NOR on the MT7621:** added a vendor flash part to the kernel's flash layer, configured partitions in the DTS, and validated erase, read and write across the whole map.
- **U-Boot flashing:** a `firm` command that pulls an image over TFTP and writes it to the boot media.
- **Say plainly:** "My hands-on work is on raw flash. For eMMC and UFS I know the architecture and the boot flow, but I have not written those drivers."

### 24.1 UBI in depth

**Definition:** UBI (Unsorted Block Images) is a volume manager for raw flash. It maps **logical** eraseblocks (LEBs) to **physical** eraseblocks (PEBs), and provides wear leveling, bad-block handling, volumes and atomic updates. Filesystems like UBIFS sit on top of UBI volumes and never see physical blocks.

**On-flash layout of every PEB:**

| Part | Content |
| --- | --- |
| EC header (erase counter header) | Magic, **erase counter** for this PEB, offsets of the VID header and data |
| VID header (volume identifier header) | Volume ID, **LEB number**, sequence number, and for static volumes a data CRC. A PEB without a valid VID header is free. |
| Data | The LEB content |

Because two headers occupy the start of each PEB, **LEB size = PEB size minus the header space** (for example 128 KiB PEB and 2 KiB pages gives 126976 bytes).

**Attach (say in order):**

1. The kernel attaches UBI to an MTD partition, from the command line (`ubi.mtd=3`) or with `ubiattach`.
2. UBI **scans every PEB**, reads its EC and VID headers, and builds the LEB-to-PEB map, erase counters and free and used lists in RAM.
3. It reads the **layout (volume table)** volume, which is stored twice for safety, and creates the user volumes.
4. It starts the background thread (`ubi_bgt0d`) for wear leveling and scrubbing.

**Fastmap:** scanning all PEBs takes time proportional to flash size, which is slow on large NAND. **Fastmap** (Linux 3.7 and later) stores a checkpoint of the mapping, so attach reads a small area instead of scanning everything. It is optional (`CONFIG_MTD_UBI_FASTMAP`).

**What UBI provides:**

| Feature | How |
| --- | --- |
| **Wear leveling, dynamic** | New writes go to free PEBs with the **lowest erase counter** |
| **Wear leveling, static** | If the gap between the most and least worn PEBs exceeds a threshold (default 4096), UBI moves **rarely changed data** off a low-wear PEB onto a worn one, so cold data does not hog fresh blocks |
| **Bad-block handling** | UBI reserves a share of PEBs (default 20 per 1024). When an erase or write fails, it marks the PEB bad and remaps the LEB to a reserved one |
| **Scrubbing** | A read that returns `-EUCLEAN` (bit flips corrected) makes UBI copy the data to a fresh PEB and erase the old one before the flips become uncorrectable. This is the answer to **read disturb** and retention loss |
| **Atomic LEB change** | New content is written to a new PEB, then the map is switched. The CRC detects an interrupted change, so after a power cut you see all-old or all-new data, never a mixture |
| **Volumes** | Up to 128 named volumes. **Dynamic** volumes are read and write (UBIFS uses these). **Static** volumes carry a CRC and are updated as a whole image (good for a read-only root) |
| **Block access** | `ubiblock` gives a read-only block device on a volume, so a SquashFS can sit on UBI (`ubi.block=0,rootfs`) |

**Useful tool facts:**

- `ubiformat /dev/mtd3 -f rootfs.ubi` writes an image and **preserves erase counters**. `flash_erase` followed by `nandwrite` resets them, so UBI loses the wear history. Use `ubiformat` for production updates.
- `ubiupdatevol` updates one volume atomically.
- A healthy attach prints lines such as: physical and logical eraseblock size, VID header offset, good and bad PEB counts, max and mean erase counter, and the background thread started. Read them first when something fails.

### 24.2 UBIFS in depth

**Definition:** UBIFS is a flash filesystem that runs on a UBI volume. It is **journaling**, **write-back cached**, supports **compression**, and keeps its index on flash in a tree, so mount time does not grow with the size of the flash the way JFFS2 does.

**On-flash areas (in order):**

1. **Superblock** (first LEB).
2. **Master area** (two LEBs, a redundant pair) that holds the pointer to the root of the index.
3. **Log area**, which records which LEBs are currently journal heads ("buds").
4. **LPT area** (LEB properties tree), which tracks free and dirty space per LEB for garbage collection.
5. **Orphan area** for inodes deleted while still open.
6. **Main area** with all data, inode, directory and index nodes.

**Key ideas to say:**

- **Nodes:** inode nodes, data nodes (up to 4 KiB each), directory-entry nodes, truncation nodes, and index nodes. Flash is only appended to, never rewritten in place.
- **Wandering tree:** a change to a node means writing a new version, and so new versions of the index nodes above it, up to a new root. The master node points to the current root. Nothing is overwritten, which suits flash.
- **Journal:** file changes are written to the journal first (fast, sequential). A **commit** periodically writes the updated index and resets the log.
- **Power-cut recovery:** on an unclean mount, UBIFS **replays the journal** (the log and the buds) to rebuild the index state. The filesystem is always consistent. Data that was only in the page cache and never synced is lost.
- **Write buffer:** NAND writes whole pages, so each journal head has a write buffer that gathers data until a full page is ready. `fsync` flushes it, padding the page if needed.
- **Garbage collection:** uses the LPT to find LEBs with the most dirty (obsolete) space, copies the valid nodes elsewhere, and erases the LEB.
- **Free-space budgeting:** because the compression ratio is unknown in advance, UBIFS assumes the worst. So `df` can show less space than you expect, and the filesystem can report "full" while data seems to remain. Keep some headroom.
- **Compression:** per-node, chosen with the mount option `compr=` (none, lzo, zlib, zstd). Compression costs CPU, which matters on a slow core.

**Mount flow for a root filesystem:** `root=ubi0:rootfs rootfstype=ubifs ubi.mtd=3`. The kernel attaches UBI to MTD partition 3, finds the volume named `rootfs`, then UBIFS reads the superblock and master node, replays the journal, and mounts.

**Compare (a very common question):**

| Filesystem | Designed for | Strength | Weakness |
| --- | --- | --- | --- |
| **UBIFS on UBI** | Raw NAND and NOR | Fast mount, scales, power-cut tolerant, wear leveling through UBI | Needs RAM and a minimum size; free-space accounting is conservative |
| **JFFS2** | Raw flash, small | Simple, works without UBI | Mount scans the whole flash, slow and RAM heavy on large devices; poor scaling |
| **SquashFS plus overlay** (OpenWrt style) | Read-only root plus writable layer | Small, robust, the read-only part cannot be corrupted | Needs a second filesystem for the writable layer |
| **ext4** | Disks and managed flash (eMMC, SSD) | Mature, journaling | Not for raw NAND, since it has no wear leveling or bad-block handling |
| **f2fs** | Managed flash (eMMC, UFS, SSD) | Log-structured, separates hot and cold data, friendly to the FTL, common on Android | Not for raw NAND |
| **erofs** | Android read-only partitions | Compressed, fast random reads | Read-only |

### 24.3 Block layer and page cache

**Write path (say in order):**

1. `write()` enters the VFS and the filesystem, which copies data into **page cache** pages and marks them **dirty**. The call returns. Nothing has reached the device yet.
2. Later, **writeback** threads flush dirty pages, triggered by thresholds (`dirty_background_ratio`), age (`dirty_expire_centisecs`), or an explicit `fsync`, `fdatasync` or `sync`.
3. The filesystem packs the pages into **`bio`** structures (a bio is an I/O request: a list of memory segments, a starting sector and a direction) and calls `submit_bio`.
4. The **block layer** merges adjacent bios into **requests**, optionally orders them with an I/O scheduler, and dispatches them to the driver's `queue_rq`.
5. The device completes the work and raises an interrupt. The driver finishes the request, `bio_endio` runs, and the pages are marked clean.

**Read path:** page-cache lookup. On a miss, readahead builds bios, the device reads, and the completion wakes the waiting task.

| Term | Meaning |
| --- | --- |
| **blk-mq** (multi-queue block layer) | Per-CPU software queues map to one or more hardware dispatch queues, so many CPUs can submit in parallel with little locking. Built for NVMe and fast UFS and eMMC. |
| I/O schedulers | `none` (no reordering, usual for fast flash), `mq-deadline` (bounds latency), `kyber`, `bfq` (fairness). Flash has no seek time, so reordering matters little. |
| `flush` and `FUA` | Flags asking the device to flush its volatile cache, or to make this write durable before completing. They give `fsync` its meaning. |
| `discard` (TRIM) | Tells the device which blocks the filesystem no longer uses, so the FTL can reclaim them and keep write amplification low. |
| `O_DIRECT` | Bypasses the page cache. |

**Raw flash does not use the block layer.** UBIFS talks to UBI with LEB operations and has its own cache and write-back. That is why `blktrace` shows nothing for a UBIFS mount.

### 24.4 MMC subsystem (eMMC and SD)

- **Layers:** the block driver `mmc_blk`, then the **MMC core** (protocol: card initialization, EXT\_CSD read, mode switch), then a **host controller driver** (generic `sdhci`, or a vendor one such as `sdhci-of-at91` on the SAMA5D2 or `sdhci-msm` on Qualcomm).
- **Features:** DMA (ADMA), **tuning** for HS200 and HS400 (the controller sends test patterns to find a good sampling point), voltage switching from 3.3 V to 1.8 V, **command queueing** (eMMC 5.1), cache control, **boot partitions**, **RPMB**, and health reporting.
- **DTS properties:** `bus-width`, `non-removable`, `mmc-hs200-1_8v`, `mmc-hs400-1_8v`, `cap-mmc-hw-reset`, `vmmc-supply`, `vqmmc-supply`, `max-frequency`.
- **Typical failures:** CRC errors and timeouts (bad signal quality or timing), tuning failures at high speed, voltage-switch problems. Fix by lowering the mode, checking the supplies and pin settings, then looking at the tuning window.
- **Tools:** `mmc extcsd read /dev/mmcblk0` (from `mmc-utils`) shows the lifetime-estimate and pre-end-of-life fields, boot configuration and more. Debugfs `/sys/kernel/debug/mmc0/ios` shows the current bus settings.

### 24.5 UFS and NVMe, briefly

- **UFS:** a serial, high-speed interface (UniPro link over M-PHY lanes) that carries **SCSI commands** in UPIU packets. The kernel's `ufshcd` core registers a **SCSI host**, and each LUN appears as a SCSI disk (`/dev/sdX`) through the `sd` driver. Special LUNs include boot LUNs and RPMB. It has gears (link speeds), power states (Active, Hibern8), clock scaling, a Write Booster, and in UFS 4.0 multi-queue (MCQ). Qualcomm platforms use a vendor host glue driver.
- **NVMe:** over PCIe, with paired submission and completion queues and doorbell registers, namespaces instead of LUNs, and no SCSI layer.
- **Say:** "Compared with eMMC, UFS is full duplex, uses a SCSI-style command queue, and so reaches higher throughput and lower latency."

### 24.6 Power-loss safety and firmware updates

**Where data can be lost (from top to bottom):** application buffers, page cache (volatile), filesystem journal state, the **device's own write cache**, and the NAND itself, where an interrupted program leaves a partly written page. On **MLC** NAND there is also the **paired-page problem**: a power cut during the programming of an upper page can corrupt data in the lower page that was already stored.

**Defences (say several):**

- **`fsync`** on the file **and** its directory, and the **write-temp, `fsync`, `rename`** pattern for replacing a file atomically.
- **Journaling or log-structured filesystems** (UBIFS journal, ext4 journal, f2fs) so structure stays consistent.
- **UBI atomic LEB change** and CRCs for interrupted updates.
- **Devices with power-loss protection** (capacitors) and correct use of **flush** commands.
- **Read-only root** (SquashFS, `dm-verity`) with a small writable overlay, so critical files cannot be corrupted.
- **Redundancy:** two copies of the bootloader environment, and **A/B slots** with boot counting and **rollback**.
- **Reduce writes:** keep logs in `tmpfs` or rotate them, mount with `noatime`, and avoid frequent small writes. This extends flash life.

**Safe firmware update (a likely design question):**

1. Write the new image to the **inactive slot**.
2. **Verify** its hash and signature before use.
3. Switch the boot pointer **atomically** (a redundant environment, or a single LEB or block update).
4. Boot the new slot with a **trial counter**. If it does not mark itself good, the bootloader **falls back** to the old slot.

### 24.7 Debugging storage

| Need | Tool |
| --- | --- |
| Partitions, geometry | `cat /proc/mtd`, `mtdinfo -a`, `ubinfo -a`, `/sys/class/mtd/mtdN/` |
| Kernel messages | `dmesg`, filtered with \`grep -iE 'ubi |
| Dump flash | `nanddump --bb=skipbad /dev/mtdN` |
| MTD self-tests | Kernel test modules `mtd_readtest`, `mtd_pagetest`, `mtd_oobtest`, `mtd_nandecctest`, `mtd_nandbiterrs`, `mtd_speedtest`, `mtd_stresstest`, `mtd_torturetest` (load with the `dev=N` parameter) |
| UBI and UBIFS state | `/sys/kernel/debug/ubi/`, `/sys/kernel/debug/ubifs/`, `/sys/class/ubi/` |
| Block I/O | `iostat -x`, `blktrace` with `blkparse`, ftrace `block:*` events, `/proc/diskstats`, `/sys/block/<dev>/queue/` |
| Benchmarks | `fio`, `flash_speed`, `dd` with `oflag=direct` |
| Page cache state | `/proc/meminfo` (`Dirty`, `Writeback`), `vmstat` |
| eMMC health | `mmc extcsd read` |

**Error codes to recognise:** `-74` (`EBADMSG`) is an uncorrectable ECC error. `-117` (`EUCLEAN`) means bit flips were found and corrected. `I/O error, dev mmcblk0, sector N` is a block-layer failure.

**How to debug "UBIFS fails to mount" (say in order):**

1. Read the **first** error in `dmesg`, not the last.
2. Check that the **MTD partition** is the intended one and aligned to eraseblocks. Compare the kernel's layout with U-Boot's.
3. Compare **geometry**: does the UBI attach message show the PEB size, LEB size and VID header offset you built the image for?
4. Compare **ECC settings** between U-Boot, the kernel and the ROM. A mismatch gives ECC errors or garbage.
5. Check **bad-block counts** and whether the volume (`rootfs`) exists (`ubinfo -a`).
6. Check that the image was written with `ubiformat` or `nandwrite`, not `dd`, and that nothing was written over bad blocks.
7. Check for an interrupted write (power cut), and whether UBI reports a recovery.

### 24.8 Likely questions with short answers

| Question | Short answer |
| --- | --- |
| MTD versus a block device? | MTD exposes raw flash with erase blocks, pages, OOB and bad blocks. A block device is a randomly rewritable array of sectors, where the device hides flash details. |
| Why not ext4 on raw NAND? | No erase-before-write handling, no wear leveling, no bad-block handling. Blocks would die early and bad blocks would corrupt data. |
| What does UBI add over MTD? | Wear leveling across the whole device, bad-block handling, volumes, scrubbing and atomic updates. |
| LEB versus PEB? | PEB is the physical erase block. LEB is the logical block UBI exposes, slightly smaller because of the two headers. |
| Dynamic versus static wear leveling? | Dynamic spreads new writes over low-wear blocks. Static also relocates rarely changed data so those blocks take part in wear leveling. |
| What if a block goes bad at runtime? | UBI marks the PEB bad and remaps the LEB to a reserved PEB. If the reserve runs out, the device goes read-only. |
| What is read disturb and the fix? | Repeated reads flip bits in neighbouring pages. ECC corrects them, and UBI scrubs the block to fresh flash when it sees `-EUCLEAN`. |
| Who computes ECC? | The on-host NAND controller engine (such as PMECC), software ECC in the kernel, or the chip itself (on-die ECC). The settings must match across ROM, U-Boot and kernel. |
| What is the OOB area? | The spare bytes beside each page, holding ECC bytes, the bad-block marker, and a few free bytes. |
| How does UBIFS survive a power cut? | Journal replay at mount, an index that is never overwritten in place, and UBI atomic LEB changes. Unsynced data in the page cache is lost. |
| Why is UBIFS mount fast? | It replays only the journal and does not scan all the data. UBI attach scans PEBs unless fastmap is used. |
| UBIFS versus JFFS2? | UBIFS keeps its index on flash and scales. JFFS2 scans everything at mount. |
| What is an FTL and where is it? | The firmware inside eMMC, SD, UFS and SSD controllers that maps logical to physical blocks and does wear leveling, garbage collection and ECC. Raw NAND has none, so UBI plays that role. |
| What is TRIM? | Tells the device which blocks are unused, so the FTL can reclaim them and lower write amplification. |
| What is write amplification? | The ratio of data physically written to flash to data the host wrote. |
| eMMC boot partitions? | `boot0` and `boot1`, small hardware partitions the ROM can read, selected in EXT\_CSD. Separate from the user area. |
| What does `fsync` guarantee? | The file's data (and needed metadata) is on durable storage, which means flush or FUA commands reached the device. |
| What is blk-mq? | The multi-queue block layer, with per-CPU submission queues mapped to hardware queues. |
| SLC versus TLC? | SLC stores 1 bit per cell, faster and longer-lived. TLC stores 3, cheaper and denser, but slower, with lower endurance and stronger ECC needs. |
| Safe firmware update? | A/B slots, verify the signature, switch the pointer atomically, trial boot with rollback. |
| Why must U-Boot and the kernel agree on the NAND layout? | Both read and write the same blocks. Different ECC, OOB layout or partition offsets mean corrupted reads or destroyed bad-block markers. |
| What if you don't know something? | "I haven't worked on that directly. The closest I have done is X, and I would start by reading Y." Then stop. |
