/* bk_select: the d-pad's hops (no window, no GPU).
 *
 * With desc.wide_cone (opt-in; the default is the engine's hop alone, also checked), the hop of a straight press
 * (bk_select_hop_select): where the engine's cone (about 60 degrees either side) holds a
 * target it is the engine's hop, unchanged; where it holds none, a target lying more across the press than along it
 * (up to about 80 degrees) is reached; a diagonal press with nothing ahead still stays. Through bk_select_tick, with a
 * pad's d-pad held as a person holds it: the first tick hops, the hold repeats on the engine's timing (18 ticks, then
 * every 9), a press with nothing that way at all still stays, and down from a row's first card reaches the next row's card
 * lying far across instead of doing nothing.
 *
 * CONTROLS that must fail: the engine's hop alone (cw_cursor_hop_select) leaves that straight press where it was, and
 * a d-pad held the same way through cw_cursors_step alone never reaches the next row. */
#include <math.h>
#include <string.h>

#include "boardkit/bk_select.h"
#include "cartwheel/platform.h"
#include "check.h"

/* one frame and one tick of input with the pad's buttons held */
static bk_sel_event tick(bk_select *s, uint32_t buttons, uint32_t pressed) {
  static cw_raw_input raw;
  memset(&raw, 0, sizeof raw);
  raw.pads[0].connected = true;
  raw.pads[0].buttons = buttons;
  raw.pads[0].pressed = pressed;
  cw_input_frame_begin(&raw);
  cw_input_tick_begin();
  bk_sel_event e = bk_select_tick(s, 0);
  cw_input_ticks_end();
  return e;
}

int main(void) {
  /* a row of three (y 0) and one card of the next row, low and far across (65 degrees off straight down from the first) */
  cw_vec2 pts[4] = { { 0, 0 }, { 120, 0 }, { 240, 0 }, { 190, 90 } };
  int kit = bk_select_hop_select(pts, 4, 2, 1, 0, NULL, BK_SELECT_WIDE_CONE, NULL, 0, NULL);
  CHECK(kit < 0, "nothing lies to the right of the row's end, even widely: it stays (%d)", kit);
  int engine;
  kit = bk_select_hop_select(pts, 4, 1, 1, 0, NULL, BK_SELECT_WIDE_CONE, NULL, 0, NULL);
  CHECK(kit == 2, "with a target in the engine's cone the hop is the engine's (%d)", kit);
  kit = bk_select_hop_select(pts, 4, 0, 0, 1, NULL, BK_SELECT_WIDE_CONE, NULL, 0, NULL);
  engine = cw_cursor_hop_select(pts, 4, 0, cw_v2(0, 1), NULL, NULL, 0, NULL);
  CONTROL(engine < 0, "down from the row's first card finds nothing in the engine's cone (%d)", engine);
  CHECK(kit == 3, "down from the first card: the next row's card, 65 degrees across (%d)", kit);
  cw_vec2 far[3] = { { 0, 0 }, { 400, 40 }, { 30, 200 } };
  CHECK(bk_select_hop_select(far, 3, 0, 1, 0, NULL, BK_SELECT_WIDE_CONE, NULL, 0, NULL) == 1, "a target in the cone beats a nearer one across it");
  cw_vec2 diag[2] = { { 0, 0 }, { 300, -200 } };
  CHECK(bk_select_hop_select(diag, 2, 0, 1, 1, NULL, BK_SELECT_WIDE_CONE, NULL, 0, NULL) == -1 && bk_select_hop_select(diag, 2, 0, 1, 0, NULL, BK_SELECT_WIDE_CONE, NULL, 0, NULL) == 1,
        "a diagonal press is never widened (a target 79 degrees off it stays out; the straight press reaches it)");
  CHECK(bk_select_hop_select(diag, 2, 1, 0, -1, NULL, BK_SELECT_WIDE_CONE, NULL, 0, NULL) == -1, "nothing up within 80 degrees: it stays");

  /* through bk_select_tick, a pad's d-pad */
  cw_action left = cw_action_add("left", 0.5f), right = cw_action_add("right", 0.5f), up = cw_action_add("up", 0.5f),
            down = cw_action_add("down", 0.5f), ok = cw_action_add("confirm", 0.5f);
  cw_action_bind_text(left, "pad:left"), cw_action_bind_text(right, "pad:right"), cw_action_bind_text(up, "pad:up");
  cw_action_bind_text(down, "pad:down"), cw_action_bind_text(ok, "pad:south");
  bk_select *s = bk_select_new(&(bk_select_desc){ .left = left, .right = right, .up = up, .down = down, .confirm = ok, .back = -1,
                                                  .wide_cone = BK_SELECT_WIDE_CONE });
  t3_vec3 p3[4];
  for (int i = 0; i < 4; i++) p3[i] = (t3_vec3){ pts[i].x, pts[i].y, 0 };
  cw_cursors_set_points(bk_select_cursors(s), p3, 4);
  bk_select_place(s, 0, 0);
  const uint32_t R = 1u << CW_PAD_RIGHT, D = 1u << CW_PAD_DOWN;
  tick(s, 0, 0);
  bk_sel_event e = tick(s, R, R);
  CHECK(e.kind == BK_SEL_MOVED && e.target == 1, "the first tick of right hops (to %d)", e.target);
  int hops = 0, last = 1;
  for (int t = 1; t < 18 + 9 * 2 + 1; t++) {
    e = tick(s, R, 0);
    if (e.kind == BK_SEL_MOVED) hops++, last = e.target;
  }
  CHECK(hops == 1 && last == 2, "held right: one repeat on the engine's timing reaches the row's end (%d repeats, at %d)", hops, last);
  tick(s, 0, 0);
  e = tick(s, R, R);
  CHECK(e.kind == BK_SEL_NONE && bk_select_target(s, 0) == 2, "right at the row's end with nothing that way: it stays");
  tick(s, 0, 0);
  bk_select_place(s, 0, 0);
  e = tick(s, D, D);
  CHECK(e.kind == BK_SEL_MOVED && e.target == 3, "down from the first card reaches the next row (at %d)", e.target);
  /* off by default: a select made without wide_cone hops as the engine does */
  bk_select *plain = bk_select_new(&(bk_select_desc){ .left = left, .right = right, .up = up, .down = down, .confirm = ok, .back = -1 });
  cw_cursors_set_points(bk_select_cursors(plain), p3, 4);
  bk_select_place(plain, 0, 0);
  tick(plain, 0, 0);
  e = tick(plain, D, D);
  CHECK(e.kind == BK_SEL_NONE && bk_select_target(plain, 0) == 0 && bk_select_hop_select(pts, 4, 0, 0, 1, NULL, 0, NULL, 0, NULL) == -1,
        "without wide_cone (the default) down from the first card stays, as the engine's hop does");
  bk_select_free(plain);
  /* the control: the engine's cursors alone, the same d-pad held */
  cw_cursors *c = cw_cursors_new(NULL);
  cw_cursors_set_points(c, p3, 4);
  cw_cursors_place(c, 0, 0);
  for (int t = 0; t < 40; t++) cw_cursors_step(c, 0, cw_v2(0, 1));
  CONTROL(cw_cursors_target(c, 0) == 0, "the engine's cursor alone, down held from the first card, never leaves it");
  cw_cursors_free(c);
  bk_select_free(s);
  return DONE("select");
}
