/* fx.h: the hole's effects in 3D: turf flecks off the putter and the rails, splashes and their rings, confetti and a
 * warm light that swells and fades over the cup, and the score words that rise from it (drawn by the HUD). */
#ifndef MINIGOLF_FX_H
#define MINIGOLF_FX_H

#include <stdbool.h>

#include "three.h"

#define MG_FX_POPS 4

typedef struct { float x, y, h, t; char text[24]; } mg_pop;

void mg_fx_init(t3_object *root);
void mg_fx_reset(void);
/* a spray of carpet fibres at cart (x, y) thrown along (dx, dy), k 0..1+ */
void mg_fx_turf(float x, float y, float dx, float dy, float k);
/* the ball into a pond at (x, y): drops and rings on the water at height h (px) */
void mg_fx_splash(float x, float y, float h);
/* the ball in the cup at (x, y): confetti, the light; big for a hole in one or under par */
void mg_fx_celebrate(float x, float y, bool big);
void mg_fx_popup(float x, float y, const char *text);
void mg_fx_update(float dt);
/* the popups alive, for the HUD (t: seconds since each rose) */
int mg_fx_pops(const mg_pop **out);
/* debug: particles alive, the light's energy now */
int mg_fx_alive(void);
float mg_fx_light(void);

#endif
