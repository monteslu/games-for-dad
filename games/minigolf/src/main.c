/* minigolf: 22 holes of putting on a garden course. No clock, no stroke limit, no way to lose; par is shown because it
 * is interesting, never as a threshold. Water costs a stroke and the putt is played again from where it was struck.
 * The putting physics is the original cart's (sim.c); the course is built in 3D from the same layouts (course.c).
 *
 *   pad    {aim_left|aim_right} turn the putter round the ball, {power_up} draws it back (more power), {power_down}
 *          eases it forward, {putt} putts (both face buttons, as in the original)
 *   touch / mouse   press anywhere, drag back the way a putter is drawn back, let go: the drag's length is the power
 *                   and its direction the line (measured from where the finger went down, never from the ball)
 *   minigolf_auto plays itself through the same controls: the pad, touch drags and mouse drags in turn. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/pick3d.h"
#include "cartwheel/pipeline.h"
#include "cartwheel/platform.h"
#include "cartwheel/project.h"
#include "cartwheel/prompt.h"
#include "cartwheel/quality.h"
#include "cartwheel/render2d.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "cartwheel/ui.h"
#include "course.h"
#include "fx.h"
#include "holes.h"
#include "sim_internal.h"
#include "sky.h"
#include "sound.h"
#include "textures.h"

#ifndef MINIGOLF_AUTOPILOT
#define MINIGOLF_AUTOPILOT 0
#endif

#define AIM_RATE 2.2f   /* radians a second the pad turns the putter */
#define PULL_RATE 320.0f /* px a second the pad draws it back */
#define DRAG_DEAD 8.0f  /* px of drag before it counts */
#define FOV 52.0f

enum { DEV_PAD, DEV_TOUCH, DEV_MOUSE };

static struct {
  golf_sim *sim;
  mg_textures tx;
  cw_node camera, course_node, sun, sky;
  bool in_match, built, want_round;
  cw_action aim_left, aim_right, power_up, power_down, putt;
  float aim, pull;
  int device;          /* who aims now */
  int drag_slot;       /* -1 none, 0 the mouse, 1+ a finger */
  float drag_x, drag_y;
  float swing;         /* the putter's swing after a putt (0 none) */
  float sink;          /* the ball's drop into the cup */
  float sink_dx, sink_dy;
  float prev_x, prev_y;
  char msg[48];
  float msg_t;
  float time;
  int last_player;
  /* debug fields */
  int32_t hole, strokes, total, state, holes_done, rounds_done, putts[3], waters, rail_hits, playing, ball_x, ball_y,
      ball_sx, ball_sy, cup_sx, cup_sy, aim_x1000, pull_i, fx_alive, fx_light_x100, test_hole, hud_overlaps, nudges;
  int32_t probe_px[14], probe_found;
  int32_t g_props, g_fixtures, g_missing, g_gap_um, g_worst_kind, g_worst_x, g_worst_y, g_hole;
} G;

static cw_font font;

static void new_hole_view(void);
static bool to_canvas(float x, float y, float h, float *sx, float *sy);

/* ── the camera: over the hole, leaning back so the rails show their faces (the original's framing) ── */

static void camera_place(void) {
  golf_frame f = golf_sim_frame(G.sim);
  float tanv = tanf(FOV * 0.5f * 3.14159265f / 180.0f);
  float need_w = (f.w * 0.52f) / (tanv * (1920.0f / 1080.0f)), need_h = (f.h * 0.70f) / tanv;
  float eye_h = fmaxf(need_w, need_h);
  t3_vec3 eye = mg_world(f.cx, f.cy + eye_h * 0.40f, eye_h), at = mg_world(f.cx, f.cy, 0);
  /* MINIGOLF_LOWCAM="ex,ey,eh,tx,ty,th" (cart px; development and the grounding look): a low camera across the hole */
  const char *lc = getenv("MINIGOLF_LOWCAM");
  float c6[6];
  if (lc && sscanf(lc, "%f,%f,%f,%f,%f,%f", &c6[0], &c6[1], &c6[2], &c6[3], &c6[4], &c6[5]) == 6)
    eye = mg_world(c6[0], c6[1], c6[2]), at = mg_world(c6[3], c6[4], c6[5]);
  cw_node3d_set_position(G.camera, eye);
  cw_node3d_look_at(G.camera, at, (t3_vec3){ 0, 1, 0 });
  cw_node_set(G.camera, "fov", cw_val_float(FOV));
  /* the sun's shadow covers what the camera sees of this hole and no more: its texels stay small */
  float ext = 0.5f * fmaxf(f.w * 1.4f, f.h * 1.8f) * MG_S;
  cw_node_set(G.sun, "shadow_extent", cw_val_float(ext));
}

/* the way to the sun (the sky aims the light: it shines down its -Z) */
static t3_vec3 to_sun(void) {
  t3_vec3 fwd = t3_vec3_apply_quat((t3_vec3){ 0, 0, -1 }, cw_node3d_quaternion(G.sun));
  return (t3_vec3){ -fwd.x, -fwd.y, -fwd.z };
}
/* the shadow camera stands up the sun's ray from the hole's middle, so its frustum is centred on the course */
static void sun_place(void) {
  golf_frame f = golf_sim_frame(G.sim);
  t3_vec3 s = to_sun(), c = mg_world(f.cx, f.cy, 0);
  cw_node3d_set_position(G.sun, (t3_vec3){ c.x + s.x * 6, c.y + s.y * 6, c.z + s.z * 6 });
}

/* MINIGOLF_PROBE="type,nth" (tests/minigolf-shadows.mjs): a low camera across one fixture's foot, and where its
 * shaded and lit sides meet the ground on the picture (debug field probe.px) */
static void probe_update(void) {
  const char *pe = getenv("MINIGOLF_PROBE");
  int type, nth;
  G.probe_found = 0;
  if (!pe || sscanf(pe, "%d,%d", &type, &nth) != 2) return;
  t3_vec3 s = to_sun();
  float sl = sqrtf(s.x * s.x + s.z * s.z), sx = s.x / sl, sz = s.z / sl;
  mg_probe p;
  if (!mg_course_probe(type, nth, sx, sz, &p)) return;
  /* the camera stands across the sun from the fixture, on the side toward the hole's middle (open course, not the
   * garden behind the plinth) */
  golf_frame fr = golf_sim_frame(G.sim);
  float px = -sz, pz = sx, gh = p.ground_h;
  if ((fr.cx - p.cx) * px + (fr.cy - p.cy) * pz < 0) {
    px = -px, pz = -pz;
    if (!mg_course_probe(type, nth, -sx, -sz, &p)) return; /* the front point then lies on the other side */
    float t;
    t = p.shade_x, p.shade_x = p.lit_x, p.lit_x = t;
    t = p.shade_y, p.shade_y = p.lit_y, p.lit_y = t;
  }
  float dfx = p.front_x - p.cx, dfz = p.front_y - p.cy, reach = sqrtf(dfx * dfx + dfz * dfz);
  /* a planter stands among the rails: its camera looks over them (60 px up it would stand in the rail between) */
  float lift = type == 2 ? 105.0f : 60.0f;
  t3_vec3 eye = mg_world(p.cx + px * (reach + 170), p.cy + pz * (reach + 170), gh + lift), at = mg_world(p.cx, p.cy, gh + 10);
  cw_node3d_set_position(G.camera, eye);
  cw_node3d_look_at(G.camera, at, (t3_vec3){ 0, 1, 0 });
  /* the camera-facing samples sit 8 px in from the front corner, on the face rather than its silhouette */
  float fx = p.front_x, fz = p.front_y, ix = p.cx - fx, iz = p.cy - fz, il = sqrtf(ix * ix + iz * iz);
  if (il > 1e-3f) fx += ix / il * fminf(8, il * 0.5f), fz += iz / il * fminf(8, il * 0.5f);
  float pts[7][3] = { { p.shade_x, p.shade_y, gh }, { p.shade_x - sx * 12, p.shade_y - sz * 12, gh }, { p.lit_x, p.lit_y, gh },
                      { p.lit_x + sx * 12, p.lit_y + sz * 12, gh }, { fx, fz, gh + 3 },
                      { fx, fz, gh + (p.top_h - gh) * 0.5f }, { fx + px * 14, fz + pz * 14, gh } };
  for (int i = 0; i < 7; i++) {
    float a, b;
    to_canvas(pts[i][0], pts[i][1], pts[i][2], &a, &b);
    G.probe_px[i * 2] = (int32_t)lroundf(a), G.probe_px[i * 2 + 1] = (int32_t)lroundf(b);
  }
  G.probe_found = 1;
}

static cw_rect canvas_rect(void) {
  cw_vec2 cs = cw_r2d_canvas_size();
  return (cw_rect){ 0, 0, cs.x > 0 ? cs.x : 1920, cs.y > 0 ? cs.y : 1080 };
}
static bool to_canvas(float x, float y, float h, float *sx, float *sy) {
  float depth;
  cw_vec2 p = cw_camera3d_world_to_screen(G.camera, canvas_rect(), mg_world(x, y, h), &depth);
  *sx = p.x, *sy = p.y;
  return depth > 0;
}
/* the cart point on the green under a canvas point */
static bool from_canvas(float sx, float sy, float *x, float *y) {
  cw_ray3d r = cw_camera3d_screen_ray(G.camera, canvas_rect(), (cw_vec2){ sx, sy });
  if (r.direction.y > -1e-5f) return false;
  float t = -r.origin.y / r.direction.y;
  *x = (r.origin.x + r.direction.x * t) / MG_S, *y = (r.origin.z + r.direction.z * t) / MG_S;
  return true;
}

/* ── the round ───────────────────────────────────────────────────── */

static void aim_at_cup(void) {
  float bx, by, cx, cy;
  golf_sim_ball(G.sim, &bx, &by, NULL, NULL);
  golf_sim_cup(G.sim, &cx, &cy);
  G.aim = atan2f(cy - by, cx - bx);
}

static void new_hole_view(void) {
  mg_course_build(golf_sim_hole(G.sim));
  mg_fx_reset();
  camera_place();
  G.pull = 0, G.swing = 0, G.sink = 0, G.drag_slot = -1;
  aim_at_cup();
  golf_sim_ball(G.sim, &G.prev_x, &G.prev_y, NULL, NULL);
}

static void begin_round(void) {
  golf_sim_restart(G.sim);
  new_hole_view();
  G.in_match = true;
  G.msg_t = 0;
}

static void start(int players, void *u) {
  (void)players, (void)u;
  int mine = cw_input_player_pad(0), seat = 1;
  for (int p = 0; p < CW_MAX_PADS && seat < 4; p++)
    if (p != mine) cw_input_assign(seat++, p, 0);
  if (G.built) begin_round();
  else G.want_round = G.in_match = true; /* the course is still being made: the round starts when it is */
}
static void shell_quit(void *u) {
  (void)u;
  G.in_match = false;
}
static void shell_sound(cw_shell_sound s, void *u) {
  (void)u;
  mg_sound_menu(s == CW_SHELL_SND_MOVE ? 0 : s == CW_SHELL_SND_BACK ? 2 : 1);
}
static const char *const PAUSE_ITEMS[2] = { "Start the round again", NULL };
static void pause_item(int index, void *u) {
  (void)u;
  if (index == 0 && G.in_match) begin_round();
}

static void set_msg(const char *s) {
  snprintf(G.msg, sizeof G.msg, "%s", s);
  G.msg_t = 2.2f;
}

static void rumble(float low, float high, int ms) { cw_input_rumble(G.last_player, low, high, ms); }

static void strike(int device) {
  if (!golf_sim_strike(G.sim, G.aim, G.pull)) {
    G.nudges++;
    return; /* a nudge is not a stroke */
  }
  float bx, by;
  golf_sim_ball(G.sim, &bx, &by, NULL, NULL);
  mg_fx_turf(bx, by, -cosf(G.aim), -sinf(G.aim), 0.9f);
  mg_sound_clack(0.55f, 0.95f + 0.12f * (float)(rand() % 100) / 100.0f);
  rumble(0.15f + 0.3f * G.pull / GOLF_MAX_PULL, 0.1f, 70);
  G.swing = 0.001f;
  G.putts[device]++;
  G.pull = 0;
}

/* ── the bot (minigolf_auto): it plans its putt on a second world, then plays it through the raw input ── */

#if MINIGOLF_AUTOPILOT
#define BG 10.0f
typedef struct bot_step { int frames, kind; float x0, y0, x1, y1; uint32_t buttons; } bot_step;
enum { B_WAIT, B_PAD, B_TOUCH_DRAG, B_MOUSE_DRAG };
static struct {
  golf_sim *plan;
  int plan_hole;
  float *dist; /* the walking distance to the cup over a 10 px grid, -1 where the ball cannot go */
  int gx, gy;
  float gx0, gy0;
  /* the candidates being tried */
  int cand, ncand, best_k, best_n;
  float best_score, base_aim;
  bot_step q[16];
  int n, i, f, strokes;
} BOT;

static const int PULLS[] = { 9, 17, 26, 36, 46, 56 }; /* frames of {power_up}: 48 to 300 px */
#define NPULL 6
#define NANG 57

static void bot_dist_field(void) {
  golf_frame f = golf_sim_frame(G.sim);
  BOT.gx0 = f.x0, BOT.gy0 = f.y0, BOT.gx = (int)(f.w / BG) + 1, BOT.gy = (int)(f.h / BG) + 1;
  free(BOT.dist);
  BOT.dist = malloc(sizeof(float) * (size_t)BOT.gx * (size_t)BOT.gy);
  int *queue = malloc(sizeof(int) * (size_t)BOT.gx * (size_t)BOT.gy);
  if (!BOT.dist || !queue) abort();
  for (int i = 0; i < BOT.gx * BOT.gy; i++) BOT.dist[i] = -2;
  for (int j = 0; j < BOT.gy; j++)
    for (int i = 0; i < BOT.gx; i++) {
      float x = BOT.gx0 + (float)i * BG, y = BOT.gy0 + (float)j * BG;
      bool open = mg_course_role_sd(GE_WALL, x, y) > GOLF_BALL_R + 1 && mg_course_water_sd(x, y) > GOLF_BALL_R;
      if (open) BOT.dist[j * BOT.gx + i] = -1;
    }
  float cx, cy;
  golf_sim_cup(G.sim, &cx, &cy);
  int ci = (int)lroundf((cx - BOT.gx0) / BG), cj = (int)lroundf((cy - BOT.gy0) / BG), qh = 0, qt = 0;
  if (ci >= 0 && cj >= 0 && ci < BOT.gx && cj < BOT.gy) BOT.dist[cj * BOT.gx + ci] = 0, queue[qt++] = cj * BOT.gx + ci;
  while (qh < qt) {
    int c = queue[qh++], i = c % BOT.gx, j = c / BOT.gx;
    for (int d = 0; d < 8; d++) {
      static const int DX[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, DY[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
      int ni = i + DX[d], nj = j + DY[d];
      if (ni < 0 || nj < 0 || ni >= BOT.gx || nj >= BOT.gy) continue;
      float *t = &BOT.dist[nj * BOT.gx + ni];
      if (*t != -1) continue;
      *t = BOT.dist[c] + (d < 4 ? 1.0f : 1.41421f);
      queue[qt++] = nj * BOT.gx + ni;
    }
  }
  free(queue);
}
static float bot_dist_at(float x, float y) {
  int i = (int)lroundf((x - BOT.gx0) / BG), j = (int)lroundf((y - BOT.gy0) / BG);
  float best = 1e6f;
  for (int dj = -2; dj <= 2; dj++)
    for (int di = -2; di <= 2; di++) {
      int a = i + di, b = j + dj;
      if (a < 0 || b < 0 || a >= BOT.gx || b >= BOT.gy) continue;
      float d = BOT.dist[b * BOT.gx + a];
      if (d >= 0) best = fminf(best, d + 0.5f * hypotf((float)di, (float)dj));
    }
  return best;
}

static float bot_try(int k, int n) {
  float bx, by;
  golf_sim_ball(G.sim, &bx, &by, NULL, NULL);
  golf_sim_test_place(BOT.plan, bx, by, golf_sim_spinner_angle(G.sim));
  float a = BOT.base_aim + (float)k * AIM_RATE / 60.0f, pull = (float)n * PULL_RATE / 60.0f;
  if (!golf_sim_strike(BOT.plan, a, pull)) return 1e9f;
  for (int t = 0; t < 1200; t++) {
    golf_events ev = golf_sim_tick(BOT.plan);
    if (ev.sunk) return -1e6f + (float)t;
    if (ev.water) return 5e5f;
    if (golf_sim_state(BOT.plan) != GS_ROLLING) break;
  }
  float x, y;
  golf_sim_ball(BOT.plan, &x, &y, NULL, NULL);
  return bot_dist_at(x, y);
}

static void bot_push(int kind, int frames, uint32_t buttons, float x0, float y0, float x1, float y1) {
  if (BOT.n < 16) BOT.q[BOT.n++] = (bot_step){ frames, kind, x0, y0, x1, y1, buttons };
}

static void bot_plan_step(void) {
  if (BOT.plan_hole != golf_sim_hole(G.sim)) {
    golf_sim_build(BOT.plan, golf_sim_hole(G.sim));
    BOT.plan_hole = golf_sim_hole(G.sim);
    bot_dist_field();
    BOT.cand = 0;
  }
  if (BOT.cand == 0) BOT.base_aim = G.aim, BOT.best_score = 1e18f, BOT.ncand = NANG * NPULL;
  for (int c = 0; c < 6 && BOT.cand < BOT.ncand; c++, BOT.cand++) {
    int ai = BOT.cand / NPULL, pi = BOT.cand % NPULL;
    int k = (ai - NANG / 2) * 3; /* every third step of the pad's aim, round the whole circle */
    float s = bot_try(k, PULLS[pi]) + 0.01f * (float)abs(k);
    if (s < BOT.best_score) BOT.best_score = s, BOT.best_k = k, BOT.best_n = PULLS[pi];
  }
  if (BOT.cand < BOT.ncand) return;
  BOT.cand = 0;
  BOT.n = BOT.i = BOT.f = 0;
  int method = BOT.strokes++ % 3;
  if (method == 0) { /* the pad: turn, draw back, putt */
    if (BOT.best_k) bot_push(B_PAD, abs(BOT.best_k), 1u << (BOT.best_k > 0 ? CW_PAD_RIGHT : CW_PAD_LEFT), 0, 0, 0, 0);
    bot_push(B_WAIT, 6, 0, 0, 0, 0, 0);
    bot_push(B_PAD, BOT.best_n, 1u << CW_PAD_DOWN, 0, 0, 0, 0);
    bot_push(B_WAIT, 10, 0, 0, 0, 0, 0);
    bot_push(B_PAD, 3, 1u << CW_PAD_SOUTH, 0, 0, 0, 0);
  } else { /* a drag, back from where the finger (or the mouse) goes down, as long as the pull */
    float a = BOT.base_aim + (float)BOT.best_k * AIM_RATE / 60.0f, pull = (float)BOT.best_n * PULL_RATE / 60.0f;
    float bx, by, s0x, s0y, s1x, s1y;
    golf_sim_ball(G.sim, &bx, &by, NULL, NULL);
    to_canvas(bx, by, 0, &s0x, &s0y);
    to_canvas(bx - cosf(a) * 100, by - sinf(a) * 100, 0, &s1x, &s1y);
    float dx = s1x - s0x, dy = s1y - s0y, l = hypotf(dx, dy);
    dx /= l, dy /= l;
    float ox = 960 - dx * 150, oy = 560 - dy * 150; /* start anywhere: the middle of the screen */
    bot_push(method == 1 ? B_TOUCH_DRAG : B_MOUSE_DRAG, 24, 0, ox, oy, ox + dx * pull, oy + dy * pull);
  }
  bot_push(B_WAIT, 20, 0, 0, 0, 0, 0);
}

static void bot_filter(cw_raw_input *in, uint64_t frame, void *u) {
  (void)frame, (void)u;
  in->touches[1].active = in->touches[1].tapped = false;
  in->mouse_buttons &= ~1u, in->mouse_pressed &= ~1u;
  if (!G.built || !G.in_match || cw_shell_screen_now() != CW_SHELL_PLAY) return;
  if (cw_debug_paused() && !cw_debug_steps_left()) return;
  if (getenv("MINIGOLF_BALL")) return; /* an art pose: the ball stays where it was put */
  golf_state st = golf_sim_state(G.sim);
  if (st == GS_DONE) { /* round over: putt to go again */
    static int wait;
    if (++wait > 90) in->pads[0].buttons |= 1u << CW_PAD_SOUTH, in->pads[0].pressed |= 1u << CW_PAD_SOUTH, wait = 0;
    return;
  }
  if (BOT.i >= BOT.n) {
    BOT.n = BOT.i = 0;
    if (st != GS_AIM || G.swing > 0) return;
    bot_plan_step();
    if (BOT.i >= BOT.n) return;
  }
  bot_step *s = &BOT.q[BOT.i];
  int w, h;
  cw_window_size(&w, &h);
  float sx = (float)w / 1920.0f, sy = (float)h / 1080.0f;
  float t = s->frames > 1 ? (float)BOT.f / (float)(s->frames - 1) : 1;
  switch (s->kind) {
  case B_PAD:
    in->pads[0].buttons |= s->buttons;
    if (BOT.f == 0) in->pads[0].pressed |= s->buttons;
    break;
  case B_TOUCH_DRAG:
    in->touches[1].active = BOT.f < s->frames - 1, in->touches[1].tapped = BOT.f == 0;
    in->touches[1].x = (s->x0 + (s->x1 - s->x0) * fminf(1, t * 1.3f)) * sx, in->touches[1].y = (s->y0 + (s->y1 - s->y0) * fminf(1, t * 1.3f)) * sy;
    break;
  case B_MOUSE_DRAG:
    in->mouse_present = true, in->mouse_from_touch = false;
    in->mouse_x = (s->x0 + (s->x1 - s->x0) * fminf(1, t * 1.3f)) * sx, in->mouse_y = (s->y0 + (s->y1 - s->y0) * fminf(1, t * 1.3f)) * sy;
    if (BOT.f < s->frames - 1) in->mouse_buttons |= 1;
    if (BOT.f == 0) in->mouse_pressed |= 1;
    break;
  default: break;
  }
  if (++BOT.f >= s->frames) BOT.f = 0, BOT.i++;
}
#endif

/* ── input ───────────────────────────────────────────────────────────── */

static bool held_any(cw_action a) {
  for (int p = 0; p < 4; p++)
    if (cw_action_pressed(p, a)) return G.last_player = p, true;
  return false;
}
static bool just_any(cw_action a) {
  for (int p = 0; p < 4; p++)
    if (cw_action_just_pressed(p, a)) return G.last_player = p, true;
  return false;
}

/* the pointers this tick: the mouse in slot 0, fingers after it (canvas px) */
typedef struct { bool down[1 + CW_MAX_TOUCHES], tap[1 + CW_MAX_TOUCHES]; float x[1 + CW_MAX_TOUCHES], y[1 + CW_MAX_TOUCHES]; } pointers;
static void read_pointers(pointers *p) {
  memset(p, 0, sizeof *p);
  const cw_raw_input *raw = cw_input_raw();
  if (!raw) return;
  int w, h;
  cw_window_size(&w, &h);
  float sx = 1920.0f / (float)(w > 0 ? w : 1920), sy = 1080.0f / (float)(h > 0 ? h : 1080);
  if (raw->mouse_present && !raw->mouse_from_touch)
    p->down[0] = raw->mouse_buttons & 1, p->tap[0] = raw->mouse_pressed & 1, p->x[0] = raw->mouse_x * sx, p->y[0] = raw->mouse_y * sy;
  for (int i = 0; i < CW_MAX_TOUCHES; i++)
    p->down[i + 1] = raw->touches[i].active, p->tap[i + 1] = raw->touches[i].tapped, p->x[i + 1] = raw->touches[i].x * sx,
              p->y[i + 1] = raw->touches[i].y * sy;
}

static void aim_input(void) {
  const float dt = 1.0f / 60.0f;
  bool l = held_any(G.aim_left), r = held_any(G.aim_right), up = held_any(G.power_up), dn = held_any(G.power_down);
  if (l || r || up || dn) G.device = DEV_PAD, G.drag_slot = -1;
  if (l) G.aim -= dt * AIM_RATE;
  if (r) G.aim += dt * AIM_RATE;
  if (up) G.pull = fminf(GOLF_MAX_PULL, G.pull + dt * PULL_RATE);
  if (dn) G.pull = fmaxf(0, G.pull - dt * PULL_RATE);
  if (just_any(G.putt)) {
    G.device = DEV_PAD;
    strike(DEV_PAD);
    return;
  }
  pointers p;
  read_pointers(&p);
  if (G.drag_slot < 0) {
    for (int i = 0; i <= CW_MAX_TOUCHES; i++)
      if (p.tap[i] && p.down[i]) {
        G.drag_slot = i, G.drag_x = p.x[i], G.drag_y = p.y[i];
        G.device = i == 0 ? DEV_MOUSE : DEV_TOUCH, G.pull = 0;
        break;
      }
    return;
  }
  int s = G.drag_slot;
  if (p.down[s]) {
    float dx = p.x[s] - G.drag_x, dy = p.y[s] - G.drag_y, d = hypotf(dx, dy);
    if (d > DRAG_DEAD) {
      float ax, ay, bx, by;
      /* the line is the drag's direction ON THE GREEN, reversed: drawn back, it putts forward */
      if (from_canvas(G.drag_x, G.drag_y, &ax, &ay) && from_canvas(p.x[s], p.y[s], &bx, &by)) G.aim = atan2f(ay - by, ax - bx);
      G.pull = fminf(GOLF_MAX_PULL, d);
    } else G.pull = 0;
  } else {
    G.drag_slot = -1;
    if (G.pull > 0) strike(G.device);
  }
}

/* ── the tick ────────────────────────────────────────────────────────── */

static void publish(void) {
  if (!G.built) return;
  G.playing = G.in_match && cw_shell_screen_now() == CW_SHELL_PLAY;
  G.hole = golf_sim_hole(G.sim), G.strokes = golf_sim_strokes(G.sim), G.total = golf_sim_total(G.sim), G.state = golf_sim_state(G.sim);
  float bx, by, cx, cy, sx, sy;
  golf_sim_ball(G.sim, &bx, &by, NULL, NULL);
  G.ball_x = (int32_t)lroundf(bx), G.ball_y = (int32_t)lroundf(by);
  if (to_canvas(bx, by, GOLF_BALL_R, &sx, &sy)) G.ball_sx = (int32_t)lroundf(sx), G.ball_sy = (int32_t)lroundf(sy);
  golf_sim_cup(G.sim, &cx, &cy);
  if (to_canvas(cx, cy, 0, &sx, &sy)) G.cup_sx = (int32_t)lroundf(sx), G.cup_sy = (int32_t)lroundf(sy);
  G.aim_x1000 = (int32_t)lroundf(G.aim * 1000), G.pull_i = (int32_t)lroundf(G.pull);
  G.fx_alive = mg_fx_alive(), G.fx_light_x100 = (int32_t)lroundf(mg_fx_light() * 100);
  const mg_grounding *gr = mg_course_grounding();
  G.g_props = gr->props, G.g_fixtures = gr->fixtures, G.g_missing = gr->missing, G.g_gap_um = (int32_t)lroundf(gr->max_gap_mm * 1000), G.g_worst_kind = gr->worst_kind;
  G.g_worst_x = (int32_t)lroundf(gr->worst_x), G.g_worst_y = (int32_t)lroundf(gr->worst_y), G.g_hole = golf_sim_hole(G.sim);
}

static void fixed_update(void *u, double dt) {
  (void)u, (void)dt;
  if (!G.built) return;
  if (!cw_shell_update()) {
    publish();
    return;
  }
  const float step = 1.0f / 60.0f;
  G.time += step;
  /* the art script's switches (read once the environment has arrived): MINIGOLF_HOLE=n starts on hole n */
  static bool env_read;
  if (!env_read && G.time > 0.1f) {
    env_read = true;
    const char *h = getenv("MINIGOLF_HOLE");
    if (h) G.test_hole = atoi(h);
  }
  /* the test hook: a debug write of test.hole jumps to that hole (no control reaches it) */
  if (G.test_hole > 0 && G.test_hole <= GOLF_HOLES && G.test_hole != golf_sim_hole(G.sim)) {
    golf_sim_build(G.sim, G.test_hole);
    new_hole_view();
  }
  G.test_hole = 0;
  /* MINIGOLF_BALL="x,y" (the art script's hero shots): the ball put down at rest there once the hole is up, the
   * putter and guide hidden, the bot idle */
  const char *bp = getenv("MINIGOLF_BALL");
  float bxy[2];
  if (bp && G.built && G.in_match && sscanf(bp, "%f,%f", &bxy[0], &bxy[1]) == 2)
    golf_sim_test_place(G.sim, bxy[0], bxy[1], golf_sim_spinner_angle(G.sim)); /* every frame: it stays put */
  if (!G.in_match) {
    mg_fx_update(step);
    publish();
    return;
  }
  golf_state st = golf_sim_state(G.sim);
  if (st == GS_AIM && G.swing == 0) aim_input();
  else if (st == GS_DONE) {
    pointers p;
    read_pointers(&p);
    bool tap = false;
    for (int i = 0; i <= CW_MAX_TOUCHES; i++) tap |= p.tap[i];
    if (just_any(G.putt) || tap) {
      G.rounds_done++;
      begin_round();
    }
  } else G.drag_slot = -1;
  float bx, by;
  golf_sim_ball(G.sim, &bx, &by, NULL, NULL);
  golf_events ev = golf_sim_tick(G.sim);
  if (ev.rail_hit > 0) {
    float vx, vy;
    golf_sim_ball_velocity(G.sim, &vx, &vy);
    mg_sound_clack(0.25f + ev.rail_hit * 0.6f, 0.9f + 0.25f * (float)(rand() % 100) / 100.0f);
    mg_fx_turf(ev.hit_x, ev.hit_y, -vx, -vy, 0.4f + ev.rail_hit);
    rumble(0.1f + 0.4f * ev.rail_hit, 0.2f * ev.rail_hit, 60);
    G.rail_hits++;
  }
  if (ev.water) {
    float sd = mg_course_water_sd(ev.hit_x, ev.hit_y);
    (void)sd;
    mg_fx_splash(ev.hit_x, ev.hit_y, -9.0f);
    mg_sound_clack(0.3f, 0.7f);
    rumble(0.35f, 0.1f, 140);
    set_msg("Water. Take a stroke.");
    G.waters++;
    G.pull = 0;
  }
  if (ev.sunk) {
    float cx, cy;
    golf_sim_cup(G.sim, &cx, &cy);
    float dx = cx - bx, dy = cy - by, l = hypotf(dx, dy);
    G.sink_dx = l > 1e-3f ? dx / l : 1, G.sink_dy = l > 1e-3f ? dy / l : 0;
    G.sink = 0.001f;
    int strokes = golf_sim_strokes(G.sim), d = strokes - golf_par[golf_sim_hole(G.sim) - 1];
    mg_sound_hole();
    mg_fx_celebrate(cx, cy, strokes == 1 || d <= -1);
    char b[24];
    if (strokes == 1) snprintf(b, sizeof b, "Hole in one!");
    else if (d < 0) snprintf(b, sizeof b, "%d under par", -d);
    else if (d == 0) snprintf(b, sizeof b, "Par");
    else snprintf(b, sizeof b, "+%d", d);
    mg_fx_popup(cx, cy, b);
    if (strokes > 7) mg_sound_laugh();
    rumble(0.5f, 0.3f, 220);
    G.holes_done++;
  }
  if (ev.next_hole) new_hole_view();
  if (G.swing > 0) {
    G.swing += step / 0.12f;
    if (G.swing > 1.7f) G.swing = 0;
  }
  if (G.sink > 0) G.sink = fminf(1, G.sink + step / 0.35f);
  if (G.msg_t > 0) G.msg_t -= step;
  mg_fx_update(step);
  publish();
}

/* ── the frame ───────────────────────────────────────────────────────── */

static void pose(void) {
  mg_course_pose p;
  memset(&p, 0, sizeof p);
  golf_sim_ball(G.sim, &p.ball_x, &p.ball_y, &p.ball_h, p.ball_q);
  p.spinner_angle = golf_sim_spinner_angle(G.sim);
  p.time = G.time;
  golf_state st = golf_sim_state(G.sim);
  p.aim_on = G.in_match && st == GS_AIM && G.swing == 0 && cw_shell_screen_now() == CW_SHELL_PLAY && !getenv("MINIGOLF_BALL");
  p.aim_angle = G.aim, p.aim_pull = G.pull;
  p.swing = G.swing;
  p.sink = (st == GS_SUNK || st == GS_DONE) ? fmaxf(G.sink, 0.001f) : 0;
  p.sink_dx = G.sink_dx, p.sink_dy = G.sink_dy;
  mg_course_pose_set(&p);
}

/* ── the HUD ─────────────────────────────────────────────────────────── */

static struct { cw_rect r[16]; int n; } LAY;
static void lay(cw_rect r) {
  if (LAY.n < 16) LAY.r[LAY.n++] = r;
}
static void lay_check(void) {
  int n = 0;
  for (int i = 0; i < LAY.n; i++)
    for (int j = i + 1; j < LAY.n; j++) {
      const cw_rect *a = &LAY.r[i], *b = &LAY.r[j];
      if (a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h) n++;
    }
  if (n > G.hud_overlaps) G.hud_overlaps = n;
  LAY.n = 0;
}

static cw_text_style style(float size, cw_color c) {
  return (cw_text_style){ .size = size, .color = c, .letter_spacing = size * 0.02f, .outline_width = size * 0.06f,
                          .outline_color = { 0.02f, 0.03f, 0.02f, 0.85f * c.a }, .shadow_color = { 0, 0, 0, 0.55f * c.a },
                          .shadow_offset = { 0, size * 0.05f }, .shadow_softness = size * 0.1f };
}
static float text_w(const char *s, float size) {
  cw_text_style st = style(size, (cw_color){ 1, 1, 1, 1 });
  return cw_font_measure(font, s, &st).width;
}
static void text(const char *s, float x, float y, float size, cw_color c, cw_text_align al) {
  cw_text_style st = style(size, c);
  float w = cw_font_measure(font, s, &st).width;
  if (al == CW_ALIGN_CENTER) x -= w * 0.5f;
  else if (al == CW_ALIGN_RIGHT) x -= w;
  cw_r2d_text(font, s, cw_v2(x, y), &st);
}
/* a dark glass plate the text sits on (the contrast holds over any part of the garden) */
static void plate(float x, float y, float w, float h, float a) {
  cw_r2d_round_rect(cw_rect_make(x, y, w, h), 18, 6, (cw_color){ 0.02f, 0.05f, 0.03f, 0.62f * a });
  cw_r2d_round_rect_lines(cw_rect_make(x, y, w, h), 18, 2, 6, (cw_color){ 0.95f, 0.88f, 0.62f, 0.35f * a });
  lay(cw_rect_make(x, y, w, h));
}

static const cw_color WHITE = { 0.98f, 0.97f, 0.93f, 1 }, QUIET = { 0.80f, 0.86f, 0.76f, 1 }, GOLD = { 1.0f, 0.86f, 0.45f, 1 };

static void hud(void) {
  char b[64];
  int hole = golf_sim_hole(G.sim), par = golf_par[hole - 1], total = golf_sim_total(G.sim);
  golf_state st = golf_sim_state(G.sim);
  /* the hole, top centre */
  snprintf(b, sizeof b, "HOLE %d of %d   PAR %d", hole, GOLF_HOLES, par);
  float w = text_w(b, 46) + 64;
  plate(960 - w * 0.5f, 14, w, 72, 1);
  text(b, 960, 22, 46, WHITE, CW_ALIGN_CENTER);
  /* strokes, bottom left; the round against par, bottom right */
  snprintf(b, sizeof b, "STROKES  %d", golf_sim_strokes(G.sim));
  w = text_w(b, 60) + 60;
  plate(24, 980, w, 84, 1);
  text(b, 54, 986, 60, WHITE, CW_ALIGN_LEFT);
  if (total == 0) snprintf(b, sizeof b, "ROUND  EVEN");
  else snprintf(b, sizeof b, "ROUND  %s%d", total > 0 ? "+" : "", total);
  w = text_w(b, 48) + 56;
  plate(1896 - w, 988, w, 76, 1);
  text(b, 1896 - 28, 997, 48, total < 0 ? GOLD : WHITE, CW_ALIGN_RIGHT);
  /* how to putt, until the first putt of the round's first hole; the power while drawing back */
  cw_prompt_device dev = cw_prompt_device_of(G.last_player);
  if (st == GS_AIM && G.pull > 0) {
    float k = G.pull / GOLF_MAX_PULL;
    plate(700, 984, 520, 80, 1);
    text("POWER", 740, 997, 40, QUIET, CW_ALIGN_LEFT);
    cw_r2d_round_rect(cw_rect_make(900, 1004, 290, 40), 12, 4, (cw_color){ 0.1f, 0.14f, 0.1f, 0.9f });
    cw_r2d_round_rect(cw_rect_make(902, 1006, 286 * k, 36), 11, 4, (cw_color){ 0.95f, 0.85f - 0.55f * k, 0.35f - 0.25f * k, 1 });
  } else if (st == GS_AIM && golf_sim_strokes(G.sim) == 0 && hole == 1 && G.swing == 0 && cw_shell_prompts_shown()) { /* Settings > Show controls */
    const char *s = (dev == CW_PROMPT_TOUCH || dev == CW_PROMPT_MOUSE) ? "Drag back from anywhere, let go to putt"
                                                                         : "{aim_left|aim_right} aim   {power_up|power_down} power   {putt} putt";
    cw_vec2 sz = cw_prompt_text_size(font, s, -1, 38);
    plate(960 - sz.x * 0.5f - 30, 900, sz.x + 60, 66, 1);
    cw_prompt_text(font, s, -1, cw_v2(960, 909), 38, WHITE, CW_ALIGN_CENTER);
  }
  lay_check();
  /* the message (water), centre */
  if (G.msg_t > 0) {
    float a = fminf(1, G.msg_t * 2);
    w = text_w(G.msg, 72) + 80;
    plate(960 - w * 0.5f, 470, w, 110, a);
    text(G.msg, 960, 480, 72, (cw_color){ 1, 1, 1, a }, CW_ALIGN_CENTER);
  }
  /* the score words, rising from the cup */
  const mg_pop *pops;
  int np = mg_fx_pops(&pops);
  for (int i = 0; i < np; i++) {
    float sx, sy;
    if (!to_canvas(pops[i].x, pops[i].y, pops[i].h, &sx, &sy)) continue;
    float t = pops[i].t, a = t < 0.25f ? t / 0.25f : t > 1.6f ? fmaxf(0, 1 - (t - 1.6f) / 0.6f) : 1;
    float size = 84 * (0.85f + 0.15f * fminf(1, t * 4));
    text(pops[i].text, sx, sy - 150 - 60 * t, size, (cw_color){ GOLD.r, GOLD.g, GOLD.b, a }, CW_ALIGN_CENTER);
  }
  if (st == GS_DONE) {
    plate(560, 360, 800, 330, 1);
    text("ROUND COMPLETE", 960, 390, 84, GOLD, CW_ALIGN_CENTER);
    if (total == 0) snprintf(b, sizeof b, "Even par for 22 holes");
    else snprintf(b, sizeof b, "%s%d for 22 holes", total > 0 ? "+" : "", total);
    text(b, 960, 500, 56, WHITE, CW_ALIGN_CENTER);
    if (dev == CW_PROMPT_TOUCH || dev == CW_PROMPT_MOUSE) text("Tap to play again", 960, 590, 48, QUIET, CW_ALIGN_CENTER);
    else cw_prompt_text(font, "{putt}  play again", -1, cw_v2(960, 590), 48, QUIET, CW_ALIGN_CENTER);
  }
}

static void render(void *u, double alpha) {
  (void)u, (void)alpha;
  if (G.built) pose(), sun_place(), probe_update(), mg_sky_update(cw_scene_app_tree(), G.sky, cw_node3d_position(G.camera));
  if (G.in_match && cw_shell_hud_shown() && !getenv("MINIGOLF_NO_HUD")) {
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
  mg_textures_build(&G.tx);
  t3_object *root = t3_group_new();
  cw_node3d_set_object(G.course_node, root);
  mg_course_init(root, &G.tx);
  mg_sky_init(root);
  mg_fx_init(root);
  t3_release(root);
  golf_sim_build(G.sim, 1);
  new_hole_view();
  cw_font_preload_range(font, 32, 126);
  G.built = true;
  if (G.want_round) begin_round();
  return true;
}

static void init(void *u) {
  (void)u;
  cw_project_load_input();
  G.aim_left = cw_action_find("aim_left"), G.aim_right = cw_action_find("aim_right");
  G.power_up = cw_action_find("power_up"), G.power_down = cw_action_find("power_down"), G.putt = cw_action_find("putt");
  font = cw_font_load("fonts/AtkinsonBold.ttf", &(cw_font_desc){ .sdf_padding = 10 });
  cw_prompt_set_font(font);
  cw_shell_init(&(cw_shell_desc){ .title = "MINIGOLF", .subtitle = "22 holes in a garden", .max_players = 1, .start = start,
                                  .quit = shell_quit, .sound = shell_sound, .pause_items = { PAUSE_ITEMS[0], PAUSE_ITEMS[1] },
                                  .pause_item = pause_item, .prompts_setting = true, .font = font, .accent = (cw_color){ 1.0f, 0.86f, 0.45f, 1 } });
  mg_sound_init();
  cw_node root = cw_tree_root(cw_scene_app_tree());
  G.camera = cw_node_get(root, "Garden/Camera");
  G.course_node = cw_node_get(root, "Garden/Course");
  G.sun = cw_node_get(root, "Garden/Sun");
  G.sky = cw_node_get(root, "Garden/Sky");
  if (CW_HANDLE_IS_NULL(G.sky)) CW_FATAL("minigolf: scenes/main.cwscene lacks Garden/Sky");
  if (CW_HANDLE_IS_NULL(G.sun)) CW_FATAL("minigolf: scenes/main.cwscene lacks Garden/Sun");
  if (CW_HANDLE_IS_NULL(G.camera) || CW_HANDLE_IS_NULL(G.course_node)) CW_FATAL("minigolf: scenes/main.cwscene lacks Garden/Camera or Garden/Course");
  G.sim = golf_sim_new();
  G.drag_slot = -1;
  static const char *names[] = { "game.hole", "game.strokes", "game.total", "game.state", "game.holes_done", "game.rounds_done", "game.putts_pad",
                                 "game.putts_touch", "game.putts_mouse", "game.waters", "game.rail_hits", "game.playing", "game.ball_x",
                                 "game.ball_y", "game.ball_sx", "game.ball_sy", "game.cup_sx", "game.cup_sy", "game.aim_x1000", "game.pull",
                                 "fx.alive", "fx.light_x100", "test.hole", "hud.overlaps", "game.nudges", "ground.props", "ground.fixtures", "ground.missing",
                                 "ground.max_gap_um", "ground.worst_kind", "ground.worst_x", "ground.worst_y", "ground.hole" };
  int32_t *ptrs[] = { &G.hole, &G.strokes, &G.total, &G.state, &G.holes_done, &G.rounds_done, &G.putts[DEV_PAD], &G.putts[DEV_TOUCH],
                      &G.putts[DEV_MOUSE], &G.waters, &G.rail_hits, &G.playing, &G.ball_x, &G.ball_y, &G.ball_sx, &G.ball_sy, &G.cup_sx,
                      &G.cup_sy, &G.aim_x1000, &G.pull_i, &G.fx_alive, &G.fx_light_x100, &G.test_hole, &G.hud_overlaps, &G.nudges,
                      &G.g_props, &G.g_fixtures, &G.g_missing, &G.g_gap_um, &G.g_worst_kind, &G.g_worst_x, &G.g_worst_y, &G.g_hole };
  for (int i = 0; i < (int)(sizeof names / sizeof names[0]); i++) cw_debug_i32(names[i], ptrs[i]);
  cw_debug_field("probe.px", G.probe_px, CW_DBG_I32, 14);
  cw_debug_i32("probe.found", &G.probe_found);
#if MINIGOLF_AUTOPILOT
  BOT.plan = golf_sim_new();
  cw_set_raw_input_filter(bot_filter, NULL);
  cw_shell_start(1);
#endif
}

cw_app_desc cw_main(int argc, char **argv) {
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = { .title = "Minigolf", .width = 1920, .height = 1080, .debug = true, .init = init, .warmup = warmup,
                             .fixed_update = fixed_update, .render = render, .touch_pointer = false };
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("scenes/main.cwscene", &app);
}
