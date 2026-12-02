/* textures.h: every surface's maps, made at load by code (textures.c): no image files. */
#ifndef MINIGOLF_TEXTURES_H
#define MINIGOLF_TEXTURES_H

#include "three.h"

typedef struct {
  t3_texture *map, *normal, *rough; /* albedo (sRGB), tangent-space normal, roughness in green (r187: G channel) */
} mg_surface;

typedef struct {
  mg_surface turf;    /* putting carpet: short dense fibres, matte */
  mg_surface chevron; /* the carpet of a push zone: the same fibres woven in chevrons that point downhill */
  mg_surface timber;  /* the rails: oiled hardwood, grain along u at real scale (the map covers 800 by 200 cart px) */
  mg_surface endgrain; /* a sleeper's sawn ends: growth rings round a pith below the face, a check or two (160 px a map) */
  mg_surface stone;   /* dressed sandstone blocks for the shaped walls and the pond copings */
  mg_surface sand;    /* bunker sand */
  mg_surface ball;    /* the dimples (normal only; the ball is white) */
  mg_surface bark;    /* tree trunks */
  mg_surface paving;  /* the path and the terrace round the course */
  mg_surface soil;    /* planter tops */
  mg_surface lawn;    /* the mown lawn round the course: blades, clover, the mower's stripes come from the mesh */
  mg_surface leaf;    /* the shaded inside of a shrub: small leaves packed tight */
  mg_surface sprig;   /* a box sprig on a leaf card: a twig with pairs of small oval leaves, alpha cut out */
  mg_surface pebble;  /* the pond bed: rounded river pebbles in silt */
  t3_texture *ripple; /* the pond surface: a tangent-space normal map of wind ripples */
} mg_textures;

/* build them all (a few hundred ms of CPU, under the loading screen) */
void mg_textures_build(mg_textures *t);
/* the flag's cloth for one hole: the number printed on it */
t3_texture *mg_flag_texture(int hole);
/* the sky dome's clouds and far tree line (w x h, rows from the zenith down to el_min degrees): colour is radiance
 * over the brightness of the sky's horizon divided by 1.6, alpha the sky it hides */
t3_texture *mg_sky_texture(int w, int h, float el_min);

#endif
