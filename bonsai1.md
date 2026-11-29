# Bonsai 1

A small complete computer on a **Tang Nano 1K** FPGA board: an 8-bit CPU (CPU8),
4 KB of RAM, a serial console, a PS/2-style keyboard input, a printer port and a
40×24 text screen on a composite video output. The monitor `cmon` is in the RAM
at power-up. You type or paste programs into it and run them.

```
bonsai1/
  bonsai1.gprj          Gowin project (open this file in Gowin EDA)
  src/bonsai1.vhd       top level: memory map, address decoding
  src/bonsai1.cst       pin assignments
  src/bonsai1.sdc       timing constraints
  src/rom_pkg.vhd       contents of the RAM at power-up (the monitor cmon)
  src/modules/          cpu8, RAM, UART, printer port, keyboard receiver
  src/modules/terminal/ video: timing, character ROM, video RAM, shifter
  impl/pnr/bonsai1.fs   the bitstream, ready to load into the board
```

The software (assembler, PLM8 compiler, monitor, demo programs) and the manuals
are in the separate `nanosys` software tree.

## 1. What you need

| Item | Notes |
|---|---|
| Tang Nano 1K | Gowin GW1NZ-LV1, 27 MHz crystal, USB-C for power and JTAG |
| USB serial adapter, 3.3 V | the console: 115200 baud, 8 data bits, no parity, 1 stop bit |
| Composite video | two resistors (see below) to a TV or a composite monitor |
| Keyboard (optional) | a PS/2 keyboard decoded by a second board that sends ASCII at 9600 baud on `kbd_in`, 3.3 V |
| Printer port (optional) | serial output at 19200 baud, 8N1, 3.3 V |

All pins are 3.3 V. Never connect a 5 V signal to the board.

### Pins

| Signal | Pin | Direction | Use |
|---|---|---|---|
| `sys_clk` | 47 | in | 27 MHz crystal |
| `sys_rst_n` | 44 | in | reset button (low = reset) |
| `btn_n` | 13 | in | second button: clears the screen |
| `serial_in` | 18 | in | console receive |
| `serial_out` | 17 | out | console transmit |
| `lpt_out` | 16 | out | printer port transmit |
| `kbd_in` | 28 | in | keyboard, ASCII at 9600 baud |
| `video_sync` | 30 | out | composite sync |
| `video_luma` | 31 | out | video dots |
| `led[0..2]` | 9, 10, 11 | out | LEDs, active low; `led = 110` while the CPU is halted by `HLT` |

### Video

Two resistors make the composite signal: **470 Ω from `video_sync`** and
**270 Ω from `video_luma`**, joined at the centre of the video plug (the shield
goes to ground). A 75 Ω TV input does the rest. The picture is NTSC by default;
set `SCREEN_PAL` to `true` in `bonsai1.vhd` for PAL.

## 2. Loading the FPGA

The file to load is `impl/pnr/bonsai1.fs`. Loading is done with the Gowin
Programmer, which is part of Gowin EDA (*Tools → Programmer*).

1. Connect the board with the USB cable.
2. Open the Programmer. The *Cable Setting* window opens. Wait for the message
   `Cable found: USB Debugger A` in the Output pane: the Tang Nano is detected.
   (If it does not appear, click *Query/Detect Cable*.)
3. Click **Save** to close the window.
4. The device line shows `GW1NZ-1`, operation *SRAM Program* and the `.fs` file.
   Check that the file is `impl/pnr/bonsai1.fs`.
5. Click the **Program/Configure** icon (the green arrow in the toolbar).

*SRAM Program* loads the design into the FPGA only: it is lost at power-off, and
you load it again each time. To keep it in the board's flash, change the
operation to *embedded Flash Mode* before step 5.

To rebuild the bitstream: open `bonsai1.gprj` in Gowin EDA and run *Synthesize*
then *Place & Route*. The new `.fs` appears in `impl/pnr/`.

## 3. First start

1. Open a terminal program on the serial adapter (115200, 8N1, no flow control).
2. Press the reset button. A backslash prompt appears on the terminal, and on
   the video screen too (the screen shows everything sent to the console).
3. Type `300.30F` and press Enter. The monitor shows 16 bytes of memory: it
   works.

The console takes its input from the keyboard if one is connected, and from the
serial line otherwise: whichever has a character first.

## 4. Running a program

Programs are written in PLM8 or assembly and turned into text that you paste into
the monitor. In the software tree, in a demo directory:

```
make            # builds connect4.mon
```

Open `connect4.mon` in an editor, copy everything, and paste it into the
terminal. The monitor stores the bytes, and the last line (`300R`) runs the
program. Programs end with `JUMP 0`, which brings back the monitor prompt.

### Monitor commands

| Input | Effect |
|---|---|
| `300` | show the byte at address 300 |
| `300.31F` | show the bytes from 300 to 31F |
| `.31F` | continue from the last address |
| `300: 12 34 56` | store bytes starting at 300 |
| `300R` | run the program at 300 |
| `ESC` | cancel the line |

Numbers are hexadecimal. The screen is 40 columns by 24 lines. The character
`0C` clears it.

## 5. Memory map

The CPU has 12 address bits: 4 KB.

| Address | What |
|---|---|
| `000`–`FEF` | RAM (the monitor is at `000`; programs start at `300`) |
| `FF0` | console status (bit 0: a character is waiting, bit 1: ready to send) |
| `FF1` | console data (keyboard or serial in, serial and screen out) |
| `FF2` / `FF3` | printer port: status / data |
| `FF4` / `FF5` | keyboard: status / data |
| `FF6` | screen status (bit 7 = busy while the screen clears) |
| `FF7` | screen data (7-bit ASCII, write only) |
| `FF8`–`FFF` | free for new peripherals |

The CPU does one memory access every two clock periods: 13.5 million bus cycles
per second at 27 MHz. An instruction takes 2 to 6 bus cycles, so the speed is
roughly 4 million instructions per second.

## 6. Changing the monitor

The RAM is loaded at power-up from `src/rom_pkg.vhd`. To use another program
there, build it so that it starts at address 0 (`plm8 -o 0`), then:

```
hex2vhd build/prog.hex > src/rom_pkg.vhd
```

and synthesise again. The RAM is not cleared by the reset button, so after a crash
that damages the monitor, reload the bitstream.

## 7. If nothing appears

| Symptom | Check |
|---|---|
| nothing on the terminal | the serial adapter at 3.3 V; TX and RX crossed; 115200 baud |
| garbage on the terminal | baud rate (115200) |
| no picture | the resistors; NTSC or PAL on the monitor; press the clear button |
| picture but no prompt | press reset; the prompt comes after the reset |
| keyboard silent | 9600 baud ASCII, 3.3 V, on pin 28 |
| the red LED is lit | the CPU executed `HLT`; press reset |

## 8. Related documents

| File | Subject |
|---|---|
| `cpu8.pdf` | the processor: instruction set, timing, bus |
| `cpu8asm.pdf` | the assembler |
| `cpu8opt.pdf` | the optimiser |
| `tools.pdf` | tomon, hex2vhd, simulator, monitor |
| `plm8.pdf` | the PLM8 language and compiler, console library |