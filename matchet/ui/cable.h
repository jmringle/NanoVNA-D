/* The cable check (Radio repo, matchet/docs/plans/handheld-ui.md, Cable check criteria), as the app's cable.py:
 * with the far end open or shorted, a line fitted to the echo's phase gives the delay, so the length. */
#ifndef MATCHET_CABLE_H
#define MATCHET_CABLE_H

#include <stdint.h>
#include "ui.h"

#define CABLE_COAXES 6
#define CABLE_LONGESTS 4
#define CABLE_START 1000000u
#define CABLE_LOSS_NONE 65535u
enum { CABLE_OPEN, CABLE_SHORT, CABLE_NO_ECHO, CABLE_TOO_LONG, CABLE_NO_READING };  // cable_t.end

const char *cable_coax(unsigned coax);          // "RG-58" ...
unsigned cable_vf(unsigned coax);               // hundredths: 66 ...
unsigned cable_longest_ft(unsigned longest);    // 50, 100, 200, 25
uint32_t cable_loss_hz(unsigned i);             // 7, 14, 28, 50 MHz
// The app's sweep_for: 1 MHz to start + 100 steps of 0.8 x VF x c / (4 x longest), at most 200 MHz.
uint32_t cable_stop(unsigned coax, unsigned longest);
// The app's analyze, into out's end, rough, length_mm and loss.
void cable_analyze(const float (*gamma)[2], unsigned count, uint32_t start, uint32_t stop, unsigned vf, cable_t *out);

// Distance to fault, as the app's fault.py (its grid at ECHO_COLUMNS): the echo level at each distance from 0
// to the longest cable, as pixels under 0 dB in `plot` (ECHO_PLOT_H for -60 dB), and the biggest echoes,
// biggest first. `end_mm`: the measured length, to name the far end (0: not known). Returns how many echoes.
#define ECHO_COLUMNS 200
#define ECHO_MOST 5
#define ECHO_PLOT_H 100
enum { ECHO_NEAR_END, ECHO_PARTWAY, ECHO_FAR_END };
typedef struct { uint8_t column, label; int16_t tenths_db; } echo_t;
unsigned cable_echoes(const float (*gamma)[2], unsigned count, uint32_t start, uint32_t stop, unsigned vf,
                      unsigned longest_ft, uint32_t end_mm, uint8_t *plot, echo_t *echoes);
uint32_t cable_resolution_tenths_ft(uint32_t start, uint32_t stop, unsigned vf);  // echoes closer merge
uint32_t cable_column_tenths_ft(unsigned column, unsigned longest_ft);  // a column's distance

#endif
