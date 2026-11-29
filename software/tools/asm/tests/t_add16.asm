/ 0FFFF + 1 sur 16 bits -> M[034]=00 M[035]=00
        clc
        lda alo
        add blo
        sta rlo
        lda ahi
        add bhi
        sta rhi
        hlt
rlo=34
rhi=35
30/
alo,    byte 0FF
ahi,    byte 0FF
blo,    byte 01
bhi,    byte 00
