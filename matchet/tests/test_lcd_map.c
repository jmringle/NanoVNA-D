/*
 * The mapping from Matchet's portrait screen to the NanoVNA's landscape LCD (firmware/lcd_map.h):
 *   make -C matchet lcd-map-test
 * The LCD is 320 x 240 and draws rectangles; Matchet draws on 240 x 320. Which way it turns is checked on the
 * unit (ports on top); these check that every rectangle lands inside the LCD, the right size, and that a
 * touch maps back to where it was drawn.
 */
#include <stdio.h>
#include <limits.h>
#include <stdint.h>

#include "../firmware/lcd_map.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
                                             printf(__VA_ARGS__); printf("\n"); } } while (0)

static void corners_land_in_lcd_corners(void) {
  lcd_rect_t r;
  // Matchet's top-left pixel and bottom-right pixel: opposite corners of the LCD
  CHECK(lcd_map_rect(0, 0, 1, 1, &r), "top-left drawn");
  int ax = r.x, ay = r.y;
  CHECK(lcd_map_rect(PORTRAIT_W - 1, PORTRAIT_H - 1, 1, 1, &r), "bottom-right drawn");
  CHECK((ax == 0 || ax == LANDSCAPE_W - 1) && (ay == 0 || ay == LANDSCAPE_H - 1), "a corner: %d,%d", ax, ay);
  CHECK(r.x == LANDSCAPE_W - 1 - ax && r.y == LANDSCAPE_H - 1 - ay, "the opposite corner: %d,%d", r.x, r.y);
}

static void a_rectangle_turns_and_keeps_its_size(void) {
  lcd_rect_t r;
  CHECK(lcd_map_rect(10, 20, 30, 5, &r), "drawn");
  CHECK(r.w == 5 && r.h == 30, "30 x 5 becomes 5 x 30, got %d x %d", r.w, r.h);
  CHECK(lcd_map_rect(0, 0, PORTRAIT_W, PORTRAIT_H, &r), "the whole screen drawn");
  CHECK(r.x == 0 && r.y == 0 && r.w == LANDSCAPE_W && r.h == LANDSCAPE_H, "fills the LCD: %d,%d %dx%d",
        r.x, r.y, r.w, r.h);
}

static void rectangles_off_the_screen_are_clipped(void) {
  lcd_rect_t r;
  CHECK(!lcd_map_rect(PORTRAIT_W, 0, 10, 10, &r), "right of the screen: nothing");
  CHECK(!lcd_map_rect(0, PORTRAIT_H, 10, 10, &r), "below the screen: nothing");
  CHECK(!lcd_map_rect(-10, 0, 10, 10, &r), "left of the screen: nothing");
  CHECK(!lcd_map_rect(5, 5, 0, 10, &r) && !lcd_map_rect(5, 5, 10, -3, &r), "empty: nothing");
  CHECK(lcd_map_rect(230, 310, 50, 50, &r), "partly on: drawn");
  CHECK(r.w * r.h == 10 * 10, "only the 10 x 10 on the screen, got %d x %d", r.w, r.h);
  CHECK(lcd_map_rect(-5, -5, 10, 10, &r) && r.w * r.h == 25, "top-left overhang clipped to 5 x 5");
  CHECK(lcd_map_rect(-100000, -100000, 200000, 200000, &r) && r.w * r.h == LANDSCAPE_W * LANDSCAPE_H,
        "huge: the whole LCD, no overflow");
  CHECK(lcd_map_rect(10, 0, INT_MAX, 1, &r) && r.w * r.h == PORTRAIT_W - 10, "x + w past INT_MAX: still drawn, clipped");
}

static void a_touch_maps_back_to_where_it_was_drawn(void) {
  int points[][2] = {{0, 0}, {PORTRAIT_W - 1, 0}, {0, PORTRAIT_H - 1}, {120, 160}, {17, 301}};
  for (unsigned i = 0; i < sizeof points / sizeof points[0]; i++) {
    lcd_rect_t r = {0};
    CHECK(lcd_map_rect(points[i][0], points[i][1], 1, 1, &r), "(%d,%d) drawn", points[i][0], points[i][1]);
    int x, y;
    lcd_map_touch(r.x, r.y, &x, &y);
    CHECK(x == points[i][0] && y == points[i][1], "(%d,%d) came back as (%d,%d)", points[i][0], points[i][1], x, y);
  }
}

// The LCD takes each color with its bytes swapped: NanoVNA-D's own RGB565 (nanovna.h, 16-bit pixel_t).
#define NANOVNA_RGB565(r, g, b) ((((g) & 0x1c) << 11) | (((b) & 0xf8) << 5) | ((r) & 0xf8) | (((g) & 0xe0) >> 5))
#define STANDARD_RGB565(r, g, b) ((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))

static void colors_are_sent_in_the_lcds_byte_order(void) {
  int colors[][3] = {{0, 0, 0}, {255, 255, 255}, {0, 90, 200}, {255, 200, 0}, {255, 0, 0}, {0, 255, 0}, {0, 0, 255}};
  for (unsigned i = 0; i < sizeof colors / sizeof colors[0]; i++) {
    int r = colors[i][0], g = colors[i][1], b = colors[i][2];
    uint16_t got = lcd_map_color(STANDARD_RGB565(r, g, b)), want = NANOVNA_RGB565(r, g, b);
    CHECK(got == want, "(%d,%d,%d): 0x%04x, NanoVNA-D has 0x%04x", r, g, b, got, want);
  }
}

int main(void) {
  corners_land_in_lcd_corners();
  a_rectangle_turns_and_keeps_its_size();
  rectangles_off_the_screen_are_clipped();
  a_touch_maps_back_to_where_it_was_drawn();
  colors_are_sent_in_the_lcds_byte_order();
  if (failures) { printf("FAILED\n"); return 1; }
  printf("ok: lcd map tests\n");
  return 0;
}
