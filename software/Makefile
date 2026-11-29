# ==============================================================================
# Bonsai 1 software : general Makefile
#
#   make              build everything : tools, monitor, demos, games
#   make tools        only the C tools (they go to bin/)
#   make monitor      only the monitor cmon (monitor/*/build/)
#   make demo         every program of demo/
#   make games        every program of games/
#   make life         one program, by its name (also queens, snake, ...)
#   make test         run the tests of the assembler and of the compiler
#   make list         show what this Makefile found
#   make clean        remove every build/ directory and the tools in bin/
#   make distclean    clean, and also remove mon/
#
#   make V=1 ...      show every command (without V=1 only the names are shown)
#
# Each directory has its own Makefile, this one only calls them, in this order :
#
#   1. tools/*      the C tools : cpu8asm, plm8, cpu8opt, tomon, cpu8sim ...
#   2. monitor/*    the monitor, which needs the tools
#   3. demo/*  games/plm/*     the programs, which need the tools too
#
# A program is any directory below demo/ or games/plm/ that has a Makefile : a
# new program is found without any change here.  Its .mon file, the text to paste
# into the monitor, is copied to mon/.
#
# make -j4 works : the tools are always finished before the rest starts.
# ==============================================================================

MAKEFLAGS += --no-print-directory

# V=1 shows every command of the sub-makes, otherwise they are silent
ifeq ($(V),1)
  QUIET :=
else
  QUIET := -s
endif

# ---- what there is to build, in order ------------------------------------------
TOOL_DIRS    := tools/asm tools/dasm tools/hex2vhd tools/hexcmp tools/opt \
                tools/plm tools/sim tools/tomon
MONITOR_DIRS := monitor/plm monitor/asm
DEMO_DIRS    := $(patsubst %/Makefile,%,$(wildcard demo/*/Makefile))
GAME_DIRS    := $(patsubst %/Makefile,%,$(wildcard games/plm/*/Makefile))
TEST_DIRS    := tools/asm/tests tools/plm/tests

PROGRAM_DIRS := $(DEMO_DIRS) $(GAME_DIRS)
ALL_DIRS     := $(TOOL_DIRS) $(MONITOR_DIRS) $(PROGRAM_DIRS)

# ---- the main targets --------------------------------------------------------------
.PHONY: all tools monitor demo games test list help clean distclean

all: tools monitor demo games
	@echo
	@echo "Done. The programs for the monitor are in mon/"

tools:   $(addprefix build/,$(TOOL_DIRS))
monitor: $(addprefix build/,$(MONITOR_DIRS))
demo:    $(addprefix build/,$(DEMO_DIRS))
games:   $(addprefix build/,$(GAME_DIRS))

# a directory is built by running its own Makefile
.PHONY: $(addprefix build/,$(ALL_DIRS))
$(addprefix build/,$(ALL_DIRS)):
	@echo "==> $(@:build/%=%)"
	@$(MAKE) $(QUIET) -C $(@:build/%=%)

# the monitor and the programs need the tools first.
# (order-only : the tools are waited for, but they do not force a rebuild)
$(addprefix build/,$(MONITOR_DIRS) $(PROGRAM_DIRS)): | tools

# ---- one program, by its name : make life ------------------------------------------
# A name that is already a target (all, tools, test ...) is never taken.
define program_rule
.PHONY: $(notdir $(1))
$(notdir $(1)): build/$(1)
endef
$(foreach d,$(PROGRAM_DIRS),$(eval $(call program_rule,$(d))))

# ---- tests --------------------------------------------------------------------------------
test: tools
	@for d in $(TEST_DIRS); do \
	    echo "==> $$d"; \
	    $(MAKE) $(QUIET) -C $$d || exit 1; \
	done
	@echo
	@echo "All tests passed."

# ---- information ---------------------------------------------------------------------------
list:
	@echo "tools    : $(notdir $(TOOL_DIRS))"
	@echo "monitor  : $(MONITOR_DIRS)"
	@echo "demo     : $(notdir $(DEMO_DIRS))"
	@echo "games    : $(notdir $(GAME_DIRS))"

help:
	@sed -n '2,/^# =====/p' $(firstword $(MAKEFILE_LIST)) | sed -e '1d' -e '$$d' -e 's/^# \{0,1\}//'

# ---- cleaning ------------------------------------------------------------------------------------
clean:
	@for d in $(ALL_DIRS) $(TEST_DIRS); do \
	    $(MAKE) -s -C $$d clean || exit 1; \
	done
	@echo "build directories and tools removed (mon/ is kept)"

distclean: clean
	@rm -rf mon
	@rmdir bin 2>/dev/null || true
