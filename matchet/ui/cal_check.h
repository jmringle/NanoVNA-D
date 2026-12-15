/* The calibration wizard's checks on the NanoVNA (Radio repo, matchet/docs/plans/handheld-ui.md, calibration
 * on the NanoVNA, criteria 8 and 12): is a standard what was asked for, and which saved slot fits a sweep.
 * No hardware: the firmware gives the readings and the slots. */
#ifndef MATCHET_CAL_CHECK_H
#define MATCHET_CAL_CHECK_H

#include <stdbool.h>
#include <stdint.h>
#include "ui.h"

// A standard's raw (uncalibrated) readings `m`, `count` points, against the OPEN and SHORT already taken
// (not used for OPEN; SHORT uses only the OPEN). Raw readings aren't on a known scale, so the standards are
// compared with each other (an ideal LOAD reads halfway between OPEN and SHORT):
//   SHORT within 25% of the OPEN's size of the OPEN: READS_LIKE_OPEN;
//   LOAD further from halfway than 60% of half the OPEN-SHORT distance: like the nearer of the two;
//   THRU (what reaches PORT 2) under 5% of that half-distance: NOTHING_ARRIVES.
// A point that isn't a number, or no points: MEASURE_FAILED.
cal_verdict_t cal_check(standard_t standard, const float (*m)[2], const float (*open)[2], const float (*shrt)[2],
                        unsigned count);

typedef struct { bool saved; uint32_t start, stop; } cal_slot_t;
// The saved slot whose range covers start..stop, the narrowest if several do; -1 if none.
int cal_pick_slot(uint32_t start, uint32_t stop, const cal_slot_t *slots, unsigned count);

#endif
