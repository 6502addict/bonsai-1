/ affiche "Hi\n" via putc (JSR a la PDP-8)
uartsr=0FF0
uartdr=0FF1
tmp=60
        lda c1
        jsr putc
        lda c2
        jsr putc
        lda c3
        jsr putc
        hlt
30/
c1,     byte "H
c2,     byte "i
c3,     byte 0A
40/
putc,   0                / adresse de retour
        sta tmp
wait,   lda uartsr
        rar
        rar
        skc
        jmp wait
        lda tmp
        sta uartdr
        jmp i putc
