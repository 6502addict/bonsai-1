/ attend un caractere, le renvoie, s'arrete
uartsr=0FF0
uartdr=0FF1
wait,   lda uartsr
        rar              / C = RDRF
        skc
        jmp wait
        lda uartdr
        sta uartdr
        hlt
