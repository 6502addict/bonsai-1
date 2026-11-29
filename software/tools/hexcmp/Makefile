# Makefile for hexcmp, the image comparison

CC      = gcc
CFLAGS  = -O2 -w

BIN     = ../../bin
TARGET  = $(BIN)/hexcmp
SRC     = hexcmp.c

all: $(TARGET)

$(TARGET): $(SRC)
	mkdir -p $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(TARGET)

.PHONY: all clean
