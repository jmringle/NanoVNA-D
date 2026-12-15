/* Holding the jog tilted repeats the step (jog.h). */
#include "jog.h"

bool jog_repeat_due(uint32_t held_ms, uint32_t since_ms, bool repeated) {
  if (!repeated) return held_ms >= JOG_HOLD_MS;
  return since_ms >= (held_ms >= JOG_FAST_AFTER_MS ? JOG_FAST_MS : JOG_REPEAT_MS);
}
