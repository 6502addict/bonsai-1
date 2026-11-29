# Makefile for cpu8opt, the optimiser of the cpu8 assembly text

CC      = gcc
CFLAGS  = -O2 -Wall

BIN     = ../../bin
TARGET  = $(BIN)/cpu8opt
SRC     = cpu8opt.c

all: $(TARGET)

$(TARGET): $(SRC)
	mkdir -p $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(TARGET)

.PHONY: all clean
