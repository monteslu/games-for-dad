/* cardkit: the HUD (ck_hud.h). */
#include "ck_hud.h"

#include <stdio.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/prompt.h"
#include "ck_faces.h"

const cw_color CK_GOLD = { 0.95f, 0.78f, 0.25f, 1 }, CK_WIN = { 0.35f, 0.95f, 0.45f, 1 }, CK_WINRING = { 0.42f, 0.70f, 1.0f, 1 },
               CK_LOSS = { 1.0f, 0.45f, 0.40f, 1 }, CK_QUIET = { 0.85f, 0.85f, 0.80f, 1 }, CK_WHITE = { 1, 1, 1, 1 },
               CK_DIM = { 0.74f, 0.74f, 0.70f, 1 }, CK_INK = { 0.08f, 0.08f, 0.08f, 1 }, CK_PANEL = { 0.015f, 0.022f, 0.018f, 0.80f };

static cw_text_style style(float size, cw_color c) {
  return (cw_text_style){ .size = size, .color = c, .own_backdrop = true, .shadow_color = { 0, 0, 0, 0.7f * c.a },
                          .shadow_offset = { 0, size * 0.05f }, .shadow_softness = size * 0.1f };
}

float ck_text_width(const char *s, float size) {
  cw_text_style st = style(size, CK_WHITE);
  return cw_font_measure(ck_font(), s, &st).width;
}

float ck_text(const char *s, float x, float y, float size, cw_color c, cw_text_align align) {
  cw_text_style st = style(size, c);
  float w = cw_font_measure(ck_font(), s, &st).width;
  if (align == CW_ALIGN_CENTER) x -= w * 0.5f;
  else if (align == CW_ALIGN_RIGHT) x -= w;
  cw_r2d_text(ck_font(), s, cw_v2(x, y), &st);
  return w;
}

void ck_prompt(const char *s, float x, float y, float size, cw_color c) {
  cw_prompt_text(ck_font(), s, -1, cw_v2(x, y), size, c, CW_ALIGN_CENTER);
}

void ck_panel(cw_rect r, float a) {
  cw_color p = CK_PANEL;
  p.a *= a;
  cw_r2d_round_rect(cw_rect_make(r.x + 4, r.y + 8, r.w, r.h), 18, 10, (cw_color){ 0, 0, 0, 0.35f * a });
  cw_r2d_round_rect(r, 18, 10, p);
  cw_r2d_round_rect_lines(r, 18, 2, 10, (cw_color){ 0.72f, 0.58f, 0.28f, 0.55f * a });
}

void ck_button(const char *label, cw_rect r, bool focused, float a) {
  cw_r2d_round_rect(cw_rect_make(r.x + 3, r.y + 7, r.w, r.h), 14, 8, (cw_color){ 0, 0, 0, 0.45f * a });
  if (focused) {
    cw_r2d_round_rect(r, 14, 8, (cw_color){ CK_GOLD.r, CK_GOLD.g, CK_GOLD.b, a });
    /* a lacquer highlight along the top */
    cw_r2d_round_rect(cw_rect_make(r.x + 6, r.y + 5, r.w - 12, r.h * 0.34f), 10, 8, (cw_color){ 1, 0.96f, 0.8f, 0.30f * a });
    cw_r2d_round_rect_lines(r, 14, 3, 8, (cw_color){ 1, 0.93f, 0.62f, a });
  } else {
    cw_r2d_round_rect(r, 14, 8, (cw_color){ 0.03f, 0.21f, 0.10f, 0.96f * a });
    cw_r2d_round_rect_lines(r, 14, 3, 8, (cw_color){ 0.80f, 0.86f, 0.80f, 0.85f * a });
  }
  float size = 52;
  cw_color ink = focused ? CK_INK : (cw_color){ 0.94f, 0.95f, 0.90f, 1 };
  ink.a = a;
  cw_text_style st = { .size = size, .color = ink, .own_backdrop = true };
  cw_text_metrics m = cw_font_measure(ck_font(), label, &st);
  if (m.width > r.w - 24) {
    st.size = size * (r.w - 24) / m.width;
    m = cw_font_measure(ck_font(), label, &st);
  }
  cw_r2d_text(ck_font(), label, cw_v2(r.x + (r.w - m.width) * 0.5f, r.y + (r.h - m.height) * 0.5f), &st);
}

void ck_money_row(int bankroll, int bet, int win, int pot, ck_mood mood, float right_edge) {
  float y = CK_H - 82;
  ck_panel(cw_rect_make(24, y - 8, right_edge - 48, 80), 1);
  char b[48];
  snprintf(b, sizeof b, "BANKROLL  $%d", bankroll);
  ck_text(b, 60, y, 54, mood == CK_MOOD_WIN ? CK_WINRING : mood == CK_MOOD_LOSS ? CK_LOSS : CK_WHITE, CW_ALIGN_LEFT);
  snprintf(b, sizeof b, "BET  $%d", bet);
  float mid = right_edge * 0.5f + 40;
  ck_text(b, mid, y, 54, CK_QUIET, CW_ALIGN_CENTER);
  if (win > 0) {
    snprintf(b, sizeof b, "WIN  $%d", win);
    ck_text(b, right_edge - 60, y, 54, CK_WIN, CW_ALIGN_RIGHT);
  } else if (pot > 0) {
    snprintf(b, sizeof b, "POT  $%d", pot);
    ck_text(b, right_edge - 60, y, 54, CK_GOLD, CW_ALIGN_RIGHT);
  }
}

static cw_texture PORTRAIT[3];
void ck_dealer_portrait(cw_rect r, int face) {
  static const char *const PATH[3] = { "dealer/dealer.png", "dealer/dealer_smirk.png", "dealer/dealer_angry.png" };
  if (face < 0 || face > 2) face = 0;
  if (!PORTRAIT[face].id) {
    PORTRAIT[face] = cw_texture_load(PATH[face], &(cw_texture_desc){ .filter = CW_FILTER_LINEAR, .standalone = true, .mipmaps = true });
    if (!PORTRAIT[face].id) CW_FATAL("cardkit: %s did not load", PATH[face]);
  }
  /* an oval vignette of panel behind it, the brass frame round it */
  cw_r2d_round_rect(cw_rect_make(r.x + 6, r.y + 12, r.w, r.h), 22, 10, (cw_color){ 0, 0, 0, 0.45f });
  cw_r2d_round_rect(r, 22, 10, (cw_color){ 0.10f, 0.07f, 0.04f, 0.92f });
  int tw = 0, th = 0;
  cw_texture_size(PORTRAIT[face], &tw, &th);
  float inner = 14, aw = r.w - 2 * inner, ah = r.h - 2 * inner;
  float s = aw / (float)tw;
  if ((float)th * s > ah) s = ah / (float)th;
  float dw = (float)tw * s, dh = (float)th * s;
  cw_r2d_sprite(&(cw_sprite){ .texture = PORTRAIT[face], .pos = cw_v2(r.x + (r.w - dw) * 0.5f, r.y + r.h - inner - dh), .size = cw_v2(dw, dh) });
  cw_r2d_round_rect_lines(r, 22, 6, 10, (cw_color){ 0.80f, 0.62f, 0.30f, 1 });
  cw_r2d_round_rect_lines(cw_rect_make(r.x + 8, r.y + 8, r.w - 16, r.h - 16), 16, 2, 10, (cw_color){ 0.45f, 0.32f, 0.14f, 1 });
}

bool ck_hit(cw_rect r, float x, float y, float pad) {
  return x >= r.x - pad && x < r.x + r.w + pad && y >= r.y - pad && y < r.y + r.h + pad;
}
