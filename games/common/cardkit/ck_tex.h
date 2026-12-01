/* cardkit: the card room's surfaces, painted in code at load (no image files), deterministic (integer hashing) so
 * every host paints the same room. Each surface is a colour map (sRGB) and a normal map made from the same height
 * field, tiling. */
#ifndef CK_TEX_H
#define CK_TEX_H

#include <stdint.h>

#include "cartwheel/render3d.h"

typedef struct ck_surface { t3_texture *color, *normal; } ck_surface;

ck_surface ck_tex_felt(int n);        /* green baize: fine fibres, a little nap */
ck_surface ck_tex_vinyl(int n);       /* the padded rail: dark oxblood with a pebble grain */
ck_surface ck_tex_wood(int n);        /* polished mahogany, long grain along u */
ck_surface ck_tex_carpet(int n);      /* the card room's patterned carpet */
ck_surface ck_tex_wallpaper(int n);   /* a deep green damask stripe */
/* a chip's top face (denomination colour, the white edge inserts, the inlay ring) and its rim (one chip of
 * height per v unit: the stripes and the thin line between chips) */
t3_texture *ck_tex_chip_face(int n, uint32_t rgb);
t3_texture *ck_tex_chip_rim(int n, uint32_t rgb);
/* the deck's long side: the edges of stacked card stock */
t3_texture *ck_tex_deck_edge(int n);
/* wrap REPEAT, `rx` x `ry` repeats */
void ck_tex_repeat(t3_texture *t, float rx, float ry);
void ck_surface_repeat(ck_surface *s, float rx, float ry);

float ck_fbm(float x, float y, int px, int py, int oct, uint32_t seed);

#endif
