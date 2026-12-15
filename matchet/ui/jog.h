/* Holding the jog tilted repeats the step (Radio repo, matchet/docs/plans/handheld-ui.md, "Holding the jog
 * tilted repeats"). The rule only: the firmware reads the lever and the clock (firmware/input.c). */
#ifndef MATCHET_JOG_H
#define MATCHET_JOG_H

#include <stdbool.h>
#include <stdint.h>

#define JOG_HOLD_MS 400   // held this long, the first repeat
#define JOG_REPEAT_MS 80  // then one every this long
#define JOG_FAST_AFTER_MS 2000  // held this long, faster:
#define JOG_FAST_MS 40          // one every this long (the firmware looks every 20 ms)

// Is a repeat due? held_ms: since the lever went over; since_ms: since the last repeat (unused before the
// first); repeated: there has been one since it went over.
bool jog_repeat_due(uint32_t held_ms, uint32_t since_ms, bool repeated);

#endif
