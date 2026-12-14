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

void draw_preset_detail(unsigned preset);
bool preset_detail_back_at(int x, int y);                  // is the touch on Back?

void format_mhz(char *out, size_t size, uint32_t hz);  // 6785500 is "6.7855", 108000000 is "108"

void draw_message(const char *header, const char *text);  // either may be NULL; cut to fit the screen
void draw_dfu(void);                                         // shown before the NanoVNA enters DFU mode

#endif
