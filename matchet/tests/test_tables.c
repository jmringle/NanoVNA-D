/*
 * Matchet's tables and restricted-band check, tested on the PC (not the NanoVNA):
 *   cc -std=c11 -Wall -Wextra -Werror -o test_tables matchet/tests/test_tables.c matchet/restricted.c matchet/tables.c && ./test_tables
 * The cases (restricted_cases.h) are generated from the Matchet app's tests/restricted_cases.json, so the
 * firmware's check and the app's Python check are held to the same answers.
 */
#include <stdio.h>
#include <string.h>

#include "../restricted.h"
#include "../tables.h"
#include "restricted_cases.h"

static int failures = 0;

#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static const preset_t *find(const char *name) {
  for (unsigned i = 0; i < PRESET_COUNT; i++)
    if (strcmp(presets[i].name, name) == 0) return &presets[i];
  return NULL;
}

int main(void) {
  // Every shared case: the first restricted band touched (edges count), or none.
  for (unsigned i = 0; i < RESTRICTED_CASE_COUNT; i++) {
    const restricted_case_t *c = &restricted_cases[i];
    uint32_t low = 0, high = 0;
    bool hit = restricted_overlap(c->start, c->stop, &low, &high);
    CHECK(hit == c->hit && (!hit || (low == c->low && high == c->high)),
          "%s: %lu-%lu Hz gave %s %lu-%lu", c->why, (unsigned long)c->start, (unsigned long)c->stop,
          hit ? "hit" : "no hit", (unsigned long)low, (unsigned long)high);
  }

  // Presets, worked by hand from the band edges (presets.py sweep_range):
  // 40 m: margin 3% of 7.15 MHz = 214.5 kHz; 2 m: 4.38 MHz, its top stopped 1 kHz short of 149.9 MHz.
  const preset_t *p = find("40m");
  CHECK(p && p->start == 6785500 && p->stop == 7514500 && strcmp(p->group, "Ham") == 0, "40m preset");
  p = find("2m");
  CHECK(p && p->start == 139620000 && p->stop == 149899000, "2m preset");
  p = find("ADS-B");
  CHECK(p && p->start == 1057300000 && p->stop == 1122700000 && strcmp(p->group, "Aircraft") == 0, "ADS-B preset");
  CHECK(PRESET_COUNT == 25, "25 presets, got %u", (unsigned)PRESET_COUNT);

  printf("%s: %u cases, %u presets\n", failures ? "FAILED" : "ok", (unsigned)RESTRICTED_CASE_COUNT, (unsigned)PRESET_COUNT);
  return failures ? 1 : 0;
}
