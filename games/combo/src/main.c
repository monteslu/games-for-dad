/* Combo: merge glass marbles on a 4:3 field, shot from the right with a real cue; no pockets, no clock. Two marbles of
 * one colour that touch become one of the next colour up; the life bar measures clutter. The merge mechanic is NuSan's,
 * from Combo Pool (games/combo/CREDITS); the rules and the Box2D field are the original's (cb_merge.c, cb_game.c).
 *
 *   aim   left / right swing the aim; down / up draw the cue back and push it in; the strike button shoots. Touch or
 *         mouse: drag back from the marble on the launcher and let go. Nothing is timed.
 *   over  the strike button, or a tap, starts a new table
 *   combo_auto plays itself through the same controls (the pad and touch in turn).
 * Test switches (cw_test_env): CB_SEED, CB_NO_HUD; CB_OLD_RAMP (the original's tier colours, the tier check's control);
 * CB_STAGE, a staged table for the launcher art and the checks, the bot standing aside: "tiers" one marble of every
 * tier in a row, "play" a mid-game table with the cue drawn back at a marble of the launcher's colour, "shot" that
 * table struck, "over" a table one shot from full, struck. */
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
#include "cb_game.h"
#include "cb_view.h"
#include "ck_sound.h"
#include "ck_view.h"

#ifndef COMBO_AUTOPILOT
#define COMBO_AUTOPILOT 0
#endif

#define CW_ 1920.0f
#define CH_ 1080.0f
#define COL_X 1440.0f

typedef struct save_data { int64_t best; int32_t games; } save_data;
typedef struct popup { double x, z; int value; float t; } popup;

static struct {
  cb_game g;
  bool in_match, built;
  cw_action left, right, pull, push, strike;
  bool prev[5];
  uint64_t last_edge[5], tick;
  cw_node camera;
  cw_font font;
  double pull_max;
  popup pop[16];
  int last_phase;
  /* debug fields */
  int32_t d_phase, d_shots, d_merges, d_clears, d_fulls, d_games, d_max_tier, d_banks, d_pad_shots, d_drag_shots, d_balls, d_life;
  int32_t d_cue_cx, d_cue_cy;
  int32_t d_playing, d_cue_shown, d_pull_max, d_score, d_best, d_glow_x100, d_glow_max_x100, d_chimes, d_rumbles, d_bot_shots, d_popups;
  uint32_t hash;
} G;

static save_data *save(void) { return (save_data *)cw_shell_game_save(); }

static uint32_t seed_now(void) {
  const char *s = cw_test_env("CB_SEED");
  if (s && *s) return (uint32_t)strtoul(s, NULL, 10);
  return 0x5eedc0b0u ^ ((uint32_t)G.tick * 2654435761u);
}

static void start(int players, void *u) {
  (void)players, (void)u;
  cb_game_free(&G.g);
  cb_game_init(&G.g, seed_now());
  G.g.best = save()->best;
  G.in_match = true;
  memset(G.pop, 0, sizeof G.pop);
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
static const char *const PAUSE_ITEMS[2] = { "New table", NULL };
static void pause_item(int index, void *u) {
  (void)u;
  if (index == 0 && G.in_match) cb_game_new(&G.g);
}
static void draw_background(cw_shell_screen screen, cw_vec2 canvas, void *u) { (void)screen, (void)canvas, (void)u; }

/* ── staged tables (CB_STAGE) ───────────────────────────────────────── */

static struct { int kind, t; } STAGE; /* 1 tiers, 2 play, 3 shot */

static void stage_table(const char *kind) {
  cb_game *g = &G.g;
  STAGE.kind = !strcmp(kind, "tiers") ? 1 : !strcmp(kind, "play") ? 2 : !strcmp(kind, "shot") ? 3 : !strcmp(kind, "over") ? 4 : -1;
  STAGE.t = 0;
  if (STAGE.kind < 0) {
    fprintf(stderr, "combo: CB_STAGE=%s: no such staged table (tiers, play, shot, over)\n", kind);
    return;
  }
  cb_game_clear(g);
  if (STAGE.kind == 1) {
    for (int k = 1; k <= 7; k++) cb_game_add(g, k, -420 + 125 * (k - 1), 0, false);
    return;
  }
  if (STAGE.kind == 4) {
    /* a table one shot from full: two rows of colours that cannot merge, the launcher's shot running between them */
    for (int k = 0; k < 8; k++) cb_game_add(g, (k + k / 4) % 2 ? 3 : 1, -400 + 200 * (k % 4), k < 4 ? -200 : 200, false);
    cb_game_add(g, 2, CB_W - CB_BALL_R * 1.6, 0, true);
    g->pad_used = true;
    g->shot.angle = M_PI;
    g->shot.pull = 0.5 * G.pull_max;
    return;
  }
  /* field px: x -540..540 (the launcher on the right), z -405..405 down the screen; no two of a colour touch */
  static const struct { int tier; double x, z; } P[] = { { 1, -400, -270 }, { 3, -250, -300 }, { 4, -430, 60 },
                                                         { 5, -150, -100 }, { 6, 80, -290 },   { 2, 70, 100 } };
  for (int i = 0; i < (int)(sizeof P / sizeof P[0]); i++) cb_game_add(g, P[i].tier, P[i].x, P[i].z, false);
  int cue = cb_game_add(g, 2, CB_W - CB_BALL_R * 1.6, 0, true);
  g->pad_used = true;
  g->shot.angle = atan2(100 - g->b[cue].z, 70 - g->b[cue].x);
  g->shot.pull = 0.62 * G.pull_max;
  g->score = 1840, g->life = g->life_shown = 64;
}

/* ── the bot (combo_auto) ────────────────────────────────────────────── */

static struct {
  bool planned;
  int mode, wait, settle, shots, drag_f, over_wait;
  double angle, pull;
  uint32_t rng;
} BOT = { .rng = 0xc0ffee11u };

static double bot_rnd(void) {
  uint32_t x = BOT.rng;
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  BOT.rng = x;
  return (double)(x >> 8) / 16777216.0;
}

static void bot_plan(void) {
  const cb_game *g = &G.g;
  if (G.pull_max < 1) G.pull_max = cb_view_pull_max(CW_, CH_);
  const cb_ball *c = &g->b[g->cue];
  /* a marble of the launcher's colour if there is one (the nearest), else a bank off the far wall */
  int best = -1;
  double bd = 1e18;
  for (int i = 0; i < g->n; i++) {
    const cb_ball *b = &g->b[i];
    if (i == g->cue || b->dead || b->tier != c->tier) continue;
    double d = hypot(b->x - c->x, b->z - c->z);
    if (d < bd) bd = d, best = i;
  }
  if (best >= 0) BOT.angle = atan2(g->b[best].z - c->z, g->b[best].x - c->x) + (bot_rnd() - 0.5) * 0.05, BOT.pull = (0.25 + 0.35 * bot_rnd()) * G.pull_max;
  else BOT.angle = M_PI + (bot_rnd() - 0.5) * 1.6, BOT.pull = (0.3 + 0.5 * bot_rnd()) * G.pull_max;
  BOT.mode = (g->pad_shots + g->drag_shots) % 2; /* the pad and a finger in turn */
  BOT.planned = true, BOT.wait = 25, BOT.settle = 0, BOT.drag_f = 0;
}

static void canvas_to_window(float cx, float cy, float *wx, float *wy) {
  int w, h;
  cw_window_size(&w, &h);
  *wx = cx * (float)w / CW_, *wy = cy * (float)h / CH_;
}

static void bot_filter(cw_raw_input *in, uint64_t frame, void *u) {
  (void)frame, (void)u;
  in->touches[1].active = in->touches[1].tapped = false;
  if (STAGE.kind) return;
  if (!G.in_match || cw_shell_screen_now() != CW_SHELL_PLAY) return;
  if (cw_debug_paused() && !cw_debug_steps_left()) return;
  const cb_game *g = &G.g;
  cw_pad_state *pad = &in->pads[0];
  pad->connected = true;
  if (g->phase == CB_OVER) {
    BOT.planned = false;
    if (++BOT.over_wait == 150) {
      if (BOT.shots % 2) pad->buttons |= 1u << CW_PAD_SOUTH, pad->pressed |= 1u << CW_PAD_SOUTH;
      else in->touches[1].active = in->touches[1].tapped = true, canvas_to_window(720, 540, &in->touches[1].x, &in->touches[1].y);
    }
    return;
  }
  BOT.over_wait = 0;
  if (g->phase != CB_AIM || g->cue < 0) {
    BOT.planned = false;
    return;
  }
  if (!BOT.planned) bot_plan();
  if (BOT.wait > 0) {
    BOT.wait--;
    return;
  }
  if (BOT.mode == 0) {
    if (!g->pad_used) {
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
      BOT.shots++, G.d_bot_shots++, BOT.planned = false;
    }
    return;
  }
  const int F = 36;
  BOT.drag_f++;
  if (BOT.drag_f <= 2) return;
  if (BOT.drag_f > F + 8) {
    BOT.shots++, G.d_bot_shots++, BOT.planned = false;
    return;
  }
  float k = fminf(1, (float)(BOT.drag_f - 2) / (float)F);
  double reach = 4 + (BOT.pull - 4) * k;
  const cb_ball *c = &g->b[g->cue];
  float cx, cy;
  if (BOT.drag_f <= F + 2 && cb_view_to_canvas(CW_, CH_, c->x - cos(BOT.angle) * reach, c->z - sin(BOT.angle) * reach, &cx, &cy)) {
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

static void read_input(cb_input *in) {
  memset(in, 0, sizeof *in);
  G.tick++;
  cw_action order[5] = { G.left, G.right, G.push, G.pull, G.strike };
  bool down[5], edge[5];
  for (int i = 0; i < 5; i++) {
    down[i] = held(order[i]);
    edge[i] = down[i] && !G.prev[i] && G.tick - G.last_edge[i] >= 9; /* the original's 9-tick debounce */
    if (edge[i]) G.last_edge[i] = G.tick;
    G.prev[i] = down[i];
    if (edge[i]) in->pad_press = true;
  }
  in->shot.held_left = down[0], in->shot.held_right = down[1], in->shot.held_up = down[2], in->shot.held_down = down[3];
  in->shot.edge_left = edge[0], in->shot.edge_right = edge[1], in->shot.edge_up = edge[2], in->shot.edge_down = edge[3];
  in->shot.confirm = edge[4];
  if (STAGE.kind) {
    memset(in, 0, sizeof *in);
    in->shot.confirm = (STAGE.kind == 3 || STAGE.kind == 4) && ++STAGE.t == 30;
    return;
  }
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
  if (down_any || tap) {
    double x, z;
    if (cb_view_from_canvas(CW_, CH_, px, py, &x, &z)) in->shot.ptr_on_cloth = true, in->shot.ptr_x = x, in->shot.ptr_z = z;
  }
}

/* ── the tick ────────────────────────────────────────────────────────── */

static void publish(void) {
  const cb_game *g = &G.g;
  G.d_phase = g->phase, G.d_shots = g->shots, G.d_merges = g->merges, G.d_clears = g->clears, G.d_fulls = g->fulls, G.d_games = g->games;
  G.d_max_tier = g->max_tier, G.d_banks = g->banks, G.d_pad_shots = g->pad_shots, G.d_drag_shots = g->drag_shots;
  int tiers[CB_MAX_BALLS];
  G.d_balls = cb_game_tiers(g, tiers);
  G.d_life = (int32_t)lround(g->life);
  G.d_score = (int32_t)(g->score > 2000000000 ? 2000000000 : g->score), G.d_best = (int32_t)(g->best > 2000000000 ? 2000000000 : g->best);
  G.d_playing = G.in_match && cw_shell_screen_now() == CW_SHELL_PLAY;
  G.d_cue_shown = cb_view_cue_shown();
  float ccx = -1, ccy = -1;
  if (G.built && g->cue >= 0) cb_view_to_canvas(CW_, CH_, g->b[g->cue].x, g->b[g->cue].z, &ccx, &ccy);
  G.d_cue_cx = (int32_t)lroundf(ccx), G.d_cue_cy = (int32_t)lroundf(ccy);
  G.d_pull_max = (int32_t)lround(G.pull_max);
  G.hash = cb_game_hash(g);
}

static void events(const cb_game *g) {
  cb_view_events(g);
  for (int i = 0; i < g->nev; i++) {
    const cb_event *e = &g->ev[i];
    float pan = (float)(e->x / CB_W) * 0.6f;
    switch (e->kind) {
    case CB_EV_MERGE:
      ck_sound_merge(e->tier, 0.55f + 0.06f * (float)e->tier, pan), G.d_chimes++;
      for (int k = 0; k < 16; k++)
        if (G.pop[k].t <= 0) {
          G.pop[k] = (popup){ e->x, e->z, e->gained, 1.4f };
          G.d_popups++;
          break;
        }
      if (e->tier >= 5) cw_input_rumble(0, 0.15f + 0.05f * (float)(e->tier - 5), 0.1f, 120), G.d_rumbles++;
      break;
    case CB_EV_CLEAR:
      ck_sound_clear(), cw_input_rumble(0, 0.6f, 0.4f, 500), G.d_rumbles++;
      for (int k = 0; k < 16; k++)
        if (G.pop[k].t <= 0) {
          G.pop[k] = (popup){ e->x, e->z, e->gained, 2.2f };
          break;
        }
      break;
    case CB_EV_CLICK: ck_sound_click(0.5f, pan); break;
    case CB_EV_BANK: ck_sound_cushion(fminf(1, 0.2f + e->speed * 0.12f), pan); break;
    case CB_EV_STRIKE: ck_sound_strike(0.3f + 0.7f * e->speed, pan); break;
    case CB_EV_LOAD: ck_sound_click(0.25f, 0.5f); break;
    default: break; /* a full table makes no sad noise */
    }
  }
}

static void fixed_update(void *u, double dt) {
  (void)u;
  for (int k = 0; k < 16; k++)
    if (G.pop[k].t > 0) G.pop[k].t -= (float)dt;
  if (!cw_shell_update()) {
    G.tick++;
    publish();
    return;
  }
  if (!G.in_match) return;
  cb_input in;
  read_input(&in);
  G.pull_max = cb_view_pull_max(CW_, CH_);
  if (!STAGE.kind) {
    const char *st = cw_test_env("CB_STAGE");
    if (st && *st) stage_table(st), read_input(&in);
  }
  cb_game_tick(&G.g, &in, G.pull_max);
  events(&G.g);
  if (G.g.score > save()->best) save()->best = G.g.score;
  if (G.g.phase == CB_OVER && G.last_phase != CB_OVER) {
    if (G.g.won) ck_sound_win();
#if !COMBO_AUTOPILOT
    cw_shell_save_commit();
#endif
  }
  G.last_phase = G.g.phase;
  float gl = cb_view_glow();
  G.d_glow_x100 = (int32_t)lroundf(gl * 100);
  if (G.d_glow_x100 > G.d_glow_max_x100) G.d_glow_max_x100 = G.d_glow_x100;
  publish();
}

/* ── the HUD ─────────────────────────────────────────────────────────── */

static cw_color rgba(float r, float g, float b, float a) { return (cw_color){ r, g, b, a }; }
static const cw_color PALE = { 0.96f, 0.94f, 0.88f, 1 }, QUIET = { 0.80f, 0.76f, 0.68f, 1 }, GOLD = { 0.98f, 0.80f, 0.36f, 1 };
static const cw_color WIN = { 0.55f, 0.95f, 0.55f, 1 }, LOSS = { 1.0f, 0.50f, 0.45f, 1 };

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
static void plate(cw_rect r) {
  cw_r2d_round_rect((cw_rect){ r.x + 4, r.y + 8, r.w, r.h }, 18, 8, rgba(0, 0, 0, 0.35f));
  cw_r2d_round_rect(r, 18, 8, rgba(0.045f, 0.032f, 0.024f, 0.92f));
  cw_r2d_round_rect_lines(r, 18, 2, 8, rgba(0.45f, 0.36f, 0.25f, 0.8f));
}

static void aim_line(void) {
  const cb_game *g = &G.g;
  const cb_ball *c = &g->b[g->cue];
  double dx = cos(g->shot.angle), dz = sin(g->shot.angle), reach = 2200;
  for (int i = 0; i < g->n; i++) {
    const cb_ball *b = &g->b[i];
    if (i == g->cue || b->dead) continue;
    double t = (b->x - c->x) * dx + (b->z - c->z) * dz;
    if (t <= 0) continue;
    double miss = hypot(b->x - (c->x + dx * t), b->z - (c->z + dz * t));
    if (miss < CB_BALL_R * 2) reach = fmin(reach, fmax(0, t - sqrt(fmax(0, 4 * CB_BALL_R * CB_BALL_R - miss * miss))));
  }
  if (dx > 1e-4) reach = fmin(reach, (CB_W - CB_BALL_R - c->x) / dx);
  else if (dx < -1e-4) reach = fmin(reach, (-CB_W + CB_BALL_R - c->x) / dx);
  if (dz > 1e-4) reach = fmin(reach, (CB_H - CB_BALL_R - c->z) / dz);
  else if (dz < -1e-4) reach = fmin(reach, (-CB_H + CB_BALL_R - c->z) / dz);
  if (reach < CB_BALL_R + 2) return;
  float sx, sy, ex, ey, rx, ry;
  if (!cb_view_to_canvas(CW_, CH_, c->x + dx * (CB_BALL_R + 2), c->z + dz * (CB_BALL_R + 2), &sx, &sy)) return;
  if (!cb_view_to_canvas(CW_, CH_, c->x + dx * reach, c->z + dz * reach, &ex, &ey)) return;
  cw_r2d_line(cw_v2(sx, sy), cw_v2(ex, ey), 6, rgba(0, 0, 0, 0.25f));
  cw_r2d_line(cw_v2(sx, sy), cw_v2(ex, ey), 3.5f, rgba(1, 1, 1, 0.42f));
  if (cb_view_to_canvas(CW_, CH_, c->x + dx * reach + CB_BALL_R, c->z + dz * reach, &rx, &ry))
    cw_r2d_circle_lines(cw_v2(ex, ey), fabsf(rx - ex), 3, 40, rgba(1, 1, 1, 0.38f));
}

static void hud(void) {
  const cb_game *g = &G.g;
  cw_prompt_device dev = cw_prompt_device_of(0);
  bool touchy = dev == CW_PROMPT_TOUCH || dev == CW_PROMPT_MOUSE;
  if (g->phase == CB_AIM && g->cue >= 0 && (g->pad_used || g->shot.dragging)) aim_line();
  /* the life bar: how much room is left on the table */
  int tiers[CB_MAX_BALLS];
  int n = cb_game_tiers(g, tiers);
  bool warn = cb_warning(tiers, n, CB_MAX_ALLOWED) && g->phase != CB_OVER;
  cw_rect pr = { COL_X + 24, 24, CW_ - COL_X - 48, 170 };
  plate(pr);
  text("ROOM ON THE TABLE", pr.x + pr.w / 2, pr.y + 14, 30, QUIET, CW_ALIGN_CENTER);
  cw_rect bar = { pr.x + 26, pr.y + 62, pr.w - 52, 46 };
  float frac = (float)fmax(0, fmin(1, g->life_shown / 100));
  cw_color fill = warn ? rgba(0.95f, 0.28f, 0.22f, 1) : frac < 0.5f ? rgba(0.95f, 0.72f, 0.15f, 1) : rgba(0.22f, 0.78f, 0.36f, 1);
  cw_r2d_round_rect(bar, 10, 6, rgba(0.01f, 0.01f, 0.01f, 1));
  if (frac > 0.01f) cw_r2d_round_rect((cw_rect){ bar.x + 3, bar.y + 3, (bar.w - 6) * frac, bar.h - 6 }, 8, 6, fill);
  cw_r2d_round_rect_lines(bar, 10, 2, 6, rgba(0.55f, 0.48f, 0.38f, 1));
  if (warn) text("TABLE FILLING", pr.x + pr.w / 2, pr.y + 118, 36, LOSS, CW_ALIGN_CENTER);
  else {
    /* the marble on the launcher, and the one it makes */
    if (g->cue >= 0) {
      int t = g->b[g->cue].tier;
      text("NEXT", pr.x + 26, pr.y + 120, 30, QUIET, CW_ALIGN_LEFT);
      cw_r2d_sprite(&(cw_sprite){ .texture = cb_view_chip(t), .pos = cw_v2(pr.x + 110, pr.y + 116), .size = cw_v2(40, 40) });
      if (t < 7) {
        text("+", pr.x + 168, pr.y + 118, 32, QUIET, CW_ALIGN_LEFT);
        cw_r2d_sprite(&(cw_sprite){ .texture = cb_view_chip(t), .pos = cw_v2(pr.x + 196, pr.y + 116), .size = cw_v2(40, 40) });
        text("=", pr.x + 254, pr.y + 118, 32, QUIET, CW_ALIGN_LEFT);
        cw_r2d_sprite(&(cw_sprite){ .texture = cb_view_chip(t + 1), .pos = cw_v2(pr.x + 284, pr.y + 116), .size = cw_v2(40, 40) });
      }
    }
  }
  /* the score, at the foot of the column */
  cw_rect sr = { COL_X + 24, CH_ - 24 - 196, CW_ - COL_X - 48, 196 };
  plate(sr);
  char b[48];
  text("SCORE", sr.x + 26, sr.y + 14, 32, QUIET, CW_ALIGN_LEFT);
  snprintf(b, sizeof b, "%lld", (long long)g->score);
  text(b, sr.x + 26, sr.y + 52, 84, PALE, CW_ALIGN_LEFT);
  if (g->best > 0) {
    snprintf(b, sizeof b, "BEST %lld", (long long)g->best);
    text(b, sr.x + 26, sr.y + 146, 32, QUIET, CW_ALIGN_LEFT);
  }
  /* how to play, over the score */
  if (g->phase == CB_AIM && !g->message[0] && cw_shell_prompts_shown()) { /* Settings > Show controls */
    const char *l1 = touchy ? "Drag back from the" : "{aim_left|aim_right}: aim", *l2 = touchy ? "marble, let go to shoot" : "{pull|push}: cue   {strike}: shoot";
    cw_color hc = rgba(0.94f, 0.91f, 0.84f, 0.95f);
    cw_rect hr = { COL_X + 24, sr.y - 132, CW_ - COL_X - 48, 116 };
    cw_r2d_round_rect(hr, 16, 6, rgba(0.03f, 0.02f, 0.015f, 0.72f));
    cw_prompt_text(G.font, l1, 0, cw_v2(hr.x + hr.w / 2, hr.y + 12), 34, hc, CW_ALIGN_CENTER);
    cw_prompt_text(G.font, l2, 0, cw_v2(hr.x + hr.w / 2, hr.y + 60), 34, hc, CW_ALIGN_CENTER);
  }
  /* the gains, rising from the merges */
  for (int k = 0; k < 16; k++) {
    const popup *p = &G.pop[k];
    if (p->t <= 0) continue;
    float cx, cy;
    if (!cb_view_to_canvas(CW_, CH_, p->x, p->z, &cx, &cy)) continue;
    float life = p->t, a = fminf(1, life / 0.4f);
    snprintf(b, sizeof b, "+%d", p->value);
    text(b, cx, cy - 70 - (1.4f - fminf(life, 1.4f)) * 60, 54, rgba(1, 0.94f, 0.72f, a), CW_ALIGN_CENTER);
  }
  /* the message over the field's foot: wins loud, losses quiet */
  if (g->message[0]) {
    bool over = g->phase == CB_OVER;
    float size = over ? 96 : 56, y = over ? 800 : 940;
    cw_color c = g->mood == CB_MOOD_WIN ? WIN : g->mood == CB_MOOD_LOSS ? LOSS : PALE;
    float w = text_w(g->message, size);
    cw_r2d_round_rect((cw_rect){ 720 - w / 2 - 40, y - 10, w + 80, size * 1.25f + (over ? 70 : 0) }, 24, 8, rgba(0.03f, 0.02f, 0.015f, 0.82f));
    text(g->message, 720, y, size, c, CW_ALIGN_CENTER);
    if (over) {
      cw_color hc = rgba(0.94f, 0.91f, 0.84f, 0.95f);
      if (touchy) text("Tap to play again", 720, y + size * 1.2f, 38, hc, CW_ALIGN_CENTER);
      else cw_prompt_text(G.font, "{strike}: play again", 0, cw_v2(720, y + size * 1.2f), 38, hc, CW_ALIGN_CENTER);
    }
  }
}

static void render(void *u, double alpha) {
  (void)u;
  if (G.built) cb_view_sync(&G.g, (float)alpha, 1.0f / 60.0f, G.in_match && cw_shell_screen_now() == CW_SHELL_PLAY);
  if (G.in_match && cw_shell_hud_shown() && !cw_test_env("CB_NO_HUD")) {
    cw_r2d_begin(NULL);
    hud();
    cw_r2d_end();
  }
  cw_quality_auto_measure(cw_shell_screen_now() == CW_SHELL_PLAY);
  cw_shell_draw();
}

/* ── start up ────────────────────────────────────────────────────────── */

static bool warmup(void *u) {
  (void)u;
  if (G.built) return true;
  cw_node root = cw_tree_root(cw_scene_app_tree());
  cw_node main = cw_node_get(root, "Main");
  G.camera = cw_node_get(root, "Main/Camera");
  /* straight down over the field, shifted so the field sits in the left 1440 px and the cue has the right column */
  cw_node3d_set_position(G.camera, (t3_vec3){ 0.267f, 2.30f, 0.18f });
  cw_node3d_look_at(G.camera, (t3_vec3){ 0.267f, 0, 0.0f }, (t3_vec3){ 0, 1, 0 });
  cw_node_set(G.camera, "fov", cw_val_float(30));
  ck_room_desc rd = { .cloth_y = 0, .floor_y = -0.80f, .table_hx = 0.78f, .table_hz = 0.62f, .lamp_y = 2.1f, .lamp_x = { 0 },
                      .lamps = 1, .cloth_rgb = { 0.018f, 0.135f, 0.058f }, .rug_field = { 0.06f, 0.05f, 0.12f },
                      .rug_border = { 0.04f, 0.03f, 0.02f }, .wall_rgb = { 0.08f, 0.04f, 0.035f }, .room_hx = 3.4f, .room_hz = 2.8f };
  ck_room_build(main, &rd);
  ck_env_init(cw_scene_app_tree(), &rd);
  cb_view_build(main, G.camera);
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
  cw_shell_init(&(cw_shell_desc){ .title = "COMBO POOL", .subtitle = "inspired by NuSan's PICO-8 Combo Pool", .max_players = 1,
                                  .game_save_size = sizeof(save_data), .game_save_version = 1, .start = start, .quit = shell_quit,
                                  .sound = shell_sound, .pause_items = { PAUSE_ITEMS[0], PAUSE_ITEMS[1] }, .pause_item = pause_item, .prompts_setting = true,
                                  .draw_background = draw_background, .accent = (cw_color){ 1.0f, 0.55f, 0.72f, 1 } });
  ck_sound_init();
  cb_game_init(&G.g, 20261201u); /* marbles to show behind the title */
  static const char *names[] = { "game.phase", "game.shots", "game.merges", "game.clears", "game.fulls", "game.games", "game.max_tier",
                                 "game.banks", "game.pad_shots", "game.drag_shots", "game.balls", "game.life", "game.playing", "view.cue_shown",
                                 "view.pull_max", "game.score", "game.best", "fx.glow_x100", "fx.glow_max_x100", "snd.chimes", "pad.rumbles",
                                 "bot.shots", "hud.popups", "view.cue_cx", "view.cue_cy" };
  int32_t *ptrs[] = { &G.d_phase, &G.d_shots, &G.d_merges, &G.d_clears, &G.d_fulls, &G.d_games, &G.d_max_tier, &G.d_banks, &G.d_pad_shots,
                      &G.d_drag_shots, &G.d_balls, &G.d_life, &G.d_playing, &G.d_cue_shown, &G.d_pull_max, &G.d_score, &G.d_best,
                      &G.d_glow_x100, &G.d_glow_max_x100, &G.d_chimes, &G.d_rumbles, &G.d_bot_shots, &G.d_popups, &G.d_cue_cx, &G.d_cue_cy };
  for (int i = 0; i < (int)(sizeof names / sizeof names[0]); i++) cw_debug_i32(names[i], ptrs[i]);
  cw_debug_u32("game.hash", &G.hash);
#if COMBO_AUTOPILOT
  cw_set_raw_input_filter(bot_filter, NULL);
  cw_shell_start(1);
#else
  (void)bot_filter;
#endif
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = { .title = "Combo Pool", .width = 1920, .height = 1080, .debug = true, .init = init, .warmup = warmup,
                             .fixed_update = fixed_update, .render = render, .touch_pointer = false };
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("scenes/main.cwscene", &app);
}
