/* The cable check's numbers (cable.h), from the app's cable.py. NanoVNA-D builds with -ffast-math, so bad
 * readings are found with tune_gamma_ok (bits from memory), never with isnan. */
#include "cable.h"
#include "tune.h"
#ifdef MATCHET_UI
// On the NanoVNA, its own math (vna_math.c), declared here as tune.c does: vna_math.h needs nanovna.h's
// settings, and newlib's versions would bring errno and matherr.
float vna_atan2f(float y, float x);
float vna_log10f_x_10(float x);
float vna_sqrtf(float x);
#define cable_atan2f vna_atan2f
#define cable_sqrtf vna_sqrtf
#define cable_db(power) vna_log10f_x_10(power)  // 10 log10
#else
#include <math.h>
#define cable_atan2f atan2f
#define cable_sqrtf sqrtf
#define cable_db(power) (10.0f * log10f(power))
#endif

#define PI 3.14159265f
#define LIGHT 299792458.0f
#define MATCHED 0.5f     // |S11| under this at the first point: nothing echoes from the far end
#define CLEAN_RMS 0.2f   // radians off the line: more is not a plain open or short

// Velocity factors from datasheets (read 2026-12-14; see the plan).
static const char *const coaxes[CABLE_COAXES] = {"RG-58", "RG-213", "RG-8X 9258", "LMR-240", "LMR-400"};
static const uint8_t vfs[CABLE_COAXES] = {66, 66, 82, 84, 85};
static const uint16_t longests[CABLE_LONGESTS] = {50, 100, 200, 25};  // feet; 50 first
static const uint32_t loss_hz[4] = {7000000, 14000000, 28000000, 50000000};

const char *cable_coax(unsigned c) { return coaxes[c % CABLE_COAXES]; }
unsigned cable_vf(unsigned c) { return vfs[c % CABLE_COAXES]; }
unsigned cable_longest_ft(unsigned l) { return longests[l % CABLE_LONGESTS]; }
uint32_t cable_loss_hz(unsigned i) { return loss_hz[i & 3]; }

uint32_t cable_stop(unsigned coax, unsigned longest) {
  // 100 x 0.8 x (vf / 100) x c / (4 x ft x 0.3048 m), in whole numbers: vf x c x 8000 / (12192 x ft).
  const uint64_t num = (uint64_t)cable_vf(coax) * 299792458u * 8000u, den = 12192u * (uint64_t)cable_longest_ft(longest);
  const uint64_t stop = CABLE_START + (num + den / 2) / den;
  return stop > 200000000u ? 200000000u : (uint32_t)stop;
}

// The phase at each point, unwrapped: whole turns added back wherever it jumps by more than half a turn.
typedef struct { float y, last; } unwrap_t;
static float unwrap(unwrap_t *u, const float g[2], unsigned i) {
  const float p = cable_atan2f(g[1], g[0]);
  if (i == 0) { u->y = u->last = p; return p; }
  float d = p - u->last;
  if (d > PI) d -= 2 * PI;
  else if (d < -PI) d += 2 * PI;
  u->last = p;
  u->y += d;
  return u->y;
}

void cable_analyze(const float (*g)[2], unsigned count, uint32_t start, uint32_t stop, unsigned vf, cable_t *out) {
  out->rough = false;
  out->length_mm = 0;
  for (unsigned i = 0; i < 4; i++) out->loss[i] = CABLE_LOSS_NONE;
  for (unsigned i = 0; i < count; i++)
    if (!tune_gamma_ok(g[i])) { out->end = CABLE_NO_READING; return; }
  if (g[0][0] * g[0][0] + g[0][1] * g[0][1] < MATCHED * MATCHED) { out->end = CABLE_NO_ECHO; return; }
  // A least-squares line through the phase against the point (centred, so the sums stay small for floats).
  const float mid = (float)(count - 1) / 2.0f;
  float sum_y = 0, sum_xy = 0, sum_xx = 0;
  unwrap_t u;
  for (unsigned i = 0; i < count; i++) {
    const float x = (float)i - mid, y = unwrap(&u, g[i], i);
    sum_y += y;
    sum_xy += x * y;
    sum_xx += x * x;
  }
  const float per_point = sum_xy / sum_xx, mean_y = sum_y / (float)count;
  float squares = 0;
  for (unsigned i = 0; i < count; i++) {  // a second pass, from the readings again: no array kept
    const float r = unwrap(&u, g[i], i) - (mean_y + per_point * ((float)i - mid));
    squares += r * r;
  }
  const float rms = cable_sqrtf(squares / (float)count);
  const float step = (float)(stop - start) / (float)(count - 1), per_hz = per_point / step;
  const float at_zero = mean_y - per_hz * ((float)start + step * mid);  // the line at 0 Hz
  const float turns = at_zero / (2 * PI), whole = (float)(int32_t)(turns + (turns < 0 ? -0.5f : 0.5f));
  const float start_phase = at_zero - whole * 2 * PI;  // -pi..pi: 0 is open, half a turn a short
  const float delay = -per_hz / (4 * PI);              // seconds, one way
  out->end = start_phase < PI / 2 && start_phase > -PI / 2 ? CABLE_OPEN : CABLE_SHORT;
  out->rough = !(rms < CLEAN_RMS);
  if (delay > 0) {
    const float mm = delay * ((float)vf / 100.0f) * LIGHT * 1000.0f;
    out->length_mm = mm > 9.9e6f ? 9900000u : (uint32_t)(mm + 0.5f);
  } else {
    out->end = CABLE_TOO_LONG;  // the phase turned the wrong way: aliased, or not a cable
  }
  const uint64_t span = stop - start;
  for (unsigned i = 0; i < 4; i++) {
    if (loss_hz[i] < start || loss_hz[i] > stop || span == 0) continue;
    const uint64_t at = ((uint64_t)(loss_hz[i] - start) * (count - 1) * 2 + span) / (2 * span);  // the nearest point
    const float power = g[at][0] * g[at][0] + g[at][1] * g[at][1];
    if (!(power > 0)) continue;
    const float loss = -cable_db(power) / 2.0f;  // one way: half the return loss
    out->loss[i] = loss <= 0 ? 0 : loss > 600.0f ? 60000u : (uint16_t)(loss * 100.0f + 0.5f);
  }
}
