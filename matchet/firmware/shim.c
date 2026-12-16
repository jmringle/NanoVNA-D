/*
 * What main.c calls in NanoVNA-D's plot.c and ui.c, for a build with Matchet's screens in their place
 * (make MATCHET_UI=1). The sweep, calibration and USB commands in main.c stay as they are.
 *
 * Traces, markers and on-screen measurements aren't drawn: their USB commands still set their values (the
 * trace table keeps its names and default positions), there's just nothing on the screen for them.
 * trace_info_list's names, positions and scales and apply_VNA_mode are NanoVNA-D's (DiSlord, GPL-3.0-or-later).
 */
#include "ch.h"
#include "hal.h"
#include "../../nanovna.h"

#include "firmware.h"

#pragma GCC optimize ("Os")

// Redraw when something cleared Matchet's screen; battery, marker and other plot updates don't show.
// REDRAW_AREA alone draws nothing here: it comes with a new range (update_frequencies, every USB sweep or
// scan) and the trace and marker commands. Repainting on it flashed the whole screen twice a pass while the
// app's Live swept (user 2026-12-16); Matchet's screens repaint themselves on a screen change, a press and
// their own sweep (input.c draw_all). No PC test reaches this file: checked on the unit.
// REDRAW_PLOT on its own: the main loop finished a sweep (main.c, after `if (completed)`). Other calls
// send it with other flags (a new range, a trace command), when measured[] may be old or half done.
void request_to_redraw(uint16_t mask) {
  if (mask & REDRAW_CLRSCR) matchet_request_redraw();
  if (mask == REDRAW_PLOT) matchet_sweep_done();
}

void request_to_draw_marker(uint16_t idx) { (void)idx; }
void plot_init(void) { matchet_request_redraw(); }
void update_grid(freq_t fstart, freq_t fstop) { (void)fstart; (void)fstop; }

void plot_set_measure_mode(uint8_t mode) {
  if (mode >= MEASURE_END) return;
  current_props._measure = mode;  // kept with the settings, as in NanoVNA-D
}

// No on-screen measurement needs extra channels (NanoVNA-D's MEASURE_NONE); scan picks its own.
uint16_t plot_get_measure_channels(void) { return 0; }

// The trace command sets a trace's type, then its default position and scale from here (plot.c).
const trace_info_t trace_info_list[MAX_TRACE_TYPE] = {
  [TRC_LOGMAG] = {.name = "LOGMAG",  .refpos = NGRIDY-1, .scale_unit = 10.0f},
  [TRC_PHASE]  = {.name = "PHASE",   .refpos = NGRIDY/2, .scale_unit = 90.0f},
  [TRC_DELAY]  = {.name = "DELAY",   .refpos = NGRIDY/2, .scale_unit = 1e-9f},
  [TRC_SMITH]  = {.name = "SMITH",   .refpos = 0,        .scale_unit = 1.00f},
  [TRC_POLAR]  = {.name = "POLAR",   .refpos = 0,        .scale_unit = 1.00f},
  [TRC_LINEAR] = {.name = "LINEAR",  .refpos = 0,        .scale_unit = 0.125f},
  [TRC_SWR]    = {.name = "SWR",     .refpos = 0,        .scale_unit = 0.25f},
  [TRC_REAL]   = {.name = "REAL",    .refpos = NGRIDY/2, .scale_unit = 0.25f},
  [TRC_IMAG]   = {.name = "IMAG",    .refpos = NGRIDY/2, .scale_unit = 0.25f},
  [TRC_R]      = {.name = "R",       .refpos = 0,        .scale_unit = 100.0f},
  [TRC_X]      = {.name = "X",       .refpos = NGRIDY/2, .scale_unit = 100.0f},
  [TRC_Z]      = {.name = "|Z|",     .refpos = 0,        .scale_unit = 50.0f},
  [TRC_ZPHASE] = {.name = "Z phase", .refpos = NGRIDY/2, .scale_unit = 90.0f},
  [TRC_G]      = {.name = "G",       .refpos = 0,        .scale_unit = 0.01f},
  [TRC_B]      = {.name = "B",       .refpos = NGRIDY/2, .scale_unit = 0.01f},
  [TRC_Y]      = {.name = "|Y|",     .refpos = 0,        .scale_unit = 0.02f},
  [TRC_Rp]     = {.name = "Rp",      .refpos = 0,        .scale_unit = 100.0f},
  [TRC_Xp]     = {.name = "Xp",      .refpos = NGRIDY/2, .scale_unit = 100.0f},
  [TRC_sC]     = {.name = "Cs",      .refpos = NGRIDY/2, .scale_unit = 1e-8f},
  [TRC_sL]     = {.name = "Ls",      .refpos = NGRIDY/2, .scale_unit = 1e-8f},
  [TRC_pC]     = {.name = "Cp",      .refpos = NGRIDY/2, .scale_unit = 1e-8f},
  [TRC_pL]     = {.name = "Lp",      .refpos = NGRIDY/2, .scale_unit = 1e-8f},
  [TRC_Q]      = {.name = "Q",       .refpos = 0,        .scale_unit = 10.0f},
  [TRC_Rser]   = {.name = "Rser",    .refpos = NGRIDY/2, .scale_unit = 100.0f},
  [TRC_Xser]   = {.name = "Xser",    .refpos = NGRIDY/2, .scale_unit = 100.0f},
  [TRC_Zser]   = {.name = "|Zser|",  .refpos = NGRIDY/2, .scale_unit = 100.0f},
  [TRC_Rsh]    = {.name = "Rsh",     .refpos = NGRIDY/2, .scale_unit = 100.0f},
  [TRC_Xsh]    = {.name = "Xsh",     .refpos = NGRIDY/2, .scale_unit = 100.0f},
  [TRC_Zsh]    = {.name = "|Zsh|",   .refpos = NGRIDY/2, .scale_unit = 100.0f},
  [TRC_Qs21]   = {.name = "Q",       .refpos = 0,        .scale_unit = 10.0f},
};

const char *get_trace_typename(int t, int marker_smith_format) {
  if (t == TRC_SMITH && ADMIT_MARKER_VALUE(marker_smith_format)) return "ADMIT";
  return trace_info_list[t].name;
}

// The config USB command: set, clear or toggle one of the modes stored with the settings (ui.c), without
// NanoVNA-D's screen updates (marker search, flipped display).
void apply_VNA_mode(uint16_t idx, vna_mode_ops operation) {
  uint16_t m = 1<<idx;
       if (operation == VNA_MODE_CLR) config._vna_mode&=~m; // clear
  else if (operation == VNA_MODE_SET) config._vna_mode|= m; // set
  else                                config._vna_mode^= m; // toggle
#ifdef __USE_SERIAL_CONSOLE__
  if (idx == VNA_MODE_CONNECTION) shell_reset_console();
#endif
}
