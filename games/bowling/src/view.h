/* bowling's view: the alley in 3D, built in code at start up and moved from the simulation every frame. Render only:
 * nothing here reaches the simulation.
 *
 *   our lane    polished boards (maple, pine, maple: tex.c), the arrows and dots inlaid, gutters, capping, kickbacks,
 *               the pit and its curtain, the pinsetter's sweep and table, a masking panel lit from below
 *   the alley   lanes either side with their racks standing, ball returns with house balls, carpet behind the
 *               approaches, all fading into a dim room
 *   lights      a row of lamps over each lane, the deck lamp under the masking panel (the pins' shadows), a warm light
 *               that swells over the deck on a strike or a spare and fades
 *   the ball    a reactive shell with three finger holes, lacquered; the pins lacquered maple with their red stripes */
#ifndef BOWLING_VIEW_H
#define BOWLING_VIEW_H

#include <stdbool.h>

#include "cartwheel/render3d.h"
#include "cartwheel/scene.h"
#include "sim.h"

void view_init(cw_node root);
/* builds the alley a step at a time (under the loading screen): true when done */
bool view_build_step(void);

/* moves the ball, the pins and the pinsetter to the simulation's state; dt for the lights' swells */
void view_sync(const bw_sim *s, float dt);
/* a strike (2) or a spare (1): the deck's light swells and fades */
void view_celebrate(int kind);
/* the original's framing (a side view from above the near rail, ball and rack both in frame) */
void view_camera(cw_node camera);
/* every tick: the camera follows the ball and closes in on the rack as it arrives, holds there for the count and
 * eases back out to the original's framing for the next ball */
void view_camera_update(cw_node camera, const bw_sim *s, float dt);

/* the grounding gate (tests/bowling-ground.mjs). Environment: BOWLING_GROUND_CAM=1 (a low camera behind the rack) or 2
 * (low, looking back at the ball and the ball return), BOWLING_GROUND_HIDE=1 (those props left out: the reference
 * picture), BOWLING_GROUND_RAISE=1 (our props drawn 5 cm up: the control), BOWLING_SHADOW_BIAS /
 * BOWLING_SHADOW_NORMAL_BIAS (the lamps' shadow biases: a large one is the shadow check's control). */
void view_ground_setup(void);
int view_ground_cam(void);
/* the largest gap between a placed prop and what it stands on (px; n props looked at, what the worst is) */
float view_ground_worst(const bw_sim *s, int *n, const char **what);
/* the low camera for BOWLING_GROUND_CAM (false: the game's own) */
bool view_ground_camera(cw_node camera);
/* the bases the shadow check measures by: world px x, y, z of the base's point nearest the camera, and its radius */
int view_ground_bases(const bw_sim *s, float (*out)[4], int cap);

/* render units: the simulation's px over BW_PPM */
#define VW(px) ((px) / 90.0f)

#endif
