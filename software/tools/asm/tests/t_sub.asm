/ 9 - 4 -> M[082]
        lda y
        neg
        clc
        add x
        sta r
        hlt
r=82
80/
x,      byte 09
y,      byte 04
