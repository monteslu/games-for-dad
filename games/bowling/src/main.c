/* bowling: ten frames on a polished lane, no clock, no way to lose badly. A port of the original Lua game's rules,
 * throw, hook and pin action (rules.c, shot.c, sim.c) to cartwheel, on a real alley drawn in 3D (view.c).
 *
 *   aim     the ball waits at the foul line. Pull back from it (a drag anywhere: the drag's angle is the line, its
 *           length the power) and let go; or on a pad steer the line with left and right (the original's pad),
 *           draw the ball back with down (up eases it off) and press the throw button to lock it in (with nothing
 *           pulled that is a medium ball). Then the curve meter sweeps: a tap or the throw button stops it and the
 *           ball goes. Its wide middle is straight. Nothing is timed: the ball waits as long as it takes.
 *   roll    the ball rolls, hooks late if it was thrown with a curve, and the pins knock each other down. The
 *           pinsetter sweeps the deadwood and resets the rack while the next ball is aimed.
 *   done    the final score stays up; the throw button or a tap starts another game.
 *   bowling_auto plays itself through the same controls (the pad, touch and the mouse in turn).
 * Environment (native, development): BOWLING_QUALITY=0..4. */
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
#include "bowl.h"
#include "project.h"
#include "rules.h"
#include "shot.h"
#include "sim.h"
#include "sound.h"
#include "view.h"

#ifndef BOWLING_AUTOPILOT
#define BOWLING_AUTOPILOT 0
#endif

typedef struct save_data { int32_t best, games; } save_data;

enum { ST_AIM = 1, ST_ROLL = 2, ST_DONE = 5 };

#define NSPARK 64
typedef struct spark { float x, y, vx, vy, life, age, r; } spark;

static struct {
  bw_sim sim;
  bw_game game;
  bw_shot shot;
  int state;
  bool in_match, built, sim_built;
  cw_action left, right, back, ease, thr;
  bool trace;             /* BOWLING_TRACE: the hook check's path log, a fresh rack every ball */
  int trace_n;
  cw_node camera;
  int last_player;
  uint32_t ticks;
  /* the pointer */
  bool ptr_down, ptr_was_down, dragging;
  float ptr_x, ptr_y, drag_x0, drag_y0;
  int ptr_kind; /* 1 touch, 2 mouse: who threw (debug) */
  /* the lane's axes on screen at the ball (for the drag) */
  float bx, by, zx, zy, ax, ay;
  /* the roll's sounds */
  bool rolling_sound;
  /* the banner */
  char msg[16];
  float msg_t, msg_len;
  spark sparks[NSPARK];
  int nsparks;
  float done_t;
  /* debug fields */
  int32_t d_frame, d_ball, d_state, d_score, d_nrolls, d_rolls[BW_MAX_ROLLS], d_done, d_standing, d_throws, d_pad_throws, d_touch_throws,
      d_mouse_throws, d_strikes, d_spares, d_gutters, d_games, d_balls, d_power_x100, d_spin_x100, d_aim_mrad, d_meter, d_power_set,
      d_cycling, d_rumbles, d_playing, d_frames[10], d_snd[SND_COUNT];
  float d_ball_x, d_ball_y, d_ball_z;
  int32_t d_ground_n, d_ground_worst_x1000;
  float d_bases[10 * 3]; /* the grounding gate's bases on screen: x, y and radius in canvas px */
  char d_ground_what[48];
} G;

static cw_font font;

static save_data *save(void) { return (save_data *)cw_shell_game_save(); }

/* ── the game ───────────────────────────────────────────────────────── */

static void new_game(void) {
  bw_game_new(&G.game);
  bw_sim_reset_rack(&G.sim);
  bw_sim_place_ball(&G.sim);
  bw_shot_reset(&G.shot);
  G.state = ST_AIM, G.done_t = 0, G.msg_t = 0;
  G.dragging = false;
}

static void start(int players, void *u) {
  (void)players, (void)u;
  /* one lane, every pad: seat 0 keeps the keyboard, mouse and touch; other pads sit in seats 1-3, all read */
  int mine = cw_input_player_pad(0), seat = 1;
  for (int p = 0; p < CW_MAX_PADS && seat < 4; p++)
    if (p != mine) cw_input_assign(seat++, p, 0);
  G.in_match = true;
  new_game();
}
static void shell_sound(cw_shell_sound s, void *u) {
  (void)u;
  bw_sound_play(SND_CLACK, s == CW_SHELL_SND_MOVE ? 0.25f : 0.4f, s == CW_SHELL_SND_BACK ? 0.85f : s == CW_SHELL_SND_MOVE ? 1.3f : 1.1f);
}
static void shell_quit(void *u) {
  (void)u;
  G.in_match = false;
  bw_sound_stop(SND_ROLL);
}
/* the grounding gate's runs (BOWLING_GROUND_CAM) go straight from the title into a game: the rack stands, the ball waits */
static void menu_update(cw_shell_screen screen, void *u) {
  (void)u;
  if (screen == CW_SHELL_TITLE && (getenv("BOWLING_GROUND_CAM") || G.trace)) cw_shell_start(1);
}
static const char *const PAUSE_ITEMS[2] = { "New game", NULL };
static void pause_item(int index, void *u) {
  (void)u;
  if (index == 0 && G.in_match) new_game();
}

static void rumble(float low, float high, int ms) {
  cw_input_rumble(G.last_player, low, high, ms);
  G.d_rumbles++;
}

static void banner(const char *s, float secs) {
  snprintf(G.msg, sizeof G.msg, "%s", s);
  G.msg_t = G.msg_len = secs;
}

/* the original's celebration: a burst of sparks over the rack (screen space), a big one for a strike */
static void burst(bool big) {
  cw_vec2 p = bw_project(G.camera, (t3_vec3){ 0, VW(BW_PIN_H * 0.6f), VW(BW_PIN_ROW_Z + BW_PIN_SPACING) });
  int n = big ? 34 : 16;
  for (int i = 0; i < n && G.nsparks < NSPARK; i++) {
    float a = (float)i / (float)n * 6.2831853f;
    float sp = (big ? 220.0f : 150.0f) * (0.45f + (float)((i * 37) % 100) / 100.0f * 0.8f);
    G.sparks[G.nsparks++] = (spark){ p.x + cosf(a) * 12, p.y + sinf(a) * 12, cosf(a) * sp, sinf(a) * sp - (big ? 160.0f : 110.0f),
                                     (big ? 1.6f : 1.2f) * (0.7f + (float)((i * 53) % 100) / 100.0f * 0.6f), 0, (big ? 7.0f : 5.5f) + (float)((i * 29) % 30) / 10.0f };
  }
}

static void end_of_ball(void) {
  int down = bw_sim_count_down(&G.sim);
  if (G.trace) {
    /* the hook check: the outcome, then a fresh rack and the first ball again */
    float x, y, z;
    bw_sim_ball_pos(&G.sim, &x, &y, &z);
    cw_info("BE %d %d %.2f %.2f %.2f", down, G.sim.in_gutter ? 1 : 0, x, y, z);
    bw_sound_stop(SND_ROLL), G.rolling_sound = false;
    new_game();
    return;
  }
  bw_ball_result r = bw_end_of_ball(&G.game, down);
  bw_sound_stop(SND_ROLL);
  G.rolling_sound = false;
  if (r.strike) {
    banner("STRIKE", 2.6f), bw_sound_play(SND_STRIKE, 0.85f, 1), burst(true), view_celebrate(2), rumble(0.5f, 0.7f, 450);
    G.d_strikes++;
  } else if (r.spare) {
    banner("SPARE", 2.3f), bw_sound_play(SND_SPARE, 0.8f, 1), burst(false), view_celebrate(1), rumble(0.35f, 0.5f, 300);
    G.d_spares++;
  }
  G.d_balls++;
  bw_sim_begin_cycle(&G.sim, r.rack);
  if (G.game.done) {
    G.state = ST_DONE, G.done_t = 0;
    int frames[10];
    int total = bw_score(G.game.rolls, G.game.nrolls, frames);
    save()->games++;
    if (total > save()->best) save()->best = total;
#if !BOWLING_AUTOPILOT
    cw_shell_save_commit();
#endif
    return;
  }
  bw_sim_place_ball(&G.sim);
  bw_shot_reset(&G.shot);
  G.state = ST_AIM, G.dragging = false;
}

static void throw_ball(int how) {
  float vx, vz;
  if (!bw_shot_launch(&G.shot, &vx, &vz)) return;
  bw_sim_throw(&G.sim, vx, vz, G.shot.spin);
  if (G.trace) cw_info("BT %.6f %.6f %.6f", G.shot.aim, G.shot.power_set ? G.shot.power : G.shot.pull / BW_MAX_PULL, G.shot.spin), G.trace_n = 0;
  G.state = ST_ROLL;
  float sp = sqrtf(vx * vx + vz * vz);
  bw_sound_play(SND_ROLL, 0.55f, 0.88f + sp / BW_MAX_SPEED * 0.22f);
  G.rolling_sound = true;
  G.d_throws++;
  if (how == 0) G.d_pad_throws++;
  else if (how == 1) G.d_touch_throws++;
  else G.d_mouse_throws++;
  rumble(0.12f, 0.0f, 90);
}

/* ── input ──────────────────────────────────────────────────────────── */

static bool held_any(cw_action a) {
  for (int p = 0; p < 4; p++)
    if (cw_action_pressed(p, a)) return G.last_player = p, true;
  return false;
}
static bool pressed_any(cw_action a) {
  for (int p = 0; p < 4; p++)
    if (cw_action_just_pressed(p, a)) return G.last_player = p, true;
  return false;
}

static void read_pointer(void) {
  G.ptr_was_down = G.ptr_down;
  G.ptr_down = false;
  const cw_raw_input *raw = cw_input_raw();
  if (!raw) return;
  int w, h;
  cw_window_size(&w, &h);
  float sx = 1920.0f / (float)(w > 0 ? w : 1920), sy = 1080.0f / (float)(h > 0 ? h : 1080);
  for (int i = 0; i < CW_MAX_TOUCHES; i++)
    if (raw->touches[i].active) {
      G.ptr_down = true, G.ptr_x = raw->touches[i].x * sx, G.ptr_y = raw->touches[i].y * sy, G.ptr_kind = 1;
      return;
    }
  if (raw->mouse_present && !raw->mouse_from_touch && (raw->mouse_buttons & 1))
    G.ptr_down = true, G.ptr_x = raw->mouse_x * sx, G.ptr_y = raw->mouse_y * sy, G.ptr_kind = 2;
}

/* the lane's axes as they lie on screen at the ball: down the lane (+z) and across it (+x), unit vectors */
static void screen_axes(void) {
  t3_vec3 b = { 0, VW(BW_BALL_R), VW(BW_FOUL_Z + BW_BALL_R) };
  cw_vec2 p0 = bw_project(G.camera, b);
  cw_vec2 pz = bw_project(G.camera, (t3_vec3){ b.x, b.y, b.z + VW(900) });
  cw_vec2 px = bw_project(G.camera, (t3_vec3){ b.x + VW(200), b.y, b.z });
  float zl = hypotf(pz.x - p0.x, pz.y - p0.y), al = hypotf(px.x - p0.x, px.y - p0.y);
  G.bx = p0.x, G.by = p0.y;
  if (zl > 0.001f && al > 0.001f) G.zx = (pz.x - p0.x) / zl, G.zy = (pz.y - p0.y) / zl, G.ax = (px.x - p0.x) / al, G.ay = (px.y - p0.y) / al;
}

static void aim_tick(float dt) {
  bw_shot *s = &G.shot;
  bw_shot_tick_meter(s, dt);
  /* the pad, as the original had it: left and right steer the line, down pulls the ball back, up eases it off */
  bool left = held_any(G.left), right = held_any(G.right), back = held_any(G.back), ease = held_any(G.ease);
  if (!G.dragging) bw_shot_pad(s, left, right, back, ease, dt);
  if (pressed_any(G.thr)) {
    if (!s->power_set) {
      if (bw_shot_pad_lock(s)) bw_sound_play(SND_CLACK, 0.35f, 0.9f), G.dragging = false;
    } else if (!s->spin_set) {
      bw_shot_stop_meter(s);
      bw_sound_play(SND_CLACK, 0.4f, 1.25f);
      throw_ball(0);
      return;
    }
  }
  /* the pointer: a drag pulls (from wherever it landed), letting go locks it; then a tap stops the meter */
  bool tap = G.ptr_down && !G.ptr_was_down;
  if (s->power_set && !s->spin_set) {
    if (tap) {
      bw_shot_stop_meter(s);
      bw_sound_play(SND_CLACK, 0.4f, 1.25f);
      throw_ball(G.ptr_kind);
    }
    return;
  }
  if (G.ptr_down) {
    if (!G.dragging) G.dragging = true, G.drag_x0 = G.ptr_x, G.drag_y0 = G.ptr_y;
    bw_shot_drag(s, G.ptr_x - G.drag_x0, G.ptr_y - G.drag_y0, G.zx, G.zy, G.ax, G.ay);
  } else if (G.dragging) {
    G.dragging = false;
    if (bw_shot_release(s)) bw_sound_play(SND_CLACK, 0.35f, 0.9f);
  }
}

static void roll_tick(void) {
  bw_sim *s = &G.sim;
  if (s->ev_gutter && G.rolling_sound) {
    bw_sound_stop(SND_ROLL), G.rolling_sound = false;
    bw_sound_play(SND_GUTTER, 0.6f, 1);
    rumble(0.15f, 0.05f, 140);
    G.d_gutters++;
  }
  if (s->ev_hit_rack) {
    bw_sound_stop(SND_ROLL), G.rolling_sound = false;
    float power = fminf(1, s->ev_hit_speed / (BW_MAX_SPEED * 0.7f));
    bw_sound_play(SND_PINHIT, 0.45f + power * 0.45f, 0.94f + power * 0.12f);
    rumble(0.25f + 0.45f * power, 0.3f + 0.5f * power, 160 + (int)(200 * power));
  }
  if (s->ev_pins_fell > 0) bw_sound_play(SND_PINCLACK, 0.5f, 0.86f + (float)(bw_sim_standing(s) % 5) * 0.07f);
  if (G.rolling_sound && bw_sim_ball_speed(s) < 120) bw_sound_stop(SND_ROLL), G.rolling_sound = false;
}

/* ── the bot (bowling_auto): it plays through the raw input, as a person would ─────────────────────────── */

typedef struct bot_step { int frames, kind; uint32_t buttons; float x0, y0, x1, y1; int ptr; } bot_step;
/* B_METER: wait for the curve meter to cross its straight middle, then stop it (buttons: the pad button, or the
 * pointer kind B_TOUCH / B_MOUSE that taps) */
enum { B_WAIT, B_PAD, B_TOUCH, B_MOUSE, B_METER };
/* blind: BOWLING_AUTO_BLIND, a bowler who does not aim (the bowling-auto check's control): a line anywhere within 3 degrees
 * of straight at random (up to 160 px off the head pin, past the pocket), the meter stopped after a random wait wherever
 * it happened to be */
static struct { bot_step q[32]; int n, i, f, balls, meter_f, meter_min; uint32_t rng; bool blind; } BOT;

static void bot_push(int kind, int frames, uint32_t buttons, float x0, float y0, float x1, float y1) {
  if (BOT.n < 32) BOT.q[BOT.n++] = (bot_step){ frames, kind, buttons, x0, y0, x1, y1, 0 };
}
static float bot_rand(void) {
  BOT.rng = BOT.rng * 1664525u + 1013904223u;
  return (float)(BOT.rng >> 8) / 16777216.0f;
}
static void bot_plan(void) {
  BOT.n = BOT.i = BOT.f = 0;
  if (BOT.balls == 0) BOT.blind = getenv("BOWLING_AUTO_BLIND") != NULL; /* the environment arrives after init */
  if (G.state == ST_DONE) {
    bot_push(B_WAIT, 150, 0, 0, 0, 0, 0);
    bot_push(B_PAD, 3, 1u << CW_PAD_SOUTH, 0, 0, 0, 0);
    bot_push(B_WAIT, 30, 0, 0, 0, 0, 0);
    return;
  }
  int k = BOT.balls++;
  int method = k % 3; /* the pad, a finger, the mouse */
  /* a bowler who knows the lane: the first ball into the pocket (between the head pin and the one behind it on the
   * right), a spare ball at the middle of what still stands; both straight, the meter stopped in its straight middle.
   * A small error in the line keeps it a person's game, not a machine's. */
  float bx, by, bz, tx = 0, tz = 0;
  bw_sim_ball_pos(&G.sim, &bx, &by, &bz);
  int standing = 0;
  for (int i = 0; i < 10; i++) {
    const bw_pin *p = &G.sim.pins[i];
    if (p->parked || p->down) continue;
    float x, z;
    bw_pin_spot(i, &x, &z);
    tx += x, tz += z, standing++;
  }
  bool first = standing == 10 || standing == 0;
  if (first) tx = 20, tz = BW_PIN_ROW_Z; /* a rack being set counts as a full one */
  else tx /= (float)standing, tz /= (float)standing;
  tx += (bot_rand() - 0.5f) * 64;
  float aim = atan2f(tx - bx, tz - bz);
  if (BOT.blind) aim = (bot_rand() * 2 - 1) * 3.0f * 3.14159265f / 180.0f;
  float meter_wait = 8 + 50 * bot_rand();
  BOT.meter_f = 0, BOT.meter_min = 30 + (int)(40 * bot_rand());
  float power = first ? 0.86f + 0.14f * bot_rand() : 0.78f + 0.2f * bot_rand();
  bot_push(B_WAIT, G.sim.cycling ? 60 : 30, 0, 0, 0, 0, 0);
  if (method == 0) {
    bot_push(B_PAD, (int)lroundf(power * 60), 1u << CW_PAD_DOWN, 0, 0, 0, 0);
    /* the pad steers half a degree a frame */
    int steer = (int)lroundf(aim * 180.0f / 3.14159265f / 0.5f);
    if (steer) bot_push(B_PAD, abs(steer), 1u << (steer > 0 ? CW_PAD_RIGHT : CW_PAD_LEFT), 0, 0, 0, 0);
    bot_push(B_WAIT, 12, 0, 0, 0, 0, 0);
    bot_push(B_PAD, 3, 1u << CW_PAD_SOUTH, 0, 0, 0, 0);
    if (BOT.blind) bot_push(B_WAIT, (int)meter_wait, 0, 0, 0, 0, 0);
    bot_push(B_METER, 3, 1u << CW_PAD_SOUTH, 0, 0, 0, 0);
  } else {
    /* a pull straight back along the lane's own axis on screen, off line by the aim (the ball leaves opposite the
     * pull: shot.c's bw_shot_drag) */
    float len = power * BW_MAX_PULL, off = -tanf(aim) * len;
    float x0 = 700 + bot_rand() * 400, y0 = 620 + bot_rand() * 120;
    float x1 = x0 - G.zx * len + G.ax * off, y1 = y0 - G.zy * len + G.ay * off;
    int kind = method == 1 ? B_TOUCH : B_MOUSE;
    bot_push(kind, 34, 0, x0, y0, x1, y1);
    if (BOT.blind) bot_push(B_WAIT, (int)meter_wait, 0, 0, 0, 0, 0);
    bot_push(B_METER, 3, 0, 960, 540, 960, 540);
    BOT.q[BOT.n - 1].ptr = kind;
  }
  bot_push(B_WAIT, 20, 0, 0, 0, 0, 0);
}

static void bot_filter(cw_raw_input *in, uint64_t frame, void *u) {
  (void)frame, (void)u;
  if (!G.in_match || cw_shell_screen_now() != CW_SHELL_PLAY) return;
  if (cw_debug_paused() && !cw_debug_steps_left()) return;
  in->touches[1].active = in->touches[1].tapped = false;
  in->mouse_buttons &= ~1u, in->mouse_pressed &= ~1u;
  if (BOT.i >= BOT.n) {
    if (G.state == ST_ROLL) return;
    if (G.state == ST_AIM && (G.shot.power_set || G.shot.pull > 0)) return;
    bot_plan();
  }
  bot_step *s = &BOT.q[BOT.i];
  /* the meter: watched for a moment as it sweeps (it keeps its place between balls, so it may start in the middle),
   * then stopped as it crosses its straight middle */
  if (s->kind == B_METER && BOT.f == 0 && !BOT.blind && !(G.shot.power_set && BOT.meter_f++ >= BOT.meter_min && fabsf(G.shot.spin_pos) < 0.06f)) return;
  int w, h;
  cw_window_size(&w, &h);
  float sx = (float)w / 1920.0f, sy = (float)h / 1080.0f;
  float t = s->frames > 1 ? (float)BOT.f / (float)(s->frames - 1) : 1;
  float x = s->x0 + (s->x1 - s->x0) * t, y = s->y0 + (s->y1 - s->y0) * t;
  switch (s->kind) {
  case B_PAD: in->pads[0].buttons |= s->buttons, in->pads[0].pressed |= BOT.f == 0 ? s->buttons : 0; break;
  case B_METER:
    if (s->ptr == B_TOUCH) in->touches[1].active = BOT.f < s->frames - 1, in->touches[1].tapped = BOT.f == 0, in->touches[1].x = x * sx, in->touches[1].y = y * sy;
    else if (s->ptr == B_MOUSE) {
      in->mouse_x = x * sx, in->mouse_y = y * sy, in->mouse_present = true;
      if (BOT.f < s->frames - 1) in->mouse_buttons |= 1;
      if (BOT.f == 0) in->mouse_pressed |= 1;
    } else in->pads[0].buttons |= s->buttons, in->pads[0].pressed |= BOT.f == 0 ? s->buttons : 0;
    break;
  case B_TOUCH:
    in->touches[1].active = BOT.f < s->frames - 1, in->touches[1].tapped = BOT.f == 0;
    in->touches[1].x = x * sx, in->touches[1].y = y * sy;
    break;
  case B_MOUSE:
    in->mouse_x = x * sx, in->mouse_y = y * sy, in->mouse_present = true;
    if (BOT.f < s->frames - 1) in->mouse_buttons |= 1;
    if (BOT.f == 0) in->mouse_pressed |= 1;
    break;
  default: break;
  }
  if (++BOT.f >= s->frames) BOT.f = 0, BOT.i++;
}

/* ── the tick ───────────────────────────────────────────────────────── */

static void publish(void) {
  int frames[10];
  G.d_score = bw_score(G.game.rolls, G.game.nrolls, frames);
  memcpy(G.d_frames, frames, sizeof frames);
  G.d_frame = G.game.frame, G.d_ball = G.game.ball, G.d_state = G.state, G.d_nrolls = G.game.nrolls, G.d_done = G.game.done;
  memcpy(G.d_rolls, G.game.rolls, sizeof G.d_rolls);
  G.d_standing = bw_sim_standing(&G.sim);
  G.d_power_x100 = (int32_t)lroundf((G.shot.power_set ? G.shot.power : G.shot.pull / BW_MAX_PULL) * 100);
  G.d_spin_x100 = (int32_t)lroundf(G.shot.spin * 100);
  G.d_aim_mrad = (int32_t)lroundf(G.shot.aim * 1000);
  G.d_meter = (int32_t)lroundf(G.shot.spin_pos * 100);
  G.d_power_set = G.shot.power_set;
  G.d_cycling = G.sim.cycling;
  G.d_playing = G.in_match && cw_shell_screen_now() == CW_SHELL_PLAY;
  bw_sim_ball_pos(&G.sim, &G.d_ball_x, &G.d_ball_y, &G.d_ball_z);
  {
    const char *what;
    float worst = view_ground_worst(&G.sim, &G.d_ground_n, &what);
    G.d_ground_worst_x1000 = (int32_t)lroundf(worst * 1000);
    snprintf(G.d_ground_what, sizeof G.d_ground_what, "%s", what);
  }
  memcpy(G.d_snd, bw_sound_count, sizeof G.d_snd);
}

static void fixed_update(void *u, double dt_d) {
  (void)u;
  float dt = (float)dt_d;
  G.ticks++;
  if (!cw_shell_update()) {
    publish();
    return;
  }
  if (!G.in_match || !G.built) return;
  read_pointer();
  screen_axes();
  if (G.msg_t > 0) G.msg_t -= dt;
  if (G.state == ST_AIM) aim_tick(dt);
  bool ended = bw_sim_step(&G.sim, dt);
  if (!view_ground_cam()) view_camera_update(G.camera, &G.sim, dt);
  if (G.trace && G.state == ST_ROLL && ++G.trace_n <= 600) {
    float x, y, z;
    bw_sim_ball_pos(&G.sim, &x, &y, &z);
    cw_info("BP %d %.2f %.2f %.2f", G.trace_n, x, y, z);
  }
  if (G.state == ST_ROLL) {
    roll_tick();
    if (ended) end_of_ball();
  } else if (G.state == ST_DONE) {
    G.done_t += dt;
    bool tap = G.ptr_down && !G.ptr_was_down;
    if (G.done_t > 0.8f && (pressed_any(G.thr) || tap)) new_game(), G.d_games++;
  }
  for (int i = 0; i < G.nsparks;) {
    spark *s = &G.sparks[i];
    s->age += dt;
    if (s->age >= s->life) { G.sparks[i] = G.sparks[--G.nsparks]; continue; }
    s->x += s->vx * dt, s->y += s->vy * dt;
    s->vy += 260 * dt, s->vx *= 1 - dt * 0.9f;
    i++;
  }
  publish();
}

/* ── the HUD ────────────────────────────────────────────────────────── */

static cw_color rgba(float r, float g, float b, float a) { return (cw_color){ r, g, b, a }; }
static const cw_color GOLD = { 0.95f, 0.78f, 0.25f, 1 }, QUIET = { 0.85f, 0.85f, 0.80f, 1 }, MAPLE = { 0.95f, 0.72f, 0.36f, 1 };
static const cw_color STRIKE_C = { 1.0f, 0.55f, 0.20f, 1 }, SPARE_C = { 0.45f, 0.80f, 1.0f, 1 };
static const cw_color HOOK_L = { 0.55f, 0.80f, 1.0f, 1 }, HOOK_R = { 1.0f, 0.72f, 0.35f, 1 };

static float text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = { .size = size, .color = c, .shadow_color = rgba(0, 0, 0, 0.7f * c.a), .shadow_offset = cw_v2(0, size * 0.05f), .shadow_softness = size * 0.08f };
  cw_text_metrics m = cw_font_measure(font, s, &st);
  if (al == CW_ALIGN_CENTER) x -= m.width * 0.5f;
  else if (al == CW_ALIGN_RIGHT) x -= m.width;
  cw_r2d_text(font, s, cw_v2(x, y), &st);
  return m.width;
}
/* text over the alley itself: a dark outline so it reads over the boards and the pins */
static void text_over(const char *s, float x, float y, float size, cw_color c) {
  cw_text_style st = { .size = size, .color = c, .outline_width = size * 0.07f, .outline_color = rgba(0.04f, 0.03f, 0.05f, 0.92f * c.a),
                       .shadow_color = rgba(0, 0, 0, 0.6f * c.a), .shadow_offset = cw_v2(0, size * 0.06f), .shadow_softness = size * 0.12f };
  cw_text_metrics m = cw_font_measure(font, s, &st);
  cw_r2d_text(font, s, cw_v2(x - m.width * 0.5f, y), &st);
}

static void scoreboard(void) {
  const float SB_H = 200, NAME_W = 250, F10_EXTRA = 82;
  const float FW = (1920 - NAME_W - F10_EXTRA) / 10, F10_W = FW + F10_EXTRA;
  bw_sheet_frame sheet[10];
  bw_sheet(G.game.rolls, G.game.nrolls, sheet);
  /* the alley's monitor: a deep glossy panel, a soft sheen across its top, a gold rule under it */
  cw_r2d_rect(cw_rect_make(0, 0, 1920, SB_H), rgba(0.035f, 0.035f, 0.065f, 0.95f));
  cw_r2d_rect(cw_rect_make(0, 0, 1920, SB_H * 0.42f), rgba(1, 1, 1, 0.035f));
  cw_r2d_rect(cw_rect_make(0, SB_H - 3, 1920, 3), rgba(GOLD.r, GOLD.g, GOLD.b, 0.45f));
  text("YOU", 34, 44, 46, MAPLE, CW_ALIGN_LEFT);
  char b[48];
  /* the frame and the ball on two lines, so they fit the name column beside frame 1 */
  if (G.state == ST_DONE) text("GAME OVER", 34, 112, 30, QUIET, CW_ALIGN_LEFT);
  else {
    snprintf(b, sizeof b, "FRAME %d", G.game.frame);
    text(b, 34, 104, 30, QUIET, CW_ALIGN_LEFT);
    snprintf(b, sizeof b, "BALL %d", G.game.ball);
    text(b, 34, 142, 30, QUIET, CW_ALIGN_LEFT);
  }
  for (int f = 0; f < 10; f++) {
    float w = f == 9 ? F10_W : FW, x = NAME_W + (float)f * FW;
    bool live = f + 1 == G.game.frame && G.state != ST_DONE;
    if (live) {
      cw_r2d_rect(cw_rect_make(x, 0, w, SB_H), rgba(0.14f, 0.24f, 0.44f, 0.95f));
      cw_r2d_rect(cw_rect_make(x, 0, w, 6), rgba(GOLD.r, GOLD.g, GOLD.b, 0.85f));
    }
    cw_r2d_rect(cw_rect_make(x, 8, 2, SB_H - 16), rgba(0.30f, 0.32f, 0.40f, 0.9f));
    snprintf(b, sizeof b, "%d", f + 1);
    text(b, x + w * 0.5f, 6, 26, rgba(1, 1, 1, live ? 0.95f : 0.72f), CW_ALIGN_CENTER);
    int nb = f == 9 ? 3 : 2;
    const float BS = 54;
    float bx0 = x + w - 12 - (float)nb * BS;
    for (int r = 0; r < nb; r++) {
      float bx = bx0 + (float)r * BS;
      cw_rect box = cw_rect_make(bx, 38, BS - 5, BS - 5);
      cw_r2d_round_rect(box, 6, 4, rgba(0.08f, 0.09f, 0.13f, 0.95f));
      cw_r2d_round_rect_lines(box, 6, 2, 4, rgba(0.36f, 0.39f, 0.48f, 0.9f));
      const char *m = sheet[f].marks[r];
      if (m[0]) {
        cw_color c = m[0] == 'X' ? STRIKE_C : m[0] == '/' ? SPARE_C : m[0] == '-' ? rgba(1, 1, 1, 0.75f) : rgba(1, 1, 1, 0.95f);
        text(m, bx + (BS - 5) * 0.5f, 38, 40, c, CW_ALIGN_CENTER);
      }
    }
    if (sheet[f].total >= 0) {
      snprintf(b, sizeof b, "%d", sheet[f].total);
      text(b, x + w * 0.5f, 100, 72, rgba(1, 1, 1, 1), CW_ALIGN_CENTER);
    }
  }
  cw_r2d_rect(cw_rect_make(1918, 8, 2, SB_H - 16), rgba(0.30f, 0.32f, 0.40f, 0.9f));
}

static cw_vec2 to_screen(float x, float y, float z) {
  return bw_project(G.camera, (t3_vec3){ VW(x), VW(y), VW(z) });
}

/* the pull, drawn as an arrow from where the ball is drawn back to to the ball; and the line a curve would take */
static void aim_arrow(void) {
  const bw_shot *s = &G.shot;
  float frac = s->power_set ? s->power : s->pull / BW_MAX_PULL;
  float live_spin = s->spin_set ? s->spin : bw_spin_value(s->spin_pos);
  float bz = BW_FOUL_Z + BW_BALL_R;
  if (s->power_set && fabsf(live_spin) > 0.05f) {
    /* the curve's preview, as the original drew it: a line bending the way the meter says */
    cw_vec2 prev = to_screen(0, BW_BALL_R, bz);
    for (int i = 1; i <= 16; i++) {
      float f = (float)i / 16.0f, dz = f * 1400;
      float dx = sinf(s->aim) * dz - live_spin * 190 * f * f;
      cw_vec2 q = to_screen(dx, BW_BALL_R, bz + dz);
      cw_r2d_line(prev, q, 7, rgba(0.45f, 0.85f, 1.0f, 0.85f * (1 - f * 0.5f)));
      prev = q;
    }
  }
  if (frac < 0.001f) return;
  cw_vec2 bp = to_screen(0, BW_BALL_R, bz);
  float back = frac * BW_PULL_WORLD;
  cw_vec2 pp = to_screen(-sinf(s->aim) * back, BW_BALL_R, bz - cosf(s->aim) * back);
  float ux = bp.x - pp.x, uy = bp.y - pp.y, ul = sqrtf(ux * ux + uy * uy);
  if (ul < 1) return;
  ux /= ul, uy /= ul;
  float nx = -uy, ny = ux, head = fminf(ul * 0.34f, 78), hw = 30, sw = 13;
  cw_vec2 j = cw_v2(bp.x - ux * head, bp.y - uy * head);
  cw_color c = rgba(1, 0.97f - 0.62f * frac, 0.82f - 0.72f * frac, s->power_set ? 0.95f : 0.85f);
  cw_vec2 shaft[4] = { cw_v2(pp.x + nx * sw, pp.y + ny * sw), cw_v2(j.x + nx * sw, j.y + ny * sw), cw_v2(j.x - nx * sw, j.y - ny * sw), cw_v2(pp.x - nx * sw, pp.y - ny * sw) };
  cw_vec2 tip[3] = { bp, cw_v2(j.x + nx * hw, j.y + ny * hw), cw_v2(j.x - nx * hw, j.y - ny * hw) };
  cw_r2d_polygon_lines(shaft, 4, 3, rgba(0, 0, 0, 0.5f));
  cw_r2d_polygon(shaft, 4, c);
  cw_r2d_polygon(tip, 3, c);
  cw_r2d_polygon_lines(tip, 3, 3, rgba(0, 0, 0, 0.55f));
}

/* a curve as the ball would take it on screen: rolling right, bending up (vdir 1, toward the far gutter) or down */
static void hook_arrow(float cx, float cy, float len, float vdir, cw_color c) {
  const int N = 18;
  cw_vec2 prev = cw_v2(cx, cy);
  for (int i = 1; i <= N; i++) {
    float t = (float)i / N;
    cw_vec2 p = cw_v2(cx + t * len, cy - vdir * powf(t, 2.6f) * len * 0.46f);
    cw_r2d_line(prev, p, 5 + t * 6, rgba(c.r, c.g, c.b, 0.42f + t * 0.55f));
    prev = p;
  }
  float t = 1 - 1.0f / N;
  cw_vec2 b = cw_v2(cx + t * len, cy - vdir * powf(t, 2.6f) * len * 0.46f);
  float a = atan2f(prev.y - b.y, prev.x - b.x), s = 26;
  cw_vec2 tri[3] = { cw_v2(prev.x + cosf(a) * s * 0.6f, prev.y + sinf(a) * s * 0.6f), cw_v2(prev.x + cosf(a + 2.5f) * s, prev.y + sinf(a + 2.5f) * s),
                     cw_v2(prev.x + cosf(a - 2.5f) * s, prev.y + sinf(a - 2.5f) * s) };
  cw_r2d_polygon(tri, 3, c);
}

static void curve_meter(void) {
  const bw_shot *s = &G.shot;
  const float W = 1080, X = (1920 - W) * 0.5f, Y = 876, H = 150;
  cw_r2d_round_rect(cw_rect_make(X - 26, Y - 62, W + 52, H + 92), 18, 6, rgba(0.04f, 0.035f, 0.06f, 0.9f));
  cw_prompt_device dev = cw_prompt_device_of(G.last_player);
  if (dev == CW_PROMPT_TOUCH || dev == CW_PROMPT_MOUSE) text("TAP TO SET THE CURVE", 960, Y - 54, 34, QUIET, CW_ALIGN_CENTER);
  else cw_prompt_text(font, "{throw}: SET THE CURVE", -1, cw_v2(960, Y - 56), 34, QUIET, CW_ALIGN_CENTER);
  const int SEG = 40;
  for (int i = 0; i < SEG; i++) {
    float t = (float)i / (SEG - 1) * 2 - 1, k = fabsf(t);
    cw_color c = t < 0 ? HOOK_L : HOOK_R;
    const float tr[3] = { 0.16f, 0.15f, 0.22f };
    cw_r2d_rect(cw_rect_make(X + (float)i * (W / SEG), Y, W / SEG + 1, H),
                rgba(c.r * k + tr[0] * (1 - k), c.g * k + tr[1] * (1 - k), c.b * k + tr[2] * (1 - k), 0.30f + k * 0.30f));
  }
  float dw = W * BW_SPIN_DEAD;
  cw_r2d_rect(cw_rect_make(X + W * 0.5f - dw, Y, dw * 2, H), rgba(0.82f, 0.84f, 0.90f, 0.22f));
  cw_r2d_rect_lines(cw_rect_make(X + W * 0.5f - dw, Y, dw * 2, H), 2, rgba(1, 1, 1, 0.3f));
  /* the meter's left half bends the ball toward the far gutter (up the screen), its right half toward the near one */
  hook_arrow(X + W * 0.5f - dw - 30 - 190, Y + H * 0.5f + 36, 190, 1, HOOK_L);
  hook_arrow(X + W * 0.5f + dw + 30, Y + H * 0.5f - 36, 190, -1, HOOK_R);
  text("STRAIGHT", 960, Y + H * 0.5f - 20, 30, rgba(1, 1, 1, 0.8f), CW_ALIGN_CENTER);
  float mx = X + (s->spin_pos * 0.5f + 0.5f) * W;
  cw_r2d_rect(cw_rect_make(mx - 30, Y - 18, 60, H + 36), rgba(1, 1, 1, 0.18f));
  cw_r2d_rect(cw_rect_make(mx - 15, Y - 14, 30, H + 28), s->spin_set ? GOLD : rgba(1, 1, 1, 1));
}

static void help_line(void) {
  cw_prompt_device dev = cw_prompt_device_of(G.last_player);
  bool pointer = dev == CW_PROMPT_TOUCH || dev == CW_PROMPT_MOUSE;
  const float y = 1000;
  if (G.state == ST_AIM && !G.shot.power_set && cw_shell_prompts_shown()) { /* Settings > Show controls */
    float w = 1500, h = 64;
    cw_r2d_round_rect(cw_rect_make(960 - w * 0.5f, y - 10, w, h), 16, 6, rgba(0.03f, 0.03f, 0.05f, 0.72f));
    if (pointer) text("Pull back from the ball: the angle aims, the distance is power", 960, y, 38, QUIET, CW_ALIGN_CENTER);
    else cw_prompt_text(font, "{aim_left|aim_right}: line    {pull_back}: power    {throw}: lock it in", -1, cw_v2(960, y), 38, QUIET, CW_ALIGN_CENTER);
  }
}

static void hud(void) {
  scoreboard();
  if (G.state == ST_AIM) aim_arrow();
  if (G.state == ST_AIM && G.shot.power_set) curve_meter();
  help_line();
  /* the sparks: soft discs that cool from white-gold to orange and fade (never a flash) */
  cw_r2d_set_blend(CW_BLEND_ADD);
  for (int i = 0; i < G.nsparks; i++) {
    const spark *s = &G.sparks[i];
    float k = 1 - s->age / s->life;
    cw_r2d_circle(cw_v2(s->x, s->y), s->r * (0.35f + k * 0.75f), 12, rgba(1, 0.80f + k * 0.18f, 0.35f + k * 0.30f, k * 0.85f));
  }
  cw_r2d_set_blend(CW_BLEND_ALPHA);
  if (G.msg_t > 0) {
    /* the banner swells in over a fifth of a second and fades over its last second */
    float age = G.msg_len - G.msg_t, in = fminf(1, age / 0.2f), a = fminf(1, G.msg_t);
    float size = 150 * (0.85f + 0.15f * in * in * (3 - 2 * in));
    text_over(G.msg, 960, 640 - size * 0.5f, size, rgba(1, 0.95f, 0.6f, a * in));
  } else if (G.state == ST_DONE) {
    int frames[10];
    int total = bw_score(G.game.rolls, G.game.nrolls, frames);
    char b[64];
    cw_r2d_round_rect(cw_rect_make(560, 330, 800, 380), 24, 8, rgba(0.03f, 0.03f, 0.05f, 0.85f));
    text("FINAL SCORE", 960, 360, 44, QUIET, CW_ALIGN_CENTER);
    snprintf(b, sizeof b, "%d", total);
    text(b, 960, 410, 150, MAPLE, CW_ALIGN_CENTER);
    snprintf(b, sizeof b, "BEST %d", save()->best);
    text(b, 960, 580, 36, QUIET, CW_ALIGN_CENTER);
    cw_prompt_device dev = cw_prompt_device_of(G.last_player);
    if (dev == CW_PROMPT_TOUCH || dev == CW_PROMPT_MOUSE) text("Tap to play again", 960, 636, 40, rgba(1, 1, 1, 0.95f), CW_ALIGN_CENTER);
    else cw_prompt_text(font, "{throw}: play again", -1, cw_v2(960, 636), 40, rgba(1, 1, 1, 0.95f), CW_ALIGN_CENTER);
  }
}

/* the title's page: how to play */
static void draw_page(int index, cw_vec2 canvas, void *u) {
  (void)index, (void)u;
  float s = canvas.y / 1080.0f, x = canvas.x * 0.5f, y = 170 * s;
  cw_text_style st = { .size = 64 * s, .color = MAPLE };
  cw_text_metrics m = cw_font_measure(font, "HOW TO PLAY", &st);
  cw_r2d_text(font, "HOW TO PLAY", cw_v2(x - m.width * 0.5f, y), &st);
  y += 120 * s;
  static const char *const L[] = { "Pull back from the ball and let go: the angle aims, the distance is power.",
                                   "On a pad: {aim_left|aim_right} steer the line, {pull_back} draws the ball back, {throw} locks it in.",
                                   "Then the curve meter sweeps. Stop it with a tap or {throw}:",
                                   "its wide middle rolls straight, either end hooks late into the pins.",
                                   "Ten frames. A strike takes your next two balls as a bonus, a spare your next one.",
                                   "Nothing is timed: the ball waits for you." };
  for (int i = 0; i < 6; i++) {
    cw_prompt_text(font, L[i], -1, cw_v2(x, y), 38 * s, QUIET, CW_ALIGN_CENTER);
    y += (i == 2 ? 58 : 84) * s;
  }
}

static void render(void *u, double alpha) {
  (void)u, (void)alpha;
  if (G.built && view_ground_camera(G.camera)) {
    float b[10][4];
    int n = view_ground_bases(&G.sim, b, 10);
    memset(G.d_bases, 0, sizeof G.d_bases);
    for (int i = 0; i < n; i++) {
      cw_vec2 c = to_screen(b[i][0], b[i][1], b[i][2]), e = to_screen(b[i][0] + fabsf(b[i][3]), b[i][1], b[i][2]);
      G.d_bases[i * 3] = c.x, G.d_bases[i * 3 + 1] = c.y, G.d_bases[i * 3 + 2] = copysignf(fabsf(e.x - c.x), b[i][3]);
    }
  }
  if (G.sim_built) {
    static double last;
    double now = cw_time();
    view_sync(&G.sim, last > 0 ? (float)fmin(0.1, now - last) : 0.016f);
    last = now;
  }
  static int no_hud = -1; /* BOWLING_NO_HUD (the launcher art's key frames): the alley alone */
  if (no_hud < 0 && G.ticks > 2) no_hud = getenv("BOWLING_NO_HUD") != NULL || getenv("BOWLING_GROUND_CAM") != NULL;
  if (G.in_match && cw_shell_hud_shown() && no_hud != 1) {
    cw_r2d_begin(NULL);
    hud();
    cw_r2d_end();
  }
  cw_quality_auto_measure(cw_shell_screen_now() == CW_SHELL_PLAY);
  cw_shell_draw();
}

/* ── start up ───────────────────────────────────────────────────────── */

static bool warmup(void *u) {
  (void)u;
  static int steps;
  if (!G.built) {
    cw_node root = cw_tree_root(cw_scene_app_tree());
    G.camera = cw_node_get(root, "Main/Camera");
    if (!cw_node_valid(G.camera)) CW_FATAL("bowling: the scene has no Camera");
    view_init(cw_node_get(root, "Main"));
    view_camera(G.camera);
    cw_font_preload_range(font, 32, 126);
    G.built = true;
    return false;
  }
  cw_loading_set(++steps, 9, CW_LOAD_TEXTURES);
  return view_build_step();
}

static void init(void *u) {
  (void)u;
  cw_project_load_input();
  G.left = cw_action_find("aim_left"), G.right = cw_action_find("aim_right"), G.back = cw_action_find("pull_back"), G.ease = cw_action_find("pull_ease");
  G.thr = cw_action_find("throw");
  font = cw_font_load("fonts/AtkinsonBold.ttf", &(cw_font_desc){ .sdf_padding = 10 });
  cw_prompt_set_font(font);
  static const char *const TITLE_ITEMS[2] = { "How to play", NULL };
  cw_shell_init(&(cw_shell_desc){ .title = "BOWLING", .subtitle = "ten frames on a polished lane", .max_players = 1, .game_save_size = sizeof(save_data),
                                  .game_save_version = 1, .start = start, .quit = shell_quit, .sound = shell_sound,
                                  .pause_items = { PAUSE_ITEMS[0], PAUSE_ITEMS[1] }, .pause_item = pause_item, .prompts_setting = true,
                                  .title_items = { TITLE_ITEMS[0], TITLE_ITEMS[1] }, .draw_page = draw_page, .menu_update = menu_update,
                                  .font = font, .accent = (cw_color){ 0.95f, 0.72f, 0.36f, 1 } });
  if (getenv("BOWLING_QUALITY")) cw_quality_set((cw_quality)CW_CLAMP(atoi(getenv("BOWLING_QUALITY")), 0, CW_QUALITY_COUNT - 1), true);
  bw_sound_init();
  bw_sim_build(&G.sim);
  G.sim_built = true;
  G.trace = getenv("BOWLING_TRACE") != NULL;
  /* the hook checks' controls (never in play): BOWLING_HOOK=force020, the hook as a push alone; BOWLING_HOOK_ORIGINAL_LOW=1,
   * the original's hook at every power (its slower curves run into the far gutter) */
  G.sim.hook_control = getenv("BOWLING_HOOK") && !strcmp(getenv("BOWLING_HOOK"), "force020") ? BW_HOOK_PUSH_ONLY
                       : getenv("BOWLING_HOOK_ORIGINAL_LOW") ? BW_HOOK_ORIGINAL_LOW : BW_HOOK_PLAY;
  bw_game_new(&G.game);
  bw_shot_reset(&G.shot);
  G.state = ST_AIM;
  struct { const char *n; int32_t *p; int count; } F[] = {
    { "game.frame", &G.d_frame, 1 }, { "game.ball", &G.d_ball, 1 }, { "game.state", &G.d_state, 1 }, { "game.score", &G.d_score, 1 },
    { "game.nrolls", &G.d_nrolls, 1 }, { "game.rolls", G.d_rolls, BW_MAX_ROLLS }, { "game.frames", G.d_frames, 10 }, { "game.done", &G.d_done, 1 },
    { "game.standing", &G.d_standing, 1 }, { "game.throws", &G.d_throws, 1 }, { "game.pad_throws", &G.d_pad_throws, 1 },
    { "game.touch_throws", &G.d_touch_throws, 1 }, { "game.mouse_throws", &G.d_mouse_throws, 1 }, { "game.strikes", &G.d_strikes, 1 },
    { "game.spares", &G.d_spares, 1 }, { "game.gutters", &G.d_gutters, 1 }, { "game.games", &G.d_games, 1 }, { "game.balls", &G.d_balls, 1 },
    { "shot.power_x100", &G.d_power_x100, 1 }, { "shot.spin_x100", &G.d_spin_x100, 1 }, { "shot.aim_mrad", &G.d_aim_mrad, 1 },
    { "shot.meter_x100", &G.d_meter, 1 }, { "shot.power_set", &G.d_power_set, 1 }, { "sim.cycling", &G.d_cycling, 1 },
    { "fx.rumbles", &G.d_rumbles, 1 }, { "game.playing", &G.d_playing, 1 }, { "snd.count", G.d_snd, SND_COUNT },
  };
  for (int i = 0; i < (int)(sizeof F / sizeof F[0]); i++) cw_debug_field(F[i].n, F[i].p, CW_DBG_I32, F[i].count);
  cw_debug_f32("ball.x", &G.d_ball_x);
  cw_debug_f32("ball.y", &G.d_ball_y);
  cw_debug_f32("ball.z", &G.d_ball_z);
  cw_debug_i32("ground.n", &G.d_ground_n);
  cw_debug_i32("ground.worst_x1000", &G.d_ground_worst_x1000);
  cw_debug_field("ground.bases", G.d_bases, CW_DBG_F32, 30);
  cw_debug_field("ground.what", G.d_ground_what, CW_DBG_BYTES, sizeof G.d_ground_what);
  BOT.rng = 0x6b0a11u;
#if BOWLING_AUTOPILOT
  cw_set_raw_input_filter(bot_filter, NULL);
  cw_shell_start(1);
#else
  (void)bot_filter;
#endif
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = { .title = "Bowling", .width = 1920, .height = 1080, .debug = true, .init = init, .warmup = warmup, .fixed_update = fixed_update,
                             .render = render, .touch_pointer = false };
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("scenes/main.cwscene", &app);
}
