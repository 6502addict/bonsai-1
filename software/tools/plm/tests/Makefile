# Makefile for the plm8 tests
#
#   make          build and run every test
#   make arrays   build and run one test  (arrays.plm, compared with arrays.out)
#   make clean    remove the build directory
#
# A test  name.plm  with a file  name.out  is compiled, assembled, run in
# cpu8sim, and its output is compared with  name.out.
# A test  name.plm  with a file  name.lpt  is the same, for what goes to the LPT port.
# A file  name.in , when there is one, is what the program reads on the console.
# A test  err_name.plm  must be refused by the compiler.
# make OPT=1  runs the same tests with the assembly text optimised by cpu8opt.
# The first line of a test may give options to plm8 :
#       /* PLM8ARGS: -o 400 */

BIN     = $(abspath ../../../bin)
PLM8    = $(BIN)/plm8
CPU8ASM = $(BIN)/cpu8asm
CPU8SIM = $(BIN)/cpu8sim
CPU8OPT = $(BIN)/cpu8opt
INC     = $(abspath ../../../includes)

# a program that never halts is stopped after this number of instructions
MAXINSNS = 2000000

BUILD   = build

# no built-in rules : make knows an old rule that tries to build name.out
MAKEFLAGS += --no-builtin-rules
.SUFFIXES:

OUTS    = $(wildcard *.out)
LPTS    = $(wildcard *.lpt)
RUNS    = $(OUTS:%.out=run-%) $(LPTS:%.lpt=lpt-%)
ERRS    = $(patsubst %.plm,err-%,$(wildcard err_*.plm))

PLMS    = $(filter-out err_%,$(patsubst %.plm,%,$(wildcard *.plm)))
MISSING = $(filter-out $(OUTS:%.out=%) $(LPTS:%.lpt=%),$(PLMS))

all: $(RUNS) $(ERRS)
	@for t in $(MISSING); do echo "SKIP  $$t (no $$t.out or $$t.lpt)"; done
	@echo "done : $(words $(RUNS)) run tests, $(words $(ERRS)) error tests, $(words $(MISSING)) skipped"

# make arrays  is the same as  make run-arrays
$(OUTS:%.out=%): %: run-%
	@true

$(LPTS:%.lpt=%): %: lpt-%
	@true

$(BUILD):
	mkdir -p $(BUILD)

# ---- compile : name.plm -> build/name.asm ----
$(BUILD)/%.asm: %.plm | $(BUILD)
	$(PLM8) $$(sed -n '1s/.*PLM8ARGS: *\(.*[^ ]\) *\*\/.*/\1/p' $<) $< $(if $(OPT),| $(CPU8OPT)) > $@

# ---- assemble : build/name.asm -> build/name.hex ----
$(BUILD)/%.hex: $(BUILD)/%.asm
	cd $(BUILD) && $(CPU8ASM) -I$(INC) $*.asm > $*.log 2>&1 || { cat $*.log; exit 1; }

# ---- run, and compare the output with name.out ----
run-%: $(BUILD)/%.hex %.out
	@$(CPU8SIM) -n $(MAXINSNS) $< < $(if $(wildcard $*.in),$*.in,/dev/null) 2>/dev/null | tr -d '\r' \
	    | head -n $$(wc -l < $*.out) | diff - $*.out > $(BUILD)/$*.diff \
	    && echo "ok    $*" || { echo "FAIL  $*"; cat $(BUILD)/$*.diff; exit 1; }

# ---- run, and compare what goes to the LPT port (file 3) with name.lpt ----
lpt-%: $(BUILD)/%.hex %.lpt
	@$(CPU8SIM) -n $(MAXINSNS) $< 3> $(BUILD)/$*.lptout > /dev/null 2>&1 ; \
	    tr -d '\r' < $(BUILD)/$*.lptout | head -n $$(wc -l < $*.lpt) \
	    | diff - $*.lpt > $(BUILD)/$*.diff \
	    && echo "ok    $* (lpt)" || { echo "FAIL  $* (lpt)"; cat $(BUILD)/$*.diff; exit 1; }

# ---- the compiler must refuse err_name.plm ----
err-%: %.plm
	@if $(PLM8) $< > /dev/null 2> $(BUILD)/$*.err; then \
	    echo "FAIL  $* (it was accepted)"; exit 1; \
	else echo "ok    $*"; fi

clean:
	rm -rf $(BUILD)

.PHONY: all clean
.SECONDARY:
