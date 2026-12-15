/* The choke and through-loss numbers (port2.h), from the app's balun.py. */
#include <math.h>
#include "port2.h"
#include "transformer.h"
#include "tune.h"
#include "ui.h"

#ifdef MATCHET_UI
// On the NanoVNA, its own math (vna_math.c), as cable.c declares it.
float vna_log10f_x_10(float x);
float vna_sqrtf(float x);
#define port2_db(power) vna_log10f_x_10(power)  // 10 log10
#define port2_sqrtf vna_sqrtf
#else
#define port2_db(power) (10.0f * log10f(power))
#define port2_sqrtf sqrtf
#endif

// |S21|^2 under this is over 40 dB down: 10^(-40/10).
#define DEEPEST_POWER 1.0e-4f

choke_rating_t choke_rating(float r, float z_size, float loss_db) {
  if (loss_db > PORT2_DEEPEST_DB) return CHOKE_BEYOND;
  if (loss_db < PORT2_SHALLOWEST_DB) return CHOKE_BENEATH;
  if (z_size < CHOKE_WEAK_OHMS) return CHOKE_WEAK;
  if (r >= CHOKE_PLENTY_OHMS) return CHOKE_PLENTY;
  return r >= CHOKE_GOOD_OHMS ? CHOKE_GOOD : CHOKE_FAIR;
}

static int16_t clamp16(float v) {
  return v >= 32767.0f ? 32767 : v <= -32767.0f ? -32767 : (int16_t)(v + (v < 0 ? -0.5f : 0.5f));
}

// Something arrives at some point: a reading not over 40 dB down (the app's _band_middles error).
static bool arrives(const float (*s21)[2], unsigned count) {
  for (unsigned i = 0; i < count; i++)
    if (tune_gamma_ok(s21[i]) && s21[i][0] * s21[i][0] + s21[i][1] * s21[i][1] >= DEEPEST_POWER) return true;
  return false;
}

bool choke_read(const float (*s21)[2], unsigned count, int16_t *r, uint8_t *rating) {
  for (unsigned b = 0; b < TRANSFORMER_BANDS; b++) {
    const unsigned at = count >= 2 ? transformer_point(b, count) : count;
    r[b] = 0;
    rating[b] = CHOKE_NO_READING;
    if (at >= count || !tune_gamma_ok(s21[at])) continue;
    const float re = s21[at][0], im = s21[at][1], power = re * re + im * im;
    if (power < DEEPEST_POWER) { rating[b] = CHOKE_BEYOND; continue; }  // also keeps 1 / S21 finite
    // Z = 100 (1 - S21) / S21 = 100 (conj(S21) / |S21|^2 - 1): K6JCA's series-through method.
    const float zr = 100.0f * (re / power - 1.0f), zi = -100.0f * im / power;
    r[b] = clamp16(zr);
    rating[b] = choke_rating(zr, port2_sqrtf(zr * zr + zi * zi), -port2_db(power));
  }
  return count >= 2 && arrives(s21, count);
}

bool loss_read(const float (*s21)[2], unsigned count, bool pair, int16_t *hundredths, uint8_t *status) {
  for (unsigned b = 0; b < TRANSFORMER_BANDS; b++) {
    const unsigned at = count >= 2 ? transformer_point(b, count) : count;
    hundredths[b] = 0;
    status[b] = LOSS_NO_READING;
    if (at >= count || !tune_gamma_ok(s21[at])) continue;
    const float power = s21[at][0] * s21[at][0] + s21[at][1] * s21[at][1];
    if (power < DEEPEST_POWER) { status[b] = LOSS_BEYOND; continue; }
    const float db = -port2_db(power);
    status[b] = db < -LOSS_GAIN_TOLERANCE_DB ? LOSS_GAIN : LOSS_LOSS;
    hundredths[b] = clamp16(db * 100.0f / (pair ? 2.0f : 1.0f));
  }
  return count >= 2 && arrives(s21, count);
}
