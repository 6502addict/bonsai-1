# plm.mk : common rules to build a program of nanosys2/demo (or games, ...)
#
# Each program lives in its own directory, with a two-line Makefile :
#
#       PROGRAM = lpttest
#       include ../plm.mk
#
# The source is  PROGRAM.plm  (or PROGRAM.asm if there is no .plm).
#
#   make          build, then copy PROGRAM.mon to nanosys2/mon
#   make mon      build only (everything stays in build/)
#   make run      run it in the simulator, the console is the UART,
#                 the LPT output goes to build/PROGRAM.lpt  (Control-] leaves)
#   make size     size of each procedure (PLM only)
#   make clean    remove build/
#
# Chain :  PROGRAM.plm --plm8--> .asm --cpu8asm--> .hex --tomon--> .mon
#
# The first line of the .plm can give options to plm8, for example
#       /* PLM8ARGS: -o 400 */
# Without it the program is placed at 300.

ROOT    ?= $(abspath ..)/../..
ROOT    := $(abspath $(ROOT))
BIN     ?= $(ROOT)/bin
INC     ?= $(ROOT)/includes
MONDIR  ?= $(ROOT)/mon
PLM8    ?= $(BIN)/plm8
CPU8ASM ?= $(BIN)/cpu8asm
CPU8SIM ?= $(BIN)/cpu8sim
CPU8OPT ?= $(BIN)/cpu8opt
TOMON   ?= $(BIN)/tomon
BUILD   := build

MAKEFLAGS += --no-builtin-rules

ifeq ($(wildcard $(PROGRAM).plm),)
  FROM_PLM := no
else
  FROM_PLM := yes
  PLM8ARGS := $(shell sed -n '1s|.*PLM8ARGS:\(.*\)\*/.*|\1|p' $(PROGRAM).plm)
  ifeq ($(strip $(PLM8ARGS)),)
    PLM8ARGS := -o 300
  endif
endif

.PHONY: all mon install run size clean

all: install

mon: $(BUILD)/$(PROGRAM).mon

install: mon
	mkdir -p $(MONDIR)
	cp $(BUILD)/$(PROGRAM).mon $(MONDIR)/
	@echo "installed : $(MONDIR)/$(PROGRAM).mon"

$(BUILD):
	mkdir -p $(BUILD)

# PLM source -> assembler source
#ifeq ($(FROM_PLM),yes)
#$(BUILD)/$(PROGRAM).asm: $(PROGRAM).plm $(PLM8) | $(BUILD)
#	$(PLM8) $(PLM8ARGS) $< > $@ || { rm -f $@; exit 1; }
#else
#$(BUILD)/$(PROGRAM).asm: $(PROGRAM).asm | $(BUILD)
#	cp $< $@
#endif

# PLM source -> assembler source, then the optimizer
ifeq ($(FROM_PLM),yes)
$(BUILD)/$(PROGRAM).raw.asm: $(PROGRAM).plm $(PLM8) $(wildcard $(INC)/*.inc) | $(BUILD)
	$(PLM8) $(PLM8ARGS) $< > $@ || { rm -f $@; exit 1; }

$(BUILD)/$(PROGRAM).asm: $(BUILD)/$(PROGRAM).raw.asm $(CPU8OPT)
	$(CPU8OPT) < $< > $@ || { rm -f $@; exit 1; }
else
$(BUILD)/$(PROGRAM).asm: $(PROGRAM).asm | $(BUILD)
	cp $< $@
endif

# the assembler writes .hex .lst .err next to its source : it runs in build/
$(BUILD)/$(PROGRAM).hex: $(BUILD)/$(PROGRAM).asm $(CPU8ASM) $(wildcard $(INC)/*.inc)
	cd $(BUILD) && $(CPU8ASM) -I$(INC) $(PROGRAM).asm > $(PROGRAM).log 2>&1 \
	  || { cat $(PROGRAM).log; exit 1; }
	@grep -q "No detected errors" $(BUILD)/$(PROGRAM).lst \
	  || { echo "assembler errors :"; cat $(BUILD)/$(PROGRAM).err; exit 1; }
	@tail -n 1 $(BUILD)/$(PROGRAM).log

$(BUILD)/$(PROGRAM).mon: $(BUILD)/$(PROGRAM).hex $(TOMON)
	$(TOMON) $< $@

run: $(BUILD)/$(PROGRAM).hex
	$(CPU8SIM) -s 300 $< 3> $(BUILD)/$(PROGRAM).lpt

size: $(PROGRAM).plm
	$(PLM8) $(PLM8ARGS) -s $< > /dev/null

clean:
	rm -rf $(BUILD)
