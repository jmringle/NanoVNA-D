/*
 * Holding the jog tilted repeats (Radio repo, matchet/docs/plans/handheld-ui.md, criteria 1, 2, 5 and 6):
 *   make -C matchet jog-test
 * The firmware's half (the lever, the clock, the timer that wakes the loop) is checked on the unit.
 */
#include <stdio.h>

#include "../ui/jog.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                                             printf(__VA_ARGS__); printf("\n"); } } while (0)

// The firmware's loop, every `tick` ms for `ms`: how many repeats it sends.
static unsigned repeats_over(uint32_t ms, uint32_t tick) {
  unsigned n = 0;
  uint32_t last = 0;
  bool repeated = false;
  for (uint32_t t = 0; t <= ms; t += tick)
    if (jog_repeat_due(t, t - last, repeated)) { n++; last = t; repeated = true; }
  return n;
}

int main(void) {
  CHECK(!jog_repeat_due(0, 0, false), "just tilted: no repeat (the tilt itself is the step)");
  CHECK(!jog_repeat_due(JOG_HOLD_MS - 1, 0, false), "399 ms: not yet");
  CHECK(jog_repeat_due(JOG_HOLD_MS, 0, false), "400 ms: the first repeat");
  CHECK(!jog_repeat_due(JOG_HOLD_MS + 50, JOG_REPEAT_MS - 1, true), "79 ms after a repeat: not yet");
  CHECK(jog_repeat_due(JOG_HOLD_MS + 80, JOG_REPEAT_MS, true), "80 ms after: the next");
  CHECK(repeats_over(399, 20) == 0, "a short hold: no repeats");
  CHECK(repeats_over(1000, 20) == 8, "held a second: 8 repeats, from 400 ms every 80 (%u)", repeats_over(1000, 20));
  CHECK(repeats_over(1000, 1) == 8, "the same polled every 1 ms: the clock sets the pace, not the loop");
  CHECK(jog_repeat_due(4000000000u, 4000000000u, true), "held for weeks: still repeating");
  // Faster long holds (criterion 6): from 2 s, every 40 ms.
  CHECK(!jog_repeat_due(JOG_FAST_AFTER_MS - 1, JOG_FAST_MS, true), "1999 ms, 40 ms after a repeat: still the slow pace");
  CHECK(jog_repeat_due(JOG_FAST_AFTER_MS, JOG_FAST_MS, true), "2 s, 40 ms after: the fast pace");
  // 400-1920 ms every 80 (20 repeats), then 2000-3000 every 40 (26).
  CHECK(repeats_over(3000, 1) == 46, "held 3 s: 46 repeats (%u)", repeats_over(3000, 1));
  CHECK(repeats_over(3000, 20) == 46, "the same polled every 20 ms, as the firmware does (%u)", repeats_over(3000, 20));
  if (failures) { printf("%d failed\n", failures); return 1; }
  printf("jog: all ok\n");
  return 0;
}
