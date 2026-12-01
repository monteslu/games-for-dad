/* tt_tex: the card room's surfaces, painted in code at load (no image files): baize, leather, walnut, a damask
 * wallpaper, oak floor boards, and a normal map for each from the same height field. */
#ifndef TT_TEX_H
#define TT_TEX_H

#include <stdint.h>

#include "cartwheel/render3d.h"

typedef struct tt_surface { t3_texture *color, *normal, *rough; } tt_surface;

/* n x n, tiling. `tint` is the base colour (0xRRGGBB) where a surface takes one. */
tt_surface tt_tex_felt(int n, uint32_t tint);
tt_surface tt_tex_leather(int n, uint32_t tint);
tt_surface tt_tex_walnut(int n);
tt_surface tt_tex_wallpaper(int n);
tt_surface tt_tex_floor(int n);
tt_surface tt_tex_brass(int n);
/* repeat a surface's maps (wrap REPEAT, `rep` times each way) */
void tt_tex_repeat(tt_surface *s, float rx, float ry);

/* value noise and fbm on a torus of period p (tiling), for the painters */
float tt_noise(float x, float y, int px, int py, uint32_t seed);
float tt_fbm(float x, float y, int px, int py, int oct, uint32_t seed);

#endif
