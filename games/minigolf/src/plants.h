/* plants.h: the garden's plants as geometry, made once at load (plants.c): flower clumps of four kinds, clipped box
 * (a shell of leaf cards round a solid core) as balls, groundcover domes and a hedge. Every geometry stands on y = 0
 * (its lowest vertex), so a placed instance's foot is its bounding box's bottom. */
#ifndef MINIGOLF_PLANTS_H
#define MINIGOLF_PLANTS_H

#include "three.h"

enum { MG_TULIP, MG_MARIGOLD, MG_VIOLA, MG_DAISY, MG_FLOWER_KINDS };

/* a clump of one kind (metres, cart px times MG_S inside: stems 8 to 30 px, heads 12 to 20 px across, open to the
 * sky), vertex colours, seed varies the clump */
t3_geometry *mg_flower_clump(int kind, int seed);

/* clipped box: leaf cards (uv over the sprig texture, normals bent toward the shape's own so it shades as one soft
 * mass) over an ellipsoid of radii rx (across) and ry (up), foot at 0; `cards` of them, each `card` units across.
 * The core is the same ellipsoid a little smaller, solid, the shaded inside of the shrub. */
t3_geometry *mg_leafball_cards(float rx, float ry, int cards, float card, int seed);
t3_geometry *mg_leafball_core(float rx, float ry);

/* a clipped hedge in metres: `len` long along x (centred on 0), `depth` along z, `height` up, the top's edges rounded
 * by `round`; cards of `card` metres over its top, its front (+z) and its ends, and its core */
t3_geometry *mg_hedge_cards(float len, float depth, float height, float round, float card, int seed);
t3_geometry *mg_hedge_core(float len, float depth, float height, float round);

#endif
