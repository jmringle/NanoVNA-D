/* Matchet's screens. */
#include "screens.h"
#include "gfx.h"
#include "../tables.h"

#define ROW_H 16
#define TITLE_H 20

// The preset list: a title, then one row per preset, scrolled so the selected one is on screen.
void draw_preset_list(const preset_list_t *list) {
  gfx_fill(0, 0, SCREEN_W, SCREEN_H, COLOR_BLACK);
  gfx_text(4, 4, "Presets", &font_body, COLOR_WHITE);
  const unsigned rows = (SCREEN_H - TITLE_H) / ROW_H;
  const unsigned selected = list->selected < PRESET_COUNT ? list->selected : 0;
  const unsigned top = selected < rows ? 0 : selected - rows + 1;
  for (unsigned i = top; i < PRESET_COUNT && i < top + rows; i++) {
    int y = TITLE_H + (int)(i - top) * ROW_H;
    if (i == selected) gfx_fill(0, y, SCREEN_W, ROW_H, COLOR_SELECTED);
    gfx_text(8, y + (ROW_H - font_body.height) / 2, presets[i].name, &font_body, COLOR_WHITE);
  }
}
