/* Matchet's screens, each drawn from plain data (no hardware calls), so the NanoVNA and the simulator run
 * the same code. Each screen's layout also answers where a touch lands, so touch and drawing agree. */
#ifndef MATCHET_SCREENS_H
#define MATCHET_SCREENS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct { unsigned selected; } preset_list_t;  // an index into presets[] (tables.h)

void draw_preset_list(const preset_list_t *list);
int preset_list_row_at(unsigned selected, int x, int y);  // the preset under a touch, or -1

#include "ui.h"
#include "gfx.h"

// The detail screen's buttons: Back and Tune along the bottom, Calibrate across above them. A button is
// left out when there's no NanoVNA function for it; `focus` is the one the jog is on.
enum { BUTTON_BACK, BUTTON_TUNE, BUTTON_CALIBRATE };
void draw_preset_detail(unsigned preset, unsigned focus, bool can_tune, bool can_calibrate);
int preset_detail_button_at(int x, int y, bool can_tune, bool can_calibrate);  // a BUTTON_, or -1

void draw_cal_range(unsigned preset, unsigned focus);  // the ranges, then Cancel (row CAL_RANGE_COUNT)
int cal_range_row_at(int x, int y);                     // the row under a touch, or -1
void draw_cal_step(unsigned range, unsigned preset, standard_t standard, cal_verdict_t verdict, unsigned focus);
int cal_step_button_at(int x, int y);                   // 0 Measure, 1 Cancel, or -1
void draw_cal_done(unsigned range, unsigned preset, bool saved);
bool cal_done_button_at(int x, int y);                  // OK

// Tune Mode as fixed slots of text, so an update redraws only the slots that changed (a whole-screen redraw
// after every sweep flashes on the NanoVNA). An empty text: nothing in that slot.
#define TUNE_SLOTS 7
typedef struct { char text[32]; int x, y; const font_t *font; color_t color; } tune_slot_t;
typedef struct { tune_slot_t slot[TUNE_SLOTS]; } tune_view_t;

void tune_view(unsigned preset, const tune_t *tune, tune_view_t *out);
void draw_tune_view(const tune_view_t *before, const tune_view_t *now);  // before NULL: the whole screen
void draw_tune(unsigned preset, const tune_t *tune);                     // the whole screen
bool tune_back_at(int x, int y);

void format_mhz(char *out, size_t size, uint32_t hz);  // 6785500 is "6.7855", 108000000 is "108"

void draw_message(const char *header, const char *text);  // either may be NULL; cut to fit the screen
void draw_dfu(void);                                         // shown before the NanoVNA enters DFU mode

#endif
