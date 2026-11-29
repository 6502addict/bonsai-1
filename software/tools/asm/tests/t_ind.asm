/ LDA indirect : M[070] <- M[M[050]]
        lda i ptr
        sta r
        hlt
r=70
50/
ptr,    60               / pointeur 12 bits sur 2 octets : 00 60
60/
        byte 5A
