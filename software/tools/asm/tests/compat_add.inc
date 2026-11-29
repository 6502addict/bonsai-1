/ The first assembler had a bare "add" (opcode 4xxx, add with carry in).
/ It is now called adc, and ops.inc defines add as "clc ; adc".
/ The old test sources do their own clc, so they are assembled with this
/ prelude : add = adc, no clc.  Nothing is emitted by the definition itself.
DEFINE add operand
        adc operand
TERMINATE
