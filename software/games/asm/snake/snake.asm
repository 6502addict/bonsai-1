/ SNAKE pour CPU8 (terminal ANSI, 9600 8N1)  -  Didier / cpu8asm
/ Touches : W A S D pour tourner, + et - pour la vitesse, Q pour quitter.
/ Charge en 260 (apres le moniteur) ; lancement : 260R
/ RAM : variables 0E00-0E3F, corps du serpent 0800 (x) et 0900 (y), carte 0A00.
/ Terrain 16x16, une case = 2 caracteres.

uartsr=0FF0
uartdr=0FF1
dflt=80              / vitesse au demarrage (spd) : plus petit = plus rapide

pp=0E00              / pointeur de travail (2 octets)
pph=0E00
ppl=0E01
hx=0E02
hy=0E03
dx=0E04
dy=0E05
ldx=0E06
ldy=0E07
ndx=0E08
ndy=0E09
nx=0E0A
ny=0E0B
fx=0E0C
fy=0E0D
hd=0E0E
tl=0E0F
score=0E10
rnd=0E11
cnt=0E12
eat=0E13
gx=0E14
gy=0E15
gr=0E16
gc=0E17
dch=0E18
ch=0E19
ptmp=0E1A
pv=0E1B
pz=0E1C
lastf=0E1D
mdv=0E1E
t1=0E1F
t2=0E20
dc=0E21
dd=0E22
spd=0E23             / vitesse (8..F8 par pas de 8) : + accelere, - ralentit
dm=0E24

define jeq k,tgt     / saute a tgt si ch = k
        clc
        lda ch
        add (-k)
        snz
        jmp tgt
termin

define mkp hi,idx    / pp <- hi:idx
        lda (hi)
        sta pph
        lda idx
        sta ppl
termin

260/
        lda (dflt)
        sta spd
go,     jsr csi
        jsr pmsg
        ASCIZ "2J"
        jsr csi
        jsr pmsg
        ASCIZ "?25l"
        lda (8)
        sta gr
        lda (6)
        sta gc
        jsr gotoxy
        jsr pmsg
        ASCIZ "SNAKE CPU8   W A S D = diriger, Q = quitter"
        lda (0A)
        sta gr
        lda (6)
        sta gc
        jsr gotoxy
        jsr pmsg
        ASCIZ "Une touche pour commencer"
        lda (0C)
        sta gr
        lda (6)
        sta gc
        jsr gotoxy
        jsr pmsg
        ASCIZ "+ / - = vitesse"
tw,     lda cnt
        inc
        sta cnt
        jsr getk
        snz
        jmp tw
        jeq 51,quit
        jsr csi
        jsr pmsg
        ASCIZ "2J"
        jsr bord
        jsr zmap
        lda (0FF)
        sta hd
        lda (0)
        sta tl
        sta score
        sta dy
        sta ldy
        lda (1)
        sta dx
        sta ldx
        lda (8)
        sta hy
        lda (5)
        sta hx
        lda (3)
        sta t2
in1,    jsr place
        lda hx
        sta gx
        lda hy
        sta gy
        lda (6F)
        jsr drawc
        lda hx
        inc
        sta hx
        lda t2
        clc
        add (-1)
        sta t2
        skz
        jmp in1
        lda hx
        clc
        add (-1)
        sta hx
        lda hx
        sta gx
        lda hy
        sta gy
        lda (40)
        jsr drawc
        jsr showsc
        jsr food
        jmp wait

/ ---- un pas de jeu ----
loop,   lda dx
        sta ldx
        lda dy
        sta ldy
        clc
        lda hx
        add dx
        sta nx
        clc
        lda hy
        add dy
        sta ny
        lda nx               / mur ? (coordonnee hors 0..15)
        cma
        nor (0F)
        skz
        jmp dead
        lda ny
        cma
        nor (0F)
        skz
        jmp dead
        lda (0)              / pomme mangee ?
        sta eat
        lda fx
        cma
        sec
        add nx
        sta t1
        lda fy
        cma
        sec
        add ny
        nor t1
        cma
        skz
        jmp noeat
        lda (1)
        sta eat
        jmp chk
noeat,  mkp 8,tl             / on efface la queue
        lda i pp
        sta gx
        mkp 9,tl
        lda i pp
        sta gy
        jsr mapp
        lda (0)
        sta i pp
        lda (20)
        jsr drawc
        lda tl
        inc
        sta tl
chk,    lda nx               / collision avec le corps ?
        sta gx
        lda ny
        sta gy
        jsr mapp
        lda i pp
        skz
        jmp dead
        lda hx               / l'ancienne tete devient corps
        sta gx
        lda hy
        sta gy
        lda (6F)
        jsr drawc
        lda nx
        sta hx
        lda ny
        sta hy
        jsr place
        lda hx
        sta gx
        lda hy
        sta gy
        lda (40)
        jsr drawc
        lda eat
        snz
        jmp wait
        lda score
        inc
        sta score
        jsr showsc
        jsr food
wait,   lda (4)              / attente (4 x spd x 256 tours), avec lecture du clavier
        sta dm
dl0,    lda spd
        sta dc
dl1,    lda (0)
        sta dd
dl2,    lda cnt
        inc
        sta cnt
        jsr getk
        snz
        jmp dl3
        jsr keyh
dl3,    lda dd
        clc
        add (-1)
        sta dd
        skz
        jmp dl2
        lda dc
        clc
        add (-1)
        sta dc
        skz
        jmp dl1
        lda dm
        clc
        add (-1)
        sta dm
        skz
        jmp dl0
        jmp loop

dead,   lda (0A)
        sta gr
        lda (0B)
        sta gc
        jsr gotoxy
        jsr pmsg
        ASCIZ " GAME OVER "
        jsr showsc
        lda (16)
        sta gr
        lda (1)
        sta gc
        jsr gotoxy
        jsr pmsg
        ASCIZ "Une touche = rejouer, Q = quitter"
dw1,    jsr getk
        snz
        jmp dw1
        jeq 51,quit
        jmp go

quit,   lda (16)
        sta gr
        lda (1)
        sta gc
        jsr gotoxy
        jsr csi
        jsr pmsg
        ASCIZ "?25h"
        jmp 0

/ ---- clavier ----
keyh,   0                    / A = touche (majuscule)
        jeq 51,quit
        jeq 57,kw
        jeq 53,ks
        jeq 41,ka
        jeq 44,kd
        jeq 2B,kf
        jeq 2D,kl
        jmp i keyh
kf,     clc                  / '+' : plus vite (spd >= 10 -> spd - 8)
        lda spd
        add (0F0)
        skc
        jmp i keyh
        lda spd
        clc
        add (-8)
        sta spd
        jmp i keyh
kl,     clc                  / '-' : plus lent (spd < F0 -> spd + 8)
        lda spd
        add (10)
        skc
        jmp kl2
        jmp i keyh
kl2,    lda spd
        clc
        add (8)
        sta spd
        jmp i keyh
kw,     lda (0)
        sta ndx
        lda (0FF)
        sta ndy
        jmp kgo
ks,     lda (0)
        sta ndx
        lda (1)
        sta ndy
        jmp kgo
ka,     lda (0FF)
        sta ndx
        lda (0)
        sta ndy
        jmp kgo
kd,     lda (1)
        sta ndx
        lda (0)
        sta ndy
kgo,    clc                  / demi-tour interdit (par rapport au dernier pas)
        lda ldx
        add ndx
        sta t1
        clc
        lda ldy
        add ndy
        nor t1
        cma
        snz
        jmp i keyh
        lda ndx
        sta dx
        lda ndy
        sta dy
        jmp i keyh

getk,   0                    / A = touche majuscule, ou 0 si rien
        lda uartsr
        rar
        skc
        jmp gk0
        lda uartdr
        sta ch
        clc
        add (-61)
        lda ch
        skc
        jmp gk1
        clc
        add (-20)
        sta ch
gk1,    lda ch
        jmp i getk
gk0,    lda (0)
        jmp i getk

/ ---- jeu ----
place,  0                    / ajoute (hx,hy) a la tete du serpent
        lda hd
        inc
        sta hd
        mkp 8,hd
        lda hx
        sta i pp
        mkp 9,hd
        lda hy
        sta i pp
        lda hx
        sta gx
        lda hy
        sta gy
        jsr mapp
        lda (1)
        sta i pp
        jmp i place

mapp,   0                    / pp <- carte(gx,gy) = 0A00 + gy*16 + gx
        lda (0A)
        sta pph
        lda gy
        clc ral
        clc ral
        clc ral
        clc ral
        clc
        add gx
        sta ppl
        jmp i mapp

zmap,   0
        lda (0A)
        sta pph
        lda (0)
        sta ppl
zm1,    lda (0)
        sta i pp
        lda ppl
        inc
        sta ppl
        skz
        jmp zm1
        jmp i zmap

food,   0
fd1,    jsr rand
        jsr nib
        sta fx
        jsr rand
        jsr nib
        sta fy
        lda fx
        sta gx
        lda fy
        sta gy
        jsr mapp
        lda i pp
        skz
        jmp fd1
        lda (2A)
        jsr drawc
        jmp i food

rand,   0                    / rnd <- 5*rnd + cnt + 1
        lda rnd
        clc
        add rnd
        clc
        add rnd
        clc
        add rnd
        clc
        add rnd
        clc
        add cnt
        inc
        sta rnd
        jmp i rand

nib,    0                    / A <- A >> 4
        clc rar
        clc rar
        clc rar
        clc rar
        jmp i nib

showsc, 0
        lda (14)
        sta gr
        lda (1)
        sta gc
        jsr gotoxy
        jsr pmsg
        ASCIZ "SCORE "
        lda score
        jsr pdec
        jmp i showsc

bord,   0                    / cadre 36x18
        lda (1)
        sta gr
bo1,    lda (1)
        sta gc
        jsr gotoxy
        lda gr
        clc
        add (-1)
        snz
        jmp bo2
        lda gr
        clc
        add (-12)
        snz
        jmp bo2
        jsr pmsg
        ASCIZ "##"
        lda (23)
        sta gc
        jsr gotoxy
        jsr pmsg
        ASCIZ "##"
        jmp bo3
bo2,    jsr pmsg
        ASCIZ "####################################"
bo3,    lda gr
        inc
        sta gr
        clc
        add (-13)
        skz
        jmp bo1
        jmp i bord

drawc,  0                    / affiche A deux fois en case (gx,gy)
        sta dch
        clc
        lda gy
        add (2)
        sta gr
        lda gx
        clc ral
        clc
        add (3)
        sta gc
        jsr gotoxy
        lda dch
        jsr putc
        lda dch
        jsr putc
        jmp i drawc

/ ---- terminal ----
gotoxy, 0                    / ESC [ gr ; gc H
        jsr csi
        lda gr
        jsr pdec
        lda (3B)
        jsr putc
        lda gc
        jsr pdec
        lda (48)
        jsr putc
        jmp i gotoxy

csi,    0                    / envoie ESC [
        lda (1B)
        jsr putc
        lda (5B)
        jsr putc
        jmp i csi

pmsg,   0                    / affiche la chaine ASCIZ qui suit le JSR
pm1,    lda i pmsg
        sta ptmp
        lda pmsg+1
        inc
        sta pmsg+1
        lda pmsg
        add (0)
        sta pmsg
        lda ptmp
        snz
        jmp i pmsg
        jsr putc
        jmp pm1

pdec,   0                    / A en decimal, sans zeros de tete
        sta pv
        lda (0)
        sta pz
        sta lastf
        lda (-64)
        sta mdv
        jsr pdg
        lda (-0A)
        sta mdv
        jsr pdg
        lda (1)
        sta lastf
        lda (-1)
        sta mdv
        jsr pdg
        jmp i pdec
pdg,    0
        lda (0)
        sta t1
pg1,    clc
        lda pv
        add mdv
        skc
        jmp pg2
        sta pv
        lda t1
        inc
        sta t1
        jmp pg1
pg2,    lda t1
        nor pz
        cma
        nor lastf
        cma
        snz
        jmp i pdg
        lda (1)
        sta pz
        clc
        lda t1
        add (30)
        jsr putc
        jmp i pdg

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
