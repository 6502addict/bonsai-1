# Makefile for the cmon monitor module (nanosys/monitor)

ROOT     = ../..
ASM      = $(ROOT)/bin/cpu8asm
TOMON    = $(ROOT)/bin/tomon
HEX2VHD  = $(ROOT)/bin/hex2vhd
INCLUDES = $(abspath $(ROOT)/includes)

NAME     = cmon
BUILD    = build

#all: $(BUILD)/$(NAME).hex $(BUILD)/$(NAME).mon
all: $(BUILD)/$(NAME).hex $(BUILD)/$(NAME).mon $(BUILD)/rom_pkg.vhd

# The assembler writes .hex/.lst/.err next to its source file,
# so it runs inside the build directory on a copy of the source.
$(BUILD)/$(NAME).hex: $(NAME).asm $(ASM) $(wildcard $(INCLUDES)/*.inc)
	mkdir -p $(BUILD)
	cp $(NAME).asm $(BUILD)/
	cd $(BUILD) && ../$(ASM) -I$(INCLUDES) $(NAME).asm > $(NAME).log || { cat $(NAME).log; exit 1; }
	@tail -n 1 $(BUILD)/$(NAME).log

# Text form that can be typed into the monitor
$(BUILD)/$(NAME).mon: $(BUILD)/$(NAME).hex $(TOMON)
	$(TOMON) $< $@

$(BUILD)/rom_pkg.vhd: $(BUILD)/$(NAME).hex $(HEX2VHD)
	$(HEX2VHD) $< > $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean

