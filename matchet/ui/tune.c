/* Tune Mode's arithmetic (tune.h). */
#include <math.h>
#include <string.h>
#include "tune.h"

#ifdef MATCHET_UI
// On the NanoVNA, its own square root (vna_math.c): newlib's sqrtf brings errno and matherr, about 1.9 KB.
float vna_sqrtf(float x);
#define tune_sqrtf vna_sqrtf
#else
#define tune_sqrtf sqrtf
#endif

static bool is_reading(float swr) { return swr >= 1.0f; }  // TUNE_NO_READING is -1

// Finite: the exponent bits aren't all ones (all ones is NaN or infinity). The bits are copied straight
// from the readings' memory: had they passed through a float, the compiler could assume it finite and
// drop the check (Clang does, the fast-math test showed).
bool tune_gamma_ok(const float gamma[2]) {
  uint32_t u[2];
  memcpy(u, gamma, sizeof u);
  return (u[0] & 0x7F800000u) != 0x7F800000u && (u[1] & 0x7F800000u) != 0x7F800000u;
}

uint32_t tune_hz(uint32_t start, uint32_t stop, unsigned count, unsigned i) {
  if (count < 2) return start;
  return start + (uint32_t)((uint64_t)(stop - start) * i / (count - 1));  // NanoVNA-D's evenly spaced points
}

unsigned tune_nearest(uint32_t start, uint32_t stop, unsigned count, uint32_t hz) {
  if (count < 2 || hz <= start || stop <= start) return 0;
  if (hz >= stop) return count - 1;
  return (unsigned)(((uint64_t)(hz - start) * (count - 1) + (stop - start) / 2) / (stop - start));
}

unsigned tune_scale(unsigned now, float high) {
  static const unsigned steps[] = {3, 5, 10, 25};
  if (high < 1.0f) return now ? now : 25;  // TUNE_NO_READING
  unsigned need = 25;
  for (unsigned i = 0; i < 4; i++)
    if (high <= (float)steps[i]) { need = steps[i]; break; }
  if (need >= now) return need;
  unsigned below = 3;  // the step under now
  for (unsigned i = 1; i < 4; i++)
    if (steps[i] == now) below = steps[i - 1];
  return high < 0.8f * (float)below ? need : now;
}

float tune_swr(const float gamma[2]) {
  if (!tune_gamma_ok(gamma)) return TUNE_NO_READING;
  const float g2 = gamma[0] * gamma[0] + gamma[1] * gamma[1];
  if (g2 >= 1.0f) return TUNE_OFF_SCALE;     // nothing attached, or a bad calibration
  const float g = tune_sqrtf(g2);
  return (1.0f + g) / (1.0f - g);
}

dip_t tune_dip(const float (*gamma)[2], unsigned count) {
  dip_t d = {false, 0, 0.0f};
  for (unsigned i = 0; i < count; i++) {
    const float swr = tune_swr(gamma[i]);
    if (is_reading(swr) && (!d.found || swr < d.swr)) d = (dip_t){true, i, swr};
  }
  return d;
}

unsigned tune_trim_tenths(uint32_t dip_hz, uint32_t low, uint32_t high) {
  const uint64_t middle = low + (high - low) / 2;
  const uint64_t off = dip_hz > middle ? dip_hz - middle : middle - dip_hz;
  const unsigned tenths = (unsigned)((off * 1000 + middle / 2) / middle);
  return tenths ? tenths : 1;
}

unsigned tune_trim_inch_tenths(uint32_t dip_hz, uint32_t low, uint32_t high) {
  // 2808 x |1/fm - 1/fd| inches with MHz is 2808e6 x |fd - fm| / (fm x fd) with Hz; tenths: 2808e7.
  const uint64_t middle = low + (high - low) / 2;
  const uint64_t off = dip_hz > middle ? dip_hz - middle : middle - dip_hz;
  const uint64_t product = middle * dip_hz;
  const unsigned tenths = (unsigned)((28080000000ull * off + product / 2) / product);
  return tenths ? tenths : 1;
}

void format_length(char *out, size_t size, unsigned inch_tenths) {
  const bool feet = inch_tenths >= 1000;
  const unsigned t = feet ? (inch_tenths + 6) / 12 : inch_tenths;  // tenths of a foot
  char digits[12];
  unsigned n = 0, whole = t / 10;
  do { digits[n++] = (char)('0' + whole % 10); whole /= 10; } while (whole && n < sizeof digits);
  size_t i = 0;
  while (n && i + 1 < size) out[i++] = digits[--n];
  const char *rest = feet ? " ft" : " in";
  char tail[6] = {'.', (char)('0' + t % 10), rest[0], rest[1], rest[2], 0};
  for (unsigned k = 0; tail[k] && i + 1 < size; k++) out[i++] = tail[k];
  if (size) out[i] = 0;
}

void tune_graph_range(uint32_t start, uint32_t stop, uint32_t low, uint32_t high, uint32_t *from, uint32_t *to) {
  const bool band = high > low;
  *from = band ? low : start;
  *to = band ? high : stop;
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
