/* Matchet's screens, each drawn from plain data (no hardware calls), so the NanoVNA and the simulator run
 * the same code. */
#ifndef MATCHET_SCREENS_H
#define MATCHET_SCREENS_H

typedef struct { unsigned selected; } preset_list_t;  // an index into presets[] (tables.h)

void draw_preset_list(const preset_list_t *list);

#endif
