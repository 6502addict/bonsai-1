# Makefile for cpu8asm, the assembler

CC      = gcc
CFLAGS  = -O2 -w
# The assembler is derived from macro1.c, so warnings are silenced on purpose.

BIN     = ../../bin
TARGET  = $(BIN)/cpu8asm
SRC     = cpu8asm.c

all: $(TARGET)

$(TARGET): $(SRC)
	mkdir -p $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(TARGET)

.PHONY: all clean
