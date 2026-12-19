/* Home's SWR chart and Smith chart over any range (Radio repo, matchet/docs/plans/handheld-ui.md, "Home's
 * SWR chart and Smith chart"): the setup's arithmetic and the cursor's text. No drawing, no hardware. */
#ifndef MATCHET_SWEEP_H
#define MATCHET_SWEEP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ui.h"

// NanoVNA-D's own limits (nanovna.h FREQUENCY_MIN/MAX; the firmware checks they're equal when it builds).
#define SWEEP_MIN_HZ 600u
#define SWEEP_MAX_HZ 2700000000u
#define SWEEP_GAP_HZ 1000u          // Start stays at least this far under Stop
#define SWEEP_HARMONICS_HZ 300000100u  // above this the H measures on harmonics (nanovna.h FREQUENCY_THRESHOLD)
#define SWEEP_STEPS 6               // 1 kHz, 10 kHz ... 100 MHz
#define SWEEP_FIRST_START 50000u    // NanoVNA-D's default sweep (main.c)
#define SWEEP_FIRST_STOP 900000000u
#define SWEEP_FIRST_STEP 3          // 1 MHz

enum { SWEEP_START, SWEEP_STOP, SWEEP_STEP };  // the setup's options, in order

void sweep_init(sweep_t *s);
uint32_t sweep_step_hz(unsigned step);
// Tilt an option one notch: Start or Stop to the next whole step up or down, held inside the limits; Step to
// the next size round. by 0: only put a bad range (a stray write) back inside the limits.
void sweep_turn(sweep_t *s, unsigned option, int by);
bool sweep_harmonics(const sweep_t *s);
// The number pad (user 2026-12-19: MHz only). Keys '0'-'9', '.' and '<' (delete); others are ignored. Up to 4
// digits before the point and 6 after (1 Hz), one point ("." first types "0."), no leading zeros.
void sweep_pad_key(char text[SWEEP_PAD_LEN], char key);
enum { SWEEP_PAD_OK, SWEEP_PAD_EMPTY, SWEEP_PAD_RANGE, SWEEP_PAD_ORDER };
// The typed MHz as Start or Stop of s: SWEEP_PAD_OK and *hz, or why not: nothing typed, outside 600 Hz to
// 2700 MHz, or Start not at least SWEEP_GAP_HZ under Stop.
int sweep_pad_value(const sweep_t *s, unsigned option, const char *text, uint32_t *hz);  // part of it is measured on harmonics
// "600 Hz", "1.6 kHz", "50 kHz", "1.05 MHz" (from 1 MHz, to the kHz), "2700 MHz".
void format_hz(char *out, size_t size, uint32_t hz);
// R + jX from S11: "48+j12 ohm", "over 9999 ohm"; false and "" if it isn't a reading.
bool format_impedance(char *out, size_t size, const float gamma[2]);

#endif
