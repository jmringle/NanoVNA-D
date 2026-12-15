/* Holding the jog tilted repeats the step (jog.h). */
#include "jog.h"

bool jog_repeat_due(uint32_t held_ms, uint32_t since_ms, bool repeated) {
  return repeated ? since_ms >= JOG_REPEAT_MS : held_ms >= JOG_HOLD_MS;
}
