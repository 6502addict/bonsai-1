# plm8 : a PL/M subset for the cpu8 (draft 0.1)

Status : specification and one hand-compiled example (`examples/hex16.plm` →
`examples/hex16.asm`).  The asm was assembled and run in `cpu8sim` : it prints
`00 01 02 ... 0F` on the UART, 163 bytes of code and data.  There is no
compiler yet.

## Why PL/M
- Variables and parameters are **static** (a fixed memory cell each) : no stack
  is needed, which suits the cpu8 (no stack, no index register).
- A procedure is not re-entrant : **no recursion**, as in PL/M-80.  The compiler
  can check it on the call graph and refuse it.
- Types are explicit : `BYTE` here.  (`ADDRESS`, 16 bits, comes in version 0.2.)

## The subset (version 0.1, BYTE only)
    DECLARE name BYTE;                     a variable
    DECLARE name BYTE AT (0FF0H);          a variable at a fixed address (I/O)
    DECLARE name(size) BYTE;               an array, size <= 256   (planned)
    name: PROCEDURE (p1, p2) [BYTE];       parameters are BYTE, result optional
        DECLARE ... ;
        statements
    END name;
    statements : assignment      x = expression;
                 IF e THEN s [ELSE s]
                 DO; ... END;              block
                 DO WHILE e; ... END;
                 DO i = a TO b [BY c]; ... END;
                 CALL name(args);
                 RETURN [e];
                 GOTO label;               (planned)
                 HALT;                     the instruction HLT
    expressions : + - AND OR XOR NOT, = <> < > <= >= (unsigned),
                  SHR(x, n) SHL(x, n) with n a constant, function calls
    numbers : 10  0FFH  101B  'A'          names may hold $ (put$char)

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
| `a < c` (constant c)    | `lda a ; clc ; adc (-c) ; bcs else`                | 5     |
| `a <= b`                | `b - a` as above, then `bcc` / `bcs` on the carry  | 8     |
| `e = 0` as a condition  | the accumulator is tested directly : `beq` / `bne` | 2     |
| `SHR(x, 1)`             | `clc ; rar`                                        | 2     |
| `CALL p(e)`             | `<e> ; sta pNv0 ; jsr pN`                          | 2 + e |

Checked by running : `AND` with a constant, `<` with a constant, `+` with a
constant, `SHR(x, 4)`, `= 0` on the accumulator, `DO i = 0 TO 15`, `CALL` with
one argument, return with `jmp i`.  The other lines are the plan.

## Planned for version 0.2
`ADDRESS` (16 bits : add with `add` then `adc`), arrays and pointers through
the indirect bit (`lda i ptr`), `GOTO`, `BASED`, include of the monitor jump
table (`conin`, `conout`) once it exists, and a size report (`-s`) that shows
the words used by each procedure.

## Open points
- Where the data area goes (after the code, as in the example, or a fixed page).
- Temporaries : one `tN` per nesting level of an expression.
- The first compiler : one pass, recursive descent, in C, writing the assembler
  text, like `cpu8asm` it needs no library.
  