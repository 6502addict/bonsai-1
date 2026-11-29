# bonsai-1
Minimum machine (apple 1 like) for tang nano 1K

![Bonsai 1 schematic](system_bonsai1.png)

This machine would have never existed without the help of claude sonnet

the first step was to create a cpu small enough to fit a tang nano 1k
the usual micro processors (6502,6800, 6809) too bigh fit the tang nano 1K,
I started to explore old machines for the 50's TX-0 and PDP-1

TOOLS:
cpu8asm:      cpu8 assembler
cpu8sim:      simulator in C for the cpu8 code
plm8:         a subset of the PL/M compiler
optimizer:    To improve the PLM8 compiler an optimiser cpu8opt was added to reduce the size of the generated code
Disassembler: cpu8dasm takes as argument file.hex of file.mon
hes2vhd:      transforme file.hex into rom_pkg.vhd to for the monitor in vhdl 
tomon:        tranform file.hex into file.mon (a file format suitable to be uploaded in the machine)
hexcmp:       compare 2 file.hex


The MACHINE:
- cpu8   8 instructions  address space 4K bytes  runs at 27Mhz
- uart   115200 8N1 to connect the machine to a terminal (I uses ZOC)
- lpt    printer output 19200 8N1  to capture the lpt output on second terminal session
- kbd    ascii kbd input the ascii data are provided by a pico XIAO RP2040 + usb keyboard
- video  generate a PAL or NTSC black on white signal using 2 pin of the tang + 270 and 470 ohms resistor 

in software/mon you will find a series of binaries in .mon format read to be uploaded and exzecu

GENESIS:

Software:
- The assembler, created by claude from cp8.vhd and the source code of macro-1 for the PDP-1
  PDP-1 assembler is dérived from midas the TX-0 assembler but a version exist in C

- The simulator, also created by claude appeared as the the next step to test the assembler and the monitor
  this is a pure claude creation, I've not given any specification except at the end to turn it into a standalone command.
  
- plm8 compiler, created by claude, it was a very long process, several solutions where tried, basic interpretor, basic compiler,
  I asked him to evaluate the possibility but with a lack of stack in the cpu it was not easy
  finally as subset of PL/M seemed the best solutions
  the first version was quite rudimentary but I asked many new commands such as the support on a way to include files

- optimizer, As the PL/M8 compiled code is bigger than cpu8asm code I had the idea that could help, so he wrote me the optimizer

- monitor, 2 monitors exists both are derived of the commands of the apple 1, he wrote me the first one in cpu8 assembler
           but I wanted something more readable so a second one was written in plm
  
Hardware:
- cpu8.vhd,            Created by claude from my spécifications and documents for the TX-0 and PDP-1
                       Several option where tried but the TX-0 fit the best, JSR is using the return mode of the PDP-8
- cpu8_ram.vhd,        Inferred by claude in vhdl and base ont the ram modules I used in my other machine
                       at one exception there is no rom but an initialized ram (content in rom_pkg.vhd)
- clock_divider.vhd    taken as it from my other projects
- kbd_receiver.vhd     Derived from my kbd_port used in my replica1 on de10 / max1000
- uart_send.vhd        taken from my other projects
- uart_receive.vhd     taken from my other projects
- lpt_face.vhd         adapted by claude from my 88-pio form my altair project
- fifo_sync.vhd        created by claude to enhance the lpt module
- pal_charset_2513.vhd taken directly from my replica1 project
- video_ram.vhd        adapted by clone from my video_ram module for PAL on replica1
- video_shifter.vhd    simplified version of the shifter for the replica 1 project
- video_timing.vhd     adapted by claude from my pal_ctrl.vhd from replica 1 project
- video_screen.vhd     adapted by claude from the equivalent module from replica1 project
- video_terminal.vhd   created by claude from spécifications
- button_pulse.vhd     debouncer for the second button of the tang nano (clear screen)
- rom_pkg.vhd          produced by hex2vhd from the hex file produced by plm8

Futur modules:
- mspi_iface.vhd       my cpu inferface for spi controller from other projects not yet tested on tang nano
- spi_master.vhd       my spi master module
- mi2c_iface.vhd       i2c cpu interface created by claude on the model of mspi_iface.vhd
- i2c_master.vhd       created by claude from my spi_master.vhd
- ps2_iface.vhd        cpu interface to the ps/2 module
- ps2.vhd              ps/2 controller taken from MO5 project
           
DEMO and GAMES
  several demo an games were written to test the system in softwares/mon you will find
  all these demo / games were written by claude on by one to test the capabilities of the system
  and eventually enhance the tools assembler, optimizer, plm8 compilers
  in softwares/mon you will find:
  - connect4:   a game similar to puissance 4
  - fiB16:      computation of fibonacci  (max 16 limited to cp8 limitations)
  - hangman:    classical game
  - hanoi:      the towers of hanoi
  - hello:      "hello, world"
  - kbd:        a program to test the keyboard mapping
  - lander:     lunar lander a classic
  - life:       also classic
  - lpttest:    printer port test
  - pascal:     triangle of pascal
  - queens:     8 queens on a chess board
  - snake:      snake need a terminal with ansi

  note some of these program only works on a terminal and some others such as lander, life only works on the screen
  all the sources of these games demo are in demo or game/asm or game/plm
  snakes exists in 2 versions asm and plm

  
  
