/ ============================================================================
/ branch.inc : conditional branches in the style of the 6502
/
/ Use :  INCLUDE "branch.inc"        (before the first branch)
/
/   bcc  target   branch if the carry is 0
/   bcs  target   branch if the carry is 1
/   beq  target   branch if the accumulator is zero
/   bne  target   branch if the accumulator is not zero
/   bmi  target   branch if the accumulator is negative (bit 7 = 1)
/   bpl  target   branch if the accumulator is positive or zero (bit 7 = 0)
/   bra  target   branch always (the same as jmp)
/
/ How they work : the cpu8 has no branch, only "skip the next instruction when
/ ...".  Each macro is a skip that jumps over the jmp when the condition is
/ false, then a jmp.  So each one takes two words and can reach any address.
/
/ Differences with the 6502 :
/   - There is no flag register.  Zero and negative are tested on the
/     accumulator as it is at the moment of the branch, not on the result of
/     the last instruction.  Load or compute the value, then branch.
/   - The carry is the carry of ADD, RAR, RAL, CLC, SEC and CMC, as usual.
/   - The branch does not change the accumulator or the carry.
/ ============================================================================

DEFINE bcc target
        skc                     / carry set : skip the jmp
        jmp target
TERMINATE

DEFINE bcs target
        snc                     / carry clear : skip the jmp
        jmp target
TERMINATE

DEFINE beq target
        snz                     / not zero : skip the jmp
        jmp target
TERMINATE

DEFINE bne target
        skz                     / zero : skip the jmp
        jmp target
TERMINATE

DEFINE bmi target
        spa                     / positive or zero : skip the jmp
        jmp target
TERMINATE

DEFINE bpl target
        skn                     / negative : skip the jmp
        jmp target
TERMINATE

DEFINE bra target
        jmp target
TERMINATE
