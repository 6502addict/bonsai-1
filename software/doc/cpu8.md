---
title: "CPU8 — The Processor"
subtitle: "Programmer's model, instruction set, timing and bus"
author: "Didier Derny"
date: "2026-11-28"
---

# 1. Overview

CPU8 is a minimal 8-bit processor with a 4 KB address space, eight opcodes and a
fixed 2-byte instruction. It is small enough to read in one sitting and complete
enough to run a monitor, a BASIC interpreter and the output of a PL/M compiler.
It is written in VHDL and runs on a Tang Nano 1K (Gowin GW1NZ-LV1).

This document describes **the processor only**: what a program sees and what the
core does on its bus. The memory map of a particular board, its UART, video or
keyboard are *system* matters, not CPU matters; they appear only as examples
(section 8). Related documents:

| Document | Subject |
|---|---|
| `cpu8asm` | the assembler |
| `cpu8opt` | the assembly-text optimiser |
| `tools` | `tomon`, `hex2vhd` and the other small tools |
| `plm8` | the PL/M language and its compiler |

| Item | Value |
|---|---|
| Data width | 8 bits |
| Address width | 12 bits, byte addressed (4096 bytes) |
| Visible registers | `A` (8-bit accumulator), `C` (carry, 1 bit), `PC` (12 bits) |
| Derived conditions | `Z` (A = 0) and `N` (bit 7 of A), computed on demand, not stored |
| Instruction | always 2 bytes, big-endian |
| Stack | none in hardware (PDP-8 style subroutine call) |
| Interrupts | none |
| State at reset | `PC = 000`, `A = 00`, `C = 0`, running |

The design follows the PDP-8 and the TX-0: few instructions, one accumulator, no
stack, and microcoded bit masks (the `OPR` class) for everything that does not
fit in an opcode.

# 2. Programmer's model

A program sees three registers: the accumulator `A`, the carry `C` and the
program counter `PC`. All address arithmetic is modulo 4096. Instructions may
start at any address; no alignment is required.

## 2.1 Instruction word

Every instruction is two bytes, high byte first:

```
byte 0:  o2 o1 o0  I  a11 a10 a9 a8
byte 1:  a7 a6 a5 a4 a3 a2 a1 a0

word = (opcode << 13) | (I << 12) | address12
```

The three opcode bits select one of eight operations, `I` selects indirect
addressing (or the second `OPR` group), and the low 12 bits are the address (or,
for `OPR`, a mask of micro-operations).

## 2.2 Addressing

- **Direct** (`I = 0`): the effective address `EA` is the 12-bit field.
  Assembler form: `lda 0F00`.
- **Indirect** (`I = 1`): the field points to a 2-byte pointer in memory, **high
  byte first**; only the low 4 bits of the high byte are used. `EA` is the value
  of that pointer. Assembler form: `lda i ptr`.

There is no immediate mode, no index register and no relative mode. A constant
is read from a memory cell; the assembler automates this with a pool of
constants (see the assembler manual, "Literals"). The CPU itself knows nothing
about it.

## 2.3 Registers

| Register | Width | Notes |
|---|---|---|
| `A` | 8 bits | accumulator, the only data register |
| `C` | 1 bit | carry: set by `ADC`, `INC`, `RAR`, `RAL`, `CLC`, `CMC`; used as carry-in by `ADC` |
| `PC` | 12 bits | next instruction address, advances by 2 |

There is no flag register. The tests `Z` (A = 0) and `N` (bit 7 of A) are
evaluated directly from `A` by the skip instructions of `OPR` group 2. `LDA`,
`STA`, `NOR` and `JMP` do not change `C`.

## 2.4 Subroutines without a stack

`JSR adr` works as on the PDP-8. The return address is stored in the first two
bytes of the subroutine, and execution starts at `adr + 2`. The subroutine
returns with `jmp i adr`. Consequences:

- A routine cannot call itself, directly or not: there is **no recursion**.
- A subroutine cannot live in ROM, since its first two bytes are written.
- Subroutines are cheap: no stack pointer, no push or pop.

# 3. Instruction set

Seven opcodes do real work, one is reserved, and the `OPR` class packs everything
else into a bit mask. In the word column, `adr` is the 12-bit address; with
`I = 1` add `1000` to the word.

| Op | Mnemonic | Word (I = 0) | Effect |
|---|---|---|---|
| 0 | `LDA` | `0000` + adr | `A ← M[EA]` |
| 1 | `STA` | `2000` + adr | `M[EA] ← A` |
| 2 | `ADC` | `4000` + adr | `A ← A + M[EA] + C`, `C ←` carry out |
| 3 | `NOR` | `6000` + adr | `A ← NOT (A OR M[EA])`, `C` unchanged |
| 4 | `JMP` | `8000` + adr | `PC ← EA` |
| 5 | reserved | `A000` | executes as a 2-cycle `NOP` |
| 6 | `JSR` | `C000` + adr | save return address in `M[EA]`, `M[EA+1]`; `PC ← EA + 2` |
| 7 | `OPR` | `E000` + mask | operations on `A` and `C`, conditional skips, halt |

**`ADC` always adds the carry in**, like `ADC` on the 6502. For a plain addition
execute `CLC` first. This is what makes multi-byte arithmetic possible. (The
assembler include file `ops.inc` defines a macro `add` that is `clc` followed by
`adc`; it is not an instruction.)

**`JSR adr`** stores `PC'[11:8]` in `M[EA]` (upper nibble 0) and `PC'[7:0]` in
`M[EA+1]`, where `PC'` is the address of the instruction after the `JSR`, then
continues at `EA + 2`. A subroutine reserves its first two bytes for the return
address and returns with `jmp i` on its own address.

## 3.1 OPR group 1 (I = 0): operations on A and C

The word is `E000` plus a mask. Several bits may be set in one instruction. They
execute in the order of the table.

| Mask | Mnemonic | Effect |
|---|---|---|
| `800` | `CLA` | `A ← 0` |
| `400` | `CLC` | `C ← 0` |
| `200` | `CMA` | `A ← NOT A` |
| `100` | `CMC` | `C ← NOT C` |
| `080` | `INC` | `A ← A + 1`, `C ←` carry out |
| `040` | `RAR` | rotate `C:A` right by one bit (9 bits) |
| `020` | `RAL` | rotate `C:A` left by one bit (9 bits) |

`RAR` sets `C ← A0` and `A ← C : A7..A1`. `RAL` sets `C ← A7` and
`A ← A6..A0 : C`. With both set, no rotation happens. The low five mask bits are
reserved and must be 0. An undefined bit or combination does nothing and never
raises an error: this is how new operations will be added.

Frequent combinations have names in the assembler:

| Name | Equals | Word | Effect |
|---|---|---|---|
| `NOP` | | `E000` | nothing |
| `SEC` | `CLC CMC` | `E500` | `C ← 1` |
| `NEG` | `CMA INC` | `E280` | `A ← −A` |
| `LDM1` | `CLA CMA` | `EA00` | `A ← FF` |

## 3.2 OPR group 2 (I = 1): conditional skips and halt

The word is `F000` plus a mask. You select one or more conditions, evaluated on
`A` and `C` as they were at the start of the instruction.

| Mask | Mnemonic | Condition |
|---|---|---|
| `800` | `SKZ` | `A = 0` |
| `400` | `SKN` | bit 7 of `A` is 1 (negative) |
| `200` | `SKC` | `C = 1` |
| `100` | `REV` | reverse the sense of the test |
| `080` | `HLT` | stop the CPU until reset |

Without `REV`, the next instruction is skipped if at least one selected
condition is true. With `REV`, it is skipped if none of them is true. With no
condition selected, `REV` alone skips always. A skip always jumps exactly 2
bytes, because every instruction has 2 bytes.

| Name | Equals | Word | Skips the next instruction if |
|---|---|---|---|
| `SKP` | `REV` | `F100` | always |
| `SNZ` | `REV SKZ` | `F900` | `A ≠ 0` |
| `SNC` | `REV SKC` | `F300` | `C = 0` |
| `SPA` | `REV SKN` | `F500` | `A ≥ 0` |

A full conditional jump is a test followed by a `JMP`. Because the test skips
the `JMP` when its condition is **true**, read the pair like this:

| To jump to `X` when | Write |
|---|---|
| `A = 0` | `snz` then `jmp X` |
| `A ≠ 0` | `skz` then `jmp X` |
| `C = 1` | `snc` then `jmp X` |
| `C = 0` | `skc` then `jmp X` |
| `A < 0` (bit 7 set) | `spa` then `jmp X` |
| `A ≥ 0` | `skn` then `jmp X` |

The include file `branch.inc` wraps these pairs as `beq`, `bne`, `bcc`, `bcs`,
`bmi`, `bpl` and `bra` (two words each, any distance).

# 4. Timing

One bus cycle is one memory access. Every instruction starts with two reads
(byte 0 at `PC`, byte 1 at `PC+1`). An indirect access adds two pointer reads
(high byte, then low byte).

| Instruction | Direct | Indirect |
|---|---|---|
| `LDA`, `ADC`, `NOR`, `STA` | 3 | 5 |
| `JMP` | 2 | 4 |
| `JSR` | 4 | 6 |
| `OPR`, reserved opcode | 2 | not applicable |

The number of clock periods per bus cycle depends on the system. With a
synchronous block RAM one bus cycle lasts two clock periods (see section 5,
signal `ce`).

# 5. Bus interface of the core

The core `cpu8` has a simple 6502/6800 style bus. The signal names below follow
the original specification; check them against `cpu8.vhd` before wiring the core
into another design.

| Signal | Direction | Meaning |
|---|---|---|
| `clk` | in | system clock, rising edge |
| `rst` | in | reset, active high |
| `ce` | in | cycle enable: with `ce = 0` the CPU freezes its state, which adds wait states |
| `addr[11:0]` | out | address, stable during the whole bus cycle |
| `data_in[7:0]` | in | sampled at the end of the cycle |
| `data_out[7:0]` | out | valid during writes |
| `rw` | out | 1 = read, 0 = write |
| `vma` | out | always 1 (6800 compatibility) |

With a synchronous RAM, the system toggles `ce` at every clock: the address
changes, the RAM output settles, and the CPU samples `data_in` on the next
enabled edge. A slow peripheral is handled the same way, by holding `ce` low.

The core has no I/O instruction and no I/O space. Peripherals are ordinary
memory locations decoded by the system. The core has no interrupt input.

# 6. Common idioms

There is no `AND`, `OR`, `XOR` or `SUB`. They are built from `NOR`, `CMA` and
`ADC`. The following fragments were assembled and run in the simulator.

```
/ AND: x AND y = NOR(NOT x, NOT y)
        lda x
        cma
        sta t
        lda y
        cma
        nor t

/ OR: x OR y = NOT NOR(x, y)
        lda x
        nor y
        cma

/ unsigned compare, 8 bits: C = 1 when x >= y
        lda y
        cma
        sta ny
        sec
        lda x
        adc ny

/ 16-bit negate of (hi:lo)
        lda lo
        neg             / the carry out of the INC stays in C
        sta lo
        lda hi
        cma
        adc (0)         / adds that carry (ADC, not the macro ADD)
        sta hi

/ 16-bit increment of (hi:lo)
        lda lo
        inc
        sta lo
        lda hi
        adc (0)
        sta hi
```

XOR is `NOR(AND(x, y), NOR(x, y))`. A subtraction `x - y` is
`NOT(NOT x + y)`: this is what the macro `sub` of `ops.inc` does. A 16-bit
comparison chains the carry through the low and high bytes. For a signed
comparison, flip the sign bit of both operands first (add `80` to each), then
compare as unsigned.

A rotation through `C` gives access to any bit. To wait for bit 1 of a status
register:

```
wait,   lda status
        rar             / C = bit 0
        rar             / C = bit 1
        skc             / skip the jmp when C = 1
        jmp wait
```

# 7. A worked example: 16-bit addition

The carry makes multi-byte arithmetic direct. The low bytes are added with `C`
cleared, and the carry out of that addition goes into the high-byte addition
because `ADC` always includes `C`.

```
/ 16-bit addition: (ahi:alo) + (bhi:blo) -> (rhi:rlo)
rlo=0F40
rhi=0F41

        300/
        clc                 / no carry into the low byte
        lda alo
        adc blo             / low bytes, carry out in C
        sta rlo
        lda ahi
        adc bhi             / high bytes plus that carry
        sta rhi
        hlt

alo,    byte 0FF            / 00FF
ahi,    byte 00
blo,    byte 01             / 0001
bhi,    byte 00
```

With `00FF + 0001` the program leaves `00` in `0F40` and `01` in `0F41`, the
result `0100`. (Assembled with `cpu8asm`, run in `cpu8sim`, memory checked with
`-d F40-F41`.)

# 8. Systems built around the core

The core defines no memory map. Two systems of this project, for illustration:

| System | Peripherals at the top of memory |
|---|---|
| nanosys (`cpu8_top`) | `FF0`/`FF1` UART (MC6850 subset), `FF2`/`FF3` address translation (index / physical page), `FF4`–`FF7` I2C master |
| Bonsai 1 (cpu8 + PLM8 + monitor + 40×24 text screen) | `FF0`/`FF1` console (serial and keyboard merged), `FF2`/`FF3` printer port, `FF4`/`FF5` keyboard, `FF6` screen status (bit 7 busy) / `FF7` screen data (`0C` = clear and home) |

On both, the processor starts at `000`, where the monitor sits (see the tools
manual). The simulator `cpu8sim` presents a UART at `FF0`/`FF1` and a printer
port at `FF2`/`FF3`; every other address is plain memory.

# Appendix A: Quick reference

Add `1000` to a memory-reference word for indirect addressing. `adr` is the
12-bit address.

| Mnemonic | Word | Effect |
|---|---|---|
| `LDA adr` | `0` + adr | `A ← M[EA]` |
| `STA adr` | `2` + adr | `M[EA] ← A` |
| `ADC adr` | `4` + adr | `A ← A + M[EA] + C` |
| `NOR adr` | `6` + adr | `A ← NOT (A OR M[EA])` |
| `JMP adr` | `8` + adr | `PC ← EA` |
| `JSR adr` | `C` + adr | return address to `M[EA..EA+1]`, `PC ← EA + 2` |
| `NOP` | `E000` | nothing |
| `CLA` `CLC` `CMA` `CMC` `INC` `RAR` `RAL` | `E800` `E400` `E200` `E100` `E080` `E040` `E020` | combinable by adding the masks |
| `SEC` `NEG` `LDM1` | `E500` `E280` `EA00` | `C ← 1`, `A ← −A`, `A ← FF` |
| `SKZ` `SKN` `SKC` `REV` `HLT` | `F800` `F400` `F200` `F100` `F080` | skip conditions, halt |
| `SKP` `SNZ` `SNC` `SPA` | `F100` `F900` `F300` `F500` | skip always, if `A ≠ 0`, if `C = 0`, if `A ≥ 0` |
