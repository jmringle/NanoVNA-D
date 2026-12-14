/* Matchet's drawing (ui/gfx.h) on the NanoVNA's LCD: each rectangle clipped, turned to the landscape LCD
 * (lcd_map.h) and filled by NanoVNA-D's lcd_fill. */
#include "ch.h"
#include "hal.h"
#include "../../nanovna.h"

#include "../ui/gfx.h"
#include "lcd_map.h"

_Static_assert(sizeof(pixel_t) == 2, "Matchet draws 16-bit color");
_Static_assert(SCREEN_W == PORTRAIT_W && SCREEN_H == PORTRAIT_H, "the screen is the portrait LCD");
_Static_assert(LCD_WIDTH == LANDSCAPE_W && LCD_HEIGHT == LANDSCAPE_H, "the 2.8\" NanoVNA-H's 320 x 240 LCD");

void gfx_fill(int x, int y, int w, int h, color_t color) {
  lcd_rect_t r;
  if (!lcd_map_rect(x, y, w, h, &r)) return;
  background_color = lcd_map_color(color);
  lcd_fill(r.x, r.y, r.w, r.h);
}

void gfx_text_drawn(int x, int y, int w, int h, const char *text) {  // only the simulator records text
  (void)x; (void)y; (void)w; (void)h; (void)text;
}
