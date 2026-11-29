# Makefile for cpu8dasm, the disassembler

CC      = gcc
CFLAGS  = -O2 -w

BIN     = ../../bin
TARGET  = $(BIN)/cpu8dasm
SRC     = cpu8dasm.c

all: $(TARGET)

$(TARGET): $(SRC)
	mkdir -p $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(TARGET)

.PHONY: all clean
