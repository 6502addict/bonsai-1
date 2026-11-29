# Makefile for tomon, image to monitor text

CC      = gcc
CFLAGS  = -O2 -w

BIN     = ../../bin
TARGET  = $(BIN)/tomon
SRC     = tomon.c

all: $(TARGET)

$(TARGET): $(SRC)
	mkdir -p $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(TARGET)

.PHONY: all clean
