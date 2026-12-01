/* course.h: one hole as 3D: the carpet green on its stone plinth, the timber rails, the stone beds and planters with
 * their plants, the brass pegs, ponds, sand, the push zones, the spinning gate, the cup and its flag, the ball and the
 * putter. Built from the same layout the physics uses (holes_data.c through sim.c), so what is drawn is what the ball
 * meets. */
#ifndef MINIGOLF_COURSE_H
#define MINIGOLF_COURSE_H

#include "holes.h"
#include "textures.h"
#include "three.h"

/* metres per cart pixel: the ball's 11.5 px is a real golf ball's 21.3 mm radius */
#define MG_S (0.02135f / GOLF_BALL_R)
#define MG_CUP_DEPTH 56.0f /* px: a cup about 10 cm deep */

void mg_course_init(t3_object *root, const mg_textures *tx);
/* tear down the last hole's meshes and build hole n's */
void mg_course_build(int hole);
/* where cart pixel (px, py) at height h (px) is in the world */
static inline t3_vec3 mg_world(float px, float py, float h) { return (t3_vec3){ px * MG_S, h * MG_S, py * MG_S }; }
/* the frame of the hole being shown (golf_hole_frame) */
golf_frame mg_course_frame(void);
/* the signed distance (px) from cart point (x, y) to the nearest pond of the hole being shown (negative inside) */
float mg_course_water_sd(float x, float y);
/* the same for any role (GE_WALL, GE_SAND, ...) */
float mg_course_role_sd(int role, float x, float y);

/* the grounding check of the hole being shown (course.c): every placed prop (box balls, groundcover, flower
 * clumps, lily pads, grass tufts, the tee mat) measured from its instance as it draws: its geometry's bottom after
 * scale against the highest surface drawn under its axis */
typedef struct {
  int props, missing;       /* props measured; props with no surface under them at all */
  int fixtures;             /* of them, fixtures (walls, beds, planters, pegs, the gate, the plinth, kerbs) */
  float max_gap_mm;         /* the largest |bottom - surface| in millimetres */
  int worst_kind;           /* course.c's plant kind, -1 the tee mat, 100 + a fixture type: the worst prop */
  float worst_x, worst_y;   /* where it is (cart px) */
} mg_grounding;
const mg_grounding *mg_course_grounding(void);
/* the shadow check (tests/minigolf-shadows.mjs): the nth fixture of a type (course.c FX_*: 0 sleeper, 1 stone bed,
 * 2 stone planter, 3 brass peg, 4 the gate), its middle, the point of its foot furthest from the sun (horizontal sun
 * direction sx, sz) and the point nearest it, the point furthest across the sun (toward (-sz, sx)), in cart px, the surface height under it and its top */
typedef struct { float cx, cy, shade_x, shade_y, lit_x, lit_y, front_x, front_y, ground_h, top_h; } mg_probe;
bool mg_course_probe(int type, int nth, float sx, float sz, mg_probe *out);
const char *mg_course_prop_name(int kind);

typedef struct {
  float ball_x, ball_y, ball_h; /* cart px */
  float ball_q[4];              /* the solver's orientation (x, y, z, w) */
  float spinner_angle;
  float time;                   /* seconds, for the flag and the water */
  bool aim_on;                  /* the putter and the guide show */
  float aim_angle, aim_pull;    /* radians (cart space), px of pull */
  float swing;                  /* 0 = at address, 1 = the putter met the ball; above 1 the follow-through fades it */
  float sink;                   /* 0 = not in the cup; 0..1 the ball dropping to the cup's floor */
  float sink_dx, sink_dy;       /* the direction it came in from (unit, cart space) */
} mg_course_pose;
void mg_course_pose_set(const mg_course_pose *p);

#endif
