/*
 * The calibration wizard (Radio repo, matchet/docs/plans/handheld-ui.md, wizard criteria 1-3, 5, 6; seam 2):
 *   make -C matchet wizard-test
 * The hardware is a fake nanovna_ops_t: it records what the wizard asks for and answers with scripted
 * verdicts. Ranges: the user's choice of 2026-12-14 (HF 1.7-56, VHF 78-232, UHF 410-482, LoRa/33cm
 * 874-956 MHz, and one band).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../sim/sim.h"
#include "../ui/ui.h"
#include "../ui/cal_ranges.h"
#include "../ui/cal_check.h"
#include "../ui/screens.h"
#include "../tables.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                                             printf(__VA_ARGS__); printf("\n"); } } while (0)

// The fake hardware.
static struct {
  char calls[32][48];
  unsigned count;
  cal_verdict_t script[8];  // verdicts to answer, in order; MEASURED once they run out
  unsigned scripted, used;
  bool save_ok;
} fake;

static void call(const char *what) { if (fake.count < 32) snprintf(fake.calls[fake.count++], 48, "%s", what); }

static cal_verdict_t fake_measure(standard_t s, uint32_t start, uint32_t stop) {
  char c[48];
  static const char *const names[] = {"open", "short", "load", "thru"};
  snprintf(c, sizeof c, "measure %s %u-%u", names[s],
           (unsigned)start, (unsigned)stop);
  call(c);
  return fake.used < fake.scripted ? fake.script[fake.used++] : MEASURED;
}

static bool fake_save(unsigned slot, uint32_t start, uint32_t stop) {
  char c[48];
  snprintf(c, sizeof c, "save %u %u-%u", slot, (unsigned)start, (unsigned)stop);
  call(c);
  return fake.save_ok;
}

static void fake_cancel(void) { call("cancel"); }

// What the slots hold: slot 0 1.8-30 MHz, the rest empty; the calibration in use came from slot 0.
static int in_use = 0;
static uint32_t band_start, band_stop;  // slot 5 (index 4): empty while band_stop is 0
static bool full;                      // every slot holds something (slots 2-4: 1-2 MHz)
static bool fake_slot(unsigned slot, uint32_t *start, uint32_t *stop) {
  if (slot == CAL_RANGE_ONE_BAND && band_stop) { *start = band_start; *stop = band_stop; return true; }
  if (full && slot != 0 && slot != CAL_RANGE_ONE_BAND) { *start = 1000000; *stop = 2000000; return true; }
  if (full && slot == CAL_RANGE_ONE_BAND) { *start = 890000000; *stop = 940000000; return true; }
  if (slot != 0) return false;
  *start = 1800000;
  *stop = 30000000;
  return true;
}
static int fake_slot_in_use(void) { return in_use; }

static const nanovna_ops_t ops = {.measure = fake_measure, .save = fake_save, .cancel = fake_cancel,
                                  .slot = fake_slot, .slot_in_use = fake_slot_in_use};

static void reset_fake(void) { memset(&fake, 0, sizeof fake); fake.save_ok = true; }

static ui_event_t jog(ui_event_kind_t kind) { return (ui_event_t){.kind = kind}; }

static bool on_screen(const ui_state_t *ui, const char *text) {
  sim_clear();
  controls_draw(ui);
  for (unsigned i = 0; i < sim_text_count(); i++)
    if (strcmp(sim_texts()[i].text, text) == 0) return true;
  return false;
}

static const sim_text_t *drawn(const char *text) {
  for (unsigned i = 0; i < sim_text_count(); i++)
    if (strcmp(sim_texts()[i].text, text) == 0) return &sim_texts()[i];
  return NULL;
}

static unsigned preset_index(const char *name) {
  for (unsigned i = 0; i < PRESET_COUNT; i++)
    if (strcmp(presets[i].name, name) == 0) return i;
  printf("FAIL: no preset %s\n", name);
  failures++;
  return 0;
}

// The preset's detail screen, Calibrate focused (jog right) and pressed: the band's own calibration, which
// slot to save it in first (user 2026-12-17: the band is known; the slot is chosen).
static ui_state_t at_slots(const char *preset) {
  reset_fake();
  ui_state_t ui;
  controls_init(&ui, &ops);
  controls_event(&ui, jog(UI_PRESS));  // Home: Bands
  ui.selected = preset_index(preset);
  controls_event(&ui, jog(UI_PRESS));   // open the preset
  controls_event(&ui, jog(UI_RIGHT));   // Back -> Calibrate
  controls_event(&ui, jog(UI_PRESS));
  return ui;
}

// The same, the slot offered taken: step 1.
static ui_state_t at_step(const char *preset) {
  ui_state_t ui = at_slots(preset);
  controls_event(&ui, jog(UI_PRESS));
  return ui;
}

// Settings, then Calibrate a range: the wide ranges' list. `preset`: the band last chosen (it changes nothing).
static ui_state_t at_ranges(const char *preset) {
  reset_fake();
  ui_state_t ui;
  controls_init(&ui, &ops);
  ui.selected = preset_index(preset);
  for (int i = 0; i < 8; i++) controls_event(&ui, jog(UI_RIGHT));  // Home: down to Settings, the last
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_PRESS));  // Settings: Calibrate a range, the first
  return ui;
}

static bool shown_containing(const ui_state_t *ui, const char *part) {
  sim_clear();
  controls_draw(ui);
  for (unsigned i = 0; i < sim_text_count(); i++)
    if (strstr(sim_texts()[i].text, part)) return true;
  return false;
}

static void ranges_hold_the_presets_listed_with_them(void) {
  struct { const char *preset, *range; } cases[] = {
    {"160m", "HF"}, {"40m", "HF"}, {"6m", "HF"}, {"CB", "HF"},
    {"FM broadcast", "VHF"}, {"Airband", "VHF"}, {"2m", "VHF"}, {"Marine VHF", "VHF"}, {"NOAA weather", "VHF"},
    {"MURS", "VHF"}, {"1.25m", "VHF"},
    {"70cm", "UHF"}, {"GMRS/FRS", "UHF"},
    {"LoRa 915", "LoRa/33cm"}, {"33cm", "LoRa/33cm"},
    {"ADS-B", NULL}, {"23cm", NULL},  // NULL: their own sweep, the one-band slot
  };
  for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    unsigned p = preset_index(cases[i].preset), r = 0;
    while (r < CAL_RANGE_ONE_BAND && !(cal_range(r, p).start <= presets[p].start && presets[p].stop <= cal_range(r, p).stop)) r++;
    cal_range_t range = cal_range(r, p);
    if (cases[i].range) {
      CHECK(strcmp(range.name, cases[i].range) == 0, "%s: %s, want %s", cases[i].preset, range.name, cases[i].range);
      CHECK(range.start <= presets[p].start && presets[p].stop <= range.stop, "%s inside %s", cases[i].preset, range.name);
    } else {
      CHECK(r == CAL_RANGE_ONE_BAND && range.start == presets[p].start && range.stop == presets[p].stop,
            "%s: its own sweep in the last slot", cases[i].preset);
    }
  }
  cal_range_t hf = cal_range(0, 0), lora = cal_range(3, 0);
  CHECK(hf.start == 1700000 && hf.stop == 56000000, "HF is 1.7-56 MHz");
  CHECK(lora.start == 874000000 && lora.stop == 956000000, "LoRa/33cm is 874-956 MHz");
}

static void calibrate_on_a_band_asks_which_slot_then_measures_the_band(void) {
  char why[160];
  ui_state_t ui = at_slots("40m");  // the fake: slot 1 holds 1.8-30 MHz, the rest empty
  CHECK(ui.screen == SCREEN_CAL_SLOT, "Calibrate on 40m: which slot to save in");
  CHECK(on_screen(&ui, "Save 40m in") && on_screen(&ui, "Slot 1: 1.8-30 MHz") && on_screen(&ui, "Slot 2: empty") &&
        on_screen(&ui, "Slot 5: empty") && on_screen(&ui, "Cancel"), "each slot, with what it holds");
  CHECK(sim_check(why, sizeof why), "fits (%s)", why);
  CHECK(ui.focus == 1, "offered: the first empty slot (slot 2)");
  CHECK(fake.count == 0, "nothing measured yet");
  controls_event(&ui, jog(UI_RIGHT));  // slot 3
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_CAL_STEP && ui.range == CAL_RANGE_ONE_BAND && ui.standard == STANDARD_OPEN,
        "then step 1 of 40m's own sweep");
  CHECK(on_screen(&ui, "40m only") && on_screen(&ui, "Step 1 of 4"), "named for the band");
  for (int i = 0; i < 3; i++) controls_event(&ui, jog(UI_PRESS));  // OPEN, SHORT, LOAD
  controls_event(&ui, jog(UI_RIGHT));  // THRU: Skip
  controls_event(&ui, jog(UI_PRESS));
  char want[48];
  unsigned p = preset_index("40m");
  snprintf(want, sizeof want, "save 2 %u-%u", (unsigned)presets[p].start, (unsigned)presets[p].stop);
  CHECK(fake.count == 4 && strcmp(fake.calls[3], want) == 0, "in the slot chosen: %s, want %s", fake.calls[3], want);
  CHECK(on_screen(&ui, "Saved: 40m only") && on_screen(&ui, "In slot 3"), "says where");
  controls_event(&ui, jog(UI_PRESS));  // OK
  CHECK(ui.screen == SCREEN_PRESET_DETAIL && strcmp(presets[ui.selected].name, "40m") == 0, "back on 40m");
  ui = at_slots("40m");
  for (int i = 0; i < 8; i++) controls_event(&ui, jog(UI_RIGHT));
  CHECK(ui.focus == CAL_RANGE_COUNT && on_screen(&ui, "Cancel"), "Cancel after the five slots");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_PRESET_DETAIL && fake.count == 0, "Cancel: back on 40m, nothing called");
  ui = at_step("40m");
  controls_event(&ui, jog(UI_RIGHT));  // Measure -> Cancel
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_PRESET_DETAIL && fake.count == 0, "Cancel at step 1: back on 40m");
}

// The slot offered: the one holding this band's calibration already, else the first empty, else slot 5.
static void the_slot_offered(void) {
  unsigned p = preset_index("40m");
  band_start = presets[p].start, band_stop = presets[p].stop;
  ui_state_t ui = at_slots("40m");
  CHECK(ui.focus == CAL_RANGE_ONE_BAND, "40m's own already in slot 5: slot 5");
  band_stop = 0;
  full = true;
  ui = at_slots("40m");
  CHECK(ui.focus == CAL_RANGE_ONE_BAND && on_screen(&ui, "Slot 5: 890-940 MHz"), "every slot full: slot 5");
  full = false;
}

// Any band's own sweep can be in a slot: every one fits on its row.
static void every_bands_range_fits_in_the_slot_list(void) {
  char why[160];
  for (unsigned p = 0; p < PRESET_COUNT; p++) {
    band_start = presets[p].start, band_stop = presets[p].stop;
    ui_state_t ui = at_slots(presets[p].name);
    on_screen(&ui, "");
    CHECK(sim_check(why, sizeof why), "%s in slot 5: %s", presets[p].name, why);
  }
  band_stop = 0;
}

// The wide ranges moved to Settings: HF, VHF, UHF, LoRa/33cm and Cancel; no band's own.
static void settings_calibrates_the_wide_ranges(void) {
  ui_state_t ui = at_ranges("40m");
  CHECK(ui.screen == SCREEN_CAL_RANGE && ui.focus == 0, "Settings, Calibrate a range: the list, on HF");
  CHECK(on_screen(&ui, "HF") && on_screen(&ui, "VHF") && on_screen(&ui, "UHF") && on_screen(&ui, "LoRa/33cm") &&
        on_screen(&ui, "Cancel"), "the wide ranges and Cancel");
  CHECK(!shown_containing(&ui, "only"), "no band's own sweep here");
  char why[160];
  CHECK(sim_check(why, sizeof why), "fits (%s)", why);
  controls_event(&ui, jog(UI_RIGHT));
  CHECK(on_screen(&ui, "78-232 MHz"), "the focused range's frequencies are shown");
  for (int i = 0; i < 8; i++) controls_event(&ui, jog(UI_RIGHT));
  CHECK(ui.focus == CAL_RANGE_ONE_BAND && on_screen(&ui, "Cancel"), "Cancel right after the wide ranges");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_SETTINGS && fake.count == 0, "Cancel: back in Settings, nothing called");
}

static void a_range_over_a_restricted_band_shows_the_notice(void) {
  ui_state_t ui = at_ranges("2m");  // VHF 78-232 MHz takes in 108-121.94 MHz and others
  CHECK(on_screen(&ui, "Restricted band"), "VHF: the notice");
  CHECK(fake.count == 0, "showing a range measures nothing");
}

static void the_steps_go_open_short_load_then_save(void) {
  ui_state_t ui = at_ranges("40m");
  controls_event(&ui, jog(UI_PRESS));  // HF
  CHECK(ui.screen == SCREEN_CAL_STEP && ui.standard == STANDARD_OPEN, "first: OPEN");
  CHECK(on_screen(&ui, "Attach the OPEN") && on_screen(&ui, "PORT 1") && !on_screen(&ui, "CH0"), "says what to attach, and where, by the name printed on the NanoVNA");
  controls_event(&ui, jog(UI_PRESS));  // Measure
  CHECK(ui.standard == STANDARD_SHORT && on_screen(&ui, "Attach the SHORT"), "then SHORT");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.standard == STANDARD_LOAD && on_screen(&ui, "Attach the LOAD"), "then LOAD");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_CAL_STEP && ui.standard == STANDARD_THRU && on_screen(&ui, "Step 4 of 4, optional") &&
        on_screen(&ui, "PORT 1 to PORT 2") && on_screen(&ui, "Skip"), "then THRU, step 4, with Skip");
  char why[160];
  CHECK(sim_check(why, sizeof why), "the THRU step fits (%s)", why);
  controls_event(&ui, jog(UI_RIGHT));  // Skip
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_CAL_DONE && ui.saved && on_screen(&ui, "Saved: HF"), "Skip: saved without it");
  CHECK(fake.count == 4, "three measurements and a save, got %u calls", fake.count);
  CHECK(strcmp(fake.calls[0], "measure open 1700000-56000000") == 0, "%s", fake.calls[0]);
  CHECK(strcmp(fake.calls[1], "measure short 1700000-56000000") == 0, "%s", fake.calls[1]);
  CHECK(strcmp(fake.calls[2], "measure load 1700000-56000000") == 0, "%s", fake.calls[2]);
  CHECK(strcmp(fake.calls[3], "save 0 1700000-56000000") == 0, "HF in slot 0: %s", fake.calls[3]);
  controls_event(&ui, jog(UI_PRESS));  // OK
  CHECK(ui.screen == SCREEN_SETTINGS, "back in Settings");
}

static void the_one_band_slot_saves_the_presets_own_sweep(void) {
  ui_state_t ui = at_step("ADS-B");
  for (int i = 0; i < 3; i++) controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_RIGHT));  // THRU: Skip
  controls_event(&ui, jog(UI_PRESS));
  char want[48];
  unsigned p = preset_index("ADS-B");
  snprintf(want, sizeof want, "save 1 %u-%u", (unsigned)presets[p].start, (unsigned)presets[p].stop);
  CHECK(fake.count == 4 && strcmp(fake.calls[3], want) == 0, "%s, want %s", fake.calls[3], want);
  CHECK(on_screen(&ui, "Saved: ADS-B only"), "named for the preset");
}

static void a_wrong_part_is_named_and_not_taken(void) {
  ui_state_t ui = at_ranges("40m");
  controls_event(&ui, jog(UI_PRESS));  // HF
  controls_event(&ui, jog(UI_PRESS));  // OPEN measured
  fake.script[0] = READS_LIKE_OPEN;
  fake.scripted = 1;
  controls_event(&ui, jog(UI_PRESS));  // SHORT asked; reads like OPEN
  CHECK(ui.screen == SCREEN_CAL_STEP && ui.standard == STANDARD_SHORT, "still on SHORT");
  CHECK(on_screen(&ui, "That reads like an OPEN"), "says what it read like");
  char why[160];
  CHECK(sim_check(why, sizeof why), "fits: %s", why);
  controls_event(&ui, jog(UI_PRESS));  // measured this time
  CHECK(ui.standard == STANDARD_LOAD && !on_screen(&ui, "That reads like an OPEN"), "on to LOAD; message gone");
  CHECK(strcmp(fake.calls[2], "measure short 1700000-56000000") == 0, "SHORT measured again: %s", fake.calls[2]);

  ui = at_ranges("40m");
  fake.script[0] = MEASURE_FAILED;
  fake.script[1] = READS_LIKE_LOAD;
  fake.script[2] = READS_LIKE_SHORT;
  fake.scripted = 3;
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.standard == STANDARD_OPEN && on_screen(&ui, "Measuring didn't finish"), "a failed sweep: try again");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(on_screen(&ui, "That reads like a LOAD"), "LOAD named");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(on_screen(&ui, "That reads like a SHORT") && ui.standard == STANDARD_OPEN, "SHORT named, still OPEN");
}

// Found at SHORT that step 1's OPEN was a LOAD: back to step 1, saying so; then on as usual.
static void a_load_taken_as_the_open_goes_back_to_step_1(void) {
  ui_state_t ui = at_ranges("40m");
  controls_event(&ui, jog(UI_PRESS));  // HF
  controls_event(&ui, jog(UI_PRESS));  // OPEN "measured" (a load)
  fake.script[0] = OPEN_READ_LIKE_LOAD;
  fake.scripted = 1;
  controls_event(&ui, jog(UI_PRESS));  // SHORT: step 1's OPEN read like a LOAD
  CHECK(ui.screen == SCREEN_CAL_STEP && ui.standard == STANDARD_OPEN, "back to OPEN");
  CHECK(on_screen(&ui, "Step 1 of 4") && on_screen(&ui, "Attach the OPEN"), "step 1 again");
  CHECK(on_screen(&ui, "Step 1 read like a LOAD"), "says why");
  char why[160];
  CHECK(sim_check(why, sizeof why), "fits: %s", why);
  controls_event(&ui, jog(UI_PRESS));  // OPEN
  CHECK(ui.standard == STANDARD_SHORT && !on_screen(&ui, "Step 1 read like a LOAD"), "on to SHORT; message gone");
  CHECK(strcmp(fake.calls[2], "measure open 1700000-56000000") == 0, "OPEN measured again: %s", fake.calls[2]);
}

// A loose connector reads as the wrong part (a loose SHORT reads like an OPEN, found on the unit 2026-12-16).
static void a_wrong_part_says_to_screw_it_on(void) {
  ui_state_t ui = at_ranges("40m");
  controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_PRESS));
  fake.script[0] = READS_LIKE_LOAD;
  fake.scripted = 1;
  controls_event(&ui, jog(UI_PRESS));
  CHECK(on_screen(&ui, "Screw it on fully, try again"), "the likely cause first");
}

static void cancel_puts_the_previous_calibration_back(void) {
  // From the range list: nothing measured, nothing to put back.
  ui_state_t ui = at_ranges("40m");
  for (unsigned i = 0; i < CAL_RANGE_COUNT; i++) controls_event(&ui, jog(UI_RIGHT));  // past the ranges: Cancel
  CHECK(on_screen(&ui, "Cancel"), "Cancel is a row");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_SETTINGS && fake.count == 0, "back in Settings, nothing called");
  // At each step: the calibration in use before is put back, nothing saved.
  for (int step = 0; step < 3; step++) {
    ui = at_ranges("40m");
    controls_event(&ui, jog(UI_PRESS));
    for (int i = 0; i < step; i++) controls_event(&ui, jog(UI_PRESS));
    controls_event(&ui, jog(UI_RIGHT));  // Measure -> Cancel
    controls_event(&ui, jog(UI_PRESS));
    CHECK(ui.screen == SCREEN_SETTINGS, "step %d: cancelled", step);
    CHECK(fake.count == (unsigned)step + (step > 0), "step %d: %u calls", step, fake.count);
    CHECK(step == 0 || strcmp(fake.calls[fake.count - 1], "cancel") == 0, "step %d: put back", step);
    for (unsigned i = 0; i < fake.count; i++) CHECK(strncmp(fake.calls[i], "save", 4) != 0, "never saved");
  }
}

static void a_failed_save_says_so_and_puts_the_old_one_back(void) {
  ui_state_t ui = at_ranges("40m");
  fake.save_ok = false;
  for (int i = 0; i < 5; i++) controls_event(&ui, jog(UI_PRESS));  // and THRU measured
  CHECK(ui.screen == SCREEN_CAL_DONE && !ui.saved && on_screen(&ui, "Not saved"), "says it wasn't saved");
  CHECK(strcmp(fake.calls[fake.count - 1], "cancel") == 0, "the previous calibration is put back");
}

static void touch_does_what_the_jog_does(void) {
  ui_state_t ui = at_ranges("40m");
  on_screen(&ui, "");
  const sim_text_t *vhf = drawn("VHF");
  CHECK(vhf != NULL, "VHF row drawn");
  if (vhf) controls_event(&ui, (ui_event_t){.kind = UI_TOUCH, .x = vhf->x + 2, .y = vhf->y + 2});
  CHECK(ui.screen == SCREEN_CAL_STEP && ui.range == 1, "a tap on VHF picks it");
  on_screen(&ui, "");
  const sim_text_t *measure = drawn("Measure");
  CHECK(measure != NULL, "Measure drawn");
  if (measure) controls_event(&ui, (ui_event_t){.kind = UI_TOUCH, .x = measure->x + 2, .y = measure->y + 2});
  CHECK(ui.standard == STANDARD_SHORT, "a tap on Measure measures");
  on_screen(&ui, "");
  const sim_text_t *cancel = drawn("Cancel");
  if (cancel) controls_event(&ui, (ui_event_t){.kind = UI_TOUCH, .x = cancel->x + 2, .y = cancel->y + 2});
  CHECK(ui.screen == SCREEN_SETTINGS && strcmp(fake.calls[fake.count - 1], "cancel") == 0, "a tap on Cancel");
}

// THRU (on-device criteria 8, 9): measured, then saved; nothing arriving isn't taken; Cancel there too.
static void the_thru_step(void) {
  ui_state_t ui = at_ranges("40m");
  for (int i = 0; i < 4; i++) controls_event(&ui, jog(UI_PRESS));  // HF, OPEN, SHORT, LOAD
  fake.script[0] = NOTHING_ARRIVES;
  fake.scripted = 1;
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.standard == STANDARD_THRU && on_screen(&ui, "Nothing arrives at PORT 2"), "nothing arrives: said, not taken");
  char why[160];
  CHECK(sim_check(why, sizeof why), "fits (%s)", why);
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_CAL_DONE && ui.saved, "measured: saved");
  CHECK(strcmp(fake.calls[4], "measure thru 1700000-56000000") == 0 && strcmp(fake.calls[5], "save 0 1700000-56000000") == 0,
        "thru measured, then the save (%s, %s)", fake.calls[4], fake.calls[5]);
  ui = at_ranges("40m");
  for (int i = 0; i < 4; i++) controls_event(&ui, jog(UI_PRESS));
  controls_event(&ui, jog(UI_RIGHT));
  controls_event(&ui, jog(UI_RIGHT));  // Cancel
  controls_event(&ui, jog(UI_PRESS));
  CHECK(ui.screen == SCREEN_SETTINGS && strcmp(fake.calls[fake.count - 1], "cancel") == 0, "Cancel on THRU");
}

// What a slot holds now (criterion 10) and a calibration that can't come back (criterion 11).
static void the_slot_and_the_calibration_in_use(void) {
  char why[160];
  ui_state_t ui = at_ranges("40m");  // HF: slot 1 (index 0)
  CHECK(on_screen(&ui, "Slot 1 now: 1.8-30 MHz"), "the range screen says what the slot holds");
  CHECK(sim_check(why, sizeof why), "fits (%s)", why);
  controls_event(&ui, jog(UI_RIGHT));  // VHF: slot 2, empty
  CHECK(on_screen(&ui, "Slot 2 is empty"), "an empty slot");
  controls_event(&ui, jog(UI_LEFT));
  controls_event(&ui, jog(UI_PRESS));
  CHECK(!on_screen(&ui, "isn't saved: Cancel"), "from a slot: no warning");
  in_use = -1;
  ui = at_ranges("40m");
  controls_event(&ui, jog(UI_PRESS));
  CHECK(on_screen(&ui, "The calibration in use") && on_screen(&ui, "isn't saved: Cancel can't keep it"), "not from a slot: warned");
  CHECK(sim_check(why, sizeof why), "fits (%s)", why);
  controls_event(&ui, jog(UI_PRESS));
  CHECK(!on_screen(&ui, "The calibration in use"), "gone once measuring");
  in_use = 0;
}

// The raw-reading checks (criterion 8): standards compared with each other. Raw values on an odd scale and
// turned, as an uncalibrated NanoVNA's are: OPEN at e00 + T, SHORT at e00 - T, LOAD at e00.
#define N 5
static float O[N][2], S[N][2], L[N][2], M[N][2];
static void standards(void) {
  for (int i = 0; i < N; i++) {
    const float e0 = 0.08f, e1 = 0.02f * (float)i, tr = 0.7f - 0.05f * (float)i, ti = 0.4f;  // e00 and T
    O[i][0] = e0 + tr; O[i][1] = e1 + ti;
    S[i][0] = e0 - tr; S[i][1] = e1 - ti;
    L[i][0] = e0;      L[i][1] = e1;
  }
}
static void set_m(const float (*src)[2], float k) { for (int i = 0; i < N; i++) { M[i][0] = src[i][0] * k; M[i][1] = src[i][1] * k; } }
static cal_verdict_t check(standard_t s) {
  return cal_check(s, (const float (*)[2])M, (const float (*)[2])O, (const float (*)[2])S, N);
}

static void the_raw_checks(void) {
  standards();
  set_m(O, 1); CHECK(check(STANDARD_OPEN) == MEASURED, "OPEN: taken as it reads");
  set_m(S, 1); CHECK(check(STANDARD_SHORT) == MEASURED, "a SHORT: taken");
  set_m(O, 1); CHECK(check(STANDARD_SHORT) == READS_LIKE_OPEN, "the OPEN again at SHORT: reads like an OPEN");
  set_m(L, 1); CHECK(check(STANDARD_LOAD) == MEASURED, "a LOAD: taken");
  set_m(O, 1); CHECK(check(STANDARD_LOAD) == READS_LIKE_OPEN, "the OPEN at LOAD");
  set_m(S, 1); CHECK(check(STANDARD_LOAD) == READS_LIKE_SHORT, "the SHORT at LOAD");
  for (int i = 0; i < N; i++) { M[i][0] = L[i][0] + 0.15f; M[i][1] = L[i][1]; }  // a 50 ohm load, not perfect
  CHECK(check(STANDARD_LOAD) == MEASURED, "a load a little off halfway: still taken");
  for (int i = 0; i < N; i++) { M[i][0] = 0.4f; M[i][1] = 0.1f; }  // a thru: about the OPEN/SHORT half-distance
  CHECK(check(STANDARD_THRU) == MEASURED, "a THRU: taken");
  for (int i = 0; i < N; i++) { M[i][0] = 0.001f; M[i][1] = 0.002f; }  // leakage only
  CHECK(check(STANDARD_THRU) == NOTHING_ARRIVES, "nothing at PORT 2");
  M[2][0] = NAN;
  CHECK(check(STANDARD_LOAD) == MEASURE_FAILED, "a reading that isn't a number: the sweep failed");
  CHECK(cal_check(STANDARD_SHORT, (const float (*)[2])S, (const float (*)[2])O, (const float (*)[2])S, 0) == MEASURE_FAILED,
        "no points: failed");
}

// Raw readings from the unit (NanoVNA-H, 40m only, 2026-12-16, Radio next-phase.md 1b): one point each.
static const float UNIT_LOAD[1][2] = {{0.003559637f, -0.001186052f}};
static const float UNIT_OPEN[1][2] = {{0.651776192f, -0.0171806f}};

// A LOAD at the SHORT step reflects next to nothing, where a SHORT reflects as much as the OPEN.
static void a_load_at_the_short_step(void) {
  CHECK(cal_check(STANDARD_SHORT, UNIT_LOAD, UNIT_OPEN, UNIT_OPEN, 1) == READS_LIKE_LOAD, "the unit's load: reads like a LOAD");
  standards();
  set_m(L, 1); CHECK(check(STANDARD_SHORT) == READS_LIKE_LOAD, "a LOAD at SHORT: reads like a LOAD");
}

// Step 1 has nothing to compare with, so a LOAD taken there shows at step 2: the OPEN reflects far less than
// the part after it, which a real OPEN never does. As on the unit: the load at step 1, then the open.
static void a_load_taken_as_the_open(void) {
  CHECK(cal_check(STANDARD_SHORT, UNIT_OPEN, UNIT_LOAD, UNIT_LOAD, 1) == OPEN_READ_LIKE_LOAD, "the unit's run");
  standards();
  set_m(S, 1);
  CHECK(cal_check(STANDARD_SHORT, (const float (*)[2])M, (const float (*)[2])L, (const float (*)[2])S, N) ==
        OPEN_READ_LIKE_LOAD, "a LOAD at OPEN, then the SHORT");
}

// Which saved slot a sweep uses (criterion 12): the narrowest covering it; none: -1.
static void the_slot_for_a_sweep(void) {
  const cal_slot_t slots[5] = {{true, 1700000, 56000000}, {true, 78000000, 232000000}, {false, 0, 0},
                               {true, 7000000, 7300000}, {true, 6900000, 7400000}};
  CHECK(cal_pick_slot(7000000, 7300000, slots, 5) == 3, "40m exactly: the 40m slot");
  CHECK(cal_pick_slot(7050000, 7200000, slots, 5) == 3, "inside both 40m slots: the narrower");
  CHECK(cal_pick_slot(6950000, 7300000, slots, 5) == 4, "only the wider covers it");
  CHECK(cal_pick_slot(14000000, 14350000, slots, 5) == 0, "20m: HF");
  CHECK(cal_pick_slot(1600000, 2000000, slots, 5) == -1, "below HF: none");
  CHECK(cal_pick_slot(420000000, 450000000, slots, 5) == -1, "the empty slot never counts");
  CHECK(cal_pick_slot(50000000, 80000000, slots, 5) == -1, "across two ranges: none");
}

// Settings' touch calibration (Settings criterion 7): a result that can't be right isn't kept. NanoVNA-D's
// default for the 2.8" panel is {530, 795, 3460, 3350} (nanovna.h DEFAULT_TOUCH_CONFIG), raw 0..4095.
static void a_touch_calibration_that_cant_be_right(void) {
  CHECK(touch_cal_ok((const int16_t[4]){530, 795, 3460, 3350}), "NanoVNA-D's default: kept");
  CHECK(touch_cal_ok((const int16_t[4]){1600, 1800, 2600, 2800}), "1000 counts each way: kept");
  CHECK(!touch_cal_ok((const int16_t[4]){1600, 1800, 2599, 2800}), "999 across: not kept");
  CHECK(!touch_cal_ok((const int16_t[4]){1600, 1800, 2600, 2799}), "999 down: not kept");
  CHECK(!touch_cal_ok((const int16_t[4]){2100, 2400, 600, 3300}), "a button mid-screen, then a corner: not kept");
  CHECK(!touch_cal_ok((const int16_t[4]){3460, 3350, 530, 795}), "the corners swapped: not kept");
  CHECK(!touch_cal_ok((const int16_t[4]){2000, 2000, 2000, 2000}), "the same point twice: not kept");
  CHECK(!touch_cal_ok((const int16_t[4]){-5, 795, 3460, 3350}), "under 0: not a reading");
  CHECK(!touch_cal_ok((const int16_t[4]){530, 795, 4096, 3350}), "over 4095: not a reading");
}

int main(void) {
  a_touch_calibration_that_cant_be_right();
  the_thru_step();
  the_slot_and_the_calibration_in_use();
  the_raw_checks();
  a_load_at_the_short_step();
  a_load_taken_as_the_open();
  the_slot_for_a_sweep();
  ranges_hold_the_presets_listed_with_them();
  calibrate_on_a_band_asks_which_slot_then_measures_the_band();
  the_slot_offered();
  every_bands_range_fits_in_the_slot_list();
  settings_calibrates_the_wide_ranges();
  a_range_over_a_restricted_band_shows_the_notice();
  the_steps_go_open_short_load_then_save();
  the_one_band_slot_saves_the_presets_own_sweep();
  a_wrong_part_is_named_and_not_taken();
  a_load_taken_as_the_open_goes_back_to_step_1();
  a_wrong_part_says_to_screw_it_on();
  cancel_puts_the_previous_calibration_back();
  a_failed_save_says_so_and_puts_the_old_one_back();
  touch_does_what_the_jog_does();
  printf("%s\n", failures ? "FAILED" : "ok: wizard tests");
  return failures ? 1 : 0;
}
