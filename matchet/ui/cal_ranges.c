/* The calibration ranges (cal_ranges.h). */
#include "cal_ranges.h"
#include "../tables.h"

static const cal_range_t wide[CAL_RANGE_ONE_BAND] = {
  {"HF",        1700000,   56000000},  // 160m-6m, CB
  {"VHF",      78000000,  232000000},  // FM broadcast, Airband, 2m, Marine, NOAA, MURS, 1.25m
  {"UHF",     410000000,  482000000},  // 70cm, GMRS/FRS
  {"LoRa/33cm", 874000000, 956000000}, // LoRa 915, 33cm
};

cal_range_t cal_range(unsigned r, unsigned preset) {
  if (r < CAL_RANGE_ONE_BAND) return wide[r];
  const preset_t *p = &presets[preset < PRESET_COUNT ? preset : 0];
  return (cal_range_t){p->name, p->start, p->stop};
}

unsigned cal_range_for_preset(unsigned preset) {
  const preset_t *p = &presets[preset < PRESET_COUNT ? preset : 0];
  for (unsigned r = 0; r < CAL_RANGE_ONE_BAND; r++)
    if (wide[r].start <= p->start && p->stop <= wide[r].stop) return r;
  return CAL_RANGE_ONE_BAND;
}
