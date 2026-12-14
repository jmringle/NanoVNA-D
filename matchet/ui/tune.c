/* Tune Mode's arithmetic (tune.h). */
#include "tune.h"

static bool is_reading(float swr) { return swr == swr && swr >= 1.0f; }  // swr == swr: false for NaN

uint32_t tune_hz(uint32_t start, uint32_t stop, unsigned count, unsigned i) {
  if (count < 2) return start;
  return start + (uint32_t)((uint64_t)(stop - start) * i / (count - 1));  // NanoVNA-D's evenly spaced points
}

unsigned tune_nearest(uint32_t start, uint32_t stop, unsigned count, uint32_t hz) {
  if (count < 2 || hz <= start || stop <= start) return 0;
  if (hz >= stop) return count - 1;
  return (unsigned)(((uint64_t)(hz - start) * (count - 1) + (stop - start) / 2) / (stop - start));
}

dip_t tune_dip(const float *swr, unsigned count) {
  dip_t d = {false, 0, 0.0f};
  for (unsigned i = 0; i < count; i++)
    if (is_reading(swr[i]) && (!d.found || swr[i] < d.swr)) d = (dip_t){true, i, swr[i]};
  return d;
}

dip_side_t tune_side(uint32_t hz, uint32_t low, uint32_t high) {
  return hz < low ? DIP_BELOW : hz > high ? DIP_ABOVE : DIP_IN;
}

bool format_swr(char *out, size_t size, float swr) {
  if (size < 6) { if (size) out[0] = 0; return false; }
  if (!is_reading(swr)) { out[0] = 0; return false; }
  if (swr >= 9.995f) { out[0] = '>'; out[1] = '1'; out[2] = '0'; out[3] = 0; return true; }
  unsigned hundredths = (unsigned)(swr * 100.0f + 0.5f);  // 100..999
  out[0] = (char)('0' + hundredths / 100);
  out[1] = '.';
  out[2] = (char)('0' + hundredths / 10 % 10);
  out[3] = (char)('0' + hundredths % 10);
  out[4] = 0;
  return true;
}
