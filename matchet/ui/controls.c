/* Matchet's screens as a state machine. A touch does what the jog would: a tap on a row is the jog moved
 * there and pressed; a tap on a button is that button pressed. Left and right move the focus; press acts. */
#include "ui.h"
#include "screens.h"
#include "cal_ranges.h"
#include "tune.h"
#include "../tables.h"

void controls_init(ui_state_t *ui, const nanovna_ops_t *ops) {
  *ui = (ui_state_t){.screen = SCREEN_PRESETS, .ops = ops};
}

static void move(unsigned *focus, ui_event_kind_t kind, unsigned last) {
  if (kind == UI_LEFT && *focus > 0) (*focus)--;
  if (kind == UI_RIGHT && *focus < last) (*focus)++;
}

static void show_detail(ui_state_t *ui) { ui->screen = SCREEN_PRESET_DETAIL; ui->focus = BUTTON_BACK; }

static void on_list(ui_state_t *ui, ui_event_t e) {
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) move(&ui->selected, e.kind, PRESET_COUNT - 1);
  if (e.kind == UI_TOUCH) {
    int row = preset_list_row_at(ui->selected, e.x, e.y);
    if (row < 0) return;
    ui->selected = (unsigned)row;
  }
  if (e.kind == UI_PRESS || e.kind == UI_TOUCH) show_detail(ui);
}

static bool can_tune(const ui_state_t *ui) { return ui->ops && ui->ops->tune; }
static bool can_calibrate(const ui_state_t *ui) { return ui->ops && ui->ops->measure; }

// The detail screen's buttons that are there, in jog order: Back, Tune, Chart, Calibrate.
static unsigned detail_buttons(const ui_state_t *ui, unsigned *ids) {
  unsigned n = 0;
  ids[n++] = BUTTON_BACK;
  if (can_tune(ui)) ids[n++] = BUTTON_TUNE;
  if (can_tune(ui)) ids[n++] = BUTTON_CHART;
  if (can_calibrate(ui)) ids[n++] = BUTTON_CALIBRATE;
  return n;
}

// Tune Mode or Charts: both sweep the preset's range over and over.
static void start_sweeping(ui_state_t *ui, screen_t screen) {
  const preset_t *p = &presets[ui->selected];
  ui->screen = screen;
  ui->focus = CHART_FOCUS_CURSOR;
  ui->smith = false;
  ui->tune.count = 0;
  ui->tune.top = 0;
  ui->tune.cursor = 0;
  ui->ops->tune(p->start, p->stop);
}

static void on_detail(ui_state_t *ui, ui_event_t e) {
  unsigned ids[4], n = detail_buttons(ui, ids), at = 0;
  while (at < n && ids[at] != ui->focus) at++;
  if (at == n) at = 0;
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) { move(&at, e.kind, n - 1); ui->focus = ids[at]; }
  if (e.kind == UI_TOUCH) {
    int b = preset_detail_button_at(e.x, e.y, can_tune(ui), can_calibrate(ui));
    if (b < 0) return;
    ui->focus = (unsigned)b;
  }
  if (e.kind != UI_PRESS && e.kind != UI_TOUCH) return;
  switch (ui->focus) {
    case BUTTON_TUNE: start_sweeping(ui, SCREEN_TUNE); break;
    case BUTTON_CHART: start_sweeping(ui, SCREEN_CHART); break;
    case BUTTON_CALIBRATE:
      ui->screen = SCREEN_CAL_RANGE;
      ui->focus = cal_range_for_preset(ui->selected);
      break;
    default: ui->screen = SCREEN_PRESETS; break;
  }
}

static void on_tune(ui_state_t *ui, ui_event_t e) {
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) {
    if (ui->tune.count > 1) move(&ui->tune.cursor, e.kind, ui->tune.count - 1);
    return;
  }
  if (e.kind == UI_PRESS || (e.kind == UI_TOUCH && tune_back_at(e.x, e.y))) show_detail(ui);
}

// Charts: the jog moves the cursor, within the band (the SWR graph is the band), until a press moves the
// focus to the buttons (Back, the switch, the antenna type), where left and right pick one and press acts.
// Left past Back, or switching charts, gives the jog back to the cursor.
static void on_chart(ui_state_t *ui, ui_event_t e) {
  if (e.kind == UI_TOUCH) {
    int b = chart_button_at(e.x, e.y);
    if (b < 0) return;
    ui->focus = (unsigned)b;
  }
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) {
    if (ui->focus != CHART_FOCUS_CURSOR) {  // Back, the switch, the type
      if (e.kind == UI_LEFT) ui->focus--;  // left past Back: the cursor again
      if (e.kind == UI_RIGHT && ui->focus < CHART_FOCUS_TYPE) ui->focus++;
      return;
    }
    const preset_t *p = &presets[ui->selected];
    const unsigned n = ui->tune.count, c = ui->tune.cursor;
    if (n < 2) return;
    const unsigned next = e.kind == UI_LEFT ? (c ? c - 1 : 0) : (c + 1 < n ? c + 1 : c);
    const uint32_t hz = tune_hz(p->start, p->stop, n, next);
    uint32_t from, to;
    tune_graph_range(p->start, p->stop, p->low, p->high, &from, &to);
    if (hz >= from && hz <= to) ui->tune.cursor = next;  // not off the graph
    return;
  }
  if (e.kind != UI_PRESS && e.kind != UI_TOUCH) return;
  switch (ui->focus) {
    case CHART_FOCUS_CURSOR: ui->focus = CHART_FOCUS_BACK; break;
    case CHART_FOCUS_SWITCH: ui->smith = !ui->smith; ui->focus = CHART_FOCUS_CURSOR; break;
    case CHART_FOCUS_TYPE:  // the next type; stays focused, so presses go round
      if (ui->selected < ANTENNA_PRESETS) ui->antenna[ui->selected] = (uint8_t)((ui->antenna[ui->selected] + 1) % ANTENNA_TYPES);
      break;
    default: show_detail(ui); break;
  }
}

void controls_sweep(ui_state_t *ui, const float (*gamma)[2], unsigned count) {
  const bool sweeping = ui->screen == SCREEN_TUNE || ui->screen == SCREEN_CHART;
  if (!sweeping || gamma == NULL || count < 2) return;  // not sweeping, or the sweep didn't finish
  if (count > TUNE_POINTS) count = TUNE_POINTS;
  const bool first = ui->tune.count == 0;
  for (unsigned i = 0; i < count; i++) { ui->tune.gamma[i][0] = gamma[i][0]; ui->tune.gamma[i][1] = gamma[i][1]; }
  ui->tune.count = count;
  const preset_t *p = &presets[ui->selected];
  if (first || ui->tune.cursor >= count)  // the cursor starts at the band's middle
    ui->tune.cursor = tune_nearest(p->start, p->stop, count, p->low + (p->high - p->low) / 2);
  float high = TUNE_NO_READING;  // the highest SWR on the graph (the band's), for the chart's scale
  uint32_t from, to;
  tune_graph_range(p->start, p->stop, p->low, p->high, &from, &to);
  for (unsigned i = 0; i < count; i++) {
    const uint32_t hz = tune_hz(p->start, p->stop, count, i);
    const float swr = tune_swr(ui->tune.gamma[i]);
    if (hz >= from && hz <= to && swr > high) high = swr;
  }
  ui->tune.top = tune_scale(ui->tune.top, high);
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
  if ((wizard && !can_calibrate(ui)) || ((ui->screen == SCREEN_TUNE || ui->screen == SCREEN_CHART) && !can_tune(ui))) { show_detail(ui); return; }
  switch (ui->screen) {
    case SCREEN_PRESETS:       on_list(ui, e); break;
    case SCREEN_PRESET_DETAIL: on_detail(ui, e); break;
    case SCREEN_CAL_RANGE:     on_range(ui, e); break;
    case SCREEN_CAL_STEP:      on_step(ui, e); break;
    case SCREEN_CAL_DONE:      on_done(ui, e); break;
    case SCREEN_TUNE:          on_tune(ui, e); break;
    case SCREEN_CHART:         on_chart(ui, e); break;
  }
}

void controls_draw(const ui_state_t *ui) {
  switch (ui->screen) {
    case SCREEN_PRESETS:       draw_preset_list(&(preset_list_t){.selected = ui->selected}); break;
    case SCREEN_PRESET_DETAIL: draw_preset_detail(ui->selected, ui->focus, can_tune(ui), can_calibrate(ui)); break;
    case SCREEN_CAL_RANGE:     draw_cal_range(ui->selected, ui->focus); break;
    case SCREEN_CAL_STEP:      draw_cal_step(ui->range, ui->selected, ui->standard, ui->verdict, ui->focus); break;
    case SCREEN_CAL_DONE:      draw_cal_done(ui->range, ui->selected, ui->saved); break;
    case SCREEN_TUNE:          draw_tune(ui->selected, &ui->tune); break;
    case SCREEN_CHART:         draw_chart(ui); break;
  }
}
