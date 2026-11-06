## 9. ARM vs MIPS basics

| | ARM (ARMv7 / Cortex-A) | MIPS (e.g. MT7621, mipsel) |
|---|---|---|
| Type | RISC, load/store | RISC, load/store |
| Registers | R0–R12 general, R13 = SP, R14 = LR, R15 = PC | 32 GPRs: `$zero`, `$at`, `$v0-1`, `$a0-3`, `$t0-9`, `$s0-7`, `$gp`, `$sp`, `$fp`, `$ra` |
| Status | CPSR/SPSR flags (N,Z,C,V) | **No flags register**: compare-and-branch (`beq`, `bne`), `slt` sets a register |
| Instruction set | ARM (32-bit), Thumb/Thumb-2 (16/32-bit) | Fixed 32-bit; formats R, I, J (also microMIPS/MIPS16) |
| Special features | Conditional execution on most instructions, barrel shifter | **Branch delay slot** (the instruction after a branch always executes) |
| Modes | User, FIQ, IRQ, Supervisor, Abort, Undefined, System | Kernel/Supervisor/User, exceptions handled through **CP0** |
| Exceptions | Vector table (reset, undefined, SVC, prefetch/data abort, IRQ, FIQ) | Single general exception vector, cause in CP0 Cause register |
| Syscall | `svc` | `syscall` |
| MMU | Page tables, TLB hardware-refilled | TLB, **software-refilled** |
| Memory map | Set by the SoC | Fixed segments: **KSEG0** (cached, unmapped), **KSEG1** (uncached, unmapped), KUSEG/KSEG2 (mapped) |
| 64-bit | AArch64 (x0–x30) | MIPS64 |
| Endianness | Both (Linux mostly LE) | Both (`mipsel` is LE, which OpenWrt MT7621 uses) |

Bring up these points:
- Calling convention: ARM passes args in R0–R3, and MIPS o32 in `$a0–$a3`.
- Pipeline: the classic 5 stages (IF, ID, EX, MEM, WB), and hazards (data, control, structural), forwarding, and stalls. The delay slot is MIPS's answer to the control hazard.
- Cache: I-cache/D-cache, write-through vs write-back, and why DMA needs cache maintenance.
- Boot: ARM resets to vector 0x0 (or high vectors). MIPS resets to `0xBFC00000` (uncached KSEG1), which is where the bootloader lives.
- Your MT7621 is a MIPS 1004Kc, dual-core with multi-threading, which you can say you work with directly.
