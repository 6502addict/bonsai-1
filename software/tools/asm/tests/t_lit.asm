/ litteraux, macro, TEXT, expressions : A = 5 + 3 - 1 = 7, puis M[0FE] = 7
        define sub1 x
        lda x
        neg
        clc
        add (1)          / ??? placeholder, voir plus bas
        termin
        clc
        lda (5)
        add (3)
        add (0FF)        / -1
        sta res
        hlt
res=0FE
msg,    asciz "ok"
tab,    repeat 3 0ABCD
        byte 1 2 3 -1 10+5
        tab+2
