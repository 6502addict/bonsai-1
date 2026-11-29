# Makefile for the PLM8 version of the monitor (nanosys/monitor/plm)

ROOT     = ../..
PLM8     = $(ROOT)/bin/plm8
ASM      = $(ROOT)/bin/cpu8asm
CPU8OPT  = $(ROOT)/bin/cpu8opt
TOMON    = $(ROOT)/bin/tomon
HEX2VHD  = $(ROOT)/bin/hex2vhd
INCLUDES = $(abspath $(ROOT)/includes)

NAME     = cmon
BUILD    = build

all: $(BUILD)/$(NAME).hex $(BUILD)/$(NAME).mon $(BUILD)/rom_pkg.vhd

# plm8 reads its options from the first line of the program :
#     /* PLM8ARGS: -o 0 -I ../../includes */
$(BUILD)/$(NAME).raw.asm: $(NAME).plm $(PLM8) $(wildcard $(INCLUDES)/*.inc)
	mkdir -p $(BUILD)
	$(PLM8) $$(sed -n '1s/.*PLM8ARGS: *\(.*[^ ]\) *\*\/.*/\1/p' $<) -s $< > $@

# plm8 writes the assembler text, the assembler runs inside the build directory

# then the optimiser : the same program, a few words shorter
$(BUILD)/$(NAME).asm: $(BUILD)/$(NAME).raw.asm $(CPU8OPT)
	$(CPU8OPT) < $< > $@

#build/cmon.asm: cmon.plm | build
#	../../bin/plm8 -s -o 0 -I ../../includes cmon.plm > build/cmon_raw.asm
#	../../bin/cpu8opt < build/cmon_raw.asm > build/cmon.asm


$(BUILD)/$(NAME).hex: $(BUILD)/$(NAME).asm $(ASM) $(wildcard $(INCLUDES)/*.inc)
	cd $(BUILD) && ../$(ROOT)/$(ASM:$(ROOT)/%=%) -I$(INCLUDES) $(NAME).asm > $(NAME).log || { cat $(NAME).log; exit 1; }
	@tail -n 1 $(BUILD)/$(NAME).log

$(BUILD)/$(NAME).mon: $(BUILD)/$(NAME).hex $(TOMON)
	$(TOMON) $< $@

$(BUILD)/$(NAME).rom_pkg.vhd: $(BUILD)/$(NAME).hex $(HEX2VHD)
	$(HEX2VHD) $< > $@

$(BUILD)/rom_pkg.vhd: $(BUILD)/$(NAME).rom_pkg.vhd
	cp $< $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
