/* Home's charts over any range: the setup's arithmetic and the cursor's text (sweep.h). */
#include "sweep.h"

#include <string.h>

#include "text.h"
#include "tune.h"

static const uint32_t steps[SWEEP_STEPS] = {1000, 10000, 100000, 1000000, 10000000, 100000000};

void sweep_init(sweep_t *s) { *s = (sweep_t){SWEEP_FIRST_START, SWEEP_FIRST_STOP, SWEEP_FIRST_STEP}; }

uint32_t sweep_step_hz(unsigned step) { return steps[step < SWEEP_STEPS ? step : SWEEP_FIRST_STEP]; }

// A range from a stray write (RAM isn't checked) made sane: inside the limits, Start under Stop.
static void sweep_fix(sweep_t *s) {
  if (s->step >= SWEEP_STEPS) s->step = SWEEP_FIRST_STEP;
  if (s->stop > SWEEP_MAX_HZ || s->stop < SWEEP_MIN_HZ + SWEEP_GAP_HZ) s->stop = SWEEP_MAX_HZ;
  if (s->start < SWEEP_MIN_HZ || s->start > s->stop - SWEEP_GAP_HZ) s->start = SWEEP_MIN_HZ;
}

// The next whole step up or down from hz (64 bits: 2.7 GHz plus 100 MHz is near uint32_t's top).
static uint64_t next_step(uint32_t hz, uint32_t step, int by) {
  if (by > 0) return ((uint64_t)hz / step + 1) * step;
  return hz <= step ? 0 : ((uint64_t)hz - 1) / step * step;
}

void sweep_turn(sweep_t *s, unsigned option, int by) {
  sweep_fix(s);
  if (by == 0) return;
  if (option == SWEEP_STEP) { s->step = (uint8_t)((s->step + SWEEP_STEPS + (by > 0 ? 1 : -1)) % SWEEP_STEPS); return; }
  const uint32_t step = sweep_step_hz(s->step);
  uint64_t lo = SWEEP_MIN_HZ, hi = (uint64_t)s->stop - SWEEP_GAP_HZ;  // Start's room
  uint32_t *hz = &s->start;
  if (option == SWEEP_STOP) { lo = (uint64_t)s->start + SWEEP_GAP_HZ; hi = SWEEP_MAX_HZ; hz = &s->stop; }
  uint64_t to = next_step(*hz, step, by);
  if (to < lo) to = lo;
  if (to > hi) to = hi;
  *hz = (uint32_t)to;
}

bool sweep_harmonics(const sweep_t *s) { return s->stop > SWEEP_HARMONICS_HZ; }

// whole.part with part's 3 digits, trailing zeros dropped: 1.05, 7.157, 900
static void put_thousandths(char **p, char *end, uint32_t whole, uint32_t part) {
  put_uint(p, end, whole, 1);
  if (!part) return;
  char frac[5] = {'.', (char)('0' + part / 100), (char)('0' + part / 10 % 10), (char)('0' + part % 10), 0};
  for (int i = 3; frac[i] == '0'; i--) frac[i] = 0;
  put(p, end, frac);
}

void format_hz(char *out, size_t size, uint32_t hz) {
  char *p = out, *end = out + size;
  if (!size) return;
  out[0] = 0;
  if (hz < 1000) { put_uint(&p, end, hz, 1); put(&p, end, " Hz"); return; }
  if (hz < 1000000) { put_thousandths(&p, end, hz / 1000, hz % 1000); put(&p, end, " kHz"); return; }
  const uint32_t khz = (uint32_t)(((uint64_t)hz + 500) / 1000);  // to the kHz
  put_thousandths(&p, end, khz / 1000, khz % 1000);
  put(&p, end, " MHz");
}

// Whole ohms, rounded half away from zero; "-0" isn't a number anyone writes.
static int32_t ohms(float v) { return (int32_t)(v + (v < 0 ? -0.5f : 0.5f)); }

bool format_impedance(char *out, size_t size, const float gamma[2]) {
  if (size) out[0] = 0;
  if (size < 24 || !tune_gamma_ok(gamma)) return false;  // "-9999-j9999 ohm" and room over
  char *p = out, *end = out + size;
  // Z = 50 (1 + gamma) / (1 - gamma), split into R and X over |1 - gamma|^2.
  const float re = gamma[0], im = gamma[1], d = (1.0f - re) * (1.0f - re) + im * im;
  const float r = 50.0f * (1.0f - re * re - im * im), x = 50.0f * 2.0f * im;  // each over d
  if (d < 1e-9f || r > 9999.5f * d || r < -9999.5f * d || x > 9999.5f * d || x < -9999.5f * d) {
    put(&p, end, "over 9999 ohm");  // an open, or near enough that the number means nothing
    return true;
  }
  const int32_t R = ohms(r / d), X = ohms(x / d);
  if (R < 0) put(&p, end, "-");
  put_uint(&p, end, (uint32_t)(R < 0 ? -R : R), 1);
  put(&p, end, X < 0 ? "-j" : "+j");
  put_uint(&p, end, (uint32_t)(X < 0 ? -X : X), 1);
  put(&p, end, " ohm");
  return true;
}

void sweep_pad_key(char text[SWEEP_PAD_LEN], char key) {
  size_t n = strlen(text);
  const char *point = strchr(text, '.');
  if (key == '<') {
    if (n) text[n - 1] = 0;
    return;
  }
  if (key == '.') {
    if (point) return;
    if (!n) text[n++] = '0';
    text[n++] = '.';
    text[n] = 0;
    return;
  }
  if (key < '0' || key > '9') return;
  if (point ? n - (size_t)(point - text) - 1 >= 6 : n >= 4) return;
  if (n == 1 && text[0] == '0') n = 0;  // a leading zero gives way
  text[n++] = key;
  text[n] = 0;
}

int sweep_pad_value(const sweep_t *s, unsigned option, const char *text, uint32_t *hz) {
  if (!text[0]) return SWEEP_PAD_EMPTY;
  uint64_t whole = 0, part = 0;  // 64 bits: 9999 MHz is over uint32_t
  unsigned places = 0;
  bool after = false;
  for (const char *c = text; *c; c++) {
    if (*c == '.') after = true;
    else if (after) { part = part * 10 + (uint64_t)(*c - '0'); places++; }
    else whole = whole * 10 + (uint64_t)(*c - '0');
  }
  for (; places < 6; places++) part *= 10;
  const uint64_t v = whole * 1000000u + part;
  if (v < SWEEP_MIN_HZ || v > SWEEP_MAX_HZ) return SWEEP_PAD_RANGE;
  if (option == SWEEP_START ? v + SWEEP_GAP_HZ > s->stop : v < (uint64_t)s->start + SWEEP_GAP_HZ) return SWEEP_PAD_ORDER;
  *hz = (uint32_t)v;
  return SWEEP_PAD_OK;
}
