/* The PC simulator's backend for gfx.h: a 240 x 320 framebuffer, a record of the text drawn, and checks. */
#ifndef MATCHET_SIM_H
#define MATCHET_SIM_H

#include <stdbool.h>
#include <stddef.h>
#include "../ui/gfx.h"

typedef struct { int x, y, w, h; char text[48]; } sim_text_t;

void sim_clear(void);                        // black screen, no text recorded
void sim_clear_texts(void);                  // forget the text recorded, keep the screen
color_t sim_pixel(int x, int y);
const sim_text_t *sim_texts(void);
unsigned sim_text_count(void);
// Since sim_reset_painted (or sim_clear): the largest single fill (a repaint that blanks the whole screen
// first shows as a flash on the LCD), and pixels changed.
void sim_reset_painted(void);
unsigned long sim_largest_fill(void);
unsigned long sim_changes(void);  // pixels set to a color other than the one they had (a flash changes some twice)
bool sim_check(char *why, size_t size);     // false, saying why, if text overlaps or runs off the screen
bool sim_save_bmp(const char *path);        // a screenshot, 24-bit BMP
#endif
