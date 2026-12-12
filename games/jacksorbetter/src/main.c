/* Jacks or Better: video poker at a card table, the original's rules (rules.c) in a 3D card room (cardkit).
 *
 *   play  the d-pad moves along the cards (down drops to the button below them, up climbs back), confirm holds a
 *         card or presses DEAL / DRAW. Touch or mouse: tap a card to hold it, tap the button.
 *   jacksorbetter_auto plays itself through the same raw input (pad presses, taps, clicks in turn).
 *
 * $1000, $5 a hand, full-pay 9/6; the stack refills if it ever runs short. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cardkit/ck_app.h"
#include "cardkit/ck_card.h"
#include "cardkit/ck_chips.h"
#include "cardkit/ck_faces.h"
#include "cardkit/ck_ground.h"
#include "cardkit/ck_hud.h"
#include "cardkit/ck_room.h"
#include "cardkit/ck_sound.h"
#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/project.h"
#include "cartwheel/prompt.h"
#include "cartwheel/quality.h"
#include "cartwheel/render2d.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "rules.h"

#ifndef JB_AUTOPILOT
#define JB_AUTOPILOT 0
#endif

/* ── the table's layout (units of 10 cm, the baize at y = 0, the player toward +z) ── */
/* the row lies near the far rail, so the racetrack and the rail show across the top of the frame at full card size; the
 * deck and the discards beside it, your chips and the betting circle beneath it, all in view and clear of the panels */
#define ROW_Z (-4.2f)
#define SLOT_DX 0.70f
#define HOLD_TUCK 0.16f /* a held card slides toward the player (kept = close to you), as the original tucks it down */
static const t3_vec3 DECK_AT = { 2.05f, 0, ROW_Z - 0.3f };
static const t3_vec3 DISCARD_AT = { -2.05f, 0, ROW_Z - 0.3f };
static const t3_vec3 BANK_AT = { -1.45f, 0, ROW_Z + 0.95f };
static const t3_vec3 BET_AT = { 1.5f, 0, ROW_Z + 0.95f };
static const t3_vec3 HOUSE_AT = { 0.6f, 1.4f, -8.0f }; /* over the far rail: the house's chips come and go there */
#define LEAVERS 10

static const ck_view TITLE_VIEW = { { 0, 0.5f, -6.0f }, 26.0f, 0.30f, 0, 40 };
static const ck_view PLAY_VIEW = { { 0, 0, ROW_Z }, 6.0f, 0.98f, 0, 27 };

/* the button and the hint (canvas px), as the original lays them out under the cards */
static const cw_rect BTN = { 800, 884, 320, 92 };
#define HINT_Y 822

typedef struct chipfly { ck_pile pile; t3_vec3 a, b; float t, dur; int amount; bool active; int to_bank; } chipfly;

static struct {
  jb_game g;
  bool in_match, built;
  uint32_t ticks;
  cw_node world, camera;
  ck_room room;
  cw_node card[5], focus_ring[5], win_ring[5], slot_mark[5];
  ck_card shown[5];
  float hold_k[5], focus_k[5], win_k[5];
  struct { cw_node node; ck_pose from; float t; bool active; } leave[LEAVERS];
  cw_node discard;
  int discards;
  ck_pile bank, bet;
  chipfly fly[3];
  int bank_shown_minus; /* money in flight toward the bank pile */
  int last_hands, last_state, last_bank;
  float cam_k;           /* 0 the room, 1 the table */
  float result_t, refill_t;
  /* debug */
  int32_t d_state, d_bank, d_hands, d_wins, d_draws, d_focus, d_held, d_playing, d_flights, d_leaves, d_result, d_refills;
  int32_t d_taps, d_pad, d_cam, d_holds;
  int g_card[5];
  int32_t d_card_xy[10]; /* each slot's middle on screen (canvas px, x then y): the touch gate taps there */
  int bot_hand;
} G;

/* ── poses ── */
static ck_pose slot_pose(int i, float tuck) {
  return ck_pose_flat((t3_vec3){ ((float)i - 2) * SLOT_DX, CK_CARD_T * 0.5f + 0.001f, ROW_Z + tuck * HOLD_TUCK }, 0, true);
}
static t3_vec3 deck_top(void) {
  int n = G.g.have_deck ? G.g.deck.n : 52;
  return (t3_vec3){ DECK_AT.x, ck_room_deck_top(n + 1) - CK_CARD_T * 0.5f, DECK_AT.z };
}

/* ── the pointer's target (what the rules call a tap on) ── */
static int pointer_target(float x, float y) {
  if (ck_hit(BTN, x, y, 24)) return JB_T_BUTTON;
  for (int i = 0; i < 5; i++) {
    if (G.g.hand[i].card == CK_NO_CARD || G.g.hand[i].flying) continue;
    cw_rect r = ck_card_screen(G.camera, slot_pose(i, G.g.hand[i].held ? 1.0f : 0.0f));
    if (ck_hit(r, x, y, 12)) return JB_T_CARD0 + i;
  }
  return CK_TAP_MISS;
}

static uint32_t host_random(void *u) {
  (void)u;
  /* the host's own random in 1..2^30 (the originals' love.math.random(2^30)): the engine's generator, seeded by the
   * ticks a person took before the first press */
  static uint32_t s = 0;
  if (!s) s = 0x2f6b1d35u ^ (G.ticks * 2654435761u);
  s ^= s << 13, s ^= s >> 17, s ^= s << 5;
  return s % 1073741824u + 1;
}

/* ── chips in flight ── */
static void fly_start(t3_vec3 a, t3_vec3 b, int amount, int to_bank) {
  for (int i = 0; i < 3; i++)
    if (!G.fly[i].active) {
      chipfly *f = &G.fly[i];
      f->a = a, f->b = b, f->t = 0, f->dur = 0.55f, f->amount = amount, f->active = true, f->to_bank = to_bank;
      ck_pile_set(&f->pile, amount);
      cw_node_set(f->pile.root, "visible", cw_val_bool(true));
      if (to_bank) G.bank_shown_minus += amount;
      ck_sound_play(CK_SND_CHIPS, 0.6f);
      return;
    }
}
static void fly_update(float dt) {
  G.d_flights = 0;
  for (int i = 0; i < 3; i++) {
    chipfly *f = &G.fly[i];
    if (!f->active) continue;
    G.d_flights++;
    f->t += dt / f->dur;
    float k = f->t >= 1 ? 1 : ck_ease_out(f->t);
    t3_vec3 p = { f->a.x + (f->b.x - f->a.x) * k, f->a.y + (f->b.y - f->a.y) * k + 0.5f * 4 * k * (1 - k), f->a.z + (f->b.z - f->a.z) * k };
    cw_node3d_set_position(f->pile.root, p);
    if (f->t >= 1) {
      f->active = false;
      cw_node_set(f->pile.root, "visible", cw_val_bool(false));
      if (f->to_bank) G.bank_shown_minus -= f->amount;
    }
  }
}

/* ── the match ── */
static void begin(void) {
  jb_init(&G.g, host_random, NULL);
  G.in_match = true;
  G.g.confirm_held = true; /* the press that started play must be let go before it deals (one press, one action) */
  memset(G.shown, CK_NO_CARD, sizeof G.shown);
  G.last_hands = 0, G.last_state = JB_IDLE, G.last_bank = G.g.bankroll;
  G.discards = 0;
  G.bot_hand = 0;
}
static void start(int players, void *u) {
  (void)players, (void)u;
  begin();
}
static void quit(void *u) {
  (void)u;
  G.in_match = false;
}
static void shell_sound(cw_shell_sound s, void *u) {
  (void)u;
  ck_sound_play(s == CW_SHELL_SND_MOVE ? CK_SND_PLACE : CK_SND_DEAL, 0.5f);
}

/* the events the rules raised this tick: sounds, chips, discards */
static int snd_seen[5];
static void events(void) {
  const jb_game *g = &G.g;
  int now[5] = { g->sound_deal, g->sound_place, g->sound_shuffle, g->sound_chips, g->sound_win };
  static const ck_snd S[5] = { CK_SND_DEAL, CK_SND_PLACE, CK_SND_SHUFFLE, CK_SND_CHIPS, CK_SND_WIN };
  for (int i = 0; i < 5; i++) {
    if (now[i] > snd_seen[i] && i != 3) ck_sound_play(S[i], i == 0 ? 0.9f : i == 1 ? 0.8f : 1);
    snd_seen[i] = now[i];
  }
  if (g->hands != G.last_hands) { /* a new hand: the ante leaves the stack for the betting circle */
    G.last_hands = g->hands;
    if (g->refill_msg) G.refill_t = 0;
    fly_start(BANK_AT, BET_AT, JB_BET, 0);
    ck_pile_set(&G.bet, 0);
    G.discards = 0;
  }
  if (g->state == JB_RESULT && G.last_state != JB_RESULT) { /* the house takes the bet; a win comes back to the stack */
    G.result_t = 0;
    fly_start(BET_AT, HOUSE_AT, JB_BET, 0);
    ck_pile_set(&G.bet, 0);
    if (g->last_win > 0) fly_start(HOUSE_AT, BANK_AT, g->last_win, 1);
  }
  G.last_state = g->state;
}

static void bot_plan(void);

static void fixed_update(void *u, double dt) {
  (void)u;
  G.ticks++;
  bool play = cw_shell_update();
  if (!play || !G.in_match) return;
  ck_frame_in in;
  ck_app_read(&in);
  int target = in.ptr_down ? pointer_target(in.ptr_x, in.ptr_y) : CK_TAP_MISS;
  int hands = G.g.hands;
  jb_tick(&G.g, in.down, in.ptr_down, target, dt);
  if (G.g.in.tap != CK_TAP_NONE) G.d_taps++;
  if (in.down) G.d_pad++;
  (void)hands;
  events();
#if JB_AUTOPILOT
  if (ck_bot_idle()) bot_plan();
#endif
  const jb_game *g = &G.g;
  G.d_state = g->state, G.d_bank = g->bankroll, G.d_hands = g->hands, G.d_wins = g->wins, G.d_draws = g->draws;
  G.d_focus = g->focus, G.d_refills = g->refills, G.d_holds = g->holds_toggled;
  G.d_playing = 1;
  G.d_held = 0;
  for (int i = 0; i < 5; i++) G.d_held |= g->hand[i].held ? 1 << i : 0;
  G.d_result = g->have_result ? (int32_t)g->result_key : -1;
}

/* ── the bot: one decision each time its queue empties ── */
static void bot_plan(void) {
  const jb_game *g = &G.g;
  int method = G.bot_hand % 3; /* 0 the pad, 1 taps, 2 the mouse */
  int kind = method == 1 ? CK_BOT_TAP : CK_BOT_CLICK;
  uint32_t ok = 1u << (G.bot_hand % 2 ? CW_PAD_EAST : CW_PAD_SOUTH);
  if (g->state == JB_IDLE || g->state == JB_RESULT) {
    ck_bot_push(CK_BOT_WAIT, g->state == JB_RESULT ? 110 : 40, 0, 0, 0);
    if (method == 0) ck_bot_push(CK_BOT_PAD, 4, ok, 0, 0);
    else ck_bot_push(kind, 4, 0, BTN.x + BTN.w * 0.5f, BTN.y + BTN.h * 0.5f);
    ck_bot_push(CK_BOT_WAIT, 20, 0, 0, 0);
    G.bot_hand++;
    return;
  }
  if (g->state != JB_HOLDING) {
    ck_bot_push(CK_BOT_WAIT, 6, 0, 0, 0);
    return;
  }
  /* what to keep: the cards that make a pair or better, else a high card or two (jacks and up) */
  ck_card h[5];
  for (int i = 0; i < 5; i++) h[i] = g->hand[i].card;
  uint8_t mask = 0;
  ck_hand k = ck_poker_eval(h, &mask);
  if (k == CK_HIGH) {
    mask = 0;
    for (int i = 0; i < 5; i++)
      if (CK_RANK(h[i]) >= 11) mask |= (uint8_t)(1 << i);
  }
  int want = -1;
  for (int i = 0; i < 5; i++)
    if (((mask >> i) & 1) != g->hand[i].held) { want = i; break; }
  if (method != 0) {
    if (want >= 0) {
      cw_rect r = ck_card_screen(G.camera, slot_pose(want, g->hand[want].held ? 1.0f : 0.0f));
      ck_bot_push(kind, 4, 0, r.x + r.w * 0.5f, r.y + r.h * 0.5f);
    } else
      ck_bot_push(kind, 4, 0, BTN.x + BTN.w * 0.5f, BTN.y + BTN.h * 0.5f);
    ck_bot_push(CK_BOT_WAIT, 24, 0, 0, 0);
    return;
  }
  if (want >= 0) {
    int f = g->focus;
    if (f == 0) ck_bot_push(CK_BOT_PAD, 4, 1u << CW_PAD_UP, 0, 0);
    else if (f - 1 < want) ck_bot_push(CK_BOT_PAD, 4, 1u << CW_PAD_RIGHT, 0, 0);
    else if (f - 1 > want) ck_bot_push(CK_BOT_PAD, 4, 1u << CW_PAD_LEFT, 0, 0);
    else ck_bot_push(CK_BOT_PAD, 4, ok, 0, 0);
  } else if (g->focus != 0)
    ck_bot_push(CK_BOT_PAD, 4, 1u << CW_PAD_DOWN, 0, 0);
  else
    ck_bot_push(CK_BOT_PAD, 4, ok, 0, 0);
  ck_bot_push(CK_BOT_WAIT, 16, 0, 0, 0);
}

/* ── the 3D frame ── */
static float approach(float v, float to, float rate, float dt) { return v + (to - v) * (1 - expf(-rate * dt)); }

static void view_update(float dt) {
  const jb_game *g = &G.g;
  bool playing = G.in_match && cw_shell_screen_now() == CW_SHELL_PLAY;
  G.cam_k = approach(G.cam_k, playing ? 1.0f : 0.0f, 2.2f, dt);
  float k = G.cam_k * G.cam_k * (3 - 2 * G.cam_k);
  ck_view gv;
  ck_camera_set(G.camera, ck_ground_view(&gv) ? gv : ck_view_lerp(TITLE_VIEW, PLAY_VIEW, k));
  G.d_cam = (int32_t)lroundf(G.cam_k * 100);
  ck_room_deck_set(&G.room, g->have_deck ? g->deck.n : 52);
  for (int i = 0; i < 5; i++) {
    const jb_slot *s = &g->hand[i];
    if (s->card != G.shown[i]) {
      /* a new card in the slot: the old one goes to the discards (face down), the new one flies from the deck */
      if (G.shown[i] != CK_NO_CARD) {
        for (int l = 0; l < LEAVERS; l++)
          if (!G.leave[l].active) {
            G.leave[l].active = true, G.leave[l].t = 0;
            G.leave[l].from = slot_pose(i, G.hold_k[i]);
            ck_card_set_front(G.leave[l].node, CK_FACE(G.shown[i]));
            cw_node_set(G.leave[l].node, "visible", cw_val_bool(true));
            break;
          }
      }
      G.shown[i] = s->card;
      if (s->card != CK_NO_CARD) ck_card_set_front(G.card[i], CK_FACE(s->card));
    }
    bool show = s->card != CK_NO_CARD;
    cw_node_set(G.card[i], "visible", cw_val_bool(show));
    ck_ground_active(G.g_card[i], show && !s->flying);
    G.hold_k[i] = approach(G.hold_k[i], s->held ? 1.0f : 0.0f, 14, dt);
    if (show) {
      ck_pose to = slot_pose(i, G.hold_k[i]);
      if (s->flying) {
        float f = jb_flight(g, i);
        t3_vec3 a = deck_top();
        ck_node_pose(G.card[i], ck_pose_flight(a, 0.12f, false, to.pos, 0, true, f, 0.9f));
      } else
        ck_node_pose(G.card[i], to);
    }
    bool focus = g->state == JB_HOLDING && g->focus == i + 1;
    bool won = g->state == JB_RESULT && g->have_result && ((g->result_mask >> i) & 1);
    G.focus_k[i] = approach(G.focus_k[i], focus ? 1.0f : 0.0f, 16, dt);
    G.win_k[i] = approach(G.win_k[i], won ? 1.0f : 0.0f, 6, dt);
    t3_vec3 rp = slot_pose(i, G.hold_k[i]).pos;
    rp.y = 0.004f;
    cw_node3d_set_position(G.focus_ring[i], rp);
    cw_node3d_set_position(G.win_ring[i], rp);
    ck_ring_set(G.focus_ring[i], (cw_color){ 2.4f, 1.8f, 0.45f, 1 }, G.focus_k[i]);
    ck_ring_set(G.win_ring[i], (cw_color){ 0.55f, 1.3f, 3.0f, 1 }, G.win_k[i]);
  }
  /* the discards */
  for (int i = 0; i < 5; i++) {
    cw_rect r = ck_card_screen(G.camera, slot_pose(i, 0));
    G.d_card_xy[i * 2] = (int32_t)lroundf(r.x + r.w * 0.5f), G.d_card_xy[i * 2 + 1] = (int32_t)lroundf(r.y + r.h * 0.5f);
  }
  G.d_leaves = 0;
  for (int l = 0; l < LEAVERS; l++) {
    if (!G.leave[l].active) continue;
    G.d_leaves++;
    G.leave[l].t += dt / 0.45f;
    float k2 = ck_ease_out(fminf(G.leave[l].t, 1));
    ck_pose p = G.leave[l].from;
    t3_vec3 to = { DISCARD_AT.x, 0.03f + 0.004f * (float)(G.discards % 8), DISCARD_AT.z };
    ck_node_pose(G.leave[l].node, ck_pose_flight(p.pos, 0, true, to, -0.03f, false, k2, 0.5f));
    if (G.leave[l].t >= 1) {
      G.leave[l].active = false;
      cw_node_set(G.leave[l].node, "visible", cw_val_bool(false));
      G.discards++;
    }
  }
  cw_node_set(G.discard, "visible", cw_val_bool(G.discards > 0));
  /* the money on the table */
  fly_update(dt);
  bool bet_down = g->state != JB_IDLE && g->state != JB_RESULT && !G.fly[0].active && !G.fly[1].active && !G.fly[2].active;
  if (bet_down) ck_pile_set(&G.bet, JB_BET);
  ck_pile_set(&G.bank, ck_pile_shown(g->bankroll - G.bank_shown_minus));
  G.result_t += dt, G.refill_t += dt;
  ck_ground_update(G.camera);
}

/* ── the HUD ── */
static void paytable(void) {
  const jb_game *g = &G.g;
  ck_panel(cw_rect_make(30, 18, 1170, 236), 1);
  float step = 42;
  const float colX[2] = { 60, 680 }, colW[2] = { 540, 440 };
  for (int i = 0; i < CK_PAYTABLE_ROWS; i++) {
    ck_hand key = ck_paytable_row(i);
    int col = i >= 5;
    float x = colX[col], w = colW[col], y = 32 + (float)(i % 5) * step;
    char amt[16];
    snprintf(amt, sizeof amt, "$%d", ck_jacks_multiplier(key) * JB_BET);
    if (g->state == JB_RESULT && g->have_result && g->result_key == key && g->last_win > 0) {
      cw_r2d_round_rect(cw_rect_make(x - 14, y - 2, w + 28, step - 2), 8, 6, CK_GOLD);
      cw_text_style st = { .size = 36, .color = CK_INK, .own_backdrop = true };
      cw_r2d_text(ck_font(), ck_hand_name(key), cw_v2(x, y), &st);
      float aw = cw_font_measure(ck_font(), amt, &st).width;
      cw_r2d_text(ck_font(), amt, cw_v2(x + w - aw, y), &st);
    } else {
      ck_text(ck_hand_name(key), x, y, 36, CK_QUIET, CW_ALIGN_LEFT);
      ck_text(amt, x + w, y, 36, CK_WIN, CW_ALIGN_RIGHT);
    }
  }
}

static void hud(void) {
  const jb_game *g = &G.g;
  paytable();
  ck_panel(cw_rect_make(1230, 18, 660, 110), 1);
  ck_text("JACKS OR BETTER", 1560, 40, 60, CK_GOLD, CW_ALIGN_CENTER);
  /* the result, in the clear strip between the paytable and the cards; a win swells in, a loss stays calm */
  char rt[64];
  jb_result_text(g, rt, sizeof rt);
  if (rt[0]) {
    bool up = g->last_win > 0;
    float a = fminf(1, G.result_t * 3);
    float size = up ? 88 * (1 + 0.12f * expf(-G.result_t * 5)) : 60;
    float w = ck_text_width(rt, size);
    ck_panel(cw_rect_make(960 - w * 0.5f - 40, 270 - size * 0.12f, w + 80, size * 1.24f), a);
    cw_color c = up ? CK_WIN : CK_QUIET;
    c.a = a;
    ck_text(rt, 960, 270, size, c, CW_ALIGN_CENTER);
  }
  if (g->refill_msg) {
    float w = ck_text_width("FRESH STACK - ON THE HOUSE", 40);
    ck_panel(cw_rect_make(1430 - w * 0.5f - 30, 150, w + 60, 58), 1);
    ck_text("FRESH STACK - ON THE HOUSE", 1430, 158, 40, CK_GOLD, CW_ALIGN_CENTER);
  }
  /* HELD across each held card's middle: rank and suit stay visible above it */
  for (int i = 0; i < 5; i++) {
    if (!g->hand[i].held || g->hand[i].flying || G.hold_k[i] < 0.05f) continue;
    cw_rect r = ck_card_screen(G.camera, slot_pose(i, G.hold_k[i]));
    float bh = 58, by = r.y + r.h * 0.56f - bh * 0.5f;
    cw_color gold = CK_GOLD;
    gold.a = fminf(1, G.hold_k[i] * 1.5f);
    cw_r2d_round_rect(cw_rect_make(r.x - 8, by + 4, r.w + 16, bh), 8, 6, (cw_color){ 0, 0, 0, 0.35f * gold.a });
    cw_r2d_round_rect(cw_rect_make(r.x - 8, by, r.w + 16, bh), 8, 6, gold);
    cw_text_style st = { .size = 44, .color = CK_INK, .own_backdrop = true };
    st.color.a = gold.a;
    float tw = cw_font_measure(ck_font(), "HELD", &st).width;
    cw_r2d_text(ck_font(), "HELD", cw_v2(r.x + (r.w - tw) * 0.5f, by + 6), &st);
  }
  /* the one button: the hint first, the button beneath it */
  bool ptr = ck_app_pointer_last();
  const char *label = jb_button_label(g);
  if (label) {
    const char *hint;
    if (g->state == JB_HOLDING)
      hint = ptr ? "Tap a card to hold it, then tap DRAW" : "{move_left|move_right}: choose   {confirm}: hold   {move_down}: to DRAW";
    else
      hint = ptr ? "Tap DEAL" : "{confirm}: DEAL";
    /* the reminder of how to hold goes with Settings > Show controls off; DEAL, asked for now, stays */
    if (g->state != JB_HOLDING || cw_shell_prompts_shown()) {
      float hw = ptr ? ck_text_width(hint, 34) : cw_prompt_text_size(ck_font(), hint, -1, 34).x;
      ck_panel(cw_rect_make(960 - hw * 0.5f - 26, HINT_Y - 8, hw + 52, 56), 0.9f);
      if (ptr) ck_text(hint, 960, HINT_Y, 34, CK_DIM, CW_ALIGN_CENTER);
      else ck_prompt(hint, 960, HINT_Y, 34, CK_DIM);
    }
    ck_button(label, BTN, g->state != JB_HOLDING || g->focus == 0, 1);
  }
  ck_money_row(g->bankroll, JB_BET, g->state == JB_RESULT ? g->last_win : 0, 0,
               g->mood == JB_MOOD_WIN ? CK_MOOD_WIN : g->mood == JB_MOOD_LOSS ? CK_MOOD_LOSS : CK_MOOD_NONE, 1920);
}

static void render(void *u, double alpha) {
  (void)u, (void)alpha;
  static double last;
  double now = cw_time();
  float dt = last > 0 ? (float)(now - last) : 1.0f / 60;
  if (dt > 0.1f) dt = 0.1f;
  last = now;
  if (G.built) view_update(dt);
  if (G.in_match && cw_shell_screen_now() == CW_SHELL_PLAY && cw_shell_hud_shown() && !getenv("JB_NO_HUD") && !getenv("CK_GROUND_VIEW")) {
    cw_r2d_begin(NULL);
    hud();
    cw_r2d_end();
  }
  cw_shell_draw();
}

/* ── start up ── */
static bool warmup(void *u) {
  (void)u;
  if (G.built) return true;
  cw_node root = cw_tree_root(cw_scene_app_tree());
  G.world = cw_node_get(root, "Main");
  G.camera = cw_node_get(root, "Main/Camera");
  if (!cw_node_valid(G.world) || !cw_node_valid(G.camera)) CW_FATAL("jacksorbetter: the scene has no Main/Camera");
  ck_sound_init(); /* the mixer exists from the first warmup on */
  ck_cards_init(cw_scene_app_tree());
  ck_room_build(&G.room, G.world);
  ck_room_deck(&G.room, DECK_AT, 0);
  for (int i = 0; i < 5; i++) {
    char nm[24];
    snprintf(nm, sizeof nm, "Card%d", i);
    G.card[i] = ck_card_new(G.world, nm, CK_FACE(0), CK_FACE_BACK);
    G.g_card[i] = ck_ground_add(G.card[i], -CK_CARD_T * 0.5f, CK_CARD_T * 0.5f, 0, "Card");
    cw_node_set(G.card[i], "visible", cw_val_bool(false));
    G.focus_ring[i] = ck_ring_new(G.world, "Focus", CK_CARD_W + 0.06f, CK_CARD_H + 0.06f, 0.05f, 0.05f);
    G.win_ring[i] = ck_ring_new(G.world, "Win", CK_CARD_W + 0.06f, CK_CARD_H + 0.06f, 0.05f, 0.05f);
    /* the printed slot on the baize where each card lands */
    G.slot_mark[i] = ck_ring_new(G.world, "Slot", CK_CARD_W + 0.02f, CK_CARD_H + 0.02f, 0.04f, 0.012f);
    t3_vec3 sp = slot_pose(i, 0).pos;
    sp.y = 0.002f;
    cw_node3d_set_position(G.slot_mark[i], sp);
    ck_ring_set(G.slot_mark[i], (cw_color){ 0.5f, 0.42f, 0.2f, 1 }, 0.45f);
  }
  for (int l = 0; l < LEAVERS; l++) {
    G.leave[l].node = ck_card_new(G.world, "Leaving", CK_FACE(0), CK_FACE_BACK);
    cw_node_set(G.leave[l].node, "visible", cw_val_bool(false));
  }
  G.discard = ck_card_new(G.world, "Discards", CK_FACE(0), CK_FACE_BACK);
  ck_node_pose(G.discard, ck_pose_flat((t3_vec3){ DISCARD_AT.x, CK_CARD_T * 0.5f + 0.001f, DISCARD_AT.z }, -0.03f, false));
  ck_ground_add(G.discard, -CK_CARD_T * 0.5f, CK_CARD_T * 0.5f, 0, "Discards");
  cw_node_set(G.discard, "visible", cw_val_bool(false));
  ck_room_spot(G.world, BET_AT, 0.3f);
  ck_pile_init(&G.bank, G.world, BANK_AT, 0); /* below the cards on your left: three stacks at most, taller as it grows */
  G.bank.max_stacks = 3;
  G.bank.spacing = 0.41f;
  ck_pile_init(&G.bet, G.world, BET_AT, 0);
  for (int i = 0; i < 3; i++) {
    ck_pile_init(&G.fly[i].pile, G.world, BANK_AT, 0);
    G.fly[i].pile.spacing = 0.4f;
    ck_pile_grounded(&G.fly[i].pile, false); /* chips in the air */
    cw_node_set(G.fly[i].pile.root, "visible", cw_val_bool(false));
  }
  ck_ground_probe(G.bank.ground[0], CK_CHIP_R, CK_CHIP_R);
  ck_pile_set(&G.bank, JB_START_BANK);
  ck_camera_set(G.camera, TITLE_VIEW);
  cw_font_preload_range(ck_font(), 32, 126);
  G.built = true;
  return true;
}

static void init(void *u) {
  (void)u;
  cw_project_load_input();
  ck_app_input_init();
  ck_faces_init();
  cw_prompt_set_font(ck_font());
  cw_shell_init(&(cw_shell_desc){ .title = "JACKS OR BETTER", .subtitle = "video poker at the card table", .max_players = 1,
                                  .start = start, .quit = quit, .sound = shell_sound, .font = ck_font(), .prompts_setting = true,
                                  .accent = (cw_color){ 0.95f, 0.78f, 0.25f, 1 } });
  static const char *names[] = { "game.state", "game.bankroll", "game.hands", "game.wins", "game.draws", "game.focus",
                                 "game.held", "game.playing", "view.flights", "view.leaving", "game.result", "game.refills",
                                 "input.taps", "input.pad_frames", "view.camera", "game.holds" };
  int32_t *ptrs[] = { &G.d_state, &G.d_bank, &G.d_hands, &G.d_wins, &G.d_draws, &G.d_focus, &G.d_held, &G.d_playing,
                      &G.d_flights, &G.d_leaves, &G.d_result, &G.d_refills, &G.d_taps, &G.d_pad, &G.d_cam, &G.d_holds };
  for (int i = 0; i < (int)(sizeof names / sizeof names[0]); i++) cw_debug_i32(names[i], ptrs[i]);
  cw_debug_field("view.card_xy", G.d_card_xy, CW_DBG_I32, 10);
#if JB_AUTOPILOT
  ck_bot_install();
  cw_shell_start(1);
#endif
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = { .title = "Jacks or Better", .width = 1920, .height = 1080, .debug = true, .init = init,
                             .warmup = warmup, .fixed_update = fixed_update, .render = render, .touch_pointer = false };
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("scenes/cardroom.cwscene", &app);
}
