/* cardkit: grounding. Every placed prop (furniture, the deck, chips, cards at rest) is registered with its local
 * bounds in y and the height of the surface it stands on; each frame the kit measures the gap between each visible
 * prop's lowest point and its surface (debug fields ground.checked, ground.bad: props more than 0.2 mm off,
 * ground.worst_um: the worst gap in micrometres, ground.worst: its index). Shadow probes (the deck, a chip stack)
 * also publish two felt points on screen for the shadow-contact check (tests/poker-grounding.mjs): `contact`, on the
 * felt 1.2 mm past the base on the side away from the lamp (inside the shadow a grounded prop casts there), and `open`, bare felt at the same distance from the lamp's axis
 * (the same light), as ground.probe = [contact x, contact y, open x, open y] per probe, canvas px.
 *
 * Test switches (the gate's controls): CK_TEST_LIFT=<name> raises that prop 5 cm (once), CK_TEST_SHADOW_BIAS=<b>
 * sets the lamp's shadow bias and normal bias to b. CK_GROUND_VIEW=<probe> puts the camera low beside that probe,
 * looking back toward the lamp across its shadow (ck_ground_view), and games hide their HUD. */
#ifndef CK_GROUND_H
#define CK_GROUND_H

#include <stdbool.h>

#include "cartwheel/scene.h"
#include "ck_app.h"

#define CK_GROUND_MAX 256
#define CK_GROUND_PROBES 4

/* a prop: its local lowest and highest y (its mesh's bounds), the surface's world height; returns its index */
int ck_ground_add(cw_node node, float min_y, float max_y, float support_y, const char *name);
/* a prop that moves (a card): checked only while active (resting where it belongs) */
void ck_ground_active(int index, bool on);
/* mark a prop as a shadow probe: its footprint's half sizes on the felt along its own x and z (equal: a disc) */
void ck_ground_probe(int index, float hx, float hz);
/* each frame, after the game has placed everything: the lift control, the checks, the probe points */
void ck_ground_update(cw_node camera);
/* CK_GROUND_VIEW: the low view beside the chosen probe (true when the switch is set; the game keeps its camera then) */
bool ck_ground_view(ck_view *out);
/* the lamp the probes measure against (its point on the felt, x and z); default (0, CK_LAMP_Z) */
void ck_ground_lamp(float x, float z);

#endif
