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


## Operator precedence (high → low)
**Mnemonic:** Unary > Arithmetic > Shift > Relational > Equality > Bitwise (& ^ |) > Logical (&& ||) > Ternary > Assignment > Comma.

**Classic traps:**
- `if (x & MASK == 0)` parses as `x & (MASK == 0)`. Always write `(x & MASK) == 0`.
- `1 << 2 + 3` is `1 << 5`, because `+` binds tighter than `<<`.
- `*p++` is `*(p++)`: it derefs the old pointer, then increments the pointer.
- `(*p)++` increments the value.
- `*++p` increments the pointer first, then derefs.
- `a = b, c` is `(a = b), c`.
- `i = i++ + ++i` is undefined behaviour (no sequence point).
- `&&` and `||` short-circuit: `if (p && p->x)` is safe.

## Structure padding and reordering
Each member is aligned to its own size, and the struct size is padded to a multiple of its largest member's alignment.

```c
struct A { char a; int b; char c; };   // 1+3pad +4 +1+3pad = 12 bytes
struct B { int b; char a; char c; };   // 4 +1+1+2pad       = 8 bytes  (reordered)
struct __attribute__((packed)) C { char a; int b; char c; }; // 6 bytes, but unaligned access (slow, or a fault on some ARM/MIPS)
```
- **Rule to reorder:** declare members from largest to smallest.
- Packed structs are used for protocol headers and hardware registers, and can cause unaligned-access faults on MIPS.
- `offsetof(type, member)` gives the member offset.

```c
#define offsetof(T, m)  ((size_t)&(((T *)0)->m))
#define container_of(ptr, T, m)  ((T *)((char *)(ptr) - offsetof(T, m)))
```

## Union
All members share the same memory, and the size is that of the largest member (plus padding).

```c
union U { int i; char c[4]; float f; };   // sizeof = 4

```
Use cases:
- Register views (whole 32-bit register vs individual bytes or bit-fields)
- Type punning
- Tagged unions: `struct { enum type t; union { int i; float f; } v; }`
- Saving memory

Only the last-written member is safe to read (technically), though type punning through a union is allowed in C.

## Enum
```c
enum color { RED, GREEN = 5, BLUE };   // RED=0, GREEN=5, BLUE=6 (auto-increments)
enum color c = RED;
```
- Enum constants are ints. `sizeof(enum)` is typically 4.
- C doesn't enforce type safety, so you can assign any int.
- Enum vs `#define`: enums are scoped by the compiler, visible in the debugger, and auto-numbered. `#define` is just text substitution.
- Enums are good for state machines and error codes.
- Bit-fields: `struct { unsigned a:3; unsigned b:5; }`. The layout is implementation-defined, so don't use them across platforms or endianness.

## sizeof without `sizeof`
```c
#define my_sizeof(x)  ((char *)(&(x) + 1) - (char *)&(x))     // for a variable
#define my_sizeof_type(t)  ((size_t)((t *)0 + 1))             // for a type (pointer arithmetic from address 0)
```
Reason: `&x + 1` moves the pointer by a full object, so casting both to `char *` and subtracting gives the size in bytes.

## Other tricky C questions
- **Swap without a temp:**
    `a ^= b;
     b ^= a;
     a ^= b;` (fails if `a` and `b` are the same variable).
        Or
    `a = a + b;
     b = a - b;
     a = a - b;
    `
- **Const pointers:**
  - `const int *p`: the data is const.
  - `int *const p`: the pointer is const.
  - `const int *const p`: both are const.
- **`volatile`:** 
    the compiler must not optimize the accesses. Use it for HW registers, ISR-shared variables, and memory-mapped I/O. It does NOT give atomicity or memory barriers.
- **`static`:**
  - Inside a function it keeps its value between calls (stored in .data/.bss).
  - At file scope it gives internal linkage.
- **`sizeof` gotchas:**
  - `sizeof(arr)` is the whole array, but an array passed to a function decays to a pointer, so you get 4 or 8.
  - `sizeof('a')` is 4 in C (2... no, it's `int`, so 4).
- **Memory layout:** 
        stack (grows down).
        heap (grows up),
        bss (uninitialized/zero),
        data (initialized),
        text,
- **Signed/unsigned trap:** `-1 < 1u` is false, because -1 is converted to unsigned.
- **Function pointer:** `int (*fp)(int, int) = add;`
- **Array of pointers vs pointer to array:** `int *a[5]` vs `int (*a)[5]`.
- **`memcpy` vs `memmove`:** `memmove` handles overlapping regions.
- **Endianness conversion:** `htonl`, `ntohs`, or by hand: `((x>>24)&0xff) | ((x>>8)&0xff00) | ((x<<8)&0xff0000) | (x<<24)`

```c
int a[5]; printf("%p %p", a + 1, &a + 1);
```
`a+1` moves 4 bytes (next element), and `&a+1` moves 20 bytes (the whole array). `&a` is a pointer to `int[5]`.


```c
printf("%c %c", "abc"[1], 1["abc"]);
```
`b b`. `a[i]` is defined as `*(a+i)`, which is commutative.


```c
printf("%s", "abcdef" + 2);
```
`cdef`.


```c
printf("%d", 5 > 3 > 1);
```
`0`, because it's `(5>3)>1`, i.e. `1>1`.


```c
unsigned int u = 1; int i = -1;
if (i < u) puts("less"); else puts("not less");
```
`not less`. `i` is converted to unsigned, giving a huge value. The same reason `sizeof(int) > -1` is 0.


```c
char c = 200; printf("%d", c);
```
Usually `-56` (plain `char` is signed on x86/ARM-Linux/MIPS, but unsigned on some ARM ABIs). Use `unsigned char` for raw bytes.


```c
printf("%zu", sizeof('a'));
```
---
