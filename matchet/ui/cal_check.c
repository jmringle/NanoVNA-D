#include "cal_check.h"
#include "tune.h"

// Sums of squared distances (no square roots: the F072 has no floating-point unit).
static float sq(float re, float im) { return re * re + im * im; }

cal_verdict_t cal_check(standard_t standard, const float (*m)[2], const float (*open)[2], const float (*shrt)[2],
                        unsigned count) {
  if (count == 0) return MEASURE_FAILED;
  for (unsigned i = 0; i < count; i++)
    if (!tune_gamma_ok(m[i])) return MEASURE_FAILED;
  if (standard == STANDARD_OPEN) return MEASURED;  // nothing to compare with
  float to_open = 0, open_size = 0, to_short = 0, to_middle = 0, half = 0, size = 0;
  for (unsigned i = 0; i < count; i++) {
    const float mid_re = (open[i][0] + shrt[i][0]) / 2, mid_im = (open[i][1] + shrt[i][1]) / 2;
    to_open += sq(m[i][0] - open[i][0], m[i][1] - open[i][1]);
    open_size += sq(open[i][0], open[i][1]);
    to_short += sq(m[i][0] - shrt[i][0], m[i][1] - shrt[i][1]);
    to_middle += sq(m[i][0] - mid_re, m[i][1] - mid_im);
    half += sq(open[i][0] - mid_re, open[i][1] - mid_im);
    size += sq(m[i][0], m[i][1]);
  }
  switch (standard) {
    case STANDARD_SHORT:
      if (open_size < 0.3f * 0.3f * size) return OPEN_READ_LIKE_LOAD;  // step 1 had nothing to compare with
      if (size < 0.3f * 0.3f * open_size) return READS_LIKE_LOAD;  // a SHORT reflects as much as the OPEN
      return to_open < 0.25f * 0.25f * open_size ? READS_LIKE_OPEN : MEASURED;
    case STANDARD_LOAD:
      if (to_middle <= 0.6f * 0.6f * half) return MEASURED;
      return to_open < to_short ? READS_LIKE_OPEN : READS_LIKE_SHORT;
    case STANDARD_THRU: return size < 0.05f * 0.05f * half ? NOTHING_ARRIVES : MEASURED;
    default: return MEASURED;
  }
}

int cal_pick_slot(uint32_t start, uint32_t stop, const cal_slot_t *slots, unsigned count) {
  int best = -1;
  for (unsigned i = 0; i < count; i++) {
    const cal_slot_t *s = &slots[i];
    if (!s->saved || s->start > start || s->stop < stop) continue;
    if (best < 0 || s->stop - s->start < slots[best].stop - slots[best].start) best = (int)i;
  }
  return best;
}

bool touch_cal_ok(const int16_t cal[4]) {
  for (int i = 0; i < 4; i++)
    if (cal[i] < 0 || cal[i] > 4095) return false;
  return cal[2] - cal[0] >= TOUCH_CAL_MIN_SPAN && cal[3] - cal[1] >= TOUCH_CAL_MIN_SPAN;
}
