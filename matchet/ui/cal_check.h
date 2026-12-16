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
//   SHORT reflecting under 30% of the OPEN (in amplitude): READS_LIKE_LOAD; the OPEN reflecting under 30% of
//   the SHORT: OPEN_READ_LIKE_LOAD (step 1 took a LOAD; it had nothing to compare with). A real OPEN and SHORT
//   reflect about equally: on a NanoVNA-H at 40 m, raw LOAD 0.0038, OPEN 0.652 (2026-12-16; HF only, UHF unmeasured);
//   SHORT within 25% of the OPEN's size of the OPEN: READS_LIKE_OPEN;
//   LOAD further from halfway than 60% of half the OPEN-SHORT distance: like the nearer of the two;
//   THRU (what reaches PORT 2) under 5% of that half-distance: NOTHING_ARRIVES.
// A point that isn't a number, or no points: MEASURE_FAILED.
cal_verdict_t cal_check(standard_t standard, const float (*m)[2], const float (*open)[2], const float (*shrt)[2],
                        unsigned count);

typedef struct { bool saved; uint32_t start, stop; } cal_slot_t;
// The saved slot whose range covers start..stop, the narrowest if several do; -1 if none.
int cal_pick_slot(uint32_t start, uint32_t stop, const cal_slot_t *slots, unsigned count);

// Settings' touch calibration: the raw panel readings at NanoVNA-D's two crosses (x1, y1, x2, y2; the ADC's
// 0..4095). Kept only if each is a reading and the second is at least TOUCH_CAL_MIN_SPAN past the first
// both ways: a touch that wasn't on its cross (a button's tap, the same spot twice) gives far less.
#define TOUCH_CAL_MIN_SPAN 1000
bool touch_cal_ok(const int16_t cal[4]);

#endif
