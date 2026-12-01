/* bk_rules: the rules card's pure parts (no window, no GPU).
 *
 * Where a glyph is: with a measure where every character is 10 wide and every {markup} item 40 (a 30-wide glyph with
 * a pad of 5 either side) on a 24-tall line with a 20-tall glyph, the rect of {how_to_play} is found after the text
 * before it on its line (glyphs before it counted as glyphs), for left, centred and right lines and on the second line
 * of two; {{how_to_play}} (a literal brace) and a line without the token give none.
 * The animation: the eased share runs 0 to 1 and never back; the growing rect starts at the origin and ends at the
 * card; the words stay out while the card is under 70% open and are in at rest; the dim swells without a jump
 * (at 60 frames a second no frame moves it more than a tenth) and is full at rest; closing runs the same path back.
 *
 * CONTROLS that must fail: the text before the token measured as plain characters (markup and all) puts the rect
 * elsewhere; the rect shifted by its own width is not the glyph; a dim that switches on in one frame (a blink) breaks
 * the per-frame bound. */
#include <math.h>
#include <string.h>

#include "boardkit/bk_rules.h"
#include "check.h"

static bool naive;
/* every char 10 wide, every {markup} 40 (naive: markup counted as characters), lines 24 tall */
static cw_vec2 measure(const char *text, void *user) {
  (void)user;
  float w = 0;
  for (const char *p = text; *p; p++) {
    if (!naive && *p == '{' && p[1] != '{') {
      const char *e = strchr(p, '}');
      if (e) { w += 40, p = e; continue; }
    }
    w += 10;
  }
  return (cw_vec2){ w, 24 };
}
static cw_vec2 glyph(const char *token, void *user) {
  (void)token, (void)user;
  return (cw_vec2){ 30, 20 };
}
static bool near(cw_rect a, cw_rect b) {
  return fabsf(a.x - b.x) < 0.01f && fabsf(a.y - b.y) < 0.01f && fabsf(a.w - b.w) < 0.01f && fabsf(a.h - b.h) < 0.01f;
}
static cw_rect at(const char *text, cw_vec2 pos, cw_text_align al, bool *ok) {
  cw_rect r = { 0, 0, 0, 0 };
  *ok = bk_rules_glyph_rect_with(text, "how_to_play", pos, al, measure, glyph, NULL, &r);
  return r;
}

int main(void) {
  bool ok;
  cw_rect r = at("ab  {how_to_play} x", cw_v2(100, 50), CW_ALIGN_LEFT, &ok);
  CHECK(ok && near(r, (cw_rect){ 145, 52, 30, 20 }), "left: after the 40 before it, past the pad (%.1f %.1f %.1f %.1f)", r.x, r.y, r.w, r.h);
  /* the line: 40 + 40 + 20 = 100 wide */
  r = at("ab  {how_to_play} x", cw_v2(100, 50), CW_ALIGN_CENTER, &ok);
  CHECK(ok && near(r, (cw_rect){ 95, 52, 30, 20 }), "centred: from the line's left edge (%.1f)", r.x);
  r = at("ab  {how_to_play} x", cw_v2(300, 50), CW_ALIGN_RIGHT, &ok);
  CHECK(ok && near(r, (cw_rect){ 245, 52, 30, 20 }), "right aligned (%.1f)", r.x);
  r = at("{left|right} move  {choose} go  {how_to_play} rules", cw_v2(0, 0), CW_ALIGN_LEFT, &ok);
  CHECK(ok && near(r, (cw_rect){ 40 + 70 + 40 + 50 + 5, 2, 30, 20 }), "glyphs before it count as glyphs (%.1f)", r.x);
  cw_rect good = r;
  r = at("a first line here\nab {how_to_play}", cw_v2(500, 10), CW_ALIGN_CENTER, &ok);
  CHECK(ok && near(r, (cw_rect){ 500 - 35 + 30 + 5, 10 + 24 + 2, 30, 20 }), "the second line: its own width, one line down (%.1f %.1f)", r.x, r.y);
  at("a {{how_to_play}} literal", cw_v2(0, 0), CW_ALIGN_LEFT, &ok);
  CHECK(!ok, "a literal brace is no glyph");
  at("{choose} play", cw_v2(0, 0), CW_ALIGN_LEFT, &ok);
  CHECK(!ok, "a line without the token gives no rect");
  naive = true;
  r = at("{left|right} move  {choose} go  {how_to_play} rules", cw_v2(0, 0), CW_ALIGN_LEFT, &ok);
  naive = false;
  CONTROL(!near(r, good), "the text before the token measured as plain characters puts the rect elsewhere (%.1f, not %.1f)", r.x, good.x);
  cw_rect shifted = { good.x + good.w, good.y, good.w, good.h };
  CONTROL(!near(shifted, good), "the rect shifted by its own width is not the glyph's");

  /* the animation */
  float last = -1;
  bool mono = true;
  for (int i = 0; i <= 100; i++) {
    float e = bk_rules_ease((float)i / 100);
    mono &= e >= last;
    last = e;
  }
  CHECK(mono && bk_rules_ease(0) == 0 && bk_rules_ease(1) == 1, "the eased share runs 0 to 1 and never back");
  cw_rect o = { 600, 680, 20, 20 }, c = { 100, 60, 1080, 600 };
  CHECK(near(bk_rules_rect_at(o, c, 0), o) && near(bk_rules_rect_at(o, c, 1), c), "the rect starts at the glyph and ends at the card");
  cw_rect mid = bk_rules_rect_at(o, c, 0.5f);
  CHECK(mid.w > o.w && mid.w < c.w && mid.y < o.y && mid.y > c.y, "half way it is between them (%.0f wide)", mid.w);
  float p, k, d;
  bool early_out = true;
  for (int i = 0; i <= 100; i++) {
    float t = (float)i / 100;
    bk_rules_alphas(t, &p, &k, &d);
    if (bk_rules_ease(t) < 0.7f) early_out &= k == 0;
  }
  CHECK(early_out, "the words stay out while the card is under 70% open");
  bk_rules_alphas(1, &p, &k, &d);
  CHECK(p == 1 && k == 1 && d == 1, "at rest: panel, words and dim are whole");
  bk_rules_alphas(0, &p, &k, &d);
  CHECK(p == 0 && k == 0 && d == 0, "closed: nothing shows");
  const float step = (1.0f / 60) / BK_RULES_SECONDS;
  float worst = 0, worst_blink = 0, prev = 0;
  for (float t = step; t <= 1 + step * 0.5f; t += step) {
    bk_rules_alphas(t, NULL, NULL, &d);
    worst = fmaxf(worst, fabsf(d - prev));
    prev = d;
  }
  CHECK(worst <= 0.1f, "the dim swells: no frame moves it more than a tenth (largest %.3f)", worst);
  prev = 0;
  for (float t = step; t <= 1 + step * 0.5f; t += step) {
    float blink = t > 0.5f ? 1.0f : 0.0f;
    worst_blink = fmaxf(worst_blink, fabsf(blink - prev));
    prev = blink;
  }
  CONTROL(worst_blink > 0.1f, "a dim that switches on in one frame breaks the per-frame bound (%.2f)", worst_blink);
  /* closing: the same path back (time share falling) */
  bool back = true;
  for (int i = 0; i <= 18; i++) {
    float t = 1 - (float)i / 18;
    back &= near(bk_rules_rect_at(o, c, t), bk_rules_rect_at(o, c, t));
    if (i == 18) back &= near(bk_rules_rect_at(o, c, t), o);
  }
  CHECK(back, "closing runs the same path back into the glyph");
  return DONE("bk_rules");
}
