/ ============================================================================
/ io.inc : addresses of the peripherals of ps2toascii_top
/
/ Use :  INCLUDE "io.inc"        (the Makefile passes -Isw/asm/inc)
/ ============================================================================
uartsr=0FF0             / UART status  : bit 0 = a character is waiting
uartdr=0FF1             / UART data
lptsr= 0FF2             / LPT status   : bit 0 = the fifo can take a byte
lptdr= 0FF3             / LPT data
ps2sr= 0FF4             / PS/2 status  : bit 0 = a byte is waiting
ps2dr= 0FF5             / PS/2 data    : reading it pops the fifo
