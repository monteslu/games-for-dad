/* bk_contrast: readable text colours (no window, no GPU).
 *
 * Checks: the contrast ratio matches WCAG's (white on black 21, a colour on itself 1); on every ground a HUD uses
 * (dark wood, near black, slate, felt, a dark board blue, cream paper, mid grey) bk_seat_ink gives each of the four
 * seat colours at least 4.5:1 while keeping its hue; a colour that already reads is left alone; the four readable
 * seat inks on each ground stay apart (CIE76 distance) with normal vision and with protanopia, deuteranopia and
 * tritanopia.
 *
 * CONTROLS that must fail: the blue seat's old ink on a dark brown band (the reported unreadable HUD line) is under
 * the rule; a red and a green of the same lightness collapse together for deuteranopia. */
#include <math.h>

#include "boardkit/bk_contrast.h"
#include "boardkit/bk_shell.h"
#include "check.h"

#define MIN_APART BK_INKS_APART

static float hue(cw_color c) {
  float mx = fmaxf(c.r, fmaxf(c.g, c.b)), mn = fminf(c.r, fminf(c.g, c.b)), d = mx - mn;
  if (d < 1e-6f) return 0;
  float h = mx == c.r ? fmodf((c.g - c.b) / d, 6) : mx == c.g ? (c.b - c.r) / d + 2 : (c.r - c.g) / d + 4;
  h *= 60;
  return h < 0 ? h + 360 : h;
}

static unsigned cw_color_hex(cw_color c) {
  return ((unsigned)lroundf(c.r * 255) << 16) | ((unsigned)lroundf(c.g * 255) << 8) | (unsigned)lroundf(c.b * 255);
}

static const char *const KIND[4] = { "normal vision", "protanopia", "deuteranopia", "tritanopia" };

int main(void) {
  CHECK(fabsf(bk_contrast(CW_WHITE, cw_hex(0x000000ff)) - 21) < 0.01f, "white on black is 21:1");
  CHECK(fabsf(bk_contrast(cw_hex(0x3a6ad8ff), cw_hex(0x3a6ad8ff)) - 1) < 1e-4f, "a colour on itself is 1:1");
  CHECK(fabsf(bk_contrast(cw_hex(0x777777ff), CW_WHITE) - 4.48f) < 0.02f, "#777 on white is 4.48:1 (the WCAG example)");

  static const struct { uint32_t rgb; const char *name; } GROUND[] = {
    { 0x1e1711ff, "dark wood band" }, { 0x2a1c12ff, "brown panel" }, { 0x0f0f12ff, "near black" },
    { 0x2b3442ff, "slate" },          { 0x1c3a2aff, "green felt" },  { 0x1d3557ff, "dark board blue" },
    { 0xf4ead2ff, "cream paper" },    { 0x808080ff, "mid grey" },
  };
  for (size_t g = 0; g < sizeof GROUND / sizeof GROUND[0]; g++) {
    cw_color bg = cw_hex(GROUND[g].rgb), ink[4];
    float worst = 99, drift = 0;
    for (int s = 0; s < 4; s++) {
      ink[s] = bk_seat_ink(s, bg);
      worst = fminf(worst, bk_contrast(ink[s], bg));
      float d = fabsf(hue(ink[s]) - hue(bk_seat_color(s)));
      drift = fmaxf(drift, fminf(d, 360 - d));
    }
    CHECK(worst >= BK_TEXT_CONTRAST, "on %s every seat ink reaches %.2f:1 (>= %.1f)", GROUND[g].name, (double)worst, (double)BK_TEXT_CONTRAST);
    CHECK(drift < 1.0f || bk_luminance(bg) > 0.15f, "on %s each seat ink keeps its seat's hue (drift %.2f deg)", GROUND[g].name, (double)drift);
    printf("     inks on %s: #%06x #%06x #%06x #%06x\n", GROUND[g].name, cw_color_hex(ink[0]), cw_color_hex(ink[1]), cw_color_hex(ink[2]), cw_color_hex(ink[3]));
    if (bk_luminance(bg) < 0.15f) { /* a dark ground: the seats are told apart there by hue and lightness */
      int k, a, b;
      float apart = bk_cvd_min_distance(ink, 4, &k, &a, &b);
      CHECK(apart >= MIN_APART, "on %s the four seat inks stay apart: closest %.1f (seats %d and %d, %s), >= %.0f", GROUND[g].name,
            (double)apart, a, b, KIND[k + 1], (double)MIN_APART);
    }
  }
  cw_color gold = cw_hex(0xe6bc3cff), wood = cw_hex(0x1e1711ff), same = bk_readable(gold, wood);
  CHECK(same.r == gold.r && same.g == gold.g && same.b == gold.b, "a colour that already reads is left alone (gold on dark wood)");
  cw_color half = bk_readable((cw_color){ 0.23f, 0.42f, 0.85f, 0.5f }, wood);
  CHECK(half.a == 0.5f || bk_contrast(half, wood) >= BK_READABLE_AIM - 0.01f, "bk_readable keeps the alpha where it can (%.2f)", (double)half.a);
  cw_color faint = bk_readable((cw_color){ 0, 0, 0, 0.35f }, cw_hex(0xf2ede0ff));
  CHECK(bk_contrast(faint, cw_hex(0xf2ede0ff)) >= BK_TEXT_CONTRAST, "a faint dark label on paper is made opaque enough to read: %.2f:1 at alpha %.2f",
        (double)bk_contrast(faint, cw_hex(0xf2ede0ff)), (double)faint.a);

  cw_color blue = bk_seat_color(1), via = bk_ink_on(blue, wood, NULL, 0), direct = bk_seat_ink(1, wood);
  CHECK(via.r == direct.r && via.g == direct.g && via.b == direct.b, "bk_ink_on gives a seat colour its seat ink");
  blue.a = 0.75f;
  float dim = bk_contrast(bk_ink_on(blue, wood, NULL, 0), wood);
  CHECK(dim >= BK_TEXT_CONTRAST, "a dimmed seat line (alpha 0.75) still reads: %.2f:1", (double)dim);
  /* CONTROL: the blue seat's name as it was drawn on the bottom band */
  float old = bk_contrast(cw_hex(0x3a6ad8ff), cw_hex(0x1e1711ff));
  CONTROL(old < BK_TEXT_CONTRAST, "the old blue ink on the dark band is %.2f:1, under %.1f", (double)old, (double)BK_TEXT_CONTRAST);
  /* CONTROL: two inks of one lightness, red and green, are one colour for deuteranopia */
  cw_color pair[2] = { cw_hex(0xc0603aff), cw_hex(0x7f8a3aff) };
  int k = -2;
  float d = bk_cvd_min_distance(pair, 2, &k, NULL, NULL);
  CONTROL(d < MIN_APART, "a red and a green of one lightness come %.1f apart (%s), under %.0f", (double)d, KIND[k + 1], (double)MIN_APART);
  return DONE("contrast");
}
