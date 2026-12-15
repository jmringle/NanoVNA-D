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
  static const unsigned steps[] = {3, 5, 10};  // no higher: over 10 hardly matters (user 2026-12-15); it clips
  if (high < 1.0f) return now ? now : 10;  // TUNE_NO_READING
  unsigned need = 10;
  for (unsigned i = 0; i < 3; i++)
    if (high <= (float)steps[i]) { need = steps[i]; break; }
  if (need >= now) return need;
  unsigned below = 3;  // the step under now
  for (unsigned i = 1; i < 3; i++)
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

// One side of the span, walking from `best` by `way` (-1 or +1): its edge and whether it's open.
static uint32_t span_edge(const float (*gamma)[2], unsigned count, uint32_t start, uint32_t stop, unsigned best,
                          int way, bool *open) {
  unsigned i = best;
  for (;;) {
    const bool end = way < 0 ? i == 0 : i + 1 >= count;
    const float next = end ? TUNE_NO_READING : tune_swr(gamma[i + way]);
    if (!is_reading(next)) { *open = true; return tune_hz(start, stop, count, i); }  // the end, or a bad point
    if (next > 2.0f) break;
    i += way;
  }
  // Between point i (2.0 or less) and the next (over 2.0): where a straight line crosses 2.0.
  const float here = tune_swr(gamma[i]), next = tune_swr(gamma[i + way]);
  const float f = (2.0f - here) / (next - here);
  const uint32_t a = tune_hz(start, stop, count, i), b = tune_hz(start, stop, count, i + way);
  *open = false;
  return way < 0 ? a - (uint32_t)(f * (float)(a - b) + 0.5f) : a + (uint32_t)(f * (float)(b - a) + 0.5f);
}

span_t tune_span(const float (*gamma)[2], unsigned count, uint32_t start, uint32_t stop) {
  span_t s = {0};
  const dip_t dip = tune_dip(gamma, count);
  if (!dip.found || dip.swr > 2.0f) return s;
  s.found = true;
  s.low = span_edge(gamma, count, start, stop, dip.index, -1, &s.low_open);
  s.high = span_edge(gamma, count, start, stop, dip.index, 1, &s.high_open);
  return s;
}

static char *put_text(char *p, char *end, const char *s) {
  while (*s && p < end - 1) *p++ = *s++;
  *p = 0;
  return p;
}

static char *put_number(char *p, char *end, unsigned n, unsigned digits) {  // at least `digits` digits
  char d[12];
  unsigned k = 0;
  do { d[k++] = (char)('0' + n % 10); n /= 10; } while (n || k < digits);
  while (k && p < end - 1) *p++ = d[--k];
  *p = 0;
  return p;
}

void format_span(char *out, size_t size, const span_t *span, uint32_t band_low, uint32_t band_high) {
  char *p = out, *end = out + size;
  out[0] = 0;
  if (!span->found || size < 16) return;
  p = put_text(p, end, "2:1 ");
  if (band_high && span->low <= band_low && span->high >= band_high) { put_text(p, end, "whole band"); return; }
  const uint32_t hz = span->high - span->low;
  if (hz < 1000) { put_text(p, end, "under 1 kHz"); return; }
  const char *plus = span->low_open || span->high_open ? "+" : "";
  const unsigned khz = (hz + 500) / 1000;
  if (khz < 1000) {
    p = put_number(p, end, khz, 1);
    p = put_text(p, end, plus);
    put_text(p, end, " kHz");
  } else {
    p = put_number(p, end, khz / 1000, 1);
    p = put_text(p, end, ".");
    p = put_number(p, end, khz % 1000, 3);
    p = put_text(p, end, plus);
    put_text(p, end, " MHz");
  }
}

