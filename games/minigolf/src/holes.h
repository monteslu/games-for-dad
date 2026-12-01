/* holes.h: the 22 hole layouts (holes_data.c, generated) and the physics of a putt (sim.c).
 *
 * Units are the original cart's pixels: x right, y DOWN the screen, on a 1500x1000 course offset to (210, 40).
 * The 3D world maps them as world_x = px, world_z = py, world_y = height above the green, all in cart pixels;
 * the renderer scales by 1/GOLF_U to metres-ish scene units. Physics runs in metres through PPM, exactly as the
 * original's Box3D binding did, so every tuning number below is the original's. */
#ifndef MINIGOLF_HOLES_H
#define MINIGOLF_HOLES_H

#include <stdbool.h>
#include <stdint.h>

#define GOLF_HOLES 22

typedef enum { GE_WALL, GE_TEE, GE_CUP, GE_WATER, GE_SAND, GE_PUSH, GE_SPINNER, GE_SENSOR } golf_role;
typedef enum { GK_RECT, GK_CIRCLE, GK_POLY } golf_kind;

typedef struct {
  uint8_t role, kind;
  float x, y, hw, hh, r;
  int p0, pn; /* polygon points: golf_points[2 * p0 ...], relative to (x, y) */
  float impulse, impulse_angle, restitution;
} golf_entity;

typedef struct { int first, count; } golf_hole_def;

extern const float golf_points[];
extern const golf_entity golf_entities[];
extern const golf_hole_def golf_holes[GOLF_HOLES];
extern const int golf_entity_count;
extern const int golf_par[GOLF_HOLES];

/* ── the original's tuning (main.lua / course.lua), unchanged ── */
#define GOLF_U 120.0f          /* cart px per scene unit (render only) */
#define GOLF_BALL_R 11.5f
#define GOLF_WALL_H 52.0f      /* rail height */
#define GOLF_FLOOR_T 46.0f     /* the green slab's thickness */
#define GOLF_CUP_R (GOLF_BALL_R * 2.2f)
#define GOLF_MAX_PULL 300.0f   /* px of pull at full power */
#define GOLF_MAX_SPEED 1500.0f /* px/s at full power */

typedef enum { GS_AIM, GS_ROLLING, GS_SUNK, GS_DONE } golf_state;

/* what happened during one tick, for sound, rumble and effects */
typedef struct {
  bool struck, water, sunk, next_hole;
  float rail_hit;     /* 0..1 strength of a rail hit this tick, 0 for none */
  float hit_x, hit_y; /* where */
} golf_events;

/* the frame the hole's art and camera are built around (course.lua M.build) */
typedef struct { float x0, y0, w, h, cx, cy; } golf_frame;

typedef struct golf_sim golf_sim;

golf_sim *golf_sim_new(void);
void golf_sim_free(golf_sim *g);
/* build hole n (1-based): a fresh world, the ball on the tee, strokes 0 */
void golf_sim_build(golf_sim *g, int hole);
/* a putt at `angle` (radians, cart pixel space: 0 = +x, pi/2 = +y down the screen) with `pull` px of pull;
 * returns false (no stroke) for a nudge under the original's threshold */
bool golf_sim_strike(golf_sim *g, float angle, float pull);
/* one 1/60 s tick: physics, hazards, the cup, settling, the sunk pause */
golf_events golf_sim_tick(golf_sim *g);

int golf_sim_hole(const golf_sim *g);
golf_state golf_sim_state(const golf_sim *g);
int golf_sim_strokes(const golf_sim *g);
int golf_sim_total(const golf_sim *g); /* strokes against par over the holes finished */
float golf_sim_sunk_timer(const golf_sim *g);
void golf_sim_restart(golf_sim *g); /* round over: back to hole 1, total 0 */
/* ball centre in cart px (x, y on the course; h = height above the green) and its orientation quaternion */
void golf_sim_ball(const golf_sim *g, float *x, float *y, float *h, float q[4]);
void golf_sim_ball_velocity(const golf_sim *g, float *vx, float *vy);
void golf_sim_tee(const golf_sim *g, float *x, float *y);
void golf_sim_cup(const golf_sim *g, float *x, float *y);
golf_frame golf_sim_frame(const golf_sim *g);
/* the spinner's angle (hole 13's rotating bar), radians about +y */
float golf_sim_spinner_angle(const golf_sim *g);

#endif
