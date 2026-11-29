# Makefile for the cpu8 simulator module (nanosys/sim)

ROOT    = ../..
BIN     = $(ROOT)/bin
CC      = gcc
CFLAGS  = -O2 -Wall -Wextra
BUILD   = build
LIB     = $(BUILD)/libcpu8sim.a
SIM     = $(BIN)/cpu8sim

OBJS    = $(BUILD)/cpu8core.o $(BUILD)/board.o $(BUILD)/bme_ref.o

# The final target is the program in bin/, like cpu8asm and tomon.
# The library stays for the tests, which need board and bme_ref.
all: $(SIM) $(LIB)

$(SIM): cpu8sim.c $(BUILD)/cpu8core.o $(wildcard *.h)
	mkdir -p $(BIN)
	$(CC) $(CFLAGS) -I. -o $@ cpu8sim.c $(BUILD)/cpu8core.o

$(LIB): $(OBJS)
	ar rcs $@ $^

$(BUILD)/%.o: %.c $(wildcard *.h)
	mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -rf $(BUILD) $(SIM)

.PHONY: all clean
