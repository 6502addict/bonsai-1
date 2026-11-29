---
title: "PLM8 — Programming the CPU8 in PL/M"
subtitle: "Language manual, compiler, run time and console library (version 0.4)"
author: "Didier Derny"
date: "2026-11-28"
---

# 1. Introduction

PLM8 is a subset of PL/M-80, the systems language Intel designed for the 8080,
with a compiler `plm8` that produces CPU8 assembly text. It is the language of
the monitor `cmon`, of the games of the Bonsai 1 system and of most new
programs.

Why PL/M suits the CPU8:

- Variables and parameters are **static**: each one is a fixed memory cell. The
  CPU8 has no stack and no index register, so this costs nothing.
- A procedure is not re-entrant: **there is no recursion**, as in PL/M-80. The
  compiler checks the call graph and refuses it.
- Types are explicit: `BYTE` (8 bits) and `ADDRESS` (16 bits).
- Everything a systems program needs is there: absolute addresses for devices,
  pointers (`BASED`), arrays, tables, `DO CASE`.

The compiler is one C file, one pass, recursive descent, with no library. It is
used together with the optimiser and the assembler:

```
plm8 -o 300 -I inc prog.plm > prog.raw.asm
cpu8opt prog.raw.asm        > prog.asm
cpu8asm -Iinc prog.asm                       (writes prog.hex)
tomon prog.hex prog.mon                      (text for the monitor)
```

Related manuals: the processor (`cpu8`), the assembler (`cpu8asm`), the optimiser
(`cpu8opt`) and the small tools (`tools`).

## 1.1 A first program

```
/* demo.plm : squares and a message */
$INCLUDE ('console.inc')

DECLARE msg (*) BYTE DATA ('Squares', 0);
DECLARE i BYTE;
DECLARE sq ADDRESS;

CALL put$string(.msg);
CALL put$crlf;
DO i = 1 TO 10;
    sq = DOUBLE(i) * i;
    CALL put$dec(sq);
    CALL put$char(' ');
END;
CALL put$crlf;
HALT;
```

Compiled with `plm8 -o 300 -I inc demo.plm`, optimised and assembled, it is 600
bytes and prints:

```
Squares
1 4 9 16 25 36 49 64 81 100
```

The statements outside any procedure form the **main program**. It starts at the
origin (`-o`, default 300 hexadecimal). When
the main program ends without `HALT` or `JUMP`, control jumps to address 0, the
monitor.

# 2. Lexical rules

| Item | Rule |
|---|---|
| Comments | `/* ... */`, anywhere a blank may be |
| Names | letters, digits and `$`; `put$char` is one name. The case is not significant |
| Decimal number | `10`, `255` |
| Hexadecimal | a digit, then hex digits, then `H`: `0FFH`, `300H` (it must start with a digit) |
| Binary | `101B` |
| Character | `'A'` is the number 65. One character only |
| String | `'text'` only inside `DATA ( ... )`; `''` is a quote inside a string |
| Statement end | `;` |
| Directives | a line starting with `$INCLUDE` (section 10). Any other `$word` is an error |

A constant up to 255 is a BYTE, above 255 an ADDRESS (section 5).

Names are mapped by the compiler to names the assembler accepts (`g12`, `p3`,
`l7`...) and the PL/M name is written in a comment (`g1, byte 000 / x`). You
never see them unless you read the generated assembly.

# 3. Program structure

A program is a list of declarations, procedure definitions and statements, in
any order **provided that a name is declared before it is used**. In particular a
procedure must be defined before the first `CALL` of it.

```
DECLARE counter BYTE;                     /* global variable */

bump: PROCEDURE (n) BYTE;                 /* a function */
    DECLARE n BYTE;                       /* its parameter, declared inside */
    counter = counter + n;
    RETURN counter;
END bump;

counter = 0;                              /* main program */
CALL bump(3);
```

All variables declared outside a procedure are global. Variables declared inside
a procedure are local to it, but still static: they keep their value between two
calls, and are **not** initialised at each call. A name used in a procedure that
is not declared there is looked up among the globals.

Warning: a procedure that uses a global such as `i` as a loop variable changes
the `i` of its caller. Declare the loop variable inside the procedure.

# 4. Declarations

```
DECLARE name BYTE;                        a variable
DECLARE (a, b, c) BYTE;                   three variables
DECLARE name BYTE INITIAL (5);            a variable with a start value
DECLARE name ADDRESS;                     a 16-bit variable
DECLARE name BYTE AT (0FF0H);             a variable at a fixed address (a device)
DECLARE name (10) BYTE;                   an array of 10 bytes, index 0 to 9
DECLARE name (*) BYTE DATA ('abc', 0DH, 0);   array filled by DATA, size from the data
DECLARE name (10) BYTE DATA (1, 2, 3);    the rest of the array is zero
DECLARE name (10) BYTE AT (0300H);        an array at a fixed address
DECLARE name LITERALLY 'text';            a macro (section 10)
DECLARE c BASED p BYTE;                   the byte at the address held in p
```

Several declarations can share one statement, separated by commas:

```
DECLARE cr LITERALLY '0DH', lf LITERALLY '0AH', FOREVER LITERALLY 'WHILE 1';
```

Static data is allocated after the code. A variable declared `INITIAL` or with
`DATA` is part of the program image, so it is loaded together with the code; any
other variable is written as 0 in the image, but should be set by the program
before use (a program may be run twice, and the RAM keeps the values of the
first run). An array may have 1 to 4095 elements; one of ADDRESS, 1 to
2047.

`AT` places a variable at a fixed address and allocates nothing. It is how a
device register is named:

```
DECLARE console$status BYTE AT (0FF0H);
DECLARE console$data   BYTE AT (0FF1H);
```

# 5. Types

## 5.1 BYTE

An unsigned 8-bit value. Arithmetic on two BYTEs wraps at 256.

## 5.2 ADDRESS

An unsigned 16-bit value, stored in two bytes, **low byte first** (`name`,
`name+1`). It is declared like a BYTE: as a variable, a parameter, a function
result, with `INITIAL` or `AT`.

```
DECLARE (n, total) ADDRESS;
DECLARE k ADDRESS INITIAL (1234);
average: PROCEDURE (sum, count) ADDRESS;
    DECLARE (sum, count) ADDRESS;
    RETURN sum / count;
END average;
```

Conversion rules:

- An operation with an ADDRESS operand is done on 16 bits, the other operand
  being zero-extended.
- Two BYTEs give a BYTE (the result wraps at 256). To get a 16-bit result from
  two bytes use `DOUBLE`: `DOUBLE(x) * 1000`.
- An ADDRESS where a BYTE is wanted (assignment, argument) **loses its high byte**, as in PL/M-80. A constant above 255 is
  refused there.
- A constant expression is computed on 8 bits unless a constant above 255 is in
  it.

Built-in functions on 16 bits:

| Function | Result |
|---|---|
| `LOW(x)` | the low byte of `x` (a BYTE) |
| `HIGH(x)` | the high byte of `x` (a BYTE) |
| `DOUBLE(b)` | a BYTE as an ADDRESS, with no 8-bit wrap |
| `SHR(x, n)`, `SHL(x, n)` | shift by a **constant** `n` (0 to 16) |
| `LENGTH(name)` | the number of elements of an array (a constant) |

**Shifts on a BYTE stay 8 bits wide**: `SHL(speed, 8)` on a BYTE is 0. To get a
16-bit result, put the value in an ADDRESS variable first:

```
ticks = speed;                /* ticks is an ADDRESS */
ticks = SHL(ticks, 8);
```

# 6. Expressions

## 6.1 Operators

In increasing order of precedence:

| Operators | Meaning |
|---|---|
| `OR`, `XOR` | bitwise |
| `AND` | bitwise |
| `NOT` | bitwise complement (unary) |
| `=` `<>` `<` `>` `<=` `>=` | comparisons, **unsigned**; the result is `0FFH` (true) or 0 |
| `+` `-` | addition, subtraction (unary `-` too) |
| `*` `/` `MOD` | multiplication, division, remainder |

Parentheses group. All operations are unsigned.

A comparison used as a value gives `0FFH` (true) or `0`. A condition that is
**not** a comparison (`IF flag THEN`) is true when **bit 0 is 1**, as in
PL/M-80. Write `IF x <> 0 THEN` when you mean "non-zero". The same rule applies
to `DO WHILE`.

## 6.2 Multiplication and division

The CPU8 has no multiply or divide instruction. `*`, `/` and `MOD` call two
small routines (the **run time**), added to the program only when it uses them:

| Routine | Size | Notes |
|---|---|---|
| `mul16` | 37 words | a product keeps the low 16 bits |
| `div16` | 51 words | division by zero gives quotient `0FFFFH` and the dividend as remainder (no error) |

Plus 7 bytes of work cells. A multiplication takes about 100 instructions (up to
330 when the multiplier has many bits set), a division about 600 (16 rounds of
shift, compare and subtract). `* 2^k`, `/ 2^k` and `MOD 2^k` with a constant are
done with shifts and `AND`, with no call. `*`, `/` and `MOD` on two BYTEs are
computed on 16 bits and the result is cut to a BYTE.

On a CPU this small, prefer shifts and additions in inner loops, and `put$dec8`
(section 12) over `put$dec`.

## 6.3 Constants, addresses and function calls

- `name(e)` is an element of an array; `name` alone is a scalar.
- `.name` is the **address** of a variable (an ADDRESS), `.array(k)` of an element
  (`k` constant), `.procedure` of the first instruction of a procedure:
  `p = .buf + 5;`
- `f(a, b)` calls a function; a function call cannot appear in its own
  arguments (`f(f(1))` is refused).

# 7. Statements

| Statement | Form |
|---|---|
| assignment | `x = expression;` `name(i) = expression;` |
| conditional | `IF e THEN s` and `IF e THEN s ELSE s` |
| block | `DO; ... END;` |
| loop | `DO WHILE e; ... END;` |
| counted loop | `DO i = a TO b [BY c]; ... END;` |
| selection | `DO CASE e; s0; s1; ... END;` |
| call | `CALL name(args);` |
| return | `RETURN;` `RETURN e;` |
| jump | `JUMP address;` |
| stop | `HALT;` |
| empty | `;` |

Each branch of an `IF` is **one statement**: use `DO; ... END;` for several.

```
IF x > 10 THEN
    DO;
    CALL put$char('!');
    x = 0;
    END;
ELSE
    x = x + 1;
```

## 7.1 Loops

`DO WHILE e;` tests before each round. An empty body is a waiting loop:

```
DO WHILE (console$status AND 1) = 0;
END;
```

`DO i = a TO b [BY c];` counts upward from `a` to `b` inclusive, by `c` (default
1). A BYTE `i` counts on 8 bits, an ADDRESS `i` on 16 bits (`BY` up to 65535).

An endless loop needs a definition at the top of the file:

```
DECLARE FOREVER LITERALLY 'WHILE 1';
...
DO FOREVER;
    ...
END;
```

## 7.2 DO CASE

`DO CASE e;` runs the statement whose number is the value of `e` (0 for the
first). Each case is one statement: a call, an assignment, an `IF`, a block
`DO; ... END;` or another `DO CASE`. An empty statement `;` is a case that does
nothing. A value of `e` beyond the last case **does nothing** (PL/M-80 leaves it
undefined). A `DO CASE` needs at least one statement and has 64 at most. An
ADDRESS selector is cut to its low byte.

```
DO CASE command;
    CALL do$dump;           /* 0 */
    CALL do$go;             /* 1 */
    DO;                     /* 2 */
        CALL put$char('?');
        CALL put$crlf;
    END;
END;
```

The code keeps the selector in a hidden BYTE variable, jumps over the statements
to a chain of tests placed after them, and each test goes back to its statement.
A case costs about 4 words, and the last ones a few more instructions to reach:
there is no jump table, since the CPU8 has no index register.

## 7.3 JUMP and HALT

`JUMP address;` jumps without return: `JUMP .tail;`, `JUMP 300H;`, `JUMP 0;`
(back to the monitor). `HALT;` is the instruction `HLT`: only a reset restarts
the machine. A `GOTO` is planned but does not exist yet.

# 8. Procedures

```
name: PROCEDURE (p1, p2) [BYTE | ADDRESS];
    DECLARE p1 BYTE;               /* parameters are declared inside */
    DECLARE p2 ADDRESS;
    ...
END name;
```

- A procedure without a type returns nothing; with `BYTE` or `ADDRESS` it is a
  function, and `RETURN e;` gives the value.
- Parameters and local variables are static cells of the procedure.
- A procedure is defined before it is called, and **cannot call itself**, directly
  or through others (the compiler stops with an error).
- Arrays cannot be passed as such. Pass the **address** of the array in an
  ADDRESS parameter and read it through a `BASED` variable (next section), or
  use a global array and pass the index.

## 8.1 Calling convention

```
caller : lda arg ; sta pNv0 ; jsr pN        arguments go in the cells of the callee
callee : pN, 0                               return address, written by jsr
         ... ; jmp i pN                      return
```

A function returns its value in the accumulator. A function returning an ADDRESS
leaves the low byte in the accumulator and the high byte in the cell `rh`. An
ADDRESS argument goes in the two cells of the parameter.

## 8.2 Procedures that are not called are not generated

The compiler follows the calls from the main program (and `.procedure`
references). A procedure that cannot be reached, and its variables, are left out.
A library may therefore define many procedures and only those used cost memory.
`plm8 -s` lists each procedure with its size, or "not generated".

# 9. Arrays, strings and pointers

## 9.1 Arrays

An array is a block of bytes (or ADDRESS values) in the data area, static like
any variable. An element is reached through one pointer cell:

```
name(3)      lda gN+3                          constant index: 1 word
name(i)      lda i ; clc ; adc (gN&0FF) ; sta ap+1
             lda (gN%100) ; adc (0) ; sta ap ; lda i ap       about 9 words
```

The address is 16 bits, so an array may cross a page. The value to store is
computed before the pointer is set, so `a(a(i)) = a(j) + 1` is correct. There is
**no check of the index at run time**, as in PL/M-80; only a constant index
outside the array is refused by the compiler.

An index may be a BYTE or an ADDRESS (`big(n + 1)`).

## 9.2 Strings

A string is not a type: `'HELLO'` is just a list of bytes inside `DATA`. A
string literal cannot be used inline in an expression or a call; declare it
first:

```
DECLARE hello (*) BYTE DATA ('Hello', 0DH, 0AH, 0);
...
CALL put$string(.hello);
```

(`CALL put$string(.('Hello', 0))` does not exist.)

## 9.3 Arrays of ADDRESS

`DECLARE tab (8) ADDRESS;` is an array of eight 16-bit values (16 bytes). `tab(i)`
is element `i` as a value and as a target; the index is a BYTE or an ADDRESS.
`LENGTH(tab)` is the number of **elements**, `.tab(k)` the address of element `k`.
An initial list gives 16-bit constants, low byte first in memory:

```
DECLARE vec (*) ADDRESS DATA (1234H, 0FFFFH, 5);     3 elements
DECLARE tab (4) ADDRESS AT (0300H);                   at a fixed address
```

Strings are not allowed in the `DATA` of an array of ADDRESS. A read or a write of
an element with a variable index takes about 25 words; with a constant index it is
direct.

## 9.4 BASED variables: pointers

`DECLARE c BASED p BYTE;` makes `c` the byte at the address held in the ADDRESS
variable `p`: a "peek and poke" through a pointer. `p` must be a simple ADDRESS
variable declared before. A BASED variable takes no memory and accepts no `AT`,
`INITIAL` or `DATA`.

```
DECLARE buf (16) BYTE;
DECLARE p ADDRESS;
DECLARE c BASED p BYTE;

p = .buf(3);  c = 33H;       /* buf(3) = 33H */
x = c;                       /* read the byte at p */
c = c + 1;  p = p + 1;       /* walk through memory */
```

Variants: `DECLARE v BASED p (16) BYTE;` is an array starting at `p`;
`DECLARE w BASED p ADDRESS;` is the 16-bit word at `p`; `DECLARE v BASED p (4)
ADDRESS;` is an array of ADDRESS starting at `p`. The size of a based array is
fixed.

This is how a string is printed from its address:

```
put$string: PROCEDURE (s);
    DECLARE s ADDRESS;
    DECLARE c BASED s BYTE;
    DO WHILE c <> 0;
        CALL put$char(c);
        s = s + 1;
    END;
END put$string;
```

# 10. Source-level features

## 10.1 $INCLUDE

A line starting with `$INCLUDE ('file')` (or `("file")`) is replaced by the text
of the file. Included files may include others (8 levels, 64 files in all). A
file is read **once only**: a second `$INCLUDE` of the same file, also through
another path, is ignored, so two libraries may both include `uart.inc`. The file
is searched next to the file that includes it, then in the directories given with
`-I dir` (up to 8). An error inside an included file is reported with its name and
line: `inc/bad.inc:2: error: y is not declared`.

## 10.2 LITERALLY

`DECLARE name LITERALLY 'text';` replaces every later `name` by `text`, like a
macro. The text may contain other literals (8 levels; one that uses itself is
refused). A literal is global.

```
DECLARE FOREVER LITERALLY 'WHILE 1';
DECLARE lines   LITERALLY '9';
```

# 11. Compiler reference

```
plm8 [-s] [-o origin] [-I dir] prog.plm > prog.asm
```

| Option | Effect |
|---|---|
| `-o origin` | address of the first instruction, in hexadecimal (`-o 0` for the monitor; default 300) |
| `-I dir` | search directory for `$INCLUDE` (up to 8; the directory is a separate argument) |
| `-s` | print on the standard error the size of every procedure, the run time, the main program, and "not generated" for the ones left out |

The assembly text goes to the standard output, errors go to the standard error
with the file name and line, and the exit status is non-zero.

Example of `-s` on the first program:

```
plm8: run time (mul/div)     88 words =  176 bytes
plm8: main program           43 words =   86 bytes
plm8: put$char                8 words =   16 bytes
plm8: put$crlf                7 words =   14 bytes
plm8: put$string             23 words =   46 bytes
plm8: put$dec               109 words =  218 bytes
plm8: get$char             not generated (never called)
...
plm8: code 556 bytes, data 37 bytes (literals not counted)
```

## 11.1 Generated code and memory

The assembly text has this layout:

```
/ generated by plm8 from prog.plm : do not edit
INCLUDE "branch.inc"
INCLUDE "ops.inc"
monit=0                      the monitor, jump target at the end of the main program
g1=0FF0                      AT variables become equates
0300/                        the origin
   ...main program...        ends with  jmp monit
/ ---- twice ----            one block per procedure
p1,   0                      return cell, then the body
   ...
/ ---- data ----             variables, arrays, constants
g2,   byte 000       / x
```

Assemble it with `cpu8asm -I<dir of branch.inc and ops.inc>`. The first line of
a `.plm` file may carry options for the generic makefile:

```
/* PLM8ARGS: -o 300 -I ../../includes */
```

The patterns below are produced by the compiler (a word is 2 bytes):

| PL/M | cpu8 code | words |
|---|---|---|
| `x = y` | `lda y ; sta x` | 2 |
| `x = x + c` | `lda x ; add (c) ; sta x` | 4 |
| `a AND c` | `lda a ; cma ; nor (~c)` | 3 |
| `a OR b` | `lda a ; nor b ; cma` | 3 |
| `a - b` | `lda b ; cma ; sta t ; lda a ; sec ; adc t` | 6 |
| `a < c` (constant c) | `lda a ; sec ; adc (~c) ; bcs else` | 5 |
| `e = 0` as a condition | the accumulator is tested directly: `beq` / `bne` | 2 |
| `SHR(x, 1)` | `clc ; rar` | 2 |
| `CALL p(e)` | `<e> ; sta pNv0 ; jsr pN` | 2 + e |
| `n = n + 1` (ADDRESS) | `lda n ; add (01) ; sta n ; lda n+1 ; adc (0) ; sta n+1` | 7 |
| `n = n - m` (ADDRESS) | `lda n ; sub m ; sta n ; lda n+1 ; sbc m+1 ; sta n+1` | 11 |
| `SHR(n, 1)` (ADDRESS) | `lda n+1 ; clc ; rar ; sta n+1 ; lda n ; rar ; sta n` | 7 |
| `n = a * b` | `... lda a ; sta rta ... lda b ; sta rtb ... jsr mul16 ...` | 10–20 |

## 11.2 Errors

Errors stop the compiler, with the file and line. The usual ones:

| Message | Cause |
|---|---|
| `y is not declared` | a name used before its declaration (also a procedure called before it is defined: `later is not a procedure`) |
| `the constant 300 does not fit in a BYTE` | a constant above 255 where a BYTE is wanted |
| `f calls itself : ... recursion is not possible` | a procedure that calls itself, directly or not |
| `';' expected` | a missing semicolon (reported on the next line) |
| a constant index outside an array | `a(10)` for an array of 10 |
| a division by a constant zero | |
| `DO CASE` without a statement | |

# 12. The console library: console.inc

`console.inc` is the library of the Bonsai 1 console, in PLM8. Include it with
`$INCLUDE ('console.inc')` and compile with `-I` pointing at its directory. Only
the procedures that are called are generated.

The console is the pair of registers `FF0` (status) and `FF1` (data). The
hardware gives the first source that has a character, the keyboard or the serial
line, so a program does not know which one it reads. What is written goes to the
serial line and to the screen.

```
status (FF0):  bit 0 = a character is waiting   bit 1 = ready to send
```

| Procedure | Type | Effect |
|---|---|---|
| `console$init` | | reset of the 6850 (the serial line only; the monitor does it already) |
| `key$ready` | BYTE | 1 when a character is waiting, else 0 |
| `get$char` | BYTE | wait for a character (7 bits, as it comes) |
| `get$upper` | BYTE | the same, with `a` to `z` turned into `A` to `Z` |
| `get$line(buf, max)` | BYTE | read a line into `buf`, return its length (see below) |
| `put$char(ch)` | | send a character |
| `put$crlf` | | CR LF |
| `put$string(s)` | | send the bytes from address `s` up to the 0 (not sent) |
| `put$hex(v)` | | 2 hexadecimal digits of a byte |
| `put$hex16(w)` | | 4 hexadecimal digits of an ADDRESS |
| `put$dec(w)` | | an ADDRESS in decimal, 0 to 65535, no leading zero (uses `/`, so it pulls in `div16` and `mul16`: 218 bytes) |
| `put$dec8(v)` | | a BYTE in decimal, 0 to 255, no leading zero (subtraction loops, much smaller) |

`get$line` echoes what is typed. `BS` (08H) and `DEL` (7FH) erase the last
character, `ESC` (1BH) cancels the line, `CR` (0DH) ends it. The line is stored in
`buf` ended by a 0, so `buf` must hold `max + 1` bytes. A character is refused (a
BEL is sent) when the line already holds `max` characters.

## 12.1 The Bonsai 1 screen

The 40×24 text screen is at `FF6` (status, bit 7 = busy) and `FF7` (data). The
character `0CH` clears the screen and homes the cursor. `console.inc` writes to
it through `put$char`; a program that talks to the screen directly waits for bit
7 of `FF6` to be 0 before each character.

```
DECLARE screen$status BYTE AT (0FF6H);

CALL put$char(0CH);                        /* clear the screen and home the cursor */
DO WHILE (screen$status AND 80H) <> 0;     /* wait until the clear is done */
END;
```

# 13. A larger example: Pascal's triangle

This program (571 bytes) prints nine rows of Pascal's triangle on the 40×24
screen. It uses `LITERALLY`, a device variable with `AT`, a global array, a
string in `DATA`, two procedures, nested loops and `JUMP 0` to return to the
monitor. Each row is computed in place from the previous one, from right to left.

```
/* PLM8ARGS: -o 300 -I ../../includes */
/* PASCAL : Pascal's triangle on the 40 x 24 screen
 *
 * Each number is written in 4 columns, so 9 rows are 36 columns wide.  A byte
 * holds the numbers up to row 10 (252), but the 10 rows would be exactly 40
 * columns wide, which makes the line wrap : this is why there are 9.
 *
 * Only the plain console is used (characters, CR LF, 0CH to clear the screen). */

$INCLUDE ('console.inc')

DECLARE lines  LITERALLY '9';              /* rows to show : 9 at most for a 40 column screen */

DECLARE screen$status BYTE AT (0FF6H);     /* bit 7 : the screen is busy (clearing) */

DECLARE row (12) BYTE;                     /* the current row of the triangle */
DECLARE (n, k) BYTE;
DECLARE msg$title (*) BYTE DATA ('     PASCAL TRIANGLE', 0);

spaces: PROCEDURE (count);                 /* count blanks */
    DECLARE count BYTE;

    DO WHILE count <> 0;
        CALL put$char(' ');
        count = count - 1;
    END;
END spaces;

put$cell: PROCEDURE (v);                   /* a number, right aligned on 4 columns */
    DECLARE v BYTE;

    IF v < 10 THEN
        CALL spaces(3);
    ELSE IF v < 100 THEN
        CALL spaces(2);
    ELSE
        CALL spaces(1);
    CALL put$dec8(v);
END put$cell;

/* ---- main ---- */

CALL put$char(0CH);                        /* clear the screen */
DO WHILE (screen$status AND 80H) <> 0;
END;
CALL put$string(.msg$title);
CALL put$crlf;
CALL put$crlf;

row(0) = 1;
DO n = 0 TO lines - 1;
    CALL spaces(2 * (lines - 1 - n));      /* the triangle is centred */
    DO k = 0 TO n;
        CALL put$cell(row(k));
    END;
    CALL put$crlf;

    row(n + 1) = 1;                        /* the next row, computed in place from right to left */
    k = n;
    DO WHILE k <> 0;
        row(k) = row(k) + row(k - 1);
        k = k - 1;
    END;
END;
JUMP 0;
```

A demo directory holds the program `pascal.plm` and a two-line `Makefile`:

```
PROGRAM = pascal
include ../plm.mk
```

# 14. Building with the generic makefile

`plm.mk` builds one program per directory. Targets:

| Command | Effect |
|---|---|
| `make` | build, then copy `PROGRAM.mon` to the monitor-files directory |
| `make mon` | build only (everything stays in `build/`) |
| `make run` | run in `cpu8sim` (console = UART; Control-`]` leaves; LPT output in `build/PROGRAM.lpt`) |
| `make size` | size of each procedure (`plm8 -s`) |
| `make clean` | remove `build/` |

The chain is `PROGRAM.plm → plm8 → raw.asm → cpu8opt → asm → cpu8asm → hex →
tomon → mon`. The first line of the `.plm`, `/* PLM8ARGS: ... */`, gives the
options of `plm8`; without it the program is placed at `300`.

# 15. Limits and pitfalls

- No recursion, no re-entrancy: every variable is static.
- A procedure is defined before it is called; there is no forward declaration.
- Arrays cannot be passed as parameters (pass an ADDRESS and use `BASED`).
- No run-time check of an array index; no check of the stack, since there is none.
- `SHL` and `SHR` need a constant count; on a BYTE they stay on 8 bits.
- Everything is unsigned; there is no signed comparison or division.
- A condition that is not a comparison tests bit 0 only.
- A string literal exists only inside `DATA`. `'A'` (one character) is the number
  65 anywhere.
- `GOTO` and labels do not exist yet (use `DO WHILE` and `JUMP`).
- A local variable keeps its value from one call to the next and is not
  re-initialised; a global used as a loop counter in a procedure is shared with
  the callers.
- Not generated: procedures that nothing calls. If a procedure seems to be
  missing from the program, `plm8 -s` says so.
- Assembler quirk: a `byte` line with exactly 16 operands followed by a comment
  gives a spurious error in `cpu8asm`. The `plm8` of this release writes the
  comment of an array before its label to avoid it; an older `plm8` shows the
  error as "illegal char" or "undefined" on a 16-byte array.

# 16. Version history

| Version | Added |
|---|---|
| 0.1 | `BYTE`, procedures, `IF`, `DO` forms, `AT`, `HALT`; arrays and strings in `DATA` |
| 0.2 | `ADDRESS`, `* / MOD`, `LOW HIGH DOUBLE` |
| 0.3 | `$INCLUDE`, `LITERALLY`, `BASED`, `.name`, `JUMP`, procedures not called are dropped |
| 0.4 | `DO CASE`, arrays of ADDRESS, BASED ADDRESS |
| planned | `GOTO`, a listing, arrays as parameters |
