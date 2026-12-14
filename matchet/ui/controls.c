/* Matchet's screens as a state machine. A touch does what the jog would: a tap on a row is the jog moved
 * there and pressed; a tap on a button is that button pressed. Left and right move the focus; press acts. */
#include "ui.h"
#include "screens.h"
#include "cal_ranges.h"
#include "../tables.h"

void controls_init(ui_state_t *ui, const cal_ops_t *ops) {
  *ui = (ui_state_t){.screen = SCREEN_PRESETS, .ops = ops};
}

static void move(unsigned *focus, ui_event_kind_t kind, unsigned last) {
  if (kind == UI_LEFT && *focus > 0) (*focus)--;
  if (kind == UI_RIGHT && *focus < last) (*focus)++;
}

static void show_detail(ui_state_t *ui) { ui->screen = SCREEN_PRESET_DETAIL; ui->focus = 0; }

static void on_list(ui_state_t *ui, ui_event_t e) {
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) move(&ui->selected, e.kind, PRESET_COUNT - 1);
  if (e.kind == UI_TOUCH) {
    int row = preset_list_row_at(ui->selected, e.x, e.y);
    if (row < 0) return;
    ui->selected = (unsigned)row;
  }
  if (e.kind == UI_PRESS || e.kind == UI_TOUCH) show_detail(ui);
}

static void on_detail(ui_state_t *ui, ui_event_t e) {
  const bool can_calibrate = ui->ops != NULL;
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) move(&ui->focus, e.kind, can_calibrate ? 1 : 0);
  if (e.kind == UI_TOUCH) {
    int b = preset_detail_button_at(e.x, e.y, can_calibrate);
    if (b < 0) return;
    ui->focus = (unsigned)b;
  }
  if (e.kind != UI_PRESS && e.kind != UI_TOUCH) return;
  if (ui->focus == 0) { ui->screen = SCREEN_PRESETS; return; }
  ui->screen = SCREEN_CAL_RANGE;
  ui->focus = cal_range_for_preset(ui->selected);
}

static void on_range(ui_state_t *ui, ui_event_t e) {
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) move(&ui->focus, e.kind, CAL_RANGE_COUNT);
  if (e.kind == UI_TOUCH) {
    int row = cal_range_row_at(e.x, e.y);
    if (row < 0) return;
    ui->focus = (unsigned)row;
  }
  if (e.kind != UI_PRESS && e.kind != UI_TOUCH) return;
  if (ui->focus == CAL_RANGE_COUNT) { show_detail(ui); return; }  // Cancel: nothing measured yet
  ui->range = ui->focus;
  ui->standard = STANDARD_OPEN;
  ui->verdict = MEASURED;
  ui->measured = false;
  ui->screen = SCREEN_CAL_STEP;
  ui->focus = 0;
}

static void cancel_wizard(ui_state_t *ui) {
  if (ui->measured) ui->ops->cancel();
  show_detail(ui);
}

static void measure_step(ui_state_t *ui) {
  cal_range_t r = cal_range(ui->range, ui->selected);
  ui->measured = true;  // even a measurement not taken has swept with the calibration being collected
  ui->verdict = ui->ops->measure(ui->standard, r.start, r.stop);
  if (ui->verdict != MEASURED) return;
  if (ui->standard != STANDARD_LOAD) { ui->standard++; return; }
  ui->saved = ui->ops->save(ui->range, r.start, r.stop);
  if (!ui->saved) ui->ops->cancel();
  ui->screen = SCREEN_CAL_DONE;
  ui->focus = 0;
}

static void on_step(ui_state_t *ui, ui_event_t e) {
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) move(&ui->focus, e.kind, 1);
  if (e.kind == UI_TOUCH) {
    int b = cal_step_button_at(e.x, e.y);
    if (b < 0) return;
    ui->focus = (unsigned)b;
  }
  if (e.kind != UI_PRESS && e.kind != UI_TOUCH) return;
  if (ui->focus == 0) measure_step(ui);
  else cancel_wizard(ui);
}

static void on_done(ui_state_t *ui, ui_event_t e) {
  if (e.kind == UI_PRESS || (e.kind == UI_TOUCH && cal_done_button_at(e.x, e.y))) show_detail(ui);
}

void controls_event(ui_state_t *ui, ui_event_t e) {
  if (ui->selected >= PRESET_COUNT) ui->selected = 0;
  const bool wizard = ui->screen == SCREEN_CAL_RANGE || ui->screen == SCREEN_CAL_STEP || ui->screen == SCREEN_CAL_DONE;
  if (wizard && ui->ops == NULL) { show_detail(ui); return; }  // no hardware to calibrate with
  switch (ui->screen) {
    case SCREEN_PRESETS:       on_list(ui, e); break;
    case SCREEN_PRESET_DETAIL: on_detail(ui, e); break;
    case SCREEN_CAL_RANGE:     on_range(ui, e); break;
    case SCREEN_CAL_STEP:      on_step(ui, e); break;
    case SCREEN_CAL_DONE:      on_done(ui, e); break;
  }
}

void controls_draw(const ui_state_t *ui) {
  switch (ui->screen) {
    case SCREEN_PRESETS:       draw_preset_list(&(preset_list_t){.selected = ui->selected}); break;
    case SCREEN_PRESET_DETAIL: draw_preset_detail(ui->selected, ui->focus, ui->ops != NULL); break;
    case SCREEN_CAL_RANGE:     draw_cal_range(ui->selected, ui->focus); break;
    case SCREEN_CAL_STEP:      draw_cal_step(ui->range, ui->selected, ui->standard, ui->verdict, ui->focus); break;
    case SCREEN_CAL_DONE:      draw_cal_done(ui->range, ui->selected, ui->saved); break;
  }
}
