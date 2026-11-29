/ CMON : moniteur type Wozmon pour CPU8 (Didier / cpu8asm)
/
/ Commandes (la saisie est en hexa, majuscules ou minuscules) :
/   XXX <CR>          affiche l'octet a l'adresse XXX
/   XXX.YYY <CR>      affiche les octets de XXX a YYY (8 par ligne)
/   .YYY <CR>         idem a partir de la derniere adresse
/   XXX: AA BB CC     range des octets a partir de XXX (suite avec espaces)
/   <CR> apres un :   fin de la saisie
/   XXX <CR> puis R   lance le programme a XXX  (ou  XXXR )
/   ESC               retour a l'invite  \
/ Le moniteur est a l'adresse 000 (reset) ; RAM de travail 0F00-0F0F ;
/ UART FF0 (etat, bit0=RDRF bit1=TDRE) FF1 (donnees).

uartsr=0FF0
uartdr=0FF1

/ ---- variables (RAM) ----
xamp=0F00            / pointeur d'examen (2 octets, poids fort d'abord)
xh=0F00
xl=0F01
stp=0F02             / pointeur de rangement
sh=0F02
sl=0F03
hexv=0F04            / valeur en cours de saisie
hh=0F04
hl=0F05
mode=0F06            / 0 examen, 1 rangement, 2 plage
have=0F07            / 1 si des chiffres ont ete saisis
ex=0F08              / 1 si un examen simple est en attente
first=0F09           / 1 pour le premier octet d'une plage
ch=0F0A              / dernier caractere lu
tmp=0F0B
ptmp=0F0C
ntmp=0F0D
hb=0F0E

/ ---- macros ----
define jeq k,tgt     / saute a tgt si ch = k
        clc
        lda ch
        adc (-k)
        snz
        jmp tgt
termin

define inc16 hi,lo   / (hi:lo) <- (hi:lo) + 1
        lda lo
        inc
        sta lo
        lda hi
        adc (0)
        sta hi
termin

define shl1          / hexv <- hexv * 2
        lda hl
        clc ral
        sta hl
        lda hh
        ral
        sta hh
termin

/ ======================================================================
0/
boot,   lda (03)             / 6850 master reset
        sta uartsr
	lda (15)             / CR = 15 : divide by 16, 8 bits, no parity, 1 stop 
	sta uartsr
        lda (0)
        sta xh
        sta xl
        sta sh
        sta sl
prompt, jsr crlf             / reset ou ESC : affiche '\' puis nouvelle ligne
        lda (5C)             / '\'
        jsr putc
newl,   jsr crlf             / nouvelle ligne (apres CR) : pas de '\'
        lda (0)
        sta mode
        sta have
        sta hh
        sta hl
        sta ex
next,   jsr getc
        jeq 0D,docr
        lda ch
        jsr putc             / echo
        jeq 1B,prompt        / ESC
        jeq 2E,dot           / '.'
        jeq 3A,colon         / ':'
        jeq 52,run           / 'R'
        jeq 20,space
        jsr hexd             / chiffre hexa ? C=1 si oui, A = valeur
        skc
        jmp next             / caractere ignore
        sta tmp
        shl1
        shl1
        shl1
        shl1
        lda hl
        clc
        adc tmp
        sta hl
        lda (1)
        sta have
        jmp next

dot,    jsr fin
        lda (2)
        sta mode
        jmp next
colon,  jsr fin
        lda (1)
        sta mode
        jmp next
space,  jsr fin
        jmp next
run,    jsr fin
        jmp i xamp           / saute a l'adresse XAMP (octet haut: 4 bits utiles)

docr,   jsr fin
        lda mode
        snz
        jmp dm0
        jmp newl
dm0,    lda ex
        snz
        jmp newl
        jsr crlf
        jsr paddr
        lda i xamp
        jsr phex2
        jmp newl

/ ---- fin : termine l'element saisi selon le mode ----
fin,    0
        lda have
        snz
        jmp i fin            / rien de saisi
        lda hh               / hh <- hh & 0F
        cma
        nor (0F0)
        sta hh
        lda mode
        snz
        jmp fin0
        clc
        adc (-1)
        snz
        jmp fin1
        jmp fin2
fin0,   lda hh
        sta xh
        sta sh
        lda hl
        sta xl
        sta sl
        lda (1)
        sta ex
        jmp fdone
fin1,   lda hl
        sta i stp
        inc16 sh,sl
        jmp fdone
fin2,   lda (1)
        sta first
r2loop, lda first
        snz
        jmp chk8
        jmp hdr
chk8,   lda xl
        cma
        nor (0F8)            / A = xl & 7
        snz
        jmp hdr
        jmp body
hdr,    jsr crlf
        jsr paddr
body,   lda (20)
        jsr putc
        lda i xamp
        jsr phex2
        lda (0)
        sta first
        jsr cmpge            / C=1 si xamp >= hexv
        skc
        jmp r2inc
        inc16 xh,xl          / la suite (.YYY) repart apres le dernier octet
        jmp fdone
r2inc,  inc16 xh,xl
        jmp r2loop
fdone,  lda (0)
        sta have
        sta hh
        sta hl
        jmp i fin

/ ---- cmpge : C=1 si xamp >= hexv (16 bits non signes) ----
cmpge,  0
        lda hl
        cma
        sec
        adc xl
        lda hh
        cma
        adc xh
        jmp i cmpge

/ ---- paddr : affiche "XXXX:" ----
paddr,  0
        lda xh
        jsr phex2
        lda xl
        jsr phex2
        lda (3A)
        jsr putc
        jmp i paddr

/ ---- hexd : ch -> chiffre ; C=1 valide, A = valeur ----
hexd,   0
        clc
        lda ch
        adc (-30)
        skc
        jmp hbad
        sta tmp
        clc
        adc (-0A)
        skc
        jmp hdig
        lda tmp
        clc
        adc (-11)
        skc
        jmp hbad
        lda tmp
        clc
        adc (-17)
        snc
        jmp hbad
        lda tmp
        clc
        adc (-7)
        jmp i hexd           / C=1 ici
hdig,   lda tmp
        sec
        jmp i hexd
hbad,   clc
        jmp i hexd

/ ---- phex2 : affiche A en 2 chiffres hexa ----
phex2,  0
        sta hb
        clc rar
        clc rar
        clc rar
        clc rar
        jsr nib2a
        jsr putc
        lda hb
        jsr nib2a
        jsr putc
        jmp i phex2

/ ---- nib2a : A (4 bits bas) -> caractere ASCII ----
nib2a,  0
        cma
        nor (0F0)            / A & 0F
        clc
        adc (30)
        sta ntmp
        clc
        adc (-3A)            / C=1 si >= '3A'
        lda ntmp
        skc
        jmp i nib2a          / C=0 : chiffre 0-9
        clc
        adc (7)
        jmp i nib2a

/ ---- E/S ----
crlf,   0
        lda (0D)
        jsr putc
        lda (0A)
        jsr putc
        jmp i crlf

putc,   0
        sta ptmp
pw,     lda uartsr
        rar
        rar
        skc
        jmp pw
        lda ptmp
        sta uartdr
        jmp i putc

getc,   0                    / rend le caractere (majuscule) dans A et ch
gw,     lda uartsr
        rar
        skc
        jmp gw
        lda uartdr
        sta ch
        clc
        adc (-61)            / C=1 si >= 'a'
        lda ch
        skc
        jmp i getc
        clc
        adc (-20)
        sta ch
        jmp i getc
