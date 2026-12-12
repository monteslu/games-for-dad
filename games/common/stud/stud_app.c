/* Five and seven card stud, heads-up against the dealer: the originals' rules (stud.c) in the 3D card room
 * (cardkit). One source for both games: ST_N is 5 or 7.
 *
 *   play  the d-pad cycles the action buttons (CHECK / BET / FOLD, or CALL / RAISE / FOLD facing a bet), confirm acts;
 *         between hands confirm deals. Touch or mouse: tap a button.
 *   <game>_auto plays itself through the same raw input (pad presses, taps, clicks in turn). */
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
#include "stud.h"

#ifndef ST_N
#error "ST_N (5 or 7) must be defined"
#endif
#ifndef ST_AUTOPILOT
#define ST_AUTOPILOT 0
#endif
#if ST_N == 7
#define TITLE "SEVEN CARD STUD"
#define APP_TITLE "Seven Card Stud"
#define SUBTITLE "the full game against the dealer"
#else
#define TITLE "FIVE CARD STUD"
#define APP_TITLE "Five Card Stud"
#define SUBTITLE "one hole card against the dealer"
#endif

/* ── the table (units of 10 cm, the baize at y = 0, the player toward +z) ── */
#define ROWS_X (-0.55f)
/* the dealer's row near the far rail, so the racetrack and the rail show across the top of the frame at full card size */
#define D_ROW_Z (-4.25f)
#define P_ROW_Z (D_ROW_Z + 2.48f)
#define SLOT_DX 0.72f
#define HOLE_TUCK 0.14f /* the player's own down cards sit a little nearer him, turned a touch: his to see */
#define FIRST_X (ROWS_X - (float)(ST_N - 1) * 0.5f * SLOT_DX) /* the first slot's middle */
#define LAST_X (ROWS_X + (float)(ST_N - 1) * 0.5f * SLOT_DX)
/* everything on the felt in view and clear of the panels: the house's chips beside the dealer's row, the deck and your
 * chips between the rows on the left (the deck where cards fly to both rows), the discards beside your row */
static const t3_vec3 HOUSE_AT = { FIRST_X - 0.9f, 0, D_ROW_Z };
#if ST_N == 7
static const t3_vec3 DECK_AT = { FIRST_X - 0.75f, 0, D_ROW_Z + 1.12f };
static const t3_vec3 BANK_AT = { FIRST_X + 0.1f, 0, D_ROW_Z + 1.24f };
#else
static const t3_vec3 DECK_AT = { FIRST_X - 1.2f, 0, D_ROW_Z + 1.12f };
static const t3_vec3 BANK_AT = { FIRST_X - 0.35f, 0, D_ROW_Z + 1.24f };
#endif
static const t3_vec3 DISCARD_AT = { FIRST_X - 0.8f, 0, P_ROW_Z + 0.05f };
static const t3_vec3 POT_AT = { 1.8f, 0, (D_ROW_Z + P_ROW_Z) * 0.5f };
#define LEAVERS 16

static const ck_view TITLE_VIEW = { { 0, 0.5f, -6.0f }, 26.0f, 0.30f, 0, 40 };
static const ck_view PLAY_VIEW = { { -0.1f, 0, (D_ROW_Z + P_ROW_Z) * 0.5f - 0.1f }, 9.6f, 1.02f, 0, 28 };

/* the button column (canvas px), as the originals lay it out right of the table */
#define MENU_X 1585.0f
#define MENU_Y0 520.0f
#define MENU_W 310.0f
#define MENU_H 92.0f
#define MENU_GAP 56.0f
static cw_rect slot_rect(int i) { return cw_rect_make(MENU_X, MENU_Y0 + (float)i * (MENU_H + MENU_GAP), MENU_W, MENU_H); }

typedef struct chipfly { ck_pile pile; t3_vec3 a, b; float t, dur; int amount; bool active; int to_bank, to_pot; } chipfly;
#define FLIES 6

static struct {
  st_game g;
  bool in_match, built;
  uint32_t ticks;
  cw_node world, camera;
  ck_room room;
  cw_node pc[ST_N], dc[ST_N], pwin[ST_N], dwin[ST_N], pmark[ST_N], dmark[ST_N];
  ck_card pshown[ST_N], dshown[ST_N];
  float pwin_k[ST_N], dwin_k[ST_N];
  struct { cw_node node; ck_pose from; float t; bool active; } leave[LEAVERS];
  cw_node discard;
  int discards;
  ck_pile bank, pot, house;
  int g_pc[ST_N], g_dc[ST_N];
  chipfly fly[FLIES];
  int to_bank, to_pot; /* money in flight toward the bank and the pot */
  bool pot_paid;
  int last_staked, last_state, last_hands;
  float cam_k, result_t, line_t;
  char last_action[48];
  int32_t d_state, d_bank, d_hands, d_wins, d_losses, d_folds, d_pushes, d_dfolds, d_raises, d_staked, d_focus, d_nmenu;
  int32_t d_playing, d_flights, d_leaves, d_outcome, d_face, d_taps, d_pad, d_cam, d_street, d_refills, d_actions;
  int bot_n;
} G;

/* ── poses ── */
static float slot_x(int i) { return ROWS_X + ((float)i - (float)(ST_N - 1) * 0.5f) * SLOT_DX; }
static ck_pose p_slot(int i) {
  bool hole = st_player_hole_slot(&G.g, i);
  return ck_pose_flat((t3_vec3){ slot_x(i), CK_CARD_T * 0.5f + 0.001f, P_ROW_Z + (hole ? HOLE_TUCK : 0) }, hole ? 0.05f : 0, true);
}
static ck_pose d_slot(int i, bool up) { return ck_pose_flat((t3_vec3){ slot_x(i), CK_CARD_T * 0.5f + 0.001f, D_ROW_Z }, 0, up); }
static t3_vec3 deck_top(void) {
  int n = G.g.have_deck ? G.g.deck.n : 52;
  return (t3_vec3){ DECK_AT.x, ck_room_deck_top(n + 1) - CK_CARD_T * 0.5f, DECK_AT.z };
}

static int pointer_target(float x, float y) {
  int n = G.g.state == ST_DECIDE ? G.g.nmenu : (G.g.state == ST_IDLE || G.g.state == ST_RESULT) ? 1 : 0;
  for (int i = 0; i < n; i++)
    if (ck_hit(slot_rect(i), x, y, 24)) return ST_T_SLOT0 + i;
  return CK_TAP_MISS;
}

static uint32_t host_random(void *u) {
  (void)u;
  static uint32_t s = 0;
  if (!s) s = 0x6b43a9b5u ^ (G.ticks * 2654435761u);
  s ^= s << 13, s ^= s >> 17, s ^= s << 5;
  return s % 1073741824u + 1;
}

/* ── chips in flight ── */
static void fly_start(t3_vec3 a, t3_vec3 b, int amount, int to_bank, int to_pot) {
  if (amount <= 0) return;
  for (int i = 0; i < FLIES; i++)
    if (!G.fly[i].active) {
      chipfly *f = &G.fly[i];
      f->a = a, f->b = b, f->t = 0, f->dur = 0.6f, f->amount = amount, f->active = true, f->to_bank = to_bank, f->to_pot = to_pot;
      ck_pile_set(&f->pile, amount);
      cw_node_set(f->pile.root, "visible", cw_val_bool(true));
      cw_node3d_set_position(f->pile.root, a);
      G.to_bank += to_bank ? amount : 0, G.to_pot += to_pot ? amount : 0;
      ck_sound_play(CK_SND_CHIPS, 0.55f);
      return;
    }
}
static void fly_update(float dt) {
  G.d_flights = 0;
  for (int i = 0; i < FLIES; i++) {
    chipfly *f = &G.fly[i];
    if (!f->active) continue;
    G.d_flights++;
    f->t += dt / f->dur;
    float k = f->t >= 1 ? 1 : ck_ease_out(f->t);
    t3_vec3 p = { f->a.x + (f->b.x - f->a.x) * k, f->a.y + (f->b.y - f->a.y) * k + 0.6f * 4 * k * (1 - k), f->a.z + (f->b.z - f->a.z) * k };
    cw_node3d_set_position(f->pile.root, p);
    if (f->t >= 1) {
      f->active = false;
      cw_node_set(f->pile.root, "visible", cw_val_bool(false));
      G.to_bank -= f->to_bank ? f->amount : 0, G.to_pot -= f->to_pot ? f->amount : 0;
    }
  }
}

/* ── the match ── */
static void begin(void) {
  st_init(&G.g, ST_N, host_random, NULL);
  G.in_match = true;
  G.g.confirm_held = true; /* the press that started play must be let go before it deals (one press, one action) */
  memset(G.pshown, CK_NO_CARD, sizeof G.pshown);
  memset(G.dshown, CK_NO_CARD, sizeof G.dshown);
  G.last_staked = 0, G.last_state = ST_IDLE, G.last_hands = 0, G.pot_paid = false;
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

static int snd_seen[5];
static void events(void) {
  const st_game *g = &G.g;
  int now[5] = { g->sound_deal, g->sound_place, g->sound_shuffle, g->sound_chips, g->sound_win };
  static const ck_snd S[5] = { CK_SND_DEAL, CK_SND_PLACE, CK_SND_SHUFFLE, CK_SND_CHIPS, CK_SND_WIN };
  for (int i = 0; i < 5; i++) {
    if (now[i] > snd_seen[i] && i != 3) ck_sound_play(S[i], i == 0 ? 0.9f : i == 1 ? 0.8f : 1);
    snd_seen[i] = now[i];
  }
  if (g->hands != G.last_hands) G.last_hands = g->hands, G.last_staked = 0, G.pot_paid = false, G.discards = 0;
  if (g->staked > G.last_staked) { /* the player's chips and the dealer's matching chips go into the pot */
    int d = g->staked - G.last_staked;
    fly_start(BANK_AT, POT_AT, d, 0, 1);
    fly_start(HOUSE_AT, POT_AT, d, 0, 1);
    G.last_staked = g->staked;
  }
  if (g->state == ST_RESULT && G.last_state != ST_RESULT) {
    G.result_t = 0;
    int pot = st_pot(g);
    G.pot_paid = true;
    switch (g->outcome) {
    case ST_OUT_WIN: case ST_OUT_DEALER_FOLDS: fly_start(POT_AT, BANK_AT, pot, 1, 0); break;
    case ST_OUT_PUSH: fly_start(POT_AT, BANK_AT, pot / 2, 1, 0), fly_start(POT_AT, HOUSE_AT, pot - pot / 2, 0, 0); break;
    default: fly_start(POT_AT, HOUSE_AT, pot, 0, 0); break;
    }
  }
  if (strcmp(g->action_line, G.last_action)) {
    snprintf(G.last_action, sizeof G.last_action, "%s", g->action_line);
    G.line_t = 0;
  }
  G.last_state = g->state;
}

static void bot_plan(void);

static void fixed_update(void *u, double dt) {
  (void)u;
  G.ticks++;
  bool play = cw_shell_update();
  G.d_playing = play && G.in_match;
  if (!play || !G.in_match) return;
  ck_frame_in in;
  ck_app_read(&in);
  int target = in.ptr_down ? pointer_target(in.ptr_x, in.ptr_y) : CK_TAP_MISS;
  st_tick(&G.g, in.down, in.ptr_down, target, dt);
  if (G.g.in.tap != CK_TAP_NONE) G.d_taps++;
  if (in.down) G.d_pad++;
  events();
#if ST_AUTOPILOT
  if (ck_bot_idle()) bot_plan();
#endif
  const st_game *g = &G.g;
  G.d_state = g->state, G.d_bank = g->bankroll, G.d_hands = g->hands, G.d_wins = g->wins, G.d_losses = g->losses;
  G.d_folds = g->folds, G.d_pushes = g->pushes, G.d_dfolds = g->dealer_folds, G.d_raises = g->dealer_raises;
  G.d_staked = g->staked, G.d_focus = g->focus, G.d_nmenu = g->nmenu, G.d_outcome = g->outcome, G.d_face = g->face;
  G.d_street = g->street, G.d_refills = g->refills, G.d_actions = g->actions;
}

/* ── the bot ── */
static void bot_plan(void) {
  const st_game *g = &G.g;
  int method = G.bot_n % 3; /* 0 the pad, 1 taps, 2 the mouse */
  int kind = method == 1 ? CK_BOT_TAP : CK_BOT_CLICK;
  uint32_t ok = 1u << (G.bot_n % 2 ? CW_PAD_EAST : CW_PAD_SOUTH);
  if (g->state == ST_IDLE || g->state == ST_RESULT) {
    ck_bot_push(CK_BOT_WAIT, g->state == ST_RESULT ? 120 : 40, 0, 0, 0);
    cw_rect r = slot_rect(0);
    if (method == 0) ck_bot_push(CK_BOT_PAD, 4, ok, 0, 0);
    else ck_bot_push(kind, 4, 0, r.x + r.w * 0.5f, r.y + r.h * 0.5f);
    ck_bot_push(CK_BOT_WAIT, 20, 0, 0, 0);
    G.bot_n++;
    return;
  }
  if (g->state != ST_DECIDE || g->nmenu < 1) {
    ck_bot_push(CK_BOT_WAIT, 6, 0, 0, 0);
    return;
  }
  /* mostly stay in (check or call), now and then bet or raise, rarely fold: every path gets played */
  uint32_t h = (uint32_t)(g->hands * 2654435761u) ^ (uint32_t)(g->street * 40503u) ^ (uint32_t)(g->actions * 97u);
  h ^= h >> 13;
  int roll = (int)(h % 20u);
  int want = roll < 1 ? 3 : roll < 6 ? 2 : 1; /* 1-based: the first item, the second, the third (fold) */
  if (want > g->nmenu) want = g->nmenu;
  if (method != 0) {
    cw_rect r = slot_rect(want - 1);
    ck_bot_push(CK_BOT_WAIT, 30, 0, 0, 0);
    ck_bot_push(kind, 4, 0, r.x + r.w * 0.5f, r.y + r.h * 0.5f);
    ck_bot_push(CK_BOT_WAIT, 24, 0, 0, 0);
    G.bot_n++;
    return;
  }
  if (g->focus < want) ck_bot_push(CK_BOT_PAD, 4, 1u << CW_PAD_DOWN, 0, 0);
  else if (g->focus > want) ck_bot_push(CK_BOT_PAD, 4, 1u << CW_PAD_UP, 0, 0);
  else ck_bot_push(CK_BOT_PAD, 4, ok, 0, 0), G.bot_n++;
  ck_bot_push(CK_BOT_WAIT, 18, 0, 0, 0);
}

/* ── the 3D frame ── */
static float approach(float v, float to, float rate, float dt) { return v + (to - v) * (1 - expf(-rate * dt)); }

static void leave(ck_pose from, ck_card c, bool up) {
  for (int l = 0; l < LEAVERS; l++)
    if (!G.leave[l].active) {
      G.leave[l].active = true, G.leave[l].t = -0.02f * (float)l;
      G.leave[l].from = from;
      (void)up;
      ck_card_set_front(G.leave[l].node, CK_FACE(c));
      ck_node_pose(G.leave[l].node, from);
      cw_node_set(G.leave[l].node, "visible", cw_val_bool(true));
      return;
    }
}

static void row_update(bool dealer, float dt) {
  const st_game *g = &G.g;
  for (int i = 0; i < ST_N; i++) {
    const st_card *c = dealer ? &g->d[i] : &g->p[i];
    ck_card *shown = dealer ? &G.dshown[i] : &G.pshown[i];
    cw_node node = dealer ? G.dc[i] : G.pc[i];
    bool landed_up = dealer ? (*shown != CK_NO_CARD && !st_dealer_hidden_slot(g, i)) : true;
    if (c->card != *shown) {
      if (*shown != CK_NO_CARD) leave(dealer ? d_slot(i, landed_up) : p_slot(i), *shown, landed_up);
      *shown = c->card;
      if (c->card != CK_NO_CARD) ck_card_set_front(node, CK_FACE(c->card));
    }
    bool show = c->card != CK_NO_CARD;
    ck_ground_active(dealer ? G.g_dc[i] : G.g_pc[i], show && !c->flying);
    cw_node_set(node, "visible", cw_val_bool(show));
    if (show) {
      ck_pose to = dealer ? d_slot(i, c->flying ? c->to_face_up : c->face_up) : p_slot(i);
      if (c->flying && c->flipping) { /* the showdown: turned over where it lies */
        float f = st_flight(g, dealer, i);
        ck_node_pose(node, ck_pose_flight(to.pos, 0, false, to.pos, 0, true, f, 0.55f));
      } else if (c->flying) {
        float f = st_flight(g, dealer, i);
        float yaw_to = dealer ? 0 : (st_player_hole_slot(g, i) ? 0.05f : 0);
        bool up_to = dealer ? c->to_face_up : true;
        ck_node_pose(node, ck_pose_flight(deck_top(), 0.1f, false, to.pos, yaw_to, up_to, f, 0.9f));
      } else
        ck_node_pose(node, to);
    }
    bool won = dealer ? (g->ring_d && ((g->win_d >> i) & 1)) : (g->ring_p && ((g->win_p >> i) & 1));
    won = won && g->state == ST_RESULT && show;
    float *k = dealer ? &G.dwin_k[i] : &G.pwin_k[i];
    *k = approach(*k, won ? 1.0f : 0.0f, 6, dt);
    cw_node ring = dealer ? G.dwin[i] : G.pwin[i];
    t3_vec3 rp = (dealer ? d_slot(i, true) : p_slot(i)).pos;
    rp.y = 0.004f;
    cw_node3d_set_position(ring, rp);
    ck_ring_set(ring, (cw_color){ 0.55f, 1.3f, 3.0f, 1 }, *k);
  }
}

static void view_update(float dt) {
  const st_game *g = &G.g;
  bool playing = G.in_match && cw_shell_screen_now() == CW_SHELL_PLAY;
  G.cam_k = approach(G.cam_k, playing ? 1.0f : 0.0f, 2.2f, dt);
  float k = G.cam_k * G.cam_k * (3 - 2 * G.cam_k);
  ck_view gv;
  ck_camera_set(G.camera, ck_ground_view(&gv) ? gv : ck_view_lerp(TITLE_VIEW, PLAY_VIEW, k));
  G.d_cam = (int32_t)lroundf(G.cam_k * 100);
  ck_room_deck_set(&G.room, g->have_deck ? g->deck.n : 52);
  row_update(false, dt);
  row_update(true, dt);
  G.d_leaves = 0;
  for (int l = 0; l < LEAVERS; l++) {
    if (!G.leave[l].active) continue;
    G.d_leaves++;
    G.leave[l].t += dt / 0.5f;
    if (G.leave[l].t < 0) continue;
    float k2 = ck_ease_out(fminf(G.leave[l].t, 1));
    ck_pose p = G.leave[l].from;
    bool up = fabsf(p.rot.z) < 0.5f && fabsf(p.rot.x) < 0.5f;
    t3_vec3 to = { DISCARD_AT.x, 0.03f + 0.004f * (float)(G.discards % 10), DISCARD_AT.z };
    ck_node_pose(G.leave[l].node, ck_pose_flight(p.pos, 0, up, to, -0.07f, false, k2, 0.5f));
    if (G.leave[l].t >= 1) {
      G.leave[l].active = false;
      cw_node_set(G.leave[l].node, "visible", cw_val_bool(false));
      G.discards++;
    }
  }
  cw_node_set(G.discard, "visible", cw_val_bool(G.discards > 0));
  fly_update(dt);
  int pot = G.pot_paid ? 0 : st_pot(g);
  ck_pile_set(&G.pot, pot - G.to_pot);
  ck_pile_set(&G.bank, ck_pile_shown(g->bankroll - G.to_bank));
  G.result_t += dt, G.line_t += dt;
  ck_ground_update(G.camera);
}

/* ── the HUD ── */
static void hud(void) {
  const st_game *g = &G.g;
  /* sized to the name, spelled out (the games sort under F and S, not under a digit) */
  ck_panel(cw_rect_make(30, 18, ck_text_width(TITLE, 60) + 60, 100), 1);
  ck_text(TITLE, 60, 34, 60, CK_GOLD, CW_ALIGN_LEFT);
  ck_dealer_portrait(cw_rect_make(1570, 30, 330, 470), g->face);
  /* the dealer's lines, or the result, between the two rows of cards */
  cw_vec2 mid = ck_screen(G.camera, (t3_vec3){ ROWS_X, 0, (P_ROW_Z + D_ROW_Z) * 0.5f - 0.05f });
  float cy = mid.y;
  if (g->refill_msg) {
    float w = ck_text_width("FRESH STACK - ON THE HOUSE", 40);
    ck_panel(cw_rect_make(mid.x - w * 0.5f - 30, cy - 120, w + 60, 58), 1);
    ck_text("FRESH STACK - ON THE HOUSE", mid.x, cy - 112, 40, CK_GOLD, CW_ALIGN_CENTER);
  }
  if (g->state == ST_RESULT && g->result_text[0]) {
    bool up = g->outcome == ST_OUT_WIN || g->outcome == ST_OUT_DEALER_FOLDS;
    float a = fminf(1, G.result_t * 3);
    float size = up ? 64 * (1 + 0.1f * expf(-G.result_t * 5)) : 56;
    /* "WHO - HAND" on two lines, so the panel stays between the chips on the felt */
    char l1[64], l2[64];
    const char *dash = strstr(g->result_text, " - ");
    if (dash) {
      snprintf(l1, sizeof l1, "%.*s", (int)(dash - g->result_text), g->result_text);
      snprintf(l2, sizeof l2, "%s", dash + 3);
    } else
      snprintf(l1, sizeof l1, "%s", g->result_text), l2[0] = 0;
    int lines = l2[0] ? 2 : 1;
    float w = fmaxf(ck_text_width(l1, size), l2[0] ? ck_text_width(l2, size) : 0);
    float lh = size * 1.1f, h = lh * (float)(lines - 1) + size * 1.24f;
    ck_panel(cw_rect_make(mid.x - w * 0.5f - 36, cy - h * 0.5f, w + 72, h), a);
    cw_color c = up ? CK_WIN : CK_QUIET;
    c.a = a;
    float ty = cy - h * 0.5f + size * 0.12f;
    ck_text(l1, mid.x, ty, size, c, CW_ALIGN_CENTER);
    if (l2[0]) ck_text(l2, mid.x, ty + lh, size, c, CW_ALIGN_CENTER);
  } else if (g->dealer_line[0] || g->action_line[0]) {
    float w1 = g->dealer_line[0] ? ck_text_width(g->dealer_line, 34) : 0, w2 = g->action_line[0] ? ck_text_width(g->action_line, 44) : 0;
    float w = fmaxf(w1, w2);
    float h = (g->dealer_line[0] ? 44 : 0) + (g->action_line[0] ? 54 : 0);
    ck_panel(cw_rect_make(mid.x - w * 0.5f - 30, cy - h * 0.5f - 8, w + 60, h + 16), 1);
    float y = cy - h * 0.5f;
    if (g->dealer_line[0]) ck_text(g->dealer_line, mid.x, y, 34, CK_DIM, CW_ALIGN_CENTER), y += 44;
    if (g->action_line[0]) {
      cw_color c = CK_WHITE;
      c.a = fminf(1, 0.3f + G.line_t * 3);
      ck_text(g->action_line, mid.x, y, 44, c, CW_ALIGN_CENTER);
    }
  }
  /* the buttons */
  bool ptr = ck_app_pointer_last();
  if (g->state == ST_DECIDE) {
    for (int i = 0; i < g->nmenu; i++) {
      char l[24];
      st_item_label(&g->menu[i], l, sizeof l);
      ck_button(l, slot_rect(i), g->focus == i + 1, 1);
    }
    /* the hint under the column, its right edge at the column's (Settings > Show controls) */
    if (cw_shell_prompts_shown()) {
      const char *hint = ptr ? "Tap a button" : "{move_up|move_down}: choose   {confirm}: act";
      float hw = ptr ? ck_text_width(hint, 30) : cw_prompt_text_size(ck_font(), hint, -1, 30).x;
      float x = MENU_X + MENU_W - hw * 0.5f - 12;
      ck_panel(cw_rect_make(x - hw * 0.5f - 18, 922, hw + 36, 52), 0.9f);
      if (ptr) ck_text(hint, x, 930, 30, CK_DIM, CW_ALIGN_CENTER);
      else ck_prompt(hint, x, 930, 30, CK_DIM);
    }
  } else if (g->state == ST_IDLE || g->state == ST_RESULT) {
    ck_button("DEAL", slot_rect(0), true, 1);
    const char *hint = ptr ? "Tap DEAL" : "{confirm}: DEAL";
    float hw = ptr ? ck_text_width(hint, 32) : cw_prompt_text_size(ck_font(), hint, -1, 32).x;
    ck_panel(cw_rect_make(MENU_X + MENU_W * 0.5f - hw * 0.5f - 20, 630, hw + 40, 54), 0.9f);
    if (ptr) ck_text(hint, MENU_X + MENU_W * 0.5f, 638, 32, CK_DIM, CW_ALIGN_CENTER);
    else ck_prompt(hint, MENU_X + MENU_W * 0.5f, 638, 32, CK_DIM);
  }
  ck_money_row(g->bankroll, ST_BET, 0, (g->staked > 0 && g->state != ST_IDLE) ? st_pot(g) : 0,
               g->mood == ST_MOOD_WIN ? CK_MOOD_WIN : g->mood == ST_MOOD_LOSS ? CK_MOOD_LOSS : CK_MOOD_NONE, 1550);
}

static void render(void *u, double alpha) {
  (void)u, (void)alpha;
  static double last;
  double now = cw_time();
  float dt = last > 0 ? (float)(now - last) : 1.0f / 60;
  if (dt > 0.1f) dt = 0.1f;
  last = now;
  if (G.built) view_update(dt);
  if (G.in_match && cw_shell_screen_now() == CW_SHELL_PLAY && cw_shell_hud_shown() && !getenv("ST_NO_HUD") && !getenv("CK_GROUND_VIEW")) {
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
  if (!cw_node_valid(G.world) || !cw_node_valid(G.camera)) CW_FATAL("stud: the scene has no Main/Camera");
  ck_sound_init(); /* the mixer exists from the first warmup on */
  ck_cards_init(cw_scene_app_tree());
  ck_room_build(&G.room, G.world);
  ck_room_deck(&G.room, DECK_AT, 0.1f);
  for (int i = 0; i < ST_N; i++) {
    G.pc[i] = ck_card_new(G.world, "PCard", CK_FACE(0), CK_FACE_BACK);
    G.dc[i] = ck_card_new(G.world, "DCard", CK_FACE(0), CK_FACE_BACK);
    G.g_pc[i] = ck_ground_add(G.pc[i], -CK_CARD_T * 0.5f, CK_CARD_T * 0.5f, 0, "Card");
    G.g_dc[i] = ck_ground_add(G.dc[i], -CK_CARD_T * 0.5f, CK_CARD_T * 0.5f, 0, "Card");
    cw_node_set(G.pc[i], "visible", cw_val_bool(false));
    cw_node_set(G.dc[i], "visible", cw_val_bool(false));
    G.pwin[i] = ck_ring_new(G.world, "PWin", CK_CARD_W + 0.06f, CK_CARD_H + 0.06f, 0.05f, 0.05f);
    G.dwin[i] = ck_ring_new(G.world, "DWin", CK_CARD_W + 0.06f, CK_CARD_H + 0.06f, 0.05f, 0.05f);
    G.pmark[i] = ck_ring_new(G.world, "PSlot", CK_CARD_W + 0.02f, CK_CARD_H + 0.02f, 0.04f, 0.012f);
    G.dmark[i] = ck_ring_new(G.world, "DSlot", CK_CARD_W + 0.02f, CK_CARD_H + 0.02f, 0.04f, 0.012f);
    t3_vec3 a = { slot_x(i), 0.002f, P_ROW_Z }, b = { slot_x(i), 0.002f, D_ROW_Z };
    cw_node3d_set_position(G.pmark[i], a), cw_node3d_set_position(G.dmark[i], b);
    ck_ring_set(G.pmark[i], (cw_color){ 0.5f, 0.42f, 0.2f, 1 }, 0.45f);
    ck_ring_set(G.dmark[i], (cw_color){ 0.5f, 0.42f, 0.2f, 1 }, 0.45f);
  }
  for (int l = 0; l < LEAVERS; l++) {
    G.leave[l].node = ck_card_new(G.world, "Leaving", CK_FACE(0), CK_FACE_BACK);
    cw_node_set(G.leave[l].node, "visible", cw_val_bool(false));
  }
  G.discard = ck_card_new(G.world, "Discards", CK_FACE(0), CK_FACE_BACK);
  ck_node_pose(G.discard, ck_pose_flat((t3_vec3){ DISCARD_AT.x, CK_CARD_T * 0.5f + 0.001f, DISCARD_AT.z }, -0.07f, false));
  ck_ground_add(G.discard, -CK_CARD_T * 0.5f, CK_CARD_T * 0.5f, 0, "Discards");
  cw_node_set(G.discard, "visible", cw_val_bool(false));
  ck_room_spot(G.world, POT_AT, 0.55f);
  ck_pile_init(&G.bank, G.world, BANK_AT, 0); /* a block of four stacks at most, taller as it grows */
  G.bank.per_row = 2;
  G.bank.max_stacks = 4;
  G.bank.spacing = 0.41f;
  ck_pile_init(&G.pot, G.world, POT_AT, 0);
  G.pot.cluster = true;
  ck_pile_init(&G.house, G.world, HOUSE_AT, 0); /* beside the dealer's row, a block two stacks wide */
  G.house.per_row = 2;
  G.house.spacing = 0.41f;
  ck_pile_set(&G.house, 1500);
  ck_ground_probe(G.house.ground[0], CK_CHIP_R, CK_CHIP_R); /* the end of the house's row: nothing beside it shades its base */
  for (int i = 0; i < FLIES; i++) {
    ck_pile_init(&G.fly[i].pile, G.world, BANK_AT, 0);
    G.fly[i].pile.cluster = true;
    ck_pile_grounded(&G.fly[i].pile, false); /* chips in the air */
    cw_node_set(G.fly[i].pile.root, "visible", cw_val_bool(false));
  }
  ck_pile_set(&G.bank, ST_START_BANK);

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
  cw_shell_init(&(cw_shell_desc){ .title = TITLE, .subtitle = SUBTITLE, .max_players = 1, .start = start, .quit = quit,
                                  .sound = shell_sound, .prompts_setting = true, .font = ck_font(), .accent = (cw_color){ 0.95f, 0.78f, 0.25f, 1 } });
  static const char *names[] = { "game.state", "game.bankroll", "game.hands", "game.wins", "game.losses", "game.folds",
                                 "game.pushes", "game.dealer_folds", "game.dealer_raises", "game.staked", "game.focus",
                                 "game.menu", "game.playing", "view.flights", "view.leaving", "game.outcome", "game.face",
                                 "input.taps", "input.pad_frames", "view.camera", "game.street", "game.refills", "game.actions" };
  int32_t *ptrs[] = { &G.d_state, &G.d_bank, &G.d_hands, &G.d_wins, &G.d_losses, &G.d_folds, &G.d_pushes, &G.d_dfolds,
                      &G.d_raises, &G.d_staked, &G.d_focus, &G.d_nmenu, &G.d_playing, &G.d_flights, &G.d_leaves,
                      &G.d_outcome, &G.d_face, &G.d_taps, &G.d_pad, &G.d_cam, &G.d_street, &G.d_refills, &G.d_actions };
  for (int i = 0; i < (int)(sizeof names / sizeof names[0]); i++) cw_debug_i32(names[i], ptrs[i]);
#if ST_AUTOPILOT
  ck_bot_install();
  cw_shell_start(1);
#endif
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = { .title = APP_TITLE, .width = 1920, .height = 1080, .debug = true, .init = init,
                             .warmup = warmup, .fixed_update = fixed_update, .render = render, .touch_pointer = false };
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("scenes/cardroom.cwscene", &app);
}
