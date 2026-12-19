#include <string.h>
/* Matchet's screens as a state machine. A touch does what the jog would: a tap on a row is the jog moved
 * there and pressed; a tap on a button is that button pressed. Left and right move the focus; press acts. */
#include "ui.h"
#include "screens.h"
#include "cal_ranges.h"
#include "cal_check.h"
#include "tune.h"
#include "check.h"
#include "port2.h"
#include "transformer.h"
#include "cable.h"
#include "sweep.h"
#include "../tables.h"

void controls_init(ui_state_t *ui, const nanovna_ops_t *ops) {
  *ui = (ui_state_t){.screen = SCREEN_HOME, .ops = ops};
  sweep_init(&ui->sweep);
  // Each band's antenna type starts as Dipole on the ham bands 160m to 6m (a wire at home), Other elsewhere:
  // 2m up, LoRa, CB, airband and receive bands are an HT's, a whip or a module's (user 2026-12-19).
  for (unsigned p = 0; p < PRESET_COUNT && p < ANTENNA_PRESETS; p++)
    ui->antenna[p] = strcmp(presets[p].group, "Ham") == 0 && presets[p].high <= 54000000 ? ANTENNA_DIPOLE : ANTENNA_OTHER;
}

static void move(unsigned *focus, ui_event_kind_t kind, unsigned last) {
  if (kind == UI_LEFT && *focus > 0) (*focus)--;
  if (kind == UI_RIGHT && *focus < last) (*focus)++;
}

static void show_detail(ui_state_t *ui) { ui->screen = SCREEN_PRESET_DETAIL; ui->focus = BUTTON_BACK; }

// Home: one column of buttons; the tools need sweeps, so without them Bands is all there is.
enum { HOME_BANDS, HOME_CHECK, HOME_TRANSFORMER, HOME_CABLE, HOME_CHART };
static const char *const home_labels[] = {"Bands", "Check all bands", "Test balun", "Cable check", "Chart"};
static const char *const check_menu_labels[] = {"HF bands", "VHF/UHF", "Back"};
#define CHECK_MENU_BACK 2

static const char *const settings_labels[] = {"Calibrate a range", "Touch calibration", "Firmware update", "Back"};

static bool can_tune(const ui_state_t *ui);
static bool can_calibrate(const ui_state_t *ui);
static bool has_settings(const ui_state_t *ui) { return ui->ops && (ui->ops->touch_cal || ui->ops->dfu || can_calibrate(ui)); }
// Home's buttons: Bands, the tools when there are sweeps, then Settings when there's anything in it.
static unsigned home_tools(const ui_state_t *ui) { return can_tune(ui) ? 5 : 1; }
static unsigned home_count(const ui_state_t *ui) { return home_tools(ui) + has_settings(ui); }
static unsigned home_settings(const ui_state_t *ui) { return home_tools(ui); }  // its place, when it's there
static void go_home(ui_state_t *ui, unsigned focus) { ui->screen = SCREEN_HOME; ui->focus = focus; }

static void start_check(ui_state_t *ui, unsigned set);

// A column of buttons: the jog moves the highlight, a tap picks; true when one is picked (in ui->focus).
static bool on_menu(ui_state_t *ui, ui_event_t e, unsigned count) {
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) { move(&ui->focus, e.kind, count - 1); return false; }
  if (e.kind == UI_TOUCH) {
    int at = menu_button_at(count, e.x, e.y);
    if (at < 0) return false;
    ui->focus = (unsigned)at;
  }
  return e.kind == UI_PRESS || e.kind == UI_TOUCH;
}

// Whether the choke and loss tests' sweep will be corrected at PORT 2: asked as the setup opens and at Start
// (the screens draw from the state alone).
static void ask_thru(ui_state_t *ui) {
  ui->transformer.thru = ui->ops->thru && ui->ops->thru(TRANSFORMER_START, TRANSFORMER_STOP);
}

static void on_home(ui_state_t *ui, ui_event_t e) {
  if (ui->focus >= home_count(ui)) ui->focus = HOME_BANDS;
  if (!on_menu(ui, e, home_count(ui))) return;
  if (ui->focus == home_settings(ui)) { ui->screen = SCREEN_SETTINGS; ui->focus = 0; }
  else if (ui->focus == HOME_BANDS) { ui->screen = SCREEN_PRESETS; ui->list_back = false; }
  else if (ui->focus == HOME_CHECK) { ui->screen = SCREEN_CHECK_MENU; ui->focus = 0; }
  else if (ui->focus == HOME_CHART) { ui->smith = false; ui->screen = SCREEN_SWEEP_SETUP; ui->focus = SWEEP_START; }
  else if (ui->focus == HOME_CABLE) { ui->screen = SCREEN_CABLE_SETUP; ui->focus = SETUP_FOCUS_FIRST; }
  else { ui->screen = SCREEN_TRANSFORMER_SETUP; ui->focus = SETUP_FOCUS_FIRST; ask_thru(ui); }
}

// Settings: Calibrate a range (the wide ranges: a band's own is on the band, user 2026-12-17), Touch
// calibration and Firmware update when the firmware gives them, then Back. ui->focus is the place among the
// buttons shown; `ids` says which each is (SETTINGS_).
enum { SETTINGS_CALIBRATE, SETTINGS_TOUCH, SETTINGS_DFU, SETTINGS_BACK };
#define SETTINGS_MAX 4
static unsigned settings_buttons(const ui_state_t *ui, unsigned *ids, const char **labels) {
  unsigned n = 0;
  if (can_calibrate(ui)) ids[n++] = SETTINGS_CALIBRATE;
  if (ui->ops->touch_cal) ids[n++] = SETTINGS_TOUCH;
  if (ui->ops->dfu) ids[n++] = SETTINGS_DFU;
  ids[n++] = SETTINGS_BACK;
  for (unsigned i = 0; labels && i < n; i++) labels[i] = settings_labels[ids[i]];
  return n;
}
// Where a Settings button is among those shown.
static unsigned settings_place(const ui_state_t *ui, unsigned id) {
  unsigned ids[SETTINGS_MAX], n = settings_buttons(ui, ids, NULL), i = 0;
  while (i < n && ids[i] != id) i++;
  return i < n ? i : 0;
}
static void on_settings(ui_state_t *ui, ui_event_t e) {
  unsigned ids[SETTINGS_MAX];
  const unsigned n = settings_buttons(ui, ids, NULL);
  if (!on_menu(ui, e, n)) return;
  if (ids[ui->focus] == SETTINGS_CALIBRATE) { ui->screen = SCREEN_CAL_RANGE; ui->focus = 0; ui->cal_from_settings = true; }
  else if (ids[ui->focus] == SETTINGS_TOUCH) ui->ops->touch_cal();  // the firmware redraws after it
  else if (ids[ui->focus] == SETTINGS_DFU) { ui->screen = SCREEN_DFU_ASK; ui->focus = 0; }
  else go_home(ui, home_settings(ui));
}

// The firmware update question: Back (focused) or Enter; only Enter goes on.
static void on_dfu_ask(ui_state_t *ui, ui_event_t e) {
  if (!on_menu(ui, e, 2)) return;
  if (ui->focus == 1) ui->ops->dfu();
  ui->screen = SCREEN_SETTINGS;  // after Back (on the NanoVNA, Enter doesn't return): on Firmware update
  ui->focus = settings_place(ui, SETTINGS_DFU);
}

static void on_check_menu(ui_state_t *ui, ui_event_t e) {
  if (!on_menu(ui, e, CHECK_MENU_BACK + 1)) return;
  if (ui->focus == CHECK_MENU_BACK) go_home(ui, HOME_CHECK);
  else start_check(ui, ui->focus == 0 ? CHECK_HF : CHECK_VHF);
}

// The list's rows: Back, then the presets; the jog goes up from the first preset to Back.
static unsigned list_row(const ui_state_t *ui) { return ui->list_back ? 0 : ui->selected + 1; }
static void set_list_row(ui_state_t *ui, unsigned row) {
  ui->list_back = row == 0;
  if (row) ui->selected = row - 1;
}

static void on_list(ui_state_t *ui, ui_event_t e) {
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) {
    unsigned row = list_row(ui);
    move(&row, e.kind, PRESET_COUNT);
    set_list_row(ui, row);
    ui->list_top = (uint8_t)preset_list_fit(ui->list_top, row);
  }
  if (e.kind == UI_TOUCH) {
    const preset_list_t list = {.selected = ui->selected, .back = ui->list_back, .top = ui->list_top};
    int row = preset_list_row_at(&list, e.x, e.y);
    if (row == PRESET_LIST_ABOVE || row == PRESET_LIST_BELOW) {  // page; the highlight to the first row shown
      unsigned lit;
      ui->list_top = (uint8_t)preset_list_page(preset_list_fit(ui->list_top, list_row(ui)), row == PRESET_LIST_BELOW, &lit);
      set_list_row(ui, lit);
      return;
    }
    if (row < 0) return;
    set_list_row(ui, (unsigned)row);
  }
  if (e.kind != UI_PRESS && e.kind != UI_TOUCH) return;
  if (ui->list_back) { ui->list_back = false; go_home(ui, HOME_BANDS); }
  else show_detail(ui);
}

static bool can_tune(const ui_state_t *ui) { return ui->ops && ui->ops->tune; }
static bool can_calibrate(const ui_state_t *ui) { return ui->ops && ui->ops->measure; }

// The wizard's steps for range `r`, from step 1 (OPEN).
static void start_steps(ui_state_t *ui, unsigned r) {
  ui->range = r;
  ui->standard = STANDARD_OPEN;
  ui->verdict = MEASURED;
  ui->measured = false;
  ui->screen = SCREEN_CAL_STEP;
  ui->focus = 0;
}

// Cancel or done: back where the wizard came from, the band or Settings.
static void leave_wizard(ui_state_t *ui) {
  if (!ui->cal_from_settings) { show_detail(ui); return; }
  ui->screen = SCREEN_SETTINGS;
  ui->focus = settings_place(ui, SETTINGS_CALIBRATE);
}

// What each slot holds; false when the firmware can't say.
static bool read_slots(const ui_state_t *ui, cal_slot_t *slots) {
  if (!ui->ops || !ui->ops->slot) return false;
  for (unsigned i = 0; i < CAL_RANGE_COUNT; i++) slots[i].saved = ui->ops->slot(i, &slots[i].start, &slots[i].stop);
  return true;
}

// The slot offered for a band's calibration: the one holding this band's already, else the first empty one,
// else the last (the one-band slot).
static unsigned offered_slot(const ui_state_t *ui) {
  cal_slot_t slots[CAL_RANGE_COUNT];
  if (!read_slots(ui, slots)) return CAL_RANGE_ONE_BAND;
  const cal_range_t own = cal_range(CAL_RANGE_ONE_BAND, ui->selected);
  for (unsigned i = 0; i < CAL_RANGE_COUNT; i++)
    if (slots[i].saved && slots[i].start == own.start && slots[i].stop == own.stop) return i;
  for (unsigned i = 0; i < CAL_RANGE_COUNT; i++) if (!slots[i].saved) return i;
  return CAL_RANGE_ONE_BAND;
}

// A band's slots, then Cancel: pressing a slot starts the band's own calibration, to be saved there.
static void on_slot(ui_state_t *ui, ui_event_t e) {
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) move(&ui->focus, e.kind, CAL_RANGE_COUNT);
  if (e.kind == UI_TOUCH) {
    int row = cal_slot_row_at(e.x, e.y);
    if (row < 0) return;
    ui->focus = (unsigned)row;
  }
  if (e.kind != UI_PRESS && e.kind != UI_TOUCH) return;
  if (ui->focus == CAL_RANGE_COUNT) { show_detail(ui); return; }  // Cancel: nothing measured yet
  ui->slot = ui->focus;
  start_steps(ui, CAL_RANGE_ONE_BAND);
}

// The detail screen's buttons that are there, in jog order: Back, Chart, Calibrate.
static unsigned detail_buttons(const ui_state_t *ui, unsigned *ids) {
  unsigned n = 0;
  ids[n++] = BUTTON_BACK;
  if (can_tune(ui)) ids[n++] = BUTTON_CHART;
  if (can_calibrate(ui)) ids[n++] = BUTTON_CALIBRATE;
  return n;
}

// The chart sweeps the preset's range over and over; it opens on the SWR graph (its switch gives Smith).
static void start_chart(ui_state_t *ui) {
  const preset_t *p = &presets[ui->selected];
  ui->screen = SCREEN_CHART;
  ui->focus = CHART_FOCUS_CURSOR;
  ui->smith = false;
  ui->tune.count = 0;
  ui->tune.top = 0;
  ui->tune.over = false;
  ui->tune.cursor = 0;
  ui->ops->tune(p->start, p->stop);
}

static void on_detail(ui_state_t *ui, ui_event_t e) {
  unsigned ids[3], n = detail_buttons(ui, ids), at = 0;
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
    case BUTTON_CHART: start_chart(ui); break;
    case BUTTON_CALIBRATE:  // the band chosen: its own sweep; first, which slot to save it in (user 2026-12-17)
      ui->cal_from_settings = false;
      ui->screen = SCREEN_CAL_SLOT;
      ui->focus = offered_slot(ui);
      break;
    default: ui->screen = SCREEN_PRESETS; break;
  }
}

// Charts: the jog moves the cursor, within the band (the SWR graph is the band), until a press moves the
// focus to the buttons (Back, the switch, the antenna type), where left and right pick one and press acts.
// Left past Back, or switching charts, gives the jog back to the cursor.
// Home's charts (SCREEN_SWEEP) are the same over any range: the cursor goes anywhere in the sweep, there's no
// antenna type, and Back returns to their setup.
static void on_chart(ui_state_t *ui, ui_event_t e) {
  const bool any = ui->screen == SCREEN_SWEEP;
  const unsigned last = any ? CHART_FOCUS_SWITCH : CHART_FOCUS_FIELD;  // Field: a band's only
  if (e.kind == UI_TOUCH) {
    // A tap on the SWR graph puts the cursor on the point nearest it (not the Smith chart: a spot there
    // isn't a frequency), and gives the jog back to the cursor.
    uint32_t start, stop, from, to, hz;
    if (any) { start = from = ui->sweep.start; stop = to = ui->sweep.stop; }
    else {
      const preset_t *p = &presets[ui->selected];
      start = p->start; stop = p->stop;
      tune_graph_range(p->start, p->stop, p->low, p->high, &from, &to);
    }
    if (!ui->smith && ui->tune.count >= 2 && chart_tap_hz(e.x, e.y, from, to, &hz)) {
      ui->tune.cursor = tune_nearest(start, stop, ui->tune.count, hz);
      ui->focus = CHART_FOCUS_CURSOR;
      return;
    }
    int b = chart_button_at(e.x, e.y);
    if (b < 0 || (unsigned)b > last) return;
    ui->focus = (unsigned)b;
  }
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) {
    if (ui->focus != CHART_FOCUS_CURSOR) {  // Back, the switch, the type
      if (e.kind == UI_LEFT) ui->focus--;  // left past Back: the cursor again
      if (e.kind == UI_RIGHT && ui->focus < last) ui->focus++;
      return;
    }
    const unsigned n = ui->tune.count, c = ui->tune.cursor;
    if (n < 2) return;
    const unsigned next = e.kind == UI_LEFT ? (c ? c - 1 : 0) : (c + 1 < n ? c + 1 : c);
    if (any) { ui->tune.cursor = next; return; }
    const preset_t *p = &presets[ui->selected];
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
    case CHART_FOCUS_FIELD: ui->screen = SCREEN_FIELD; break;  // the same sweep and cursor, drawn big
    default:
      if (!any) { show_detail(ui); break; }
      if (ui->ops->stop) ui->ops->stop();  // any range can reach far outside the bands: no more sweeps of it
      ui->screen = SCREEN_SWEEP_SETUP;
      ui->focus = SWEEP_FOCUS_CHART;
      break;
  }
}

// The Field view: a press or a tap anywhere goes back to the Chart, Field still focused; turning does nothing
// (a knob nudged in a pocket mustn't leave it).
static void on_field(ui_state_t *ui, ui_event_t e) {
  if (e.kind != UI_PRESS && e.kind != UI_TOUCH) return;
  ui->screen = SCREEN_CHART;
  ui->focus = CHART_FOCUS_FIELD;
}

// Antenna Check: sweep each band of the set in turn (one finished sweep each), then stay on the last.
static void sweep_check_band(ui_state_t *ui) {
  const preset_t *p = &presets[ui->check.preset[ui->check.at]];
  ui->ops->tune(p->start, p->stop);
}

static void start_check(ui_state_t *ui, unsigned set) {
  unsigned at[CHECK_BANDS_MAX];
  check_t *c = &ui->check;
  c->set = (uint8_t)set;
  c->count = (uint8_t)check_set(set, at);
  c->at = 0;
  for (unsigned i = 0; i < c->count; i++) c->preset[i] = (uint8_t)at[i];
  ui->screen = SCREEN_CHECK;
  ui->focus = CHECK_FOCUS_BACK(c->count);
  if (c->count) sweep_check_band(ui);
}

// A band's verdict from its finished sweep: the best SWR inside it, and where the sweep's lowest point is.
static void check_band_done(ui_state_t *ui, const float (*gamma)[2], unsigned count) {
  check_t *c = &ui->check;
  const preset_t *p = &presets[c->preset[c->at]];
  uint32_t from, to;
  tune_graph_range(p->start, p->stop, p->low, p->high, &from, &to);
  float best = TUNE_NO_READING;
  for (unsigned i = 0; i < count; i++) {
    const uint32_t hz = tune_hz(p->start, p->stop, count, i);
    const float swr = tune_swr(gamma[i]);
    if (hz >= from && hz <= to && swr >= 1.0f && (best < 1.0f || swr < best)) best = swr;
  }
  c->best[c->at] = best;
  const dip_t dip = tune_dip(gamma, count);
  // Where the dip is, only when the band isn't already good: under 1.5 there's nothing to trim.
  const dip_side_t side = dip.found && dip.swr < 9.995f && best >= 1.5f ? tune_side(tune_hz(p->start, p->stop, count, dip.index), p->low, p->high) : DIP_IN;
  c->dip[c->at] = (uint8_t)(side == DIP_BELOW ? CHECK_DIP_BELOW : side == DIP_ABOVE ? CHECK_DIP_ABOVE : CHECK_DIP_IN);
  c->at++;
  if (c->at < c->count) sweep_check_band(ui);
}

// The check: the jog over its rows, Back and Again; a finished row opens its band's Chart.
static void on_check(ui_state_t *ui, ui_event_t e) {
  check_t *c = &ui->check;
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) { move(&ui->focus, e.kind, CHECK_FOCUS_AGAIN(c->count)); return; }
  if (e.kind == UI_TOUCH) {
    int at = check_touch_at(c->count, e.x, e.y);
    if (at < 0) return;
    ui->focus = (unsigned)at;
  }
  if (e.kind != UI_PRESS && e.kind != UI_TOUCH) return;
  if (ui->focus == CHECK_FOCUS_BACK(c->count)) { ui->screen = SCREEN_CHECK_MENU; ui->focus = c->set == CHECK_VHF; return; }
  if (ui->focus == CHECK_FOCUS_AGAIN(c->count)) { start_check(ui, c->set); return; }
  if (ui->focus >= c->at) return;  // not swept yet
  ui->selected = c->preset[ui->focus];
  start_chart(ui);  // a band's row: its SWR graph
}

// A test's setup, knob style: tilting turns the lit option, press moves on (each of the `rows` options, then
// Start); on the buttons tilting moves, and left past Back returns to the first option. Nothing sweeps
// until Start. `turn` steps an option by +-1; `start` begins the test.
static void on_setup(ui_state_t *ui, ui_event_t e, unsigned rows, void (*turn)(ui_state_t *, unsigned, int), unsigned home,
                     void (*start)(ui_state_t *)) {
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) {
    const int by = e.kind == UI_RIGHT ? 1 : -1;
    if (ui->focus < rows) turn(ui, ui->focus, by);
    else if (ui->focus == SETUP_FOCUS_BACK) ui->focus = by > 0 ? SETUP_FOCUS_START : SETUP_FOCUS_FIRST;
    else if (by < 0) ui->focus = SETUP_FOCUS_BACK;
    return;
  }
  if (e.kind == UI_TOUCH) {
    int at = setup_touch_at(e.x, e.y);
    if (at < 0 || (at <= SETUP_FOCUS_THIRD && (unsigned)at >= rows)) return;  // no option there
    ui->focus = (unsigned)at;
    if (at <= SETUP_FOCUS_THIRD) { turn(ui, (unsigned)at, 1); return; }
  }
  if (e.kind != UI_PRESS && e.kind != UI_TOUCH) return;
  if (ui->focus < rows) ui->focus = ui->focus + 1 < rows ? ui->focus + 1 : SETUP_FOCUS_START;
  else if (ui->focus == SETUP_FOCUS_BACK) go_home(ui, home);
  else start(ui);
}

static uint8_t wrap(unsigned value, int by, unsigned count) { return (uint8_t)(((int)value + (int)count + by) % (int)count); }

// Test balun: what's tested; for the transformer then the ratio (a new one starts on its ideal resistor) and
// the resistor.
static void turn_transformer(ui_state_t *ui, unsigned option, int by) {
  transformer_t *t = &ui->transformer;
  if (option == 0) t->what = wrap(t->what, by, BALUN_WHATS);
  else if (option == 1) { t->ratio = wrap(t->ratio, by, TRANSFORMER_RATIOS); t->resistor = 0; }
  else t->resistor = wrap(t->resistor, by, transformer_resistors(t->ratio));
}
static void start_transformer(ui_state_t *ui) {
  ui->transformer.swept = ui->transformer.nothing = false;
  ask_thru(ui);
  ui->screen = SCREEN_TRANSFORMER;
  ui->ops->tune(TRANSFORMER_START, TRANSFORMER_STOP);
}
static void on_transformer_setup(ui_state_t *ui, ui_event_t e) {
  on_setup(ui, e, ui->transformer.what == BALUN_TRANSFORMER ? 3 : 1, turn_transformer, HOME_TRANSFORMER, start_transformer);
}

// The cable check: the coax, then the longest cable.
static void turn_cable(ui_state_t *ui, unsigned option, int by) {
  cable_t *c = &ui->cable;
  if (option == 0) c->coax = wrap(c->coax, by, CABLE_COAXES);
  else c->longest = wrap(c->longest, by, CABLE_LONGESTS);
}
static void start_cable(ui_state_t *ui) {
  ui->cable.swept = ui->cable.echoes = false;
  ui->focus = CABLE_FOCUS_BACK;
  ui->screen = SCREEN_CABLE;
  ui->ops->tune(CABLE_START, cable_stop(ui->cable.coax, ui->cable.longest));
}
static void on_cable_setup(ui_state_t *ui, ui_event_t e) { on_setup(ui, e, 2, turn_cable, HOME_CABLE, start_cable); }

// The result: Back is its only button. Leaving stops the sweep, which goes well outside the bands.
static void leave_test(ui_state_t *ui, screen_t setup) {
  if (ui->ops->stop) ui->ops->stop();
  ui->screen = setup;
  ui->focus = SETUP_FOCUS_FIRST;
}

// The cable check's result: Back, and the switch between the length and the echoes (distance to fault).
static void on_cable_result(ui_state_t *ui, ui_event_t e) {
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) { move(&ui->focus, e.kind, CABLE_FOCUS_SWITCH); return; }
  if (e.kind == UI_TOUCH) {
    int at = cable_button_at(e.x, e.y);
    if (at < 0) return;
    ui->focus = (unsigned)at;
  }
  if (e.kind != UI_PRESS && e.kind != UI_TOUCH) return;
  if (ui->focus == CABLE_FOCUS_SWITCH) ui->cable.echoes = !ui->cable.echoes;
  else leave_test(ui, SCREEN_CABLE_SETUP);
}

// The number pad for Home's chart's Start or Stop (user 2026-12-19): turn and press, or tap the keys.
static void on_keypad(ui_state_t *ui, ui_event_t e) {
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) {
    move(&ui->focus, e.kind, KEYPAD_OK);
    return;
  }
  if (e.kind == UI_TOUCH) {
    const int at = keypad_key_at(e.x, e.y);
    if (at < 0) return;
    ui->focus = (unsigned)at;
  }
  if (e.kind != UI_PRESS && e.kind != UI_TOUCH) return;
  if (ui->focus < KEYPAD_CANCEL) {
    sweep_pad_key(ui->pad, KEYPAD_CHARS[ui->focus]);
    ui->pad_says = SWEEP_PAD_OK;
    return;
  }
  if (ui->focus == KEYPAD_OK) {
    uint32_t hz;
    ui->pad_says = (uint8_t)sweep_pad_value(&ui->sweep, ui->pad_for, ui->pad, &hz);
    if (ui->pad_says != SWEEP_PAD_OK) return;
    if (ui->pad_for == SWEEP_START) ui->sweep.start = hz;
    else ui->sweep.stop = hz;
  }
  ui->screen = SCREEN_SWEEP_SETUP;  // OK or Cancel
  ui->focus = ui->pad_for;
}

// The transformer's result.
static void on_test_result(ui_state_t *ui, ui_event_t e, screen_t setup) {
  if (e.kind == UI_TOUCH && !transformer_back_at(e.x, e.y)) return;
  if (e.kind != UI_PRESS && e.kind != UI_TOUCH) return;
  leave_test(ui, setup);
}

// Home's charts' setup: Start, Stop and Step turned knob style (sweep.h), press moves on, then Back and Chart.
static void on_sweep_setup(ui_state_t *ui, ui_event_t e) {
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) {
    const int by = e.kind == UI_RIGHT ? 1 : -1;
    if (ui->focus <= SWEEP_STEP) sweep_turn(&ui->sweep, ui->focus, by);
    else if (ui->focus == SWEEP_FOCUS_BACK) ui->focus = by > 0 ? SWEEP_FOCUS_CHART : SWEEP_START;
    else if (by < 0) ui->focus = SWEEP_FOCUS_BACK;
    return;
  }
  if (e.kind == UI_TOUCH) {
    int by;
    int at = sweep_setup_touch_at(e.x, e.y, &by);
    if (at < 0) return;
    ui->focus = (unsigned)at;
    // A row: - or + steps it as tilting does; Start's or Stop's value opens the number pad; elsewhere on it,
    // it's only lit, for the jog.
    if (at <= SWEEP_STEP) {
      if (by == SWEEP_TAP_VALUE && at != SWEEP_STEP) {
        ui->screen = SCREEN_KEYPAD;
        ui->pad_for = (uint8_t)at;
        ui->pad[0] = 0;
        ui->pad_says = SWEEP_PAD_OK;
        ui->focus = 0;
      } else if (by == 1 || by == -1) {
        sweep_turn(&ui->sweep, (unsigned)at, by);
      }
      return;
    }
  }
  if (e.kind != UI_PRESS && e.kind != UI_TOUCH) return;
  if (ui->focus < SWEEP_STEP) ui->focus++;
  else if (ui->focus == SWEEP_STEP) ui->focus = SWEEP_FOCUS_CHART;
  else if (ui->focus == SWEEP_FOCUS_BACK) go_home(ui, HOME_CHART);
  else {
    sweep_turn(&ui->sweep, SWEEP_STEP, 0);  // a range from a stray write put right before it's swept
    ui->screen = SCREEN_SWEEP;
    ui->focus = CHART_FOCUS_CURSOR;
    ui->tune.count = 0;
    ui->tune.top = 0;
    ui->tune.over = false;
    ui->tune.cursor = 0;
    ui->ops->tune(ui->sweep.start, ui->sweep.stop);
  }
}

bool controls_sweep_range(const ui_state_t *ui, uint32_t *start, uint32_t *stop) {
  if (ui->screen == SCREEN_SWEEP) { *start = ui->sweep.start; *stop = ui->sweep.stop; return true; }
  if (ui->screen == SCREEN_TRANSFORMER) { *start = TRANSFORMER_START; *stop = TRANSFORMER_STOP; return true; }
  if (ui->screen == SCREEN_CABLE) { *start = CABLE_START; *stop = cable_stop(ui->cable.coax, ui->cable.longest); return true; }
  const preset_t *p;
  if (ui->screen == SCREEN_CHART || ui->screen == SCREEN_FIELD) p = &presets[ui->selected < PRESET_COUNT ? ui->selected : 0];
  else if (ui->screen == SCREEN_CHECK && ui->check.at < ui->check.count) p = &presets[ui->check.preset[ui->check.at]];
  else if (ui->screen == SCREEN_CHECK && ui->check.count) p = &presets[ui->check.preset[ui->check.count - 1]];  // stays on the last
  else return false;
  *start = p->start;
  *stop = p->stop;
  return true;
}

void controls_sweep_s21(ui_state_t *ui, const float (*s21)[2], unsigned count) {
  transformer_t *t = &ui->transformer;
  if (s21 == NULL || count < 2 || ui->screen != SCREEN_TRANSFORMER || t->what == BALUN_TRANSFORMER) return;
  t->nothing = t->what == BALUN_CHOKE ? !choke_read(s21, count, t->value, t->grade)
                                      : !loss_read(s21, count, t->what == BALUN_LOSS_PAIR, t->value, t->grade);
  t->swept = true;
}

void controls_sweep(ui_state_t *ui, const float (*gamma)[2], unsigned count) {
  if (gamma == NULL || count < 2) return;  // the sweep didn't finish
  if (ui->screen == SCREEN_CHECK) {
    if (ui->check.at < ui->check.count) check_band_done(ui, gamma, count);
    return;
  }
  if (ui->screen == SCREEN_TRANSFORMER) {
    if (ui->transformer.what != BALUN_TRANSFORMER) return;  // its S21: controls_sweep_s21
    transformer_read(gamma, count, ui->transformer.swr, &ui->transformer.nothing);
    ui->transformer.swept = true;
    return;
  }
  if (ui->screen == SCREEN_CABLE) {
    cable_analyze(gamma, count, CABLE_START, cable_stop(ui->cable.coax, ui->cable.longest), cable_vf(ui->cable.coax), &ui->cable);
    ui->cable.swept = true;
    // Kept for the echo view, worked out when it's drawn: Tune and Chart's buffer, idle on this screen.
    ui->tune.count = count < TUNE_POINTS ? count : TUNE_POINTS;
    memcpy(ui->tune.gamma, gamma, ui->tune.count * sizeof ui->tune.gamma[0]);
    return;
  }
  if (ui->screen != SCREEN_CHART && ui->screen != SCREEN_FIELD && ui->screen != SCREEN_SWEEP) return;  // not sweeping
  if (count > TUNE_POINTS) count = TUNE_POINTS;
  const bool first = ui->tune.count == 0;
  for (unsigned i = 0; i < count; i++) { ui->tune.gamma[i][0] = gamma[i][0]; ui->tune.gamma[i][1] = gamma[i][1]; }
  ui->tune.count = count;
  // The graph: a band's, or the whole of a Home chart's sweep.
  const preset_t *p = &presets[ui->selected];
  uint32_t start = p->start, stop = p->stop, from, to;
  if (ui->screen == SCREEN_SWEEP) { start = from = ui->sweep.start; stop = to = ui->sweep.stop; }
  else tune_graph_range(p->start, p->stop, p->low, p->high, &from, &to);
  if (first || ui->tune.cursor >= count)  // the cursor starts at the graph's middle
    ui->tune.cursor = tune_nearest(start, stop, count, from + (to - from) / 2);
  float high = TUNE_NO_READING;  // the highest SWR on the graph, for the chart's scale
  for (unsigned i = 0; i < count; i++) {
    const uint32_t hz = tune_hz(start, stop, count, i);
    const float swr = tune_swr(ui->tune.gamma[i]);
    if (hz >= from && hz <= to && swr > high) high = swr;
  }
  ui->tune.top = tune_scale(ui->tune.over ? 0 : ui->tune.top, high);
  if (high >= 1.0f) ui->tune.over = high > 10.0f;  // no reading changes nothing, as for the scale
}

// Settings' list: the wide ranges, then Cancel (CAL_RANGE_ONE_BAND's place).
static void on_range(ui_state_t *ui, ui_event_t e) {
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) move(&ui->focus, e.kind, CAL_RANGE_ONE_BAND);
  if (e.kind == UI_TOUCH) {
    int row = cal_range_row_at(e.x, e.y);
    if (row < 0) return;
    ui->focus = (unsigned)row;
  }
  if (e.kind != UI_PRESS && e.kind != UI_TOUCH) return;
  if (ui->focus == CAL_RANGE_ONE_BAND) { leave_wizard(ui); return; }  // Cancel: nothing measured yet
  ui->slot = ui->focus;  // a wide range is saved in its own slot
  start_steps(ui, ui->focus);
}

static void cancel_wizard(ui_state_t *ui) {
  if (ui->measured) ui->ops->cancel();
  leave_wizard(ui);
}

// The last step measured or skipped: saved to the range's slot, or the one before put back if that fails.
static void save_calibration(ui_state_t *ui) {
  cal_range_t r = cal_range(ui->range, ui->selected);
  ui->saved = ui->ops->save(ui->slot, r.start, r.stop);
  if (!ui->saved) ui->ops->cancel();
  ui->screen = SCREEN_CAL_DONE;
  ui->focus = 0;
}

static void measure_step(ui_state_t *ui) {
  cal_range_t r = cal_range(ui->range, ui->selected);
  ui->measured = true;  // even a measurement not taken has swept with the calibration being collected
  ui->verdict = ui->ops->measure(ui->standard, r.start, r.stop);
  if (ui->verdict == OPEN_READ_LIKE_LOAD) ui->standard = STANDARD_OPEN;  // found at SHORT: step 1 again
  if (ui->verdict != MEASURED) return;
  if (ui->standard != STANDARD_THRU) { ui->standard++; ui->focus = 0; return; }
  save_calibration(ui);
}

// Measure and Cancel; THRU (optional) has Skip between them.
static void on_step(ui_state_t *ui, ui_event_t e) {
  const bool thru = ui->standard == STANDARD_THRU;
  if (e.kind == UI_LEFT || e.kind == UI_RIGHT) move(&ui->focus, e.kind, thru ? 2 : 1);
  if (e.kind == UI_TOUCH) {
    int b = cal_step_button_at(e.x, e.y, thru);
    if (b < 0) return;
    ui->focus = (unsigned)b;
  }
  if (e.kind != UI_PRESS && e.kind != UI_TOUCH) return;
  if (ui->focus == 0) measure_step(ui);
  else if (thru && ui->focus == 1) save_calibration(ui);
  else cancel_wizard(ui);
}

// What the focused range's slot holds, for the range screen (NULL when the firmware can't say).
static const cal_slot_t *focused_slot(const ui_state_t *ui, cal_slot_t *out) {
  if (!ui->ops || !ui->ops->slot || ui->focus >= CAL_RANGE_ONE_BAND) return NULL;
  out->saved = ui->ops->slot(ui->focus, &out->start, &out->stop);
  return out;
}

static void on_done(ui_state_t *ui, ui_event_t e) {
  if (e.kind == UI_PRESS || (e.kind == UI_TOUCH && cal_done_button_at(e.x, e.y))) leave_wizard(ui);
}

void controls_event(ui_state_t *ui, ui_event_t e) {
  if (ui->selected >= PRESET_COUNT) ui->selected = 0;
  const bool wizard = ui->screen == SCREEN_CAL_SLOT || ui->screen == SCREEN_CAL_RANGE || ui->screen == SCREEN_CAL_STEP ||
                      ui->screen == SCREEN_CAL_DONE;
  const bool sweeps = ui->screen == SCREEN_CHART || ui->screen == SCREEN_FIELD || ui->screen == SCREEN_CHECK ||
                      ui->screen == SCREEN_CHECK_MENU ||
                      ui->screen == SCREEN_TRANSFORMER_SETUP || ui->screen == SCREEN_TRANSFORMER ||
                      ui->screen == SCREEN_CABLE_SETUP || ui->screen == SCREEN_CABLE ||
                      ui->screen == SCREEN_SWEEP_SETUP || ui->screen == SCREEN_KEYPAD || ui->screen == SCREEN_SWEEP;
  if ((wizard && !can_calibrate(ui)) || (sweeps && !can_tune(ui))) { show_detail(ui); return; }
  switch (ui->screen) {
    case SCREEN_HOME:          on_home(ui, e); break;
    case SCREEN_CHECK_MENU:    on_check_menu(ui, e); break;
    case SCREEN_SETTINGS:      on_settings(ui, e); break;
    case SCREEN_DFU_ASK:       on_dfu_ask(ui, e); break;
    case SCREEN_PRESETS:       on_list(ui, e); break;
    case SCREEN_PRESET_DETAIL: on_detail(ui, e); break;
    case SCREEN_CAL_SLOT:      on_slot(ui, e); break;
    case SCREEN_CAL_RANGE:     on_range(ui, e); break;
    case SCREEN_CAL_STEP:      on_step(ui, e); break;
    case SCREEN_CAL_DONE:      on_done(ui, e); break;
    case SCREEN_CHART:         on_chart(ui, e); break;
    case SCREEN_CHECK:         on_check(ui, e); break;
    case SCREEN_TRANSFORMER_SETUP: on_transformer_setup(ui, e); break;
    case SCREEN_TRANSFORMER:   on_test_result(ui, e, SCREEN_TRANSFORMER_SETUP); break;
    case SCREEN_CABLE_SETUP:   on_cable_setup(ui, e); break;
    case SCREEN_CABLE:         on_cable_result(ui, e); break;
    case SCREEN_SWEEP_SETUP:   on_sweep_setup(ui, e); break;
    case SCREEN_KEYPAD:        on_keypad(ui, e); break;
    case SCREEN_SWEEP:         on_chart(ui, e); break;
    case SCREEN_FIELD:         on_field(ui, e); break;
  }
}

void controls_draw(const ui_state_t *ui) {
  switch (ui->screen) {
    case SCREEN_HOME:          { const char *labels[7];
                                 for (unsigned i = 0; i < home_tools(ui); i++) labels[i] = home_labels[i];
                                 labels[home_settings(ui)] = "Settings";
                                 draw_menu("Matchet " MATCHET_VERSION, labels, home_count(ui), ui->focus); draw_battery(ui->battery_mv); } break;
    case SCREEN_SETTINGS:      { unsigned ids[SETTINGS_MAX]; const char *labels[SETTINGS_MAX];
                                 draw_menu("Settings", labels, settings_buttons(ui, ids, labels), ui->focus); } break;
    case SCREEN_DFU_ASK:       draw_dfu_ask(ui->focus); break;
    case SCREEN_CHECK_MENU:    draw_menu("Check all bands", check_menu_labels, CHECK_MENU_BACK + 1, ui->focus); break;
    case SCREEN_PRESETS:       { const preset_list_t list = {.selected = ui->selected, .back = ui->list_back, .top = ui->list_top};
                                 draw_preset_list(&list); } break;
    case SCREEN_PRESET_DETAIL: draw_preset_detail(ui->selected, ui->focus, can_tune(ui), can_calibrate(ui)); break;
    case SCREEN_CAL_RANGE:     { cal_slot_t slot; draw_cal_range(ui->selected, ui->focus, focused_slot(ui, &slot)); } break;
    case SCREEN_CAL_SLOT:      { cal_slot_t slots[CAL_RANGE_COUNT];
                                 draw_cal_slot(ui->selected, ui->focus, read_slots(ui, slots) ? slots : NULL); } break;
    case SCREEN_CAL_STEP:      draw_cal_step(ui->range, ui->selected, ui->standard, ui->verdict, ui->focus,
                                             !ui->measured && ui->ops->slot_in_use && ui->ops->slot_in_use() < 0); break;
    case SCREEN_CAL_DONE:      draw_cal_done(ui->range, ui->selected, ui->slot, ui->saved); break;
    case SCREEN_CHART:         draw_chart(ui); break;
    case SCREEN_CHECK:         draw_check(ui); break;
    case SCREEN_TRANSFORMER_SETUP: draw_transformer_setup(ui); break;
    case SCREEN_TRANSFORMER:   draw_transformer(ui); break;
    case SCREEN_CABLE_SETUP:   draw_cable_setup(ui); break;
    case SCREEN_CABLE:         draw_cable(ui); break;
    case SCREEN_SWEEP_SETUP:   draw_sweep_setup(ui); break;
    case SCREEN_KEYPAD:        draw_keypad(ui); break;
    case SCREEN_SWEEP:         draw_chart(ui); break;
    case SCREEN_FIELD:         draw_field(ui); break;
  }
}
