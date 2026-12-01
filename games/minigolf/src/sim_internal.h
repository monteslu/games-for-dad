/* sim_internal.h: sim.c helpers shared with the renderer and the headless tests. */
#ifndef MINIGOLF_SIM_INTERNAL_H
#define MINIGOLF_SIM_INTERNAL_H

#include "holes.h"

/* the original's behaviour where the port deliberately differs (sim.c header); tests only */
void golf_sim_set_faithful(golf_sim *g, bool on);
/* scale the ball's linear damping: the reference test's control that must fail */
void golf_sim_test_perturb(float k);
/* ear-clip a simple polygon of n points (x, y pairs); writes up to n-2 index triples, returns the count */
int golf_triangulate(const float *p, int n, int *tris);
golf_frame golf_hole_frame(int hole);
bool golf_zone_hit(const golf_entity *e, float bx, float by, bool faithful);

/* the bot plans on a second world: the ball put down at rest at (x, y), the spinner at angle spin */
void golf_sim_test_place(golf_sim *g, float x, float y, float spin);

#endif
