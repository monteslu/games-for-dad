/* tt_faces: the shared card faces (tt_faces.h). */
#include "tt_faces.h"

#include <stdio.h>

#include "boardkit/bk_card.h"
#include "cartwheel/core.h"

static cw_texture face_tex[52];

void tt_face_paint(int face, cw_vec2 px, uint32_t back, uint32_t back_ink)
{
  float w = px.x, h = px.y;
  if (face >= BK_FACE_BACK) {
    cw_color bg = cw_hex((back << 8) | 0xff), ink = cw_hex((back_ink << 8) | 0xff);
    cw_r2d_rect(cw_rect_make(0, 0, w, h), cw_hex(0xf7f3eaff)); /* the white margin of a real back */
    float m = w * 0.055f;
    cw_r2d_round_rect(cw_rect_make(m, m, w - 2 * m, h - 2 * m), w * 0.03f, 6, bg);
    cw_r2d_push_clip(cw_rect_make(m, m, w - 2 * m, h - 2 * m));
    float s = w * 0.085f;
    for (int i = -20; i < 40; i++) {
      cw_r2d_line(cw_v2((float)i * s, 0), cw_v2((float)i * s + h, h), w * 0.008f, ink);
      cw_r2d_line(cw_v2((float)i * s, h), cw_v2((float)i * s + h, 0), w * 0.008f, ink);
    }
    cw_r2d_pop_clip();
    cw_r2d_round_rect_lines(cw_rect_make(m * 1.9f, m * 1.9f, w - 3.8f * m, h - 3.8f * m), w * 0.02f, w * 0.012f, 6, ink);
    /* a medallion in the middle */
    cw_r2d_circle(cw_v2(w * 0.5f, h * 0.5f), w * 0.16f, 48, bg);
    cw_r2d_circle_lines(cw_v2(w * 0.5f, h * 0.5f), w * 0.16f, w * 0.014f, 48, ink);
    cw_r2d_circle_lines(cw_v2(w * 0.5f, h * 0.5f), w * 0.11f, w * 0.008f, 48, ink);
    return;
  }
  if (face < 0 || face >= 52) CW_FATAL("tt_faces: no card face %d", face);
  if (!cw_texture_valid(face_tex[face])) {
    static const char RANK[] = "23456789TJQKA", SUIT[] = "SHCD";
    char path[32];
    snprintf(path, sizeof path, "cards/%c%c.png", RANK[face % 13], SUIT[face / 13]);
    face_tex[face] = cw_texture_load(path, &(cw_texture_desc){.filter = CW_FILTER_LINEAR});
    if (!cw_texture_valid(face_tex[face])) CW_FATAL("tt_faces: the card picture %s did not load", path);
  }
  cw_r2d_sprite(&(cw_sprite){.texture = face_tex[face], .pos = cw_v2(0, 0), .size = cw_v2(w, h)});
}
