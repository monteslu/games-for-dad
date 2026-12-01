/* Eight Ball's view: a 9-foot table in a pool hall, built in code at load. Worsted cloth (matte, with a sheen), rubber
 * cushions covered in the same cloth, a lacquered mahogany rail with mother-of-pearl diamonds, six leather drop pockets
 * that keep what fell into them, turned legs on oak boards and a rug, under three warm lamps whose light and shadows
 * fall across the table. The balls are lacquered phenolic: numbered, striped, and they roll as Box3D turns them.
 *
 * It reads the match (eb_game) and shows it; it decides nothing. */
#ifndef EB_VIEW_H
#define EB_VIEW_H

#include <stdbool.h>

#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "eb_game.h"

void eb_view_build(cw_node root, cw_node camera);
/* once a rendered frame: the balls' poses (alpha interpolates the physics), pocket drops, the cue */
void eb_view_sync(const eb_game *g, float alpha, float dt, bool show_cue);
/* the canvas (w x h) point of a spot on the cloth (table px), at ball-centre height */
bool eb_view_to_canvas(float w, float h, double x, double z, float *cx, float *cy);
/* a canvas point onto the cloth at ball-centre height, in table px */
bool eb_view_from_canvas(float w, float h, float cx, float cy, double *x, double *z);
/* the pull's cap: the room from the top rail to the screen's top edge, in table px (the original's pullMax) */
double eb_view_pull_max(float w, float h);
/* a HUD chip of ball n (a lit sphere, number toward the viewer) */
cw_texture eb_view_chip(int n);
/* the shown cue: drawn this frame, and how far it is drawn back (table px) */
bool eb_view_cue_shown(void);

#endif
