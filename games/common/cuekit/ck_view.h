/* The cue games' shared 3D pieces, built in code at load on cartwheel and three.c:
 *
 *   helpers   a texture from painted pixels, a mesh under a node, standard and physical materials, a prism (a profile
 *             run along x: cushions, rail caps), a turned profile (legs, cups)
 *   the hall  the floor boards, a rug under the table, the walls with their wainscot and a cue rack, all lit by the
 *             scene's lamps; and the room's light as the scene's environment (a small emissive model of the hall,
 *             prefiltered once: what the lacquered balls and rails reflect)
 *   the cue   a real two-piece cue (leather tip, ferrule, maple shaft, joint, ebony forearm, wrap, butt): its shaft's
 *             finish fades from bare maple to red as it is drawn back, the original's second channel for the power
 *   mapping   world points to the canvas and canvas points onto a horizontal plane (the cloth), through the camera
 *
 * World units are metres, y up. */
#ifndef CK_VIEW_H
#define CK_VIEW_H

#include <stdbool.h>
#include <stdint.h>

#include "cartwheel/math.h"
#include "cartwheel/scene.h"

/* ── helpers ── */
/* a texture from malloc'd RGBA8 pixels (freed here); srgb for colour maps, false for data (normal maps) */
t3_texture *ck_tex(uint8_t *px, int w, int h, bool srgb, bool repeat, float rep_u, float rep_v);
/* a node holding one mesh (the geometry and material references pass to the mesh) */
cw_node ck_piece(cw_node parent, const char *name, t3_geometry *g, t3_material *m, bool cast, bool receive);
t3_material *ck_std(float r, float g, float b, float rough, float metal);
/* a physical material with a clear coat (coat 0: none) */
t3_material *ck_coat(float r, float g, float b, float rough, float coat, float coat_rough);
/* sRGB 0..255 to linear */
float ck_lin(float srgb255);
/* a prism: the closed profile (pts[i] = {z, y}, counter-clockwise seen from +x) run from x0 to x1; uv: u along x at
 * u_per_m, v along the profile at the same scale. Capped at both ends. */
t3_geometry *ck_prism(const float (*pts)[2], int n, float x0, float x1, float u_per_m);
/* a flat surface facing +y at height y over [x0,x1] x [z0,z1] in cells of `cell`, with round holes (centres hx/hz,
 * radius hr: the grid's points inside a hole move out onto its edge) and, when inner_x > 0, the rectangle
 * |x| < inner_x, |z| < inner_z left out (a frame). uv: planar, u = x * uv_per_m, v = z * uv_per_m. */
t3_geometry *ck_holed_plane(float x0, float x1, float z0, float z1, float y, float cell, const float *hx, const float *hz, int nholes, float hr,
                            float inner_x, float inner_z, float uv_per_m);
/* a turned profile (pts[i] = {r, y}, from the bottom up) round y */
t3_geometry *ck_lathe(const float (*pts)[2], int n, int segs);
/* the rotation taking +y to the unit vector v */
t3_quat ck_quat_y_to(t3_vec3 v);

/* ── the hall ── */
typedef struct ck_room_desc {
  float cloth_y;            /* the cloth's top */
  float floor_y;            /* the floor */
  float table_hx, table_hz; /* half extents of the table's outer rail (x long) */
  float lamp_y;             /* the lamp shades' height over the floor */
  float lamp_x[3];          /* the shades along x (the env model's bright spots) */
  int lamps;
  float cloth_rgb[3];       /* the cloth's colour (its bounce in the environment) */
  float rug_field[3], rug_border[3];
  float wall_rgb[3];
  float room_hx, room_hz;   /* the walls' half extents */
} ck_room_desc;
void ck_room_build(cw_node root, const ck_room_desc *d);
/* The environment: registers a pass that prefilters the emissive model of the hall once (on the first frame the
 * renderer exists) and makes it the scene's environment. */
void ck_env_init(cw_tree *tree, const ck_room_desc *d);
/* true once the environment is in place */
bool ck_env_ready(void);
/* turn a material's view of the environment so the lamp's reflection sits where the lamp really is from `at` (the
 * environment is prefiltered once, from over the cloth's middle, with the lamp straight up): the soft reflection of
 * the shade and the lamp's own sharp highlight then fall in one place on a ball anywhere on the table */
void ck_env_aim(t3_material *m, t3_vec3 at, t3_vec3 lamp);

/* ── the cue ── */
typedef struct ck_cue {
  cw_node node;
  t3_material *shaft;      /* its colour is the power */
  cw_node butt;            /* its rubber bumper (what it stands on in a rack) */
  t3_geometry *butt_geo;
  float len, scale;
} ck_cue;
/* a cue scaled by `scale` (1: a real 58-inch cue for 57 mm balls) */
void ck_cue_build(ck_cue *c, cw_node parent, float scale);
/* the tip at `tip`, the cue running back from it along -dir (dir: the shot's direction on the cloth, unit) and raised
 * by `elev` radians at the butt; power 0..1 tints the shaft (ck_stick_color); hidden when !show */
void ck_cue_pose(ck_cue *c, t3_vec3 tip, float dir_x, float dir_z, float elev, float power, bool show);

/* ── mapping ── */
/* a world point to canvas pixels (canvas w x h); false when it is behind the camera */
bool ck_to_canvas(cw_node cam, float cw, float ch, t3_vec3 p, float *x, float *y);
/* a canvas point onto the plane y = plane_y; false when the ray misses it */
bool ck_from_canvas(cw_node cam, float cw, float ch, float cx, float cy, float plane_y, float *x, float *z);

/* keep a cue clear of the cushions round a field of half extents hw x hh whose rail tops are at top_y (the cue's
 * radius included): the butt is raised as a player jacks up near a rail, and a tip drawn back over the rail rides on
 * it. Call before ck_cue_pose. */
void ck_cue_clear(t3_vec3 *tip, float dx, float dz, float hw, float hh, float top_y, float *elev);
/* ── grounding: every placed prop and what it stands on (the grounding gate, tests/cue-grounding.mjs) ── */
/* register a node whose lowest point should touch support_y (a sphere: radius > 0, its centre less the radius; else
 * the geometry's box through the node's global transform); returns its index */
int ck_ground_add(cw_node n, t3_geometry *g, float radius, float support_y, const char *name);
/* a moving prop's support now, and whether it counts (a ball in a pocket does not) */
void ck_ground_set(int i, float support_y, bool active);
/* ck_piece, registered as standing on support_y */
cw_node ck_piece_on(cw_node parent, const char *name, t3_geometry *g, t3_material *m, bool cast, bool receive, float support_y);
/* the worst gap over its support (metres; above 0 hovers) */
float ck_ground_worst(int *worst);
/* the debug channel's `ground`, `raise` and `cam` commands; the camera `cam` parks */
void ck_ground_debug(cw_node camera);
/* while parked by `cam`, put the camera there again (call after the game places it each frame) */
void ck_ground_camera_apply(void);
bool ck_ground_camera_parked(void);
#endif
