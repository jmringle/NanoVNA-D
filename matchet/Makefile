# Matchet's PC-side tests and simulator (the firmware itself builds from the top-level Makefile).
CC ?= cc
CFLAGS = -std=c11 -Wall -Wextra -Werror -O1
OUT ?= build
UI = ui/gfx.c ui/font_body.c ui/screens.c ui/controls.c ui/cal_ranges.c ui/tune.c ui/font_big.c tables.c restricted.c

.PHONY: test sim-test tables-test controls-test lcd-map-test wizard-test tune-test sim
test: tables-test sim-test controls-test lcd-map-test wizard-test tune-test

tables-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_tables tests/test_tables.c restricted.c tables.c && $(OUT)/test_tables

sim-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_sim tests/test_sim.c sim/sim.c $(UI) && $(OUT)/test_sim

controls-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_controls tests/test_controls.c sim/sim.c $(UI) && $(OUT)/test_controls

wizard-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_wizard tests/test_wizard.c sim/sim.c $(UI) && $(OUT)/test_wizard

tune-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_tune tests/test_tune.c sim/sim.c $(UI) && $(OUT)/test_tune

lcd-map-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_lcd_map tests/test_lcd_map.c && $(OUT)/test_lcd_map

# Every screen and path, as screenshots in $(OUT)/screens; fails on overlapping or off-screen text.
sim:
	mkdir -p $(OUT)/screens && $(CC) $(CFLAGS) -o $(OUT)/sim sim/main.c sim/sim.c $(UI) && $(OUT)/sim $(OUT)/screens
