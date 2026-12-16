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
void vna_sincosf(float turns, float *sin, float *cos);  // its angle in turns: 1 is 360 degrees
#define cable_atan2f vna_atan2f
#define cable_sincos vna_sincosf
#define cable_sqrtf vna_sqrtf
#define cable_db(power) vna_log10f_x_10(power)  // 10 log10
#else
#include <math.h>
#define cable_atan2f atan2f
#define cable_sqrtf sqrtf
#define cable_db(power) (10.0f * log10f(power))
static void cable_sincos(float turns, float *s, float *c) { *s = sinf(turns * 6.28318531f); *c = cosf(turns * 6.28318531f); }
#endif

#define PI 3.14159265f
#define LIGHT 299792458.0f
#define MATCHED 0.5f     // |S11| under this at the first point: nothing echoes from the far end
#define CLEAN_RMS 0.2f   // radians off the line: more is not a plain open or short

// Velocity factors from datasheets (read 2026-12-14; see the plan). RG-316 (user 2026-12-16): solid PTFE,
// 1/sqrt(2.1) = 0.69, the app's value; last, so RG-58 stays first.
static const char *const coaxes[CABLE_COAXES] = {"RG-58", "RG-213", "RG-8X 9258", "LMR-240", "LMR-400", "RG-316"};
static const uint8_t vfs[CABLE_COAXES] = {66, 66, 82, 84, 85, 69};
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

// --- Distance to fault (the app's fault.py) ---------------------------------------------------------
#define FOOT_M 0.3048f
#define BELOW_BIGGEST_DB 25.0f  // echoes listed: at most this far under the biggest (above the window's sidelobes)
#define FLOOR_DB (-45.0f)      // and above this
#define PLOT_DB 60.0f          // the plot's depth

static float frac(float x) { return x - (float)(int32_t)x; }  // x is never negative here

uint32_t cable_resolution_tenths_ft(uint32_t start, uint32_t stop, unsigned vf) {
  const float meters = (float)vf / 100.0f * LIGHT / (float)(stop - start);  // the Hann window's width at -6 dB
  return (uint32_t)(meters / FOOT_M * 10.0f + 0.5f);
}

uint32_t cable_column_tenths_ft(unsigned column, unsigned longest_ft) {
  return (column * longest_ft * 10u * 2u + (ECHO_COLUMNS - 1)) / (2u * (ECHO_COLUMNS - 1));  // rounded
}

// The echo from one distance: each reading turned back by its round trip, Hann-windowed, summed (dB).
// The F072 has no floating-point unit, so a sine and cosine start each sum and a rotation steps it on.
static float echo_db(const float (*g)[2], unsigned count, uint32_t start, float step, float turns_per_hz) {
  float s, c, rs, rc, ws, wc;
  cable_sincos(frac(turns_per_hz * (float)start), &s, &c);   // e^(+j 2 pi f tau) at the first point
  cable_sincos(frac(turns_per_hz * step), &rs, &rc);          // and from point to point
  cable_sincos(1.0f / (float)(count - 1), &ws, &wc);          // the window's cosine steps a turn over the sweep
  float re = 0, im = 0, total = 0, wre = 1, wim = 0;
  for (unsigned k = 0; k < count; k++) {
    const float w = 0.5f * (1.0f - wre);  // Hann: 0.5 (1 - cos(2 pi k / (n - 1)))
    re += w * (g[k][0] * c - g[k][1] * s);
    im += w * (g[k][0] * s + g[k][1] * c);
    total += w;
    const float c2 = c * rc - s * rs, w2 = wre * wc - wim * ws;
    s = s * rc + c * rs;
    c = c2;
    wim = wim * wc + wre * ws;
    wre = w2;
  }
  const float power = (re * re + im * im) / (total * total);
  return cable_db(power > 1e-18f ? power : 1e-18f);  // 20 log10 |h|, at least -180 dB
}

unsigned cable_echoes(const float (*g)[2], unsigned count, uint32_t start, uint32_t stop, unsigned vf,
                      unsigned longest_ft, uint32_t end_mm, uint8_t *plot, echo_t *echoes) {
  if (count < 2 || stop <= start) return 0;
  const float speed = (float)vf / 100.0f * LIGHT, step = (float)(stop - start) / (float)(count - 1);
  const float longest_m = (float)longest_ft * FOOT_M, resolution = speed / (float)(stop - start);
  float kept_db[ECHO_MOST], biggest = -1e9f, before = 0, now = 0;
  uint8_t kept_at[ECHO_MOST];
  unsigned kept = 0;
  for (unsigned col = 0; col <= ECHO_COLUMNS; col++) {
    float next = 0;
    if (col < ECHO_COLUMNS) {
      const float d = longest_m * (float)col / (float)(ECHO_COLUMNS - 1);
      next = echo_db(g, count, start, step, 2.0f * d / speed);  // the round trip's delay, in turns per Hz
      const float px = -next * (float)ECHO_PLOT_H / PLOT_DB + 0.5f;
      plot[col] = px < 0 ? 0 : px > ECHO_PLOT_H ? ECHO_PLOT_H : (uint8_t)px;
      if (next > biggest) biggest = next;
    }
    // A peak at the column before (the app: above the one before it, at least the one after).
    const unsigned at = col - 1;
    if (col >= 1 && (at == 0 || now > before) && (col == ECHO_COLUMNS || now >= next)) {
      unsigned i = kept < ECHO_MOST ? kept++ : ECHO_MOST;  // keep the biggest few, biggest first
      while (i > 0 && kept_db[i - 1] < now) {
        if (i < ECHO_MOST) { kept_db[i] = kept_db[i - 1]; kept_at[i] = kept_at[i - 1]; }
        i--;
      }
      if (i < ECHO_MOST) { kept_db[i] = now; kept_at[i] = (uint8_t)at; }
    }
    before = now;
    now = next;
  }
  const float floor = biggest - BELOW_BIGGEST_DB > FLOOR_DB ? biggest - BELOW_BIGGEST_DB : FLOOR_DB;
  unsigned n = 0;
  for (unsigned i = 0; i < kept && kept_db[i] >= floor; i++, n++) {
    const float d = longest_m * (float)kept_at[i] / (float)(ECHO_COLUMNS - 1), end = (float)end_mm / 1000.0f;
    echoes[n].column = kept_at[i];
    echoes[n].tenths_db = (int16_t)(kept_db[i] * 10.0f + (kept_db[i] < 0 ? -0.5f : 0.5f));
    echoes[n].label = end_mm && d - end <= resolution && end - d <= resolution ? ECHO_FAR_END
                    : d <= resolution ? ECHO_NEAR_END : ECHO_PARTWAY;
  }
  return n;
}
