/ boucle de 3 tours avec SNZ
loop,   clc
        lda cnt
        add m1
        sta cnt
        snz
        jmp done
        jmp loop
        0                / mot de bourrage (jamais execute)
done,   hlt
40/
cnt,    byte 03
m1,     byte 0FF
