/* Eight Ball's table geometry, in the original's table pixels (table3d.lua). The physics runs in metres at EB_PPM
 * pixels a metre: 598, which makes the playing surface a real 9-foot table (2.54 m x 1.27 m). One conversion, named
 * once. */
#ifndef EB_GEOM_H
#define EB_GEOM_H

#include <stdbool.h>

#define EB_PPM 598.0
#define EB_W 760.0      /* half extents of the playing surface */
#define EB_H 380.0
#define EB_BALL_R 23.0
#define EB_POCKET_R 44.0 /* generous: a pocket that rejects a good shot is a bug as far as the player is concerned */
#define EB_RAIL 26.0     /* cushion thickness */

typedef struct eb_pt { double x, z; } eb_pt;

/* the six pocket centres: four corners and two side pockets (the side ones 4 px out, as in the original) */
extern const eb_pt EB_POCKETS[6];

/* is (x, z) over a pocket mouth */
static inline bool eb_over_pocket(double x, double z) {
  for (int i = 0; i < 6; i++) {
    double dx = x - EB_POCKETS[i].x, dz = z - EB_POCKETS[i].z;
    if (dx * dx + dz * dz < EB_POCKET_R * EB_POCKET_R) return true;
  }
  return false;
}
/* is (x, z) on the playing surface, a ball's radius in from the cushions */
static inline bool eb_on_table(double x, double z) {
  return x > -EB_W + EB_BALL_R && x < EB_W - EB_BALL_R && z > -EB_H + EB_BALL_R && z < EB_H - EB_BALL_R;
}

#endif
