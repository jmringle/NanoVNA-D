# Matchet's PC-side tests and simulator (the firmware itself builds from the top-level Makefile).
CC ?= cc
# The undefined-behavior sanitizer stops a test at, say, a division by zero: x86 traps on one, but Apple's
# ARM chips quietly give 0, so without it a Mac passes what CI's Linux crashes on.
CFLAGS = -std=c11 -Wall -Wextra -Werror -O1 -fsanitize=undefined -fno-sanitize-recover=all
OUT ?= build
LDLIBS = -lm  # the cable check's atan2f and log10f: Linux keeps them in libm, macOS in libc
UI = ui/text.c ui/gfx.c ui/font_body.c ui/screens.c ui/controls.c ui/cal_ranges.c ui/cal_check.c ui/tune.c ui/check.c ui/transformer.c ui/port2.c ui/cable.c ui/sweep.c ui/jog.c ui/font_big.c tables.c restricted.c

# The simulator can draw Home's title as a unit flashed with a release does (make sim MATCHET_VERSION=0.1.2),
# for the Radio repo's tests/test_hardware_screens.py. Digits, dots and b only, as the firmware's Makefile.
# The tests always build without it ("dev").
ifneq ($(MATCHET_VERSION),)
  version_rest := $(MATCHET_VERSION)
  $(foreach c,0 1 2 3 4 5 6 7 8 9 . b,$(eval version_rest := $$(subst $(c),,$$(version_rest))))
  ifneq ($(strip $(version_rest))$(words $(MATCHET_VERSION)),1)
    $(error MATCHET_VERSION must be like 0.1.2 or 0.2.0b3: digits, dots and b only)
  endif
  SIM_VERSION = -DMATCHET_VERSION=\"$(MATCHET_VERSION)\"
endif

.PHONY: test sim-test tables-test controls-test lcd-map-test wizard-test tune-test chart-test check-test transformer-test port2-test cable-test sweep-test jog-test redraw-test fast-math-test field-test sim
test: tables-test sim-test controls-test lcd-map-test wizard-test tune-test chart-test check-test transformer-test port2-test cable-test sweep-test jog-test redraw-test field-test fast-math-test

tables-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_tables tests/test_tables.c restricted.c tables.c && $(OUT)/test_tables

sim-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_sim tests/test_sim.c sim/sim.c $(UI) $(LDLIBS) && $(OUT)/test_sim

controls-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_controls tests/test_controls.c sim/sim.c $(UI) $(LDLIBS) && $(OUT)/test_controls

wizard-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_wizard tests/test_wizard.c sim/sim.c $(UI) $(LDLIBS) && $(OUT)/test_wizard

tune-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_tune tests/test_tune.c sim/sim.c $(UI) $(LDLIBS) && $(OUT)/test_tune

field-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_field tests/test_field.c sim/sim.c $(UI) $(LDLIBS) && $(OUT)/test_field

chart-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_chart tests/test_chart.c sim/sim.c $(UI) $(LDLIBS) && $(OUT)/test_chart

check-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_check tests/test_check.c sim/sim.c $(UI) $(LDLIBS) && $(OUT)/test_check

transformer-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_transformer tests/test_transformer.c sim/sim.c $(UI) $(LDLIBS) && $(OUT)/test_transformer

port2-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_port2 tests/test_port2.c sim/sim.c $(UI) $(LDLIBS) && $(OUT)/test_port2

cable-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_cable tests/test_cable.c sim/sim.c $(UI) $(LDLIBS) && $(OUT)/test_cable

redraw-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_redraw tests/test_redraw.c sim/sim.c $(UI) $(LDLIBS) && $(OUT)/test_redraw

jog-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_jog tests/test_jog.c ui/jog.c && $(OUT)/test_jog

sweep-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_sweep tests/test_sweep.c sim/sim.c $(UI) $(LDLIBS) && $(OUT)/test_sweep

# The screens' code as the NanoVNA builds it: NanoVNA-D's Makefile adds -ffast-math, under which the
# compiler may assume no number is ever NaN or infinite and drop checks for them. The tests themselves
# build as usual, so they can still hand the screens such values, as a bad reading would.
fast-math-test:
	mkdir -p $(OUT)/fast-math
	cd $(OUT)/fast-math && $(CC) $(CFLAGS) -ffast-math -c $(addprefix $(CURDIR)/,$(UI))
	for t in tune chart field check transformer port2 cable sweep redraw controls wizard; do \
	  $(CC) $(CFLAGS) -o $(OUT)/fast-math/test_$$t tests/test_$$t.c sim/sim.c $(OUT)/fast-math/*.o $(LDLIBS) || exit 1; \
	  echo "fast math:"; $(OUT)/fast-math/test_$$t || exit 1; \
	done

lcd-map-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_lcd_map tests/test_lcd_map.c && $(OUT)/test_lcd_map

# Every screen and path, as screenshots in $(OUT)/screens; fails on overlapping or off-screen text.
sim:
	mkdir -p $(OUT)/screens && $(CC) $(CFLAGS) $(SIM_VERSION) -o $(OUT)/sim sim/main.c sim/sim.c $(UI) $(LDLIBS) && $(OUT)/sim $(OUT)/screens
