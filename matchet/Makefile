# Matchet's PC-side tests and simulator (the firmware itself builds from the top-level Makefile).
CC ?= cc
CFLAGS = -std=c11 -Wall -Wextra -Werror -O1
OUT ?= build
UI = ui/gfx.c ui/font_body.c ui/screens.c tables.c restricted.c

.PHONY: test sim-test tables-test sim
test: tables-test sim-test

tables-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_tables tests/test_tables.c restricted.c tables.c && $(OUT)/test_tables

sim-test:
	mkdir -p $(OUT) && $(CC) $(CFLAGS) -o $(OUT)/test_sim tests/test_sim.c sim/sim.c $(UI) && $(OUT)/test_sim

# Every screen and path, as screenshots in $(OUT)/screens; fails on overlapping or off-screen text.
sim:
	mkdir -p $(OUT)/screens && $(CC) $(CFLAGS) -o $(OUT)/sim sim/main.c sim/sim.c $(UI) && $(OUT)/sim $(OUT)/screens
