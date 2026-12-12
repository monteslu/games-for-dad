/* Eight Ball: 8-ball against a CPU opponent on a 9-foot table in a pool hall, on cartwheel and three.c. The rules, the
 * CPU and the Box3D table are the original's (eb_rules.c, eb_bot.c, eb_table.c); this is the app round them.
 *
 *   aim     left / right swing the aim; down / up draw the cue back and push it in (how far back IS the power, and the
 *           shaft's finish fades from bare maple to red as it is drawn); the strike button shoots. Touch or mouse: drag
 *           back from the cue ball and let go. Nothing is timed.
 *   placing ball in hand: the d-pad (or a finger) moves the cue ball, the strike button or the PLACE button puts it down
 *   over    the strike button, or a tap, racks again
 *   eightball_auto plays the player's seat itself through the same controls (the pad and touch in turn).
 * Test switches (cw_test_env): EB_SEED (the rack), EB_NO_HUD (clean frames for the art script). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/audio.h"
#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/pipeline.h"
#include "cartwheel/platform.h"
#include "cartwheel/project.h"
#include "cartwheel/prompt.h"
#include "cartwheel/quality.h"
#include "cartwheel/render2d.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "ck_sound.h"
#include "ck_view.h"
#include "eb_game.h"
#include "eb_view.h"

#ifndef EIGHTBALL_AUTOPILOT
#define EIGHTBALL_AUTOPILOT 0
#endif

#define CW_ 1920.0f
#define CH_ 1080.0f
static const cw_rect PLACE_BTN = { 1560, 900, 300, 120 };

typedef struct save_data { int32_t wins, losses, games; } save_data;

static struct {
  eb_game g;
  bool in_match, built;
  cw_action left, right, pull, push, strike;
  bool prev[5];
  uint64_t last_edge[5], tick;
  bool ptr_prev;
  uint32_t seed;
  cw_node camera;
  cw_font font;
  double pull_max;
  int last_mood, last_phase;
  /* debug fields */
  int32_t d_phase, d_turn, d_shots, d_cpu_shots, d_pad_shots, d_drag_shots, d_racks, d_fouls, d_wins, d_losses, d_places, d_reracks;
  int32_t d_cue_cx, d_cue_cy;
  int32_t d_on_table, d_playing, d_cue_shown, d_pull_max, d_groups[2], d_pocket_sounds, d_clicks, d_rumbles, d_bot_shots;
  uint32_t hash;
} G;

static save_data *save(void) { return (save_data *)cw_shell_game_save(); }

/* ── the match ───────────────────────────────────────────────────────── */

static uint32_t seed_now(void) {
  const char *s = cw_test_env("EB_SEED");
  if (s && *s) return (uint32_t)strtoul(s, NULL, 10);
  return 0x51ed2701u ^ ((uint32_t)G.tick * 2654435761u); /* the ticks a person takes to start: every game differs */
}

static void start(int players, void *u) {
  (void)players, (void)u;
  eb_game_free(&G.g);
  eb_game_init(&G.g, seed_now());
  G.in_match = true;
  G.last_phase = G.g.phase, G.last_mood = 0;
  save()->games++;
}

static void shell_quit(void *u) {
  (void)u;
  G.in_match = false;
}
static void shell_sound(cw_shell_sound s, void *u) {
  (void)u;
  ck_sound_menu(s == CW_SHELL_SND_MOVE ? 0 : s == CW_SHELL_SND_BACK ? 2 : 1);
}
static const char *const PAUSE_ITEMS[2] = { "Rack again", NULL };
static void pause_item(int index, void *u) {
  (void)u;
  if (index == 0 && G.in_match) eb_game_rack(&G.g);
}
/* the menus show the table itself behind them */
static void draw_background(cw_shell_screen screen, cw_vec2 canvas, void *u) { (void)screen, (void)canvas, (void)u; }

/* ── the bot (eightball_auto): it plays the player's seat through the raw input, as a person would ──────── */

static struct {
  bool planned;
  int mode;            /* 0 the pad, 1 a finger */
  double angle, pull;
  int wait, settle, shots, drag_f, over_wait, place_wait;
  uint32_t rng;
} BOT = { .rng = 0x8badf00du };

static double bot_rnd(void *u) {
  (void)u;
  uint32_t x = BOT.rng;
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  BOT.rng = x;
  return (double)(x >> 8) / 16777216.0;
}

static void bot_plan(void) {
  const eb_game *g = &G.g;
  if (G.pull_max < 1) G.pull_max = eb_view_pull_max(CW_, CH_);
  eb_bot_ball snap[16];
  for (int i = 0; i < 16; i++) snap[i] = (eb_bot_ball){ g->t.b[i].num, g->t.b[i].x, g->t.b[i].z, g->t.b[i].pocketed };
  bool pk[16] = { 0 };
  for (int i = 0; i < 16; i++) pk[g->t.b[i].num] = g->t.b[i].pocketed;
  int tgt = eb_target_group(g->groups, pk, EB_PLAYER);
  eb_pt cue = { g->t.b[0].x, g->t.b[0].z };
  eb_bot_shot s = eb_bot_choose(snap, 16, cue, tgt, bot_rnd, NULL);
  if (!s.ok) s = eb_bot_safety(snap, 16, cue, tgt, bot_rnd, NULL);
  if (!s.ok) s.angle = bot_rnd(NULL) * M_PI * 2, s.power = 0.4;
  if (g->is_break) s.angle = M_PI + (bot_rnd(NULL) - 0.5) * 0.02, s.power = 0.95;
  BOT.angle = s.angle;
  BOT.pull = fmin(1.0, fmax(0.12, s.power)) * G.pull_max;
  BOT.mode = (g->pad_shots + g->drag_shots) % 2; /* the pad and a finger in turn */
  BOT.planned = true;
  BOT.wait = 25, BOT.settle = 0, BOT.drag_f = 0;
}

static void canvas_to_window(float cx, float cy, float *wx, float *wy) {
  int w, h;
  cw_window_size(&w, &h);
  *wx = cx * (float)w / CW_, *wy = cy * (float)h / CH_;
}

static void bot_filter(cw_raw_input *in, uint64_t frame, void *u) {
  (void)frame, (void)u;
  in->touches[1].active = in->touches[1].tapped = false;
  if (!G.in_match || cw_shell_screen_now() != CW_SHELL_PLAY) return;
  if (cw_debug_paused() && !cw_debug_steps_left()) return;
  const eb_game *g = &G.g;
  cw_pad_state *pad = &in->pads[0];
  pad->connected = true;
  if (g->phase == EB_OVER) {
    BOT.planned = false;
    if (++BOT.over_wait == 120) {
      if (BOT.shots % 2) pad->buttons |= 1u << CW_PAD_SOUTH, pad->pressed |= 1u << CW_PAD_SOUTH;
      else in->touches[1].active = in->touches[1].tapped = true, canvas_to_window(960, 540, &in->touches[1].x, &in->touches[1].y);
    }
    return;
  }
  BOT.over_wait = 0;
  if (g->phase == EB_PLACING) {
    BOT.planned = false;
    if (!g->place_ok) {
      if (BOT.place_wait % 2 == 0) pad->buttons |= 1u << CW_PAD_UP;
      BOT.place_wait++;
      return;
    }
    if (++BOT.place_wait > 40) {
      BOT.place_wait = 0;
      if (g->places % 2) pad->buttons |= 1u << CW_PAD_SOUTH, pad->pressed |= 1u << CW_PAD_SOUTH;
      else
        in->touches[1].active = in->touches[1].tapped = true,
        canvas_to_window(PLACE_BTN.x + PLACE_BTN.w / 2, PLACE_BTN.y + PLACE_BTN.h / 2, &in->touches[1].x, &in->touches[1].y);
    }
    return;
  }
  if (g->phase != EB_AIM || g->turn != EB_PLAYER) {
    BOT.planned = false;
    return;
  }
  if (!BOT.planned) bot_plan();
  if (BOT.wait > 0) {
    BOT.wait--;
    return;
  }
  if (BOT.mode == 0) {
    if (!g->pad_used) { /* the first press only wakes the pad's cue */
      pad->buttons |= 1u << CW_PAD_DOWN, pad->pressed |= 1u << CW_PAD_DOWN;
      BOT.wait = 10;
      return;
    }
    double d = remainder(BOT.angle - g->shot.angle, 2 * M_PI);
    bool done = true;
    if (fabs(d) > 0.012) pad->buttons |= 1u << (d > 0 ? CW_PAD_RIGHT : CW_PAD_LEFT), done = false;
    else if (g->shot.pull < BOT.pull - 8) pad->buttons |= 1u << CW_PAD_DOWN, done = false;
    else if (g->shot.pull > BOT.pull + 8) pad->buttons |= 1u << CW_PAD_UP, done = false;
    if (!done) {
      BOT.settle = 0;
      return;
    }
    if (++BOT.settle == 20) {
      pad->buttons |= 1u << CW_PAD_SOUTH, pad->pressed |= 1u << CW_PAD_SOUTH;
      BOT.shots++, G.d_bot_shots++;
      BOT.planned = false;
    }
    return;
  }
  /* a finger: down on the cue ball, drawn back opposite the aim, lifted */
  const int F = 36;
  BOT.drag_f++;
  if (BOT.drag_f <= 2) return; /* a released frame first: the drag arms on a lifted screen */
  if (BOT.drag_f > F + 8) {
    BOT.shots++, G.d_bot_shots++;
    BOT.planned = false;
    return;
  }
  float k = fminf(1, (float)(BOT.drag_f - 2) / (float)F);
  double reach = 4 + (BOT.pull - 4) * k;
  double x = g->t.b[0].x - cos(BOT.angle) * reach, z = g->t.b[0].z - sin(BOT.angle) * reach;
  float cx, cy;
  if (BOT.drag_f <= F + 2 && eb_view_to_canvas(CW_, CH_, x, z, &cx, &cy)) {
    in->touches[1].active = true, in->touches[1].tapped = BOT.drag_f == 3;
    canvas_to_window(cx, cy, &in->touches[1].x, &in->touches[1].y);
  }
}

/* ── input ───────────────────────────────────────────────────────────── */

static bool held(cw_action a) {
  for (int p = 0; p < 4; p++)
    if (cw_action_pressed(p, a)) return true;
  return false;
}

static void read_input(eb_input *in) {
  memset(in, 0, sizeof *in);
  G.tick++;
  /* the original's readEdges: an edge counts once per 9 ticks per button (a resting thumb or a flaky mapping can
   * double up; a person cannot) */
  cw_action order[5] = { G.left, G.right, G.push, G.pull, G.strike };
  bool down[5], edge[5];
  for (int i = 0; i < 5; i++) {
    down[i] = held(order[i]);
    edge[i] = down[i] && !G.prev[i] && G.tick - G.last_edge[i] >= 9;
    if (edge[i]) G.last_edge[i] = G.tick;
    G.prev[i] = down[i];
    if (edge[i]) in->pad_press = true;
  }
  in->shot.held_left = down[0], in->shot.held_right = down[1], in->shot.held_up = down[2], in->shot.held_down = down[3];
  in->shot.edge_left = edge[0], in->shot.edge_right = edge[1], in->shot.edge_up = edge[2], in->shot.edge_down = edge[3];
  in->shot.confirm = edge[4];
  /* the pointer: the mouse and every finger drive the one cue */
  const cw_raw_input *raw = cw_input_raw();
  if (!raw) return;
  int w, h;
  cw_window_size(&w, &h);
  float sx = CW_ / (float)(w > 0 ? w : 1920), sy = CH_ / (float)(h > 0 ? h : 1080);
  bool down_any = false, tap = false;
  float px = 0, py = 0;
  if (raw->mouse_present && (raw->mouse_buttons & 1)) down_any = true, px = raw->mouse_x * sx, py = raw->mouse_y * sy;
  if (raw->mouse_present && (raw->mouse_pressed & 1)) tap = true, px = raw->mouse_x * sx, py = raw->mouse_y * sy;
  for (int i = 0; i < CW_MAX_TOUCHES; i++) {
    const cw_touch_state *t = &raw->touches[i];
    if (t->active || t->tapped) {
      if (!down_any || t->tapped) px = t->x * sx, py = t->y * sy;
      if (t->active) down_any = true;
      if (t->tapped) tap = true;
    }
  }
  in->shot.ptr_down = down_any;
  in->tap = tap;
  bool on_place = px >= PLACE_BTN.x && px < PLACE_BTN.x + PLACE_BTN.w && py >= PLACE_BTN.y && py < PLACE_BTN.y + PLACE_BTN.h;
  in->ptr_on_place = (down_any || tap) && on_place;
  in->tap_place = tap && on_place && G.g.phase == EB_PLACING;
  if (down_any || tap) {
    double x, z;
    if (eb_view_from_canvas(CW_, CH_, px, py, &x, &z)) in->shot.ptr_on_cloth = true, in->shot.ptr_x = x, in->shot.ptr_z = z;
  }
}

/* ── the tick ────────────────────────────────────────────────────────── */

static void publish(void) {
  const eb_game *g = &G.g;
  G.d_phase = g->phase, G.d_turn = g->turn, G.d_shots = g->shots, G.d_cpu_shots = g->cpu_shots, G.d_pad_shots = g->pad_shots;
  G.d_drag_shots = g->drag_shots, G.d_racks = g->racks, G.d_fouls = g->fouls, G.d_wins = g->wins, G.d_losses = g->losses;
  G.d_places = g->places, G.d_reracks = g->reracks, G.d_groups[0] = g->groups[0], G.d_groups[1] = g->groups[1];
  int on = 0;
  for (int i = 0; i < 16; i++) on += !g->t.b[i].pocketed;
  G.d_on_table = on;
  G.d_playing = G.in_match && cw_shell_screen_now() == CW_SHELL_PLAY;
  G.d_cue_shown = eb_view_cue_shown();
  float ccx = -1, ccy = -1;
  if (G.built) eb_view_to_canvas(CW_, CH_, g->t.b[0].x, g->t.b[0].z, &ccx, &ccy);
  G.d_cue_cx = (int32_t)lroundf(ccx), G.d_cue_cy = (int32_t)lroundf(ccy);
  G.d_pull_max = (int32_t)lround(G.pull_max);
  G.hash = eb_table_hash(&g->t) ^ ((uint32_t)g->phase << 24) ^ ((uint32_t)g->turn << 28);
}

static void play_sounds(const eb_game *g) {
  for (int i = 0; i < g->t.nsnd; i++) {
    const eb_sound *s = &g->t.snd[i];
    float pan = (float)(s->x / EB_W) * 0.6f;
    switch (s->kind) {
    case EB_SND_STRIKE: ck_sound_strike(s->volume, pan); break;
    case EB_SND_CLICK: ck_sound_click(s->volume, pan), G.d_clicks++; break;
    case EB_SND_CUSHION: ck_sound_cushion(s->volume, pan); break;
    case EB_SND_POCKET:
      ck_sound_pocket(s->volume, pan), G.d_pocket_sounds++;
      cw_input_rumble(0, 0.25f, 0.1f, 90), G.d_rumbles++; /* a ball home: a soft knock in the hands */
      break;
    }
  }
}

static void fixed_update(void *u, double dt) {
  (void)u, (void)dt;
  if (!cw_shell_update()) {
    G.tick++;
    publish();
    return;
  }
  if (!G.in_match) return;
  eb_input in;
  read_input(&in);
  G.pull_max = eb_view_pull_max(CW_, CH_);
  eb_game_tick(&G.g, &in, G.pull_max);
  play_sounds(&G.g);
  if (G.g.phase == EB_OVER && G.last_phase != EB_OVER) {
    if (G.g.mood == EB_MOOD_WIN) ck_sound_win(), cw_input_rumble(0, 0.35f, 0.25f, 260), G.d_rumbles++;
    if (G.g.winner == EB_PLAYER) save()->wins++;
    else save()->losses++;
#if !EIGHTBALL_AUTOPILOT
    cw_shell_save_commit();
#endif
  }
  G.last_phase = G.g.phase;
  publish();
}

/* ── the HUD ─────────────────────────────────────────────────────────── */

static cw_color rgba(float r, float g, float b, float a) { return (cw_color){ r, g, b, a }; }
static const cw_color GOLD = { 0.98f, 0.80f, 0.36f, 1 }, PALE = { 0.96f, 0.94f, 0.88f, 1 }, QUIET = { 0.80f, 0.76f, 0.68f, 1 };
static const cw_color WIN = { 0.55f, 0.95f, 0.55f, 1 }, LOSS = { 1.0f, 0.55f, 0.50f, 1 };

static float text_w(const char *s, float size) {
  cw_text_style st = { .size = size };
  return cw_font_measure(G.font, s, &st).width;
}
static void text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = { .size = size, .color = c, .outline_width = size * 0.06f, .outline_color = rgba(0.02f, 0.015f, 0.01f, 0.85f * c.a),
                       .shadow_color = rgba(0, 0, 0, 0.6f * c.a), .shadow_offset = cw_v2(0, size * 0.06f), .shadow_softness = size * 0.1f };
  float w = cw_font_measure(G.font, s, &st).width;
  if (al == CW_ALIGN_CENTER) x -= w * 0.5f;
  else if (al == CW_ALIGN_RIGHT) x -= w;
  cw_r2d_text(G.font, s, cw_v2(x, y), &st);
}
static void plate(cw_rect r, bool active) {
  cw_r2d_round_rect((cw_rect){ r.x + 4, r.y + 8, r.w, r.h }, 18, 8, rgba(0, 0, 0, 0.35f));
  cw_r2d_round_rect(r, 18, 8, rgba(0.045f, 0.032f, 0.024f, 0.92f));
  cw_r2d_round_rect_lines(r, 18, active ? 5 : 2, 8, active ? GOLD : rgba(0.45f, 0.36f, 0.25f, 0.8f));
}

static void panel(int seat, float x, const char *label) {
  const eb_game *g = &G.g;
  bool active = g->turn == seat && g->phase != EB_OVER;
  cw_rect r = { x, 22, 540, 168 };
  plate(r, active);
  text(label, r.x + 26, r.y + 14, 46, active ? GOLD : QUIET, CW_ALIGN_LEFT);
  int grp = g->groups[seat];
  bool pk[16] = { 0 };
  for (int i = 0; i < 16; i++) pk[g->t.b[i].num] = g->t.b[i].pocketed;
  if (grp) {
    int left = eb_remaining(pk, grp);
    char b[32];
    snprintf(b, sizeof b, left == 0 ? "ON THE 8" : "%d LEFT", left);
    text(b, r.x + r.w - 26, r.y + 20, 38, left == 0 ? WIN : PALE, CW_ALIGN_RIGHT);
    text(grp == EB_SOLIDS ? "SOLIDS" : "STRIPES", r.x + 26, r.y + 66, 32, QUIET, CW_ALIGN_LEFT);
  } else if (g->phase != EB_OVER)
    text("OPEN TABLE", r.x + 26, r.y + 66, 32, QUIET, CW_ALIGN_LEFT);
  /* the balls this player has sunk, as the lit balls they were */
  int n = 0;
  for (int num = 1; num < 16; num++) {
    if (num == 8 || !pk[num] || !grp || eb_group_of(num) != grp) continue;
    float cx = r.x + 30 + (float)n * 62;
    cw_r2d_sprite(&(cw_sprite){ .texture = eb_view_chip(num), .pos = cw_v2(cx, r.y + 112), .size = cw_v2(52, 52) });
    n++;
  }
}

/* the aim line: from the cue ball to the first ball or cushion it would meet (the original's guide; a hint about
 * direction, not a solved shot) */
static void aim_line(void) {
  const eb_game *g = &G.g;
  const eb_ball *cue = &g->t.b[0];
  double dx = cos(g->shot.angle), dz = sin(g->shot.angle), reach = 2200;
  for (int i = 1; i < 16; i++) {
    const eb_ball *b = &g->t.b[i];
    if (b->pocketed) continue;
    double rx = b->x - cue->x, rz = b->z - cue->z, t = rx * dx + rz * dz;
    if (t <= 0) continue;
    double px = cue->x + dx * t, pz = cue->z + dz * t, miss = hypot(b->x - px, b->z - pz);
    if (miss < EB_BALL_R * 2) reach = fmin(reach, fmax(0, t - sqrt(fmax(0, 4 * EB_BALL_R * EB_BALL_R - miss * miss))));
  }
  if (dx > 1e-4) reach = fmin(reach, (EB_W - EB_BALL_R - cue->x) / dx);
  else if (dx < -1e-4) reach = fmin(reach, (-EB_W + EB_BALL_R - cue->x) / dx);
  if (dz > 1e-4) reach = fmin(reach, (EB_H - EB_BALL_R - cue->z) / dz);
  else if (dz < -1e-4) reach = fmin(reach, (-EB_H + EB_BALL_R - cue->z) / dz);
  reach = fmax(0, reach);
  float sx, sy, ex, ey;
  if (!eb_view_to_canvas(CW_, CH_, cue->x + dx * (EB_BALL_R + 2), cue->z + dz * (EB_BALL_R + 2), &sx, &sy)) return;
  if (!eb_view_to_canvas(CW_, CH_, cue->x + dx * reach, cue->z + dz * reach, &ex, &ey)) return;
  if (reach < EB_BALL_R + 2) return;
  cw_r2d_line(cw_v2(sx, sy), cw_v2(ex, ey), 5, rgba(0, 0, 0, 0.25f));
  cw_r2d_line(cw_v2(sx, sy), cw_v2(ex, ey), 3, rgba(1, 1, 1, 0.42f));
  /* where the cue ball arrives: a faint ring of its size */
  float rx, ry;
  if (eb_view_to_canvas(CW_, CH_, cue->x + dx * reach + EB_BALL_R, cue->z + dz * reach, &rx, &ry))
    cw_r2d_circle_lines(cw_v2(ex, ey), fabsf(rx - ex), 2.5f, 32, rgba(1, 1, 1, 0.38f));
}

static void hud(void) {
  const eb_game *g = &G.g;
  cw_prompt_device dev = cw_prompt_device_of(0);
  bool touchy = dev == CW_PROMPT_TOUCH || dev == CW_PROMPT_MOUSE;
  /* the guide and the ball-in-hand marker under the panels */
  if (g->phase == EB_AIM && g->turn == EB_PLAYER && (g->pad_used || g->shot.dragging) && !g->t.b[0].pocketed) aim_line();
  if (g->phase == EB_PLACING) {
    float sx, sy, ex, ey;
    if (eb_view_to_canvas(CW_, CH_, g->place_x, g->place_z, &sx, &sy) && eb_view_to_canvas(CW_, CH_, g->place_x + EB_BALL_R, g->place_z, &ex, &ey)) {
      float r = fabsf(ex - sx);
      cw_color c = g->place_ok ? GOLD : LOSS;
      cw_r2d_circle(cw_v2(sx, sy), r, 40, rgba(1, 1, 1, 0.35f));
      cw_r2d_circle_lines(cw_v2(sx, sy), r + 6, 5, 40, c);
      cw_r2d_line(cw_v2(sx - r - 26, sy), cw_v2(sx - r - 6, sy), 5, c), cw_r2d_line(cw_v2(sx + r + 6, sy), cw_v2(sx + r + 26, sy), 5, c);
      cw_r2d_line(cw_v2(sx, sy - r - 26), cw_v2(sx, sy - r - 6), 5, c), cw_r2d_line(cw_v2(sx, sy + r + 6), cw_v2(sx, sy + r + 26), 5, c);
    }
  }
  panel(EB_PLAYER, 40, "YOU");
  panel(EB_CPU, CW_ - 40 - 540, "CPU");
  /* the message, in the band under the table: wins loud, losses quiet */
  bool hint = g->phase == EB_PLACING || (g->phase == EB_AIM && g->turn == EB_PLAYER);
  float base = g->phase == EB_OVER ? 930 : hint ? 940 : 968;
  if (g->message[0]) {
    float size = g->phase == EB_OVER ? 84 : hint ? 48 : 58;
    cw_color c = g->mood == EB_MOOD_WIN ? WIN : g->mood == EB_MOOD_LOSS ? LOSS : PALE;
    float w = text_w(g->message, size);
    cw_r2d_round_rect((cw_rect){ CW_ / 2 - w / 2 - 36, base - 8, w + 72, size * 1.25f }, 22, 8, rgba(0.03f, 0.02f, 0.015f, 0.8f));
    text(g->message, CW_ / 2, base, size, c, CW_ALIGN_CENTER);
  }
  float py = g->phase == EB_OVER ? 1026 : 1030;
  cw_color hc = rgba(0.94f, 0.91f, 0.84f, 0.95f);
  if (g->phase == EB_OVER) {
    if (touchy) text("Tap to rack again", CW_ / 2, py - 8, 36, hc, CW_ALIGN_CENTER);
    else cw_prompt_text(G.font, "{strike}: rack again", 0, cw_v2(CW_ / 2, py - 8), 36, hc, CW_ALIGN_CENTER);
  } else if (!g->message[0] || hint) {
    const char *line = NULL;
    if (g->phase == EB_PLACING) line = touchy ? "Drag the white ball, then tap PLACE" : "{aim_left|aim_right|push|pull}: move   {strike}: place";
    else if (g->phase == EB_AIM && g->turn == EB_PLAYER)
      line = touchy ? "Drag back from the white ball, let go to shoot" : "{aim_left|aim_right}: aim   {pull|push}: draw the cue   {strike}: shoot";
    else if (g->turn == EB_CPU && g->phase != EB_ROLL) line = "The CPU is lining up its shot";
    /* the two lines of controls go with Settings > Show controls off; whose shot it is stays */
    if (g->turn != EB_CPU && !cw_shell_prompts_shown()) line = NULL;
    if (line) {
      cw_vec2 sz = cw_prompt_text_size(G.font, line, 0, 36);
      cw_r2d_round_rect((cw_rect){ CW_ / 2 - sz.x / 2 - 24, py - 14, sz.x + 48, sz.y + 16 }, 16, 6, rgba(0.03f, 0.02f, 0.015f, 0.72f));
      cw_prompt_text(G.font, line, 0, cw_v2(CW_ / 2, py - 8), 36, hc, CW_ALIGN_CENTER);
    }
  }
  /* ball in hand: the one case that needs a button (there is no drag to let go of) */
  if (g->phase == EB_PLACING) {
    cw_rect b = PLACE_BTN;
    cw_r2d_round_rect((cw_rect){ b.x + 4, b.y + 8, b.w, b.h }, 24, 8, rgba(0, 0, 0, 0.4f));
    cw_r2d_round_rect(b, 24, 8, g->place_ok ? rgba(0.80f, 0.60f, 0.20f, 1) : rgba(0.35f, 0.30f, 0.26f, 1));
    cw_r2d_round_rect_lines(b, 24, 4, 8, rgba(1, 0.92f, 0.7f, 0.9f));
    text("PLACE", b.x + b.w / 2, b.y + b.h / 2 - 30, 56, rgba(0.08f, 0.05f, 0.02f, 1), CW_ALIGN_CENTER);
  }
}

static void render(void *u, double alpha) {
  (void)u;
  float dt = 1.0f / 60.0f;
  if (G.built) eb_view_sync(&G.g, (float)alpha, dt, G.in_match && cw_shell_screen_now() == CW_SHELL_PLAY);
  if (G.in_match && cw_shell_hud_shown() && !cw_test_env("EB_NO_HUD")) {
    cw_r2d_begin(NULL);
    hud();
    cw_r2d_end();
  }
  cw_quality_auto_measure(cw_shell_screen_now() == CW_SHELL_PLAY);
  cw_shell_draw();
}

/* ── start up ────────────────────────────────────────────────────────── */

static void place_camera(void) {
  /* over the player's side of the table, about 64 degrees down: the whole table and every pocket in view, the rails
   * and legs standing in depth, and the far balls still big enough to aim at from the couch */
  cw_node3d_set_position(G.camera, (t3_vec3){ 0, 3.3f, 1.6f });
  cw_node3d_look_at(G.camera, (t3_vec3){ 0, 0, 0 }, (t3_vec3){ 0, 1, 0 });
  cw_node_set(G.camera, "fov", cw_val_float(36));
}

static bool warmup(void *u) {
  (void)u;
  if (G.built) return true;
  cw_node root = cw_tree_root(cw_scene_app_tree());
  cw_node main = cw_node_get(root, "Main");
  G.camera = cw_node_get(root, "Main/Camera");
  place_camera();
  const float cloth = 10.0f / (float)EB_PPM;
  ck_room_desc rd = { .cloth_y = cloth, .floor_y = cloth - 0.80f, .table_hx = 1.43f, .table_hz = 0.80f, .lamp_y = 1.85f,
                      .lamp_x = { -0.85f, 0, 0.85f }, .lamps = 3, .cloth_rgb = { 0.02f, 0.15f, 0.062f },
                      .rug_field = { 0.20f, 0.035f, 0.030f }, .rug_border = { 0.05f, 0.03f, 0.02f }, .wall_rgb = { 0.045f, 0.075f, 0.055f },
                      .room_hx = 4.2f, .room_hz = 3.2f };
  ck_room_build(main, &rd);
  ck_env_init(cw_scene_app_tree(), &rd);
  eb_view_build(main, G.camera);
  ck_ground_debug(G.camera); /* `ground`, `raise`, `cam`: the grounding gate (tests/cue-grounding.mjs) */
  cw_font_preload_range(G.font, 32, 126);
  G.built = true;
  return true;
}

static void init(void *u) {
  (void)u;
  cw_project_load_input();
  G.left = cw_action_find("aim_left"), G.right = cw_action_find("aim_right"), G.pull = cw_action_find("pull"), G.push = cw_action_find("push");
  G.strike = cw_action_find("strike");
  G.font = cw_ui_font_sans();
  cw_prompt_set_font(G.font);
  cw_shell_init(&(cw_shell_desc){ .title = "EIGHT BALL", .subtitle = "a game of pool against the CPU", .max_players = 1,
                                  .game_save_size = sizeof(save_data), .game_save_version = 1, .start = start, .quit = shell_quit,
                                  .sound = shell_sound, .pause_items = { PAUSE_ITEMS[0], PAUSE_ITEMS[1] }, .pause_item = pause_item, .prompts_setting = true,
                                  .draw_background = draw_background, .accent = (cw_color){ 0.98f, 0.80f, 0.36f, 1 } });
  ck_sound_init();
  eb_game_init(&G.g, 20261201u); /* a rack to show behind the title */
  cw_post_settings *ps = cw_pipeline_settings(cw_pipeline_of(cw_scene_app_tree()));
  (void)ps;
  static const char *names[] = { "game.phase", "game.turn", "game.shots", "game.cpu_shots", "game.pad_shots", "game.drag_shots", "game.racks",
                                 "game.fouls", "game.wins", "game.losses", "game.places", "game.reracks", "game.on_table", "game.playing",
                                 "view.cue_shown", "view.pull_max", "snd.pockets", "snd.clicks", "pad.rumbles", "bot.shots", "view.cue_cx", "view.cue_cy" };
  int32_t *ptrs[] = { &G.d_phase, &G.d_turn, &G.d_shots, &G.d_cpu_shots, &G.d_pad_shots, &G.d_drag_shots, &G.d_racks, &G.d_fouls, &G.d_wins,
                      &G.d_losses, &G.d_places, &G.d_reracks, &G.d_on_table, &G.d_playing, &G.d_cue_shown, &G.d_pull_max, &G.d_pocket_sounds,
                      &G.d_clicks, &G.d_rumbles, &G.d_bot_shots, &G.d_cue_cx, &G.d_cue_cy };
  for (int i = 0; i < (int)(sizeof names / sizeof names[0]); i++) cw_debug_i32(names[i], ptrs[i]);
  cw_debug_field("game.groups", G.d_groups, CW_DBG_I32, 2);
  cw_debug_u32("game.hash", &G.hash);
#if EIGHTBALL_AUTOPILOT
  cw_set_raw_input_filter(bot_filter, NULL);
  cw_shell_start(1);
#else
  (void)bot_filter;
#endif
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = { .title = "Eight Ball", .width = 1920, .height = 1080, .debug = true, .init = init, .warmup = warmup,
                             .fixed_update = fixed_update, .render = render, .touch_pointer = false };
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("scenes/main.cwscene", &app);
}
