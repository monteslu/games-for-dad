/* bk_tip: the tooltip's pure parts and its audit (no window, no GPU).
 *
 * Placement (a thing inside a keep-out takes the whole keep-out), over a sweep of thing positions and sizes and box sizes on a 1920 x 1080 canvas: the box lies on the
 * canvas and never overlaps the thing it describes (whenever some side fits); near the right edge it flips to the
 * left; with the person's panel to the right of a thing it goes elsewhere instead of covering the panel.
 * Among other things (bk_tip_place_among): the box for one card of a row hides no other card, a seat panel's box keeps
 * off the next seat's panel, a tall box in a crowded corner covers other things before the person's own plate, and a box
 * beside a thing just under the person's plate at the canvas edge goes past the plate.
 * The look closer line: a seat with no device yet and no seat at all get the pad's look button, a seat on the keyboard
 * its own device's, the mouse its right button (the look key when a game's back has that button), a finger words.
 * Contrast: the box's ink on its paper is at least WCAG 4.5:1.
 * Audit: a game whose describe gives every thing words, and its face kinds a close-up, passes (bk.tip_ok 1) with
 * every inventory kind seen; HUD regions the pointer rests on count.
 *
 * CONTROLS that must fail: a box centred on its thing (what a naive tooltip does) is caught by the overlap check;
 * mid grey on mid grey is under 4.5:1; one kind's words removed from describe, and one face kind's close-up
 * removed, each drop bk.tip_ok to 0; a kind left out of the inventory drops it too; the place made without the others
 * covers neighbouring cards and the next seat's panel, the four centred sides cover the person's plate; the look action
 * for every seat, with no seat holding a device, draws no glyph (the line before); a back on the right button is seen. */
#include <math.h>
#include <string.h>

#include "boardkit/bk_tip.h"
#include "cartwheel/prompt.h"
#include "check.h"

static bool overlaps(cw_rect a, cw_rect b) {
  return a.x + 0.01f < b.x + b.w && b.x + 0.01f < a.x + a.w && a.y + 0.01f < b.y + b.h && b.y + 0.01f < a.y + a.h;
}
static bool on_canvas(cw_vec2 c, cw_rect r) { return r.x >= -0.01f && r.y >= -0.01f && r.x + r.w <= c.x + 0.01f && r.y + r.h <= c.y + 0.01f; }

/* the placement rules over a sweep; place == NULL: the naive centred box (the control) */
static int placement_broken(bool naive) {
  cw_vec2 cv = { 1920, 1080 };
  int bad = 0;
  for (float x = 0; x < 1900; x += 37)
    for (float y = 0; y < 1060; y += 29)
      for (int s = 0; s < 3; s++) {
        float tw = 40 + 60 * s, th = 40 + 90 * s;
        cw_rect thing = { x, y, tw, th };
        cw_vec2 box = { 300 + 80 * s, 180 + 160 * s };
        int side;
        cw_rect r = naive ? (cw_rect){ x + tw * 0.5f - box.x * 0.5f, y + th * 0.5f - box.y * 0.5f, box.x, box.y }
                          : bk_tip_place(cv, thing, box, NULL, 0, 20, &side);
        if (!naive && side == 4) continue; /* no side fits (a huge thing): checked below */
        bad += !on_canvas(cv, r) && !naive;
        bad += overlaps(r, thing);
      }
  return bad;
}

/* the place before bk_tip_place_among: the four sides centred on the thing, the first that covers no keep-out, else the
 * one covering least (the control for the crowded corner) */
static cw_rect centred_place(cw_vec2 canvas, cw_rect thing, cw_vec2 box, const cw_rect *keep, int nkeep, float gap) {
  const float m = canvas.y * 0.012f;
  float cx = thing.x + thing.w * 0.5f, cy = thing.y + thing.h * 0.5f;
  cw_rect cand[4] = { { thing.x + thing.w + gap, cy - box.y * 0.5f, box.x, box.y }, { thing.x - gap - box.x, cy - box.y * 0.5f, box.x, box.y },
                      { cx - box.x * 0.5f, thing.y - gap - box.y, box.x, box.y }, { cx - box.x * 0.5f, thing.y + thing.h + gap, box.x, box.y } };
  int best = -1;
  float best_cover = INFINITY;
  for (int i = 0; i < 4; i++) {
    cw_rect *r = &cand[i];
    if (i < 2) r->y = fminf(fmaxf(r->y, m), canvas.y - m - box.y);
    else r->x = fminf(fmaxf(r->x, m), canvas.x - m - box.x);
    if (!on_canvas(canvas, *r) || overlaps(*r, thing)) continue;
    float cover = 0;
    for (int k = 0; k < nkeep; k++) cover += overlaps(*r, keep[k]) ? 1 : 0;
    if (cover < best_cover) best_cover = cover, best = i;
  }
  return best >= 0 ? cand[best] : (cw_rect){ 0, 0, box.x, box.y };
}

/* a pretend game: three cards (a face kind), a space, a score chip in the HUD */
static int mode; /* 0 all said, 1 the space's words removed, 2 a card's close-up removed, 3 a kind not in the inventory */
static void face(int thing, cw_rect r, void *user) { (void)thing, (void)r, (void)user; }
static bool describe(int thing, bk_tip_text *t, void *user) {
  (void)user;
  if (thing == BK_TIP_REGION + 0) {
    t->kind = mode == 3 ? "mystery" : "score";
    bk_tip_title(t, "Red's score");
    bk_tip_line(t, "12 points");
    return true;
  }
  if (thing == BK_TIP_REGION + 1) {
    t->kind = "space";
    if (mode == 1) return false;
    bk_tip_title(t, "Market square");
    bk_tip_line(t, "Trade two goods for one coin");
    return true;
  }
  if (thing >= BK_TIP_REGION + 2 && thing <= BK_TIP_REGION + 4) {
    t->kind = "card";
    bk_tip_title(t, "Copper mine");
    bk_tip_line(t, "Costs 3 coins, scores 2 points");
    if (!(mode == 2 && thing == BK_TIP_REGION + 3)) t->face = face, t->face_aspect = 0.7f;
    return true;
  }
  return false;
}

int main(void) {
  CHECK(placement_broken(false) == 0, "the box stays on the canvas and never covers its thing (sweep)");
  CONTROL(placement_broken(true) > 0, "a box centred on its thing covers it");

  cw_vec2 cv = { 1920, 1080 };
  int side;
  cw_rect thing = { 1840, 500, 60, 80 };
  cw_rect r = bk_tip_place(cv, thing, cw_v2(400, 300), NULL, 0, 20, &side);
  CHECK(side == 1 && r.x + r.w <= thing.x, "at the right edge the box flips to the left (side %d)", side);
  cw_rect mid = { 900, 500, 60, 80 }, panel = { 980, 300, 500, 500 };
  r = bk_tip_place(cv, mid, cw_v2(400, 300), &panel, 1, 20, &side);
  CHECK(!overlaps(r, panel) && !overlaps(r, mid), "with the person's panel to the right it goes elsewhere (side %d)", side);
  cw_rect part = { 120, 60, 60, 40 }, own = { 20, 10, 460, 160 };
  r = bk_tip_place(cv, part, cw_v2(400, 200), &own, 1, 20, &side);
  CHECK(!overlaps(r, own), "a thing inside the person's own panel: the box goes beside the whole panel (side %d)", side);
  cw_rect top = { 900, 4, 60, 60 };
  r = bk_tip_place(cv, top, cw_v2(400, 300), NULL, 0, 20, &side);
  CHECK(on_canvas(cv, r) && !overlaps(r, top), "a thing at the top edge: the box stays on screen");

  /* among other things: a row of goal cards across the middle; the box for one card goes where it hides no other card */
  cw_rect row[9];
  for (int i = 0; i < 9; i++) row[i] = (cw_rect){ 300.0f + 150 * i, 420, 120, 170 };
  cw_vec2 big = { 380, 420 };
  cw_rect old = bk_tip_place(cv, row[4], big, NULL, 0, 20, &side);
  int hid_old = 0, hid_new = 0;
  for (int i = 0; i < 9; i++) hid_old += i != 4 && overlaps(old, row[i]);
  CONTROL(hid_old > 0, "the box placed without the others covers %d neighbouring cards", hid_old);
  cw_rect others[8];
  for (int i = 0, k = 0; i < 9; i++) if (i != 4) others[k++] = row[i];
  r = bk_tip_place_among(cv, row[4], big, NULL, 0, others, 8, 20, &side);
  for (int i = 0; i < 9; i++) hid_new += i != 4 && overlaps(r, row[i]);
  CHECK(hid_new == 0 && on_canvas(cv, r) && !overlaps(r, row[4]), "among the row the box hides no other card (side %d)", side);
  /* seat panels side by side along the top, no person seated: a panel's box keeps off the next panel */
  cw_rect seat0 = { 20, 20, 400, 200 }, seat1 = { 440, 20, 400, 200 }, seat2 = { 860, 20, 400, 200 };
  cw_rect seats[2] = { seat1, seat2 };
  old = bk_tip_place(cv, seat0, cw_v2(380, 300), NULL, 0, 20, &side);
  CONTROL(overlaps(old, seat1), "the seat panel's box placed without the others covers the next seat's panel");
  r = bk_tip_place_among(cv, seat0, cw_v2(380, 300), NULL, 0, seats, 2, 20, &side);
  CHECK(!overlaps(r, seat1) && !overlaps(r, seat2) && on_canvas(cv, r), "among the panels it covers no other seat's panel (side %d)", side);
  /* a tall box in a crowded corner: it may cover other things, never the person's own name plate */
  cw_rect corner_thing = { 60, 700, 80, 80 }, plate = { 170, 880, 300, 100 }, stuff[2] = { { 170, 80, 300, 300 }, { 170, 420, 300, 300 } };
  old = centred_place(cv, corner_thing, cw_v2(400, 700), &plate, 1, 20);
  CONTROL(overlaps(old, plate), "the tall box centred on its one fitting side (the place before) covers the person's plate");
  r = bk_tip_place_among(cv, corner_thing, cw_v2(400, 700), &plate, 1, stuff, 2, 20, &side);
  CHECK(!overlaps(r, plate) && !overlaps(r, corner_thing) && on_canvas(cv, r), "it covers the other things before the person's plate (side %d)", side);
  /* the first plot of the person's board, just under their name plate at the left edge (a harbour's hillside): a tall box
   * with a face fits only on the right, where any place level with the plot covers the plate: it goes past the plate */
  cw_rect plot = { 50, 600, 56, 50 }, own_plate = { 70, 505, 140, 95 };
  old = centred_place(cv, plot, cw_v2(547, 540), &own_plate, 1, 20);
  CONTROL(overlaps(old, own_plate), "the box beside the first plot (the place before) covers the person's plate");
  r = bk_tip_place_among(cv, plot, cw_v2(547, 540), &own_plate, 1, NULL, 0, 20, &side);
  CHECK(!overlaps(r, own_plate) && !overlaps(r, plot) && on_canvas(cv, r), "it goes past the plate instead (side %d, x %.0f)", side, r.x);

  float c1 = bk_contrast(bk_tip_ink(), bk_tip_paper()), c2 = bk_contrast(bk_tip_ink_soft(), bk_tip_paper());
  CHECK(c1 >= 4.5f && c2 >= 4.5f, "ink on paper %.1f:1, soft ink %.1f:1 (WCAG 4.5:1)", c1, c2);
  CONTROL(bk_contrast(cw_hex(0x777777ff), cw_hex(0x8a8a8aff)) < 4.5f, "mid grey on mid grey is under 4.5:1");
  CHECK(fabsf(bk_contrast(CW_WHITE, CW_BLACK) - 21) < 0.05f, "white on black is 21:1");

  static const char *const KINDS[] = { "score", "space", "card", NULL };
  static const char *const FACES[] = { "card", NULL };
  bk_tip *tip = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .face_kinds = FACES });
  for (int i = 0; i < 5; i++) bk_tip_region(tip, i, (cw_rect){ 100.0f + 120 * i, 40, 100, 60 });
  mode = 0;
  CHECK(bk_tip_audit(tip, NULL, -1), "every thing has words, every card a close-up, every kind seen: ok");
  bk_tip_audit_reset(tip);
  mode = 1;
  CONTROL(!bk_tip_audit(tip, NULL, -1), "the space's description removed");
  bk_tip_audit_reset(tip);
  mode = 2;
  CONTROL(!bk_tip_audit(tip, NULL, -1), "one card's close-up removed");
  bk_tip_audit_reset(tip);
  mode = 3;
  CONTROL(!bk_tip_audit(tip, NULL, -1), "a kind left out of the inventory");
  bk_tip_audit_reset(tip);
  mode = 0;
  CHECK(bk_tip_audit(tip, NULL, -1), "back to whole: ok again");
  /* another inventory: a kind nothing on the table describes is never seen; a list without it is whole again */
  static const char *const MORE[] = { "score", "space", "card", "harbour", NULL };
  bk_tip_set_kinds(tip, MORE);
  CONTROL(!bk_tip_audit(tip, NULL, -1), "a new inventory with a kind nothing shows is not ok");
  bk_tip_set_kinds(tip, KINDS);
  CHECK(bk_tip_audit(tip, NULL, -1), "back to the first inventory: ok");
  /* the rules in words */
  bk_tip_text w;
  memset(&w, 0, sizeof w);
  bk_tip_title(&w, "Crate rack");
  bk_tip_line(&w, "Stores 4 crates of bottled soda");
  bk_tip_line(&w, "Draws 14 power");
  CHECK(bk_tip_says(&w, "4 crate") && bk_tip_says(&w, "STORES crates") && bk_tip_says(&w, "rack"), "a line holding every token says it");
  CONTROL(!bk_tip_says(&w, "4 power"), "a number matches only as a whole number (4 is not 14)");
  CONTROL(!bk_tip_says(&w, "4 crate power"), "the tokens must share one line");
  bk_tip_rules_reset();
  bk_tip_rule_expect(&w, "rack", "4 crate");
  bk_tip_rule_expect(&w, "rack", "14 power");
  CHECK(bk_tip_rules_missing() == 0, "both rules said: none missing");
  bk_tip_rule_expect(&w, "rack", "2 crew");
  CONTROL(bk_tip_rules_missing() == 1, "a rule the words leave out is counted missing");
  bk_tip_rules_reset();
  /* the look closer line: a glyph for whoever pointed, whether or not a seat has a device yet */
  char pr[96];
  for (int p = 0; p < 4; p++) cw_input_assign(p, -1, 0); /* no seat holds a device yet (a cart before any input) */
  bk_tip_look_prompt(tip, 0, false, false, pr, sizeof pr);
  CHECK(!strcmp(pr, "{pad:west} look closer"), "the pad cursor of a seat with no device yet: the pad's look button (%s)", pr);
  bk_tip_look_prompt(tip, -1, false, false, pr, sizeof pr);
  CHECK(!strcmp(pr, "{pad:west} look closer"), "no seat (a computer's turn): the pad's look button (%s)", pr);
  cw_action lk = bk_tip_look_action(tip);
  uint32_t codes[4];
  CONTROL(cw_prompt_action_codes(&lk, 1, -1, codes, 4) == 0, "the look action for every seat with no device present draws no glyph (the old line)");
  cw_binding wb;
  cw_binding_parse("pad:west", &wb);
  CHECK(cw_prompt_glyph_code(wb) != 0, "the pad's look button is a glyph");
  cw_prompt_force_device(0, CW_PROMPT_KEYBOARD);
  bk_tip_look_prompt(tip, 0, false, false, pr, sizeof pr);
  CHECK(!strcmp(pr, "{look} look closer"), "a seat on the keyboard: the look action on its device (%s)", pr);
  cw_prompt_force_device(-1, CW_PROMPT_NONE);
  bk_tip_look_prompt(tip, -1, true, false, pr, sizeof pr);
  CHECK(!strcmp(pr, "{mouse:right} look closer") && !bk_tip_right_button_taken(tip), "the mouse: its right button (%s)", pr);
  bk_tip_look_prompt(tip, 0, true, true, pr, sizeof pr);
  CHECK(strstr(pr, "finger") && !strchr(pr, '{'), "a finger: words, no glyph (%s)", pr);
  /* a game's back on the right button: the right button no longer looks closer, the look key does */
  cw_action back = cw_action_add("back", 0.5f);
  cw_action_bind_text(back, "pad:east, key:backspace, mouse:right");
  CONTROL(bk_tip_right_button_taken(tip), "a back on the right button takes the button from the look");
  bk_tip_look_prompt(tip, -1, true, false, pr, sizeof pr);
  CHECK(!strcmp(pr, "{key:v} look closer"), "the mouse with the right button taken: the look key (%s)", pr);
  /* no_look: a game without the close look adds no look action (the one above, the control, has one) */
  CONTROL(!(bk_tip_look_action(tip) < 0), "a tooltip with the close look has no look action");
  bk_tip *plain = bk_tip_new(&(bk_tip_desc){ .describe = describe, .kinds = KINDS, .no_look = true });
  CHECK(bk_tip_look_action(plain) < 0 && !bk_tip_looking(plain), "no_look: no look action, never looking");
  bk_tip_free(plain);
  bk_tip_free(tip);
  return DONE("tip");
}
