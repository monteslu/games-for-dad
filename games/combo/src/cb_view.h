/* Combo's view: a pocketless table in the pool hall, its 4:3 field on the left of the screen and the cue's room on the
 * right. Cat's-eye glass marbles, one colour per tier (the ramp from Combo Pool), roll as they travel; a merge draws the
 * two together, the new marble swells into place and a light of its colour blooms and fades on the cloth; the top
 * tier's detonation fills the table with light. Built in code at load; it reads the match and decides nothing. */
#ifndef CB_VIEW_H
#define CB_VIEW_H

#include <stdbool.h>

#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "cb_game.h"

void cb_view_build(cw_node root, cw_node camera);
/* the match's events of this tick (merges, clears): their effects */
void cb_view_events(const cb_game *g);
void cb_view_sync(const cb_game *g, float alpha, float dt, bool show_cue);
bool cb_view_to_canvas(float w, float h, double x, double z, float *cx, float *cy);
bool cb_view_from_canvas(float w, float h, float cx, float cy, double *x, double *z);
/* the pull's cap: the room from the right rail to the screen's edge, in field px (the original's pullMax) */
double cb_view_pull_max(float w, float h);
bool cb_view_cue_shown(void);
/* a HUD chip of a tier's marble */
cw_texture cb_view_chip(int tier);
/* the strongest merge light now (0..1), for the effects check */
float cb_view_glow(void);
/* the tiers' colours (sRGB), 1..7 */
extern const float CB_TIER_RGB[8][3];

#endif
