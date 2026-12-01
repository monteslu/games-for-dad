/* tt_hud: see tt_hud.h. */
#include "tt_hud.h"

#include <math.h>

#include "boardkit/bk_contrast.h"
#include "cartwheel/core.h"
#include "cartwheel/prompt.h"
#include "tt_cards.h"

/* the originals' palette (lib/theme.lua), made opaque where they relied on alpha */
const cw_color TT_GOLD = {0.95f, 0.78f, 0.25f, 1};
const cw_color TT_WHITE = {1, 1, 1, 1};
const cw_color TT_INK = {0.08f, 0.08f, 0.08f, 1};
const cw_color TT_WIN = {0.35f, 0.95f, 0.45f, 1};
const cw_color TT_WIN_RING = {0.42f, 0.70f, 1.0f, 1};
const cw_color TT_LOSS = {1.0f, 0.45f, 0.40f, 1};
const cw_color TT_QUIET = {0.88f, 0.88f, 0.83f, 1};
const cw_color TT_DIM = {0.74f, 0.74f, 0.71f, 1};
const cw_color TT_PANEL = {0.035f, 0.045f, 0.04f, 1};

static cw_font FONT;
static int low_contrast, low_contrast_now;

void tt_hud_init(void)
{
  FONT = cw_font_load("fonts/AtkinsonBold.ttf", &(cw_font_desc){.sdf_padding = 8});
  if (!FONT.id) CW_FATAL("tricktable: fonts/AtkinsonBold.ttf did not load");
  cw_prompt_set_font(FONT);
}

cw_font tt_font(void) { return FONT; }

static cw_text_style style(float size, cw_color c) { return (cw_text_style){.size = size, .color = c, .own_backdrop = true}; }

float tt_text_width(const char *s, float size)
{
  cw_text_style st = style(size, TT_WHITE);
  return cw_font_measure(FONT, s, &st).width;
}

float tt_text(const char *s, float x, float y, float w, int align, float size, cw_color c)
{
  cw_text_style st = style(size, c);
  float tw = cw_font_measure(FONT, s, &st).width;
  float px = align == TT_CENTER ? x + (w - tw) * 0.5f : align == TT_RIGHT ? x + w - tw : x;
  /* the plates are this dark: a colour under 4.5:1 against them is a bug in the palette (counted, never hidden) */
  if (bk_contrast(c, TT_PANEL) < 4.5f) low_contrast_now++;
  cw_r2d_text(FONT, s, cw_v2(px, y), &st);
  return tw;
}

void tt_prompt(const char *s, float cx, float y, float size, cw_color c)
{
  if (bk_contrast(c, TT_PANEL) < 4.5f) low_contrast_now++;
  cw_prompt_text(FONT, s, -1, cw_v2(cx, y), size, c, CW_ALIGN_CENTER);
}

void tt_plate(cw_rect r, float alpha)
{
  float rad = fminf(r.h * 0.18f, 22.0f);
  cw_r2d_round_rect(cw_rect_make(r.x + 3, r.y + 5, r.w, r.h), rad, 8, cw_rgba(0, 0, 0, 0.35f * alpha)); /* its shadow */
  cw_r2d_round_rect(r, rad, 8, cw_rgba(TT_PANEL.r, TT_PANEL.g, TT_PANEL.b, alpha));
  cw_r2d_round_rect_lines(r, rad, 2.5f, 8, cw_rgba(TT_GOLD.r, TT_GOLD.g, TT_GOLD.b, 0.75f * alpha));
}

void tt_button(const char *label, cw_rect r, bool live)
{
  float rad = r.h * 0.22f;
  cw_r2d_round_rect(cw_rect_make(r.x + 4, r.y + 6, r.w, r.h), rad, 8, cw_rgba(0, 0, 0, 0.4f));
  cw_r2d_round_rect(r, rad, 8, live ? TT_GOLD : cw_rgba(0.06f, 0.08f, 0.07f, 0.92f));
  cw_r2d_round_rect_lines(r, rad, 3, 8, live ? cw_rgba(1, 0.95f, 0.8f, 1) : cw_rgba(0.8f, 0.8f, 0.76f, 0.9f));
  cw_text_style st = style(TT_FONT_BIG, live ? TT_INK : TT_QUIET);
  float tw = cw_font_measure(FONT, label, &st).width;
  cw_r2d_text(FONT, label, cw_v2(r.x + (r.w - tw) * 0.5f, r.y + (r.h - TT_FONT_BIG) * 0.5f - 2), &st);
}

void tt_pip(int suit, float cx, float cy, float r)
{
  cw_color c = tt_suit_red(suit) ? cw_rgba(0.95f, 0.30f, 0.32f, 1) : cw_rgba(0.94f, 0.94f, 0.96f, 1);
  if (suit == TT_D) {
    cw_vec2 p[4] = {{cx, cy - r}, {cx + r * 0.72f, cy}, {cx, cy + r}, {cx - r * 0.72f, cy}};
    cw_r2d_polygon(p, 4, c);
  } else if (suit == TT_H) {
    cw_r2d_circle(cw_v2(cx - r * 0.42f, cy - r * 0.30f), r * 0.52f, 24, c);
    cw_r2d_circle(cw_v2(cx + r * 0.42f, cy - r * 0.30f), r * 0.52f, 24, c);
    cw_vec2 p[3] = {{cx - r * 0.92f, cy - r * 0.10f}, {cx + r * 0.92f, cy - r * 0.10f}, {cx, cy + r}};
    cw_r2d_polygon(p, 3, c);
  } else if (suit == TT_S) {
    cw_vec2 p[3] = {{cx, cy - r}, {cx + r * 0.82f, cy + r * 0.22f}, {cx - r * 0.82f, cy + r * 0.22f}};
    cw_r2d_polygon(p, 3, c);
    cw_r2d_circle(cw_v2(cx - r * 0.40f, cy + r * 0.20f), r * 0.44f, 24, c);
    cw_r2d_circle(cw_v2(cx + r * 0.40f, cy + r * 0.20f), r * 0.44f, 24, c);
    cw_vec2 s[4] = {{cx - r * 0.16f, cy + r * 0.24f}, {cx + r * 0.16f, cy + r * 0.24f}, {cx + r * 0.34f, cy + r}, {cx - r * 0.34f, cy + r}};
    cw_r2d_polygon(s, 4, c);
  } else {
    cw_r2d_circle(cw_v2(cx, cy - r * 0.42f), r * 0.46f, 24, c);
    cw_r2d_circle(cw_v2(cx - r * 0.48f, cy + r * 0.20f), r * 0.46f, 24, c);
    cw_r2d_circle(cw_v2(cx + r * 0.48f, cy + r * 0.20f), r * 0.46f, 24, c);
    cw_vec2 s[4] = {{cx - r * 0.16f, cy + r * 0.20f}, {cx + r * 0.16f, cy + r * 0.20f}, {cx + r * 0.34f, cy + r}, {cx - r * 0.34f, cy + r}};
    cw_r2d_polygon(s, 4, c);
  }
}

int tt_hud_low_contrast(void)
{
  low_contrast = low_contrast_now;
  low_contrast_now = 0;
  return low_contrast;
}
