/ ============================================================================
/ ops.inc : operations on memory variables, with the names of the 6502, 6800,
/           6809, 8080 and Z80
/
/ Use :  INCLUDE "ops.inc"
/
/   dec  var            var = var - 1                  6502 / 6800 / 6809 DEC
/   incm var            var = var + 1                  INC of those, see below
/   clr  var            var = 0                        6800 / 6809 CLR
/   tst  var            A = var, to test it with beq bne bmi bpl   6800 TST
/   ldi  var,value      var = value                    8080 MVI
/   mov  dest,source    dest = source                  8080 MOV
/   djnz var,target    var = var - 1, branch if not zero          Z80 DJNZ
/   add  operand        A = A + operand, carry ignored             6800 / 6809 ADDA
/                       (macro : CLC then ADC, two words)
/
/ Write the arguments with a comma and no blank after it : ldi count,5
/
/ ADC is the cpu8 instruction itself : A = A + operand + carry (6502 / 6800 ADC).
/ ADD is a macro, so it takes one more word than ADC.  For the low byte of a
/ 16-bit sum use ADD, then ADC for the high byte.
/
/ The name INC is the cpu8 instruction "increment the accumulator" (INCA of the
/ 6800), so the memory form is called INCM.
/
/ After each of them the accumulator holds the new value of the variable, so a
/ branch (branch.inc) can follow at once.  The carry is not kept : dec, incm and
/ djnz change it.
/ ============================================================================

DEFINE add operand
        clc
        adc operand
TERMINATE

DEFINE sub operand
        cma
        clc
        adc operand
        cma
TERMINATE

DEFINE sbc operand
        cma
        adc operand
        cma
TERMINATE

DEFINE dec var
        lda var
        clc
        adc (-1)
        sta var
TERMINATE

DEFINE incm var
        lda var
        inc
        sta var
TERMINATE

DEFINE clr var
        cla
        sta var
TERMINATE

DEFINE tst var
        lda var
TERMINATE

DEFINE ldi var, value
        lda (value)
        sta var
TERMINATE

DEFINE mov dest, source
        lda source
        sta dest
TERMINATE

DEFINE djnz var, target
        lda var
        clc
        adc (-1)
        sta var
        skz                     / zero : skip the jmp
        jmp target
TERMINATE
