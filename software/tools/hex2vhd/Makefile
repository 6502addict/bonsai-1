# Makefile for hex2vhd, image to VHDL RAM contents

CC      = gcc
CFLAGS  = -O2 -w

BIN     = ../../bin
TARGET  = $(BIN)/hex2vhd
SRC     = hex2vhd.c

all: $(TARGET)

$(TARGET): $(SRC)
	mkdir -p $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(TARGET)

.PHONY: all clean
