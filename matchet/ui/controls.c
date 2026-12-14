/* Matchet's screens as a state machine. A touch does what the jog would: on the list, a tap on a row is
 * the jog moved there and pressed; on a preset, a tap on Back is a press (Back has the focus). */
#include "ui.h"
#include "screens.h"
#include "../tables.h"

void controls_init(ui_state_t *ui) { *ui = (ui_state_t){.screen = SCREEN_PRESETS, .selected = 0}; }

static void on_list(ui_state_t *ui, ui_event_t e) {
  switch (e.kind) {
    case UI_LEFT:  if (ui->selected > 0) ui->selected--; break;
    case UI_RIGHT: if (ui->selected + 1 < PRESET_COUNT) ui->selected++; break;
    case UI_PRESS: ui->screen = SCREEN_PRESET_DETAIL; break;
    case UI_TOUCH: {
      int row = preset_list_row_at(ui->selected, e.x, e.y);
      if (row >= 0) { ui->selected = (unsigned)row; ui->screen = SCREEN_PRESET_DETAIL; }
      break;
    }
  }
}

static void on_detail(ui_state_t *ui, ui_event_t e) {
  if (e.kind == UI_PRESS || (e.kind == UI_TOUCH && preset_detail_back_at(e.x, e.y)))
    ui->screen = SCREEN_PRESETS;
}

void controls_event(ui_state_t *ui, ui_event_t e) {
  if (ui->selected >= PRESET_COUNT) ui->selected = 0;
  if (ui->screen == SCREEN_PRESETS) on_list(ui, e);
  else on_detail(ui, e);
}

void controls_draw(const ui_state_t *ui) {
  if (ui->screen == SCREEN_PRESETS) draw_preset_list(&(preset_list_t){.selected = ui->selected});
  else draw_preset_detail(ui->selected);
}
