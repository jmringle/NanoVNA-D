/* The choke and through-loss tests (Radio repo, matchet/docs/plans/handheld-ui.md, Choke and through loss
 * criteria): S21 from PORT 1 to PORT 2 over the transformer test's sweep, at each band's middle, as the
 * app's balun.py analyze_choke and analyze_loss. */
#ifndef MATCHET_PORT2_H
#define MATCHET_PORT2_H

#include <stdbool.h>
#include <stdint.h>

// The app's rules of thumb (balun.py, read 2026-11-17): Palomar/AK6R, G3TXQ and K9YC via K6JCA.
#define CHOKE_WEAK_OHMS 500.0f
#define CHOKE_GOOD_OHMS 1000.0f
#define CHOKE_PLENTY_OHMS 5000.0f
#define PORT2_SHALLOWEST_DB 1.0f   // under this, mostly calibration error
#define PORT2_DEEPEST_DB 40.0f     // over this, near the noise floor
#define LOSS_GAIN_TOLERANCE_DB 0.1f  // gain up to this is noise (the app's judgement, unverified on hardware)

typedef enum { CHOKE_NO_READING, CHOKE_BENEATH, CHOKE_WEAK, CHOKE_FAIR, CHOKE_GOOD, CHOKE_PLENTY, CHOKE_BEYOND } choke_rating_t;
typedef enum { LOSS_NO_READING, LOSS_LOSS, LOSS_GAIN, LOSS_BEYOND } loss_status_t;

// The app's choke_rating: r and z_size in ohms, loss_db the through loss.
choke_rating_t choke_rating(float r, float z_size, float loss_db);

// Each band's (TRANSFORMER_BANDS) R in ohms (limited to +-32767) and rating, from a 1.8-54 MHz S21 sweep.
// False when nothing arrives: every point over 40 dB down or not a reading (an unconnected PORT 2).
bool choke_read(const float (*s21)[2], unsigned count, int16_t *r, uint8_t *rating);

// Each band's loss in hundredths of a dB (each one's half when `pair`, back to back) and status; the status
// is the whole path's, as the app's. False as choke_read.
bool loss_read(const float (*s21)[2], unsigned count, bool pair, int16_t *hundredths, uint8_t *status);

#endif
