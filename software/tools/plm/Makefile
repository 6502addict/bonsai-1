# Makefile for the plm8

CC      = gcc
CFLAGS  = -O2 -w
BIN     = ../../bin
TARGET  = $(BIN)/plm8
SRC     = plm8.c

all: $(TARGET)

$(TARGET): $(SRC)
	mkdir -p $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(TARGET)

.PHONY: all clean
