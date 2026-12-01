/* tt_tex: the card room's surfaces. Baize, leather and a damask wallpaper are painted in code at load, with a normal
 * map from the same height field; the wood (the wall panelling, the furniture, the parquet floor) is photographed:
 * CC0 textures from Poly Haven in assets/textures (see CREDITS). */
#ifndef TT_TEX_H
#define TT_TEX_H

#include <stdbool.h>
#include <stdint.h>

#include "cartwheel/render3d.h"

/* shared: the maps belong to loaded resources (tt_tex_file) and are never released */
typedef struct tt_surface { t3_texture *color, *normal, *rough; bool shared; } tt_surface;

/* n x n, tiling. `tint` is the base colour (0xRRGGBB) where a surface takes one. */
tt_surface tt_tex_felt(int n, uint32_t tint);
tt_surface tt_tex_leather(int n, uint32_t tint);
tt_surface tt_tex_wallpaper(int n);
/* a photographed surface: textures/<name>_c.jpg (colour), _n.jpg (normal, OpenGL convention), _r.jpg (roughness) */
tt_surface tt_tex_file(const char *name);
/* repeat a surface's maps (wrap REPEAT, `rep` times each way) */
void tt_tex_repeat(tt_surface *s, float rx, float ry);

/* value noise and fbm on a torus of period p (tiling), for the painters */
float tt_noise(float x, float y, int px, int py, uint32_t seed);
float tt_fbm(float x, float y, int px, int py, int oct, uint32_t seed);

#endif
