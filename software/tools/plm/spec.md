# plm8 : a PL/M subset for the cpu8 (draft 0.4, with arrays, strings, ADDRESS, include, BASED, DO CASE and arrays of ADDRESS)

Status : the compiler `plm8.c` exists (BYTE and ADDRESS).  `examples/hex16.plm`
compiles to a program of the same size as the hand-written `examples/hex16.asm`
(163 bytes) and prints `00 01 02 ... 0F` in `cpu8sim`.  `tests/ops.plm` checks
arithmetic, logic, the six comparisons, loops, functions and conditions : its
output is compared line by line with `tests/ops.out` (35 lines, all equal).

    plm8 [-s] [-o origin] [-I dir] prog.plm > prog.asm      -s : size of each procedure
    cpu8asm -Iincludes prog.asm ; cpu8sim prog.hex

## Why PL/M
- Variables and parameters are **static** (a fixed memory cell each) : no stack
  is needed, which suits the cpu8 (no stack, no index register).
- A procedure is not re-entrant : **no recursion**, as in PL/M-80.  The compiler
  can check it on the call graph and refuse it.
- Types are explicit : `BYTE` (8 bits) and `ADDRESS` (16 bits, see below).

## The subset (BYTE ; ADDRESS is described after the arrays)
    DECLARE name BYTE;                     a variable
    DECLARE name BYTE AT (0FF0H);          a variable at a fixed address (I/O)
    DECLARE name ADDRESS;                  a 16-bit variable (see ADDRESS)
    DECLARE name(size) BYTE;               an array, size 1 to 4095, index 0 to size-1
    DECLARE name(*) BYTE DATA ('text', 0DH, 0);   an array filled by DATA, size from the data
    DECLARE name(size) BYTE DATA (...);    the rest of the array is zero
    DECLARE name(size) BYTE AT (0300H);    an array at a fixed address
    name: PROCEDURE (p1, p2) [BYTE];       parameters are BYTE, result optional
        DECLARE ... ;
        statements
    END name;
    statements : assignment      x = expression;
                 IF e THEN s [ELSE s]
                 DO; ... END;              block
                 DO WHILE e; ... END;
                 DO CASE e; s0; s1; ... END;   statement number e (see DO CASE)
                 DO i = a TO b [BY c]; ... END;
                 CALL name(args);
                 RETURN [e];
                 GOTO label;               (planned)
                 HALT;                     the instruction HLT
    expressions : + - * / MOD AND OR XOR NOT, = <> < > <= >= (unsigned),
                  SHR(x, n) SHL(x, n) with n a constant, LOW HIGH DOUBLE, function calls
                  name(e)  an element of an array,  LENGTH(name)  its size (a constant)
    assignment  name(e) = expression;
    numbers : 10  0FFH  101B  'A'          names may hold $ (put$char)
    strings : 'text'  only inside DATA ( ... ) ;  '' is a quote inside a string

## Arrays and strings
An array is a block of bytes in the data area, static like any variable.  An
element is reached through one pointer cell `ap` (2 bytes, high byte first) :

    name(3)      lda gN+3                          constant index : no pointer, 1 word
    name(i)      lda i ; clc ; adc (gN&0FF) ; sta ap+1
                 lda (gN%100) ; adc (0) ; sta ap ; lda i ap      9 words
    name(i) = e  <e> ; sta tmp ; <i> ; <pointer as above> ; lda tmp ; sta i ap

The address is 16 bits, so an array may cross a page.  The value is computed
before the pointer is set, and the pointer is used at once, so
`a(a(i)) = a(j) + 1` is correct.  There is no check of the index at run time (as in
PL/M-80) ; a constant index outside the array is refused by the compiler.
A string is not a type : `'HELLO'` is only a list of bytes inside `DATA`, and
`'A'` (one character) is the number 65 anywhere.  Arrays cannot yet be passed to a
procedure (needs ADDRESS) : use a global array, or pass the index.
Tests : `tests/arrays.plm` (compile with `-o 400`), output in `tests/arrays.out`.

## ADDRESS : 16 bits (version 0.2)
`ADDRESS` is an unsigned 16-bit number, two bytes in memory, **low byte first**
(`name`, `name+1`).  It is declared like a BYTE, as a variable, a parameter, a
function result, `INITIAL (1234)` or `AT (...)`.  An array of ADDRESS exists
since 0.4 (see the end of this chapter, "Arrays of ADDRESS").

    DECLARE (n, total) ADDRESS;   DECLARE k ADDRESS INITIAL (1234);
    average: PROCEDURE (sum, count) ADDRESS;  DECLARE (sum, count) ADDRESS;  ...

**Types.**  A constant up to 255 is a BYTE, above it an ADDRESS.  An operation
with an ADDRESS operand is done on 16 bits, the other operand being zero
extended.  Two BYTEs give a BYTE (it wraps at 256).  An ADDRESS where a BYTE is
wanted (assignment, argument, array element) loses its high byte, as in PL/M-80 ;
a constant above 255 is refused there.  A constant expression is computed on
8 bits unless a constant above 255 is in it.

    LOW (x)    the low byte of x (a BYTE)      HIGH (x)   the high byte (a BYTE)
    DOUBLE (b) a BYTE as an ADDRESS : DOUBLE (x) * 1000   no 8-bit wrap

**Operators on 16 bits** : `+ - AND OR XOR NOT`, unary `-`, the six comparisons
(unsigned), `SHR (x, n)` and `SHL (x, n)` with n a constant from 0 to 16, and
`* / MOD` (precedence of `*` `/` `MOD` above `+` `-`).  Loops : `DO i = a TO b [BY c]`
with an ADDRESS `i` counts on 16 bits, `BY` up to 65535.  An ADDRESS can also be an array
index : `big (n + 1)`.

**Multiplication and division** call two small routines (the "run time"), added
to the program only when it uses them : `mul16` (37 words) and `div16` (51 words),
with the cells `rta rtb rtc rtn` (7 bytes).  A product keeps the low 16 bits.
A division by zero gives a quotient of 0FFFFH and the dividend as remainder
(no error).  `* 2^k`, `/ 2^k` and `MOD 2^k` with a constant are done by shifts and
AND, without the routines.  `*` `/` `MOD` on two BYTEs are done on 16 bits and the
result is cut to a BYTE.  A multiplication takes about 100 instructions (up to 330 when the
multiplier has many bits), a division about 600 (16 rounds of shift, compare, subtract).

**Code patterns** (a word is 2 bytes) :

| PL/M            | cpu8 code                                              | words |
|-----------------|--------------------------------------------------------|-------|
| `n = n + 1`     | `lda n ; add (01) ; sta n ; lda n+1 ; adc (0) ; sta n+1` | 7     |
| `n = n - m`     | `lda n ; sub m ; sta n ; lda n+1 ; sbc m+1 ; sta n+1`    | 11    |
| `n < m`         | `lda n ; cma ; clc ; adc m ; lda n+1 ; cma ; adc m+1 ; bcs` | 9  |
| `n = 0`         | `lda n ; nor n+1 ; cma ; beq`                          | 5     |
| `SHR (n, 1)`    | `lda n+1 ; clc ; rar ; sta n+1 ; lda n ; rar ; sta n`  | 7     |
| `n = a * b`     | `... lda a ; sta rta ... lda b ; sta rtb ... jsr mul16 ...` | 10-20 |

A function that returns an ADDRESS leaves the low byte in the accumulator and the
high byte in the cell `rh`.  An ADDRESS argument goes in the two cells of the
parameter.  The result of an expression is computed in two temporary cells (or
straight in the variable when no operand is spoiled : `n = n + m`).

Tests : `tests/addr_arith.plm`, `addr_compare.plm`, `addr_muldiv.plm`,
`addr_loops.plm` (each with its `.out`), and `err_addr_*.plm` (refused).

## Source level : $INCLUDE, LITERALLY, BASED, `.`, JUMP (version 0.3)

**$INCLUDE.**  A line that starts with `$INCLUDE ('file')` (or `("file")`) is replaced by
the text of the file.  Several lines are allowed, and an included file may include
others (8 levels at most, 64 files in all).  A file is read **once only** : a second
`$INCLUDE` of the same file (also through another path) is ignored, so two libraries
may both include `uart.inc`.  The file is searched next to the file that includes it, then in
the directories given with `-I dir` (up to 8).  An error is reported with the name and the
line of the file where it is : `inc/bad.inc:2: error: y is not declared`.
Another `$word` is an error.

    plm8 [-s] [-o origin] [-I dir] prog.plm > prog.asm

**LITERALLY.**  `DECLARE name LITERALLY 'text';` : every later `name` is replaced by
`text` (a macro, as in PL/M-80).  The text may hold other literals, up to 8 levels
(a literal that uses itself is refused).  `DECLARE FOREVER LITERALLY 'WHILE 1';`
then `DO FOREVER;`.  A literal is global : declare it at the top of a library.

**BASED.**  `DECLARE c BASED p BYTE;` : `c` is the byte at the address held in the ADDRESS
variable `p` (a "peek and poke" through a pointer).  `DECLARE v BASED p (16) BYTE;`
(or `v (16) BASED p BYTE`) is an array that starts at `p`.  `p` must be a simple ADDRESS
variable declared before.  A BASED variable takes no memory, no `AT`, `INITIAL`
or `DATA`.  A BASED ADDRESS exists since 0.4 (see "Arrays of ADDRESS").

    p = .buf(3);  c = 33H;       buf(3) = 33H
    x = c;                       read the byte at p
    c = c + 1;  p = p + 1;       walk through memory
    code :  lda p ; sta ap+1 ; lda p+1 ; sta ap ; lda i ap     (5 words, the pointer
            is low byte first, `ap` high byte first as the cpu8 wants)

**Address of** : `.name` is the ADDRESS of a variable, `.array(k)` of an element (k a
constant), `.procedure` of the first instruction of a procedure.  It is an ordinary
ADDRESS expression : `p = .buf + 5;`  `CALL fill(.buf(6), 2, 66H);`.

**JUMP.**  `JUMP address;` jumps to an address without return (`JUMP .tail;`,
`JUMP 300H;`).  The compiler goes through `ap` :
`lda lo ; sta ap+1 ; lda hi ; sta ap ; jmp i ap`.

**Procedures that are not called are not generated.**  The compiler follows the
calls from the main program (also `.procedure`) ; a procedure that cannot be reached, its
variables and its temporaries are left out.  A library may therefore define
many procedures : only those used cost memory.  `-s` shows "not generated".

Tests : `tests/include1.plm`, `include2.plm`, `based1.plm`, `err_include_*.plm`,
`err_based_*.plm`, `err_literal_loop.plm`, `err_addr_index.plm`.

## DO CASE, arrays of ADDRESS and BASED ADDRESS (version 0.4)

**DO CASE.**  `DO CASE e; s0; s1; s2; END;` runs the statement whose number is the
value of `e` (0 for the first).  Each case is one statement : a call, an assignment,
an `IF`, or a block `DO; ... END;` for several statements, even another `DO CASE`.  An
empty statement `;` is a case that does nothing.  A value of `e` beyond the last case
**does nothing** (PL/M-80 leaves it undefined).  A DO CASE needs at least one statement
and has 64 at most.  The selector is an expression ; an ADDRESS is cut to its low byte.

    DO CASE command;
        CALL do$dump;           /* 0 */
        CALL do$go;             /* 1 */
        DO;                     /* 2 */
            CALL put$char('?');
            CALL put$crlf;
        END;
    END;

The code keeps the selector in a hidden BYTE variable (`case$N`, one byte of data per
DO CASE), jumps over the statements to a list of tests placed after them, and each test
goes back to its statement :

    lda sel ; sta cN                     the selector
    jmp ldisp                            over the statements
    l0:  statement 0 ; jmp lend
    l1:  statement 1 ; jmp lend
    ldisp: <test cN = 0 : go to l0> <test cN = 1 : go to l1> ...      (about 4 words a case)
    lend:

The tests are a chain, so a case costs about 4 words and the last cases a few more
instructions to reach.  There is no jump table : the cpu8 has no index register.

**Arrays of ADDRESS.**  `DECLARE tab (8) ADDRESS;` is an array of eight ADDRESS (16 bytes,
2047 elements at most).  `tab (i)` is element i, on 16 bits, as a value and as a target
(`tab (i) = e;`).  The index is a BYTE or an ADDRESS.  `LENGTH (tab)` is the number of
elements (not of bytes), `.tab (k)` the address of element k.  An initial list gives 16-bit
constants, low byte first in memory :

    DECLARE vec (*) ADDRESS DATA (1234H, 0FFFFH, 5);        3 elements
    DECLARE tab (4) ADDRESS AT (0300H);                     at a fixed address

A constant index outside the array is refused, as for a BYTE array.  Strings are not
allowed in the DATA of an array of ADDRESS.

**BASED ADDRESS.**  `DECLARE w BASED p ADDRESS;` is the 16-bit word at the address held in
the ADDRESS variable `p` ; `DECLARE v BASED p (4) ADDRESS;` is an array of ADDRESS that starts
at `p`.  The rules of the BASED BYTE hold : `p` is a simple ADDRESS declared before, no `AT`,
`INITIAL` or `DATA`, and the size of a based array is fixed.

    p = .tab(1);  w = 0BEEFH;        tab(1) = 0BEEFH
    w = w + 1;                       the two bytes of the element are read and written

**Code.**  An element is two bytes, so its offset is 2 * index.  With a constant index in an
array the code is direct (`lda gN+6`, 2 words for each byte).  Otherwise the index is doubled
by a 16-bit shift, then `ap` is set once for each byte, the second time with the carry set,
which adds the 1 for the high byte :

    lda i ; ... (index on 16 bits, shift left)  doubled
    lda doubled ; clc ; adc (gN&0FF) ; sta ap+1 ; lda doubled+1 ; adc (gN%100) ; sta ap
    lda i ap ; sta dst                          the low byte
    lda doubled ; sec ; adc (gN&0FF) ; ...      the same pointer + 1
    lda i ap ; sta dst+1                        the high byte

A read or a write of an element takes about 25 words with a variable index.  The value to
store is computed before the pointer is set, so `tab (i) = tab (i + 1) + 1` is correct.

Tests : `tests/docase.plm`, `err_case_empty.plm`, `addr_array.plm` (arrays, BASED ADDRESS,
based array, function result), `pstring.plm` (`put$string (.msg)`, an ADDRESS parameter with
a BASED BYTE), `err_addr_array_range.plm`, `err_addr_array_data.plm`,
`err_based_address_initial.plm`.  `put$string` was already possible in 0.3 : an ADDRESS
parameter plus a BASED BYTE on it.

## Naming in the generated assembler
cpu8asm keeps 6 characters of a name, and `$` is not allowed, so the compiler
makes its own names and writes the PL/M name in a comment :
`gN` global, `pN` procedure (its first word is the return address), `pNvM`
variable M of procedure N, `tN` temporary, `lN` label.

## Calling convention
    caller : lda arg ; sta pNv0 ; jsr pN        arguments go in the cells of the callee
    callee : pN, 0                               return address, written by jsr
             ... ; jmp i pN                      return
    a function returns its value in the accumulator.

## Code patterns (each word = 2 bytes)
| PL/M                    | cpu8 code                                          | words |
|-------------------------|----------------------------------------------------|-------|
| `x = y`                 | `lda y ; sta x`                                    | 2     |
| `x = x + c`             | `lda x ; add (c) ; sta x`   (add = clc, adc)       | 4     |
| `a AND c`               | `lda a ; cma ; nor (~c)`                           | 3     |
| `a OR b`                | `lda a ; nor b ; cma`                              | 3     |
| `a - b`                 | `lda b ; cma ; sta t ; lda a ; sec ; adc t`        | 6     |
| `a < c` (constant c)    | `lda a ; sec ; adc (~c) ; bcs else`                | 5     |
| `a <= b`                | `b - a` as above, then `bcc` / `bcs` on the carry   | 8     |
| `e = 0` as a condition  | the accumulator is tested directly : `beq` / `bne` | 2     |
| `SHR(x, 1)`             | `clc ; rar`                                        | 2     |
| `CALL p(e)`             | `<e> ; sta pNv0 ; jsr pN`                          | 2 + e |

All these patterns are produced by `plm8` and checked by `tests/ops.plm`.
`DO WHILE e; END;` (empty body) is a waiting loop : one test and one branch back.
A comparison used as a value gives 0FFH (true) or 0.  A condition that is not a
comparison is true when its bit 0 is 1, as in PL/M-80.

Errors that stop the compiler (with the line number) : a name not declared, a
constant above 255 where a BYTE is wanted, a procedure that calls itself, a procedure used inside its
own arguments (`f(f(1))`), a division by a constant zero, a constant index outside an array,
a DO CASE without a statement.

## Planned
arrays as parameters (an ADDRESS parameter and a BASED variable already do it), `GOTO`, a
listing, include of the monitor jump table (`conin`, `conout`) once it exists.

## Open points
- Where the data area goes (after the code, as in the example, or a fixed page).
- Temporaries : one `tN` per nesting level of an expression.
- The first compiler : one pass, recursive descent, in C, writing the assembler
  text, like `cpu8asm` it needs no library.