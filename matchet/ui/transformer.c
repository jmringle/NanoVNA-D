/* The transformer test's numbers (transformer.h), from the app's balun.py. */
#include <string.h>
#include "transformer.h"
#include "tune.h"
#include "ui.h"
#include "../tables.h"

static const uint8_t ratios[TRANSFORMER_RATIOS] = {1, 4, 9, 49};
static const char *const ratio_names[TRANSFORMER_RATIOS] = {"1:1", "4:1", "9:1", "49:1"};
// The ideal first, then common values near it (E12/E24 resistors people have).
static const uint16_t resistors[TRANSFORMER_RATIOS][4] = {{50, 47, 51}, {200, 180, 220}, {450, 430, 470}, {2450, 2200, 2400, 2700}};
static const uint8_t resistor_count[TRANSFORMER_RATIOS] = {3, 3, 3, 4};
// The app's HF_BANDS: its bands inside 1.8-54 MHz (no 60 m: it's channels, not a band there).
static const char *const bands[TRANSFORMER_BANDS] = {"160m", "80m", "40m", "30m", "20m", "17m", "15m", "12m", "10m", "6m"};

unsigned transformer_ratio(unsigned r) { return ratios[r % TRANSFORMER_RATIOS]; }
const char *transformer_ratio_name(unsigned r) { return ratio_names[r % TRANSFORMER_RATIOS]; }
unsigned transformer_resistors(unsigned r) { return resistor_count[r % TRANSFORMER_RATIOS]; }
unsigned transformer_resistor(unsigned r, unsigned i) {
  r %= TRANSFORMER_RATIOS;
  return resistors[r][i < resistor_count[r] ? i : 0];
}
const char *transformer_band(unsigned b) { return b < TRANSFORMER_BANDS ? bands[b] : ""; }

float transformer_ideal_swr(unsigned n, unsigned ohms) {
  const float seen = (float)ohms / (float)n;  // an ideal n:1 shows R / n at its input
  return seen > 50.0f ? seen / 50.0f : 50.0f / seen;
}

static uint16_t hundredths(float swr) {
  if (swr < 1.0f) return TRANSFORMER_SWR_NONE;
  if (swr >= 9.995f) return TRANSFORMER_SWR_OVER;
  return (uint16_t)(swr * 100.0f + 0.5f);
}

unsigned transformer_point(unsigned b, unsigned count) {
  const uint32_t span = TRANSFORMER_STOP - TRANSFORMER_START;
  for (unsigned i = 0; b < TRANSFORMER_BANDS && count && i < PRESET_COUNT; i++) {
    if (strcmp(presets[i].name, bands[b]) != 0) continue;
    const uint32_t middle = presets[i].low + (presets[i].high - presets[i].low) / 2;
    // The nearest point: (middle - start) x (count - 1) / span, rounded.
    const uint64_t at = ((uint64_t)(middle - TRANSFORMER_START) * (count - 1) * 2 + span) / (2u * (uint64_t)span);
    return at < count ? (unsigned)at : count;
  }
  return count;
}

void transformer_read(const float (*gamma)[2], unsigned count, uint16_t *swr, bool *nothing) {
  for (unsigned b = 0; b < TRANSFORMER_BANDS; b++) {
    const unsigned at = transformer_point(b, count);
    swr[b] = at < count ? hundredths(tune_swr(gamma[at])) : TRANSFORMER_SWR_NONE;
  }
  *nothing = true;
  for (unsigned i = 0; i < count && *nothing; i++) {
    const float s = tune_swr(gamma[i]);
    *nothing = s >= 1.0f && s > 10.0f;
  }
}
