/* The calibration ranges, one per flash slot (user's choice, 2026-12-14): four wide ranges, and the fifth
 * slot for one preset's own sweep. Each wide range holds every preset sweep listed with it, edges included. */
#ifndef MATCHET_CAL_RANGES_H
#define MATCHET_CAL_RANGES_H

#include <stdint.h>

#define CAL_RANGE_COUNT 5   // NanoVNA-H (STM32F072): 5 calibration slots (hardware.h SAVEAREA_MAX)
#define CAL_RANGE_ONE_BAND (CAL_RANGE_COUNT - 1)

typedef struct { const char *name; uint32_t start, stop; } cal_range_t;

// Range `r` for preset `preset`: the wide ranges are fixed; the last is the preset's own sweep ("40m only").
cal_range_t cal_range(unsigned r, unsigned preset);

// The range the wizard opens on: the first wide range holding the preset's sweep, else its own sweep.
unsigned cal_range_for_preset(unsigned preset);

#endif
