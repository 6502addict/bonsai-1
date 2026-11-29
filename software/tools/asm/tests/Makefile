# Assembler / CPU tests (old t_*.asm suite).
#
#   make            assemble every t_*.asm, run it in cpu8sim, compare with t_*.exp
#   make t_add      one test
#   make clean
#
# For each test :
#   t_X.asm   source (assembled after compat_add.inc : old bare "add" = adc)
#   t_X.exp   expected output : console text, then the "M[addr]=bb" lines
#             asked with -d (see DUMP_ below)
#   ref/t_X.hex  (optional) hex produced by the original assembler ; the new
#             hex must be identical (hexcmp)

MAKEFLAGS += --no-builtin-rules

BIN     ?= $(abspath ../../../bin)
INC     ?= $(abspath ../../../includes)
CPU8ASM ?= $(BIN)/cpu8asm
CPU8SIM ?= $(BIN)/cpu8sim
HEXCMP  ?= $(BIN)/hexcmp
BUILD   := build

ASMS  := $(sort $(wildcard t_*.asm))
TESTS := $(ASMS:.asm=)

# memory to show at the end of the run (hex, -d from[-to])
DUMP_t_add   = 22
DUMP_t_add16 = 34-35
DUMP_t_sub   = 82
DUMP_t_ind   = 70
DUMP_t_loop  = 40
DUMP_t_lit   = FE
# characters typed on the console
INPUT_t_echo = x

all: $(TESTS)
	@echo "done : $(words $(TESTS)) assembler tests"

$(TESTS): %: $(BUILD)/%.ok

$(BUILD):
	mkdir -p $(BUILD)

# the assembler writes t_X.hex / .lst / .err next to the source : work in build/
$(BUILD)/%.hex: %.asm | $(BUILD)
	cat compat_add.inc $< > $(BUILD)/$<
	cd $(BUILD) && $(CPU8ASM) -I$(INC) $<  > $*.asmlog 2>&1 || true
	@grep -q "No detected errors" $(BUILD)/$*.lst || { echo "FAIL $*  (assembler errors)"; cat $(BUILD)/$*.err; exit 1; }

$(BUILD)/%.out: $(BUILD)/%.hex
	printf '%s' "$(INPUT_$*)" | $(CPU8SIM) $(if $(DUMP_$*),-d $(DUMP_$*)) $< 2>&1 \
	  | tr -d '\r' | grep -v '^cpu8sim:' | grep -v '^$$' > $@ || true

$(BUILD)/%.ok: $(BUILD)/%.out %.exp
	@if diff -u $*.exp $(BUILD)/$*.out > $(BUILD)/$*.diff; then \
	   if [ -f ref/$*.hex ]; then \
	     r=$$($(HEXCMP) $(BUILD)/$*.hex ref/$*.hex); \
	     if [ "$$r" != IDENTIQUE ]; then echo "FAIL $*  (hex differs from ref : $$r)"; exit 1; fi; \
	   fi; \
	   echo "ok   $*"; touch $@; \
	 else echo "FAIL $*"; cat $(BUILD)/$*.diff; exit 1; fi

clean:
	rm -rf $(BUILD)

.PHONY: all clean $(TESTS)
.SECONDARY:
