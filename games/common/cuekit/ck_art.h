/* The cue games' painted textures, made in code at load (no image files): billiard cloth and its weave, polished
 * woods, leather, the hall's floor boards and rug, and the balls (pool balls with their numbers and stripes, plain
 * colours for marbles). Deterministic (integer hashing), so every host paints the same pixels.
 *
 * Every function returns malloc'd RGBA8 (sRGB colour, or linear data for a normal map) the caller frees. */
#ifndef CK_ART_H
#define CK_ART_H

#include <stdbool.h>
#include <stdint.h>

/* billiard cloth: a fine worsted weave in a base colour (linear rgb), tileable */
uint8_t *ck_art_cloth(int n, const float rgb[3], uint32_t seed);
/* the cloth's weave as a tangent-space normal map (linear), tileable */
uint8_t *ck_art_cloth_normal(int n, uint32_t seed);
/* wood with long grain along u: base colour, grain strength (0.2 maple .. 0.4 walnut), planks across v (0: one board) */
uint8_t *ck_art_wood(int w, int h, const float rgb[3], float lines, int planks, uint32_t seed);
/* black or tan leather: a pebbled grain */
uint8_t *ck_art_leather(int n, const float rgb[3], uint32_t seed);
/* the hall's floor: oak boards in staggered lengths, tileable, `boards` boards across */
uint8_t *ck_art_floor(int n, int boards, uint32_t seed);
/* a wool rug: a deep field, a border and a woven pattern (square) */
uint8_t *ck_art_rug(int n, const float field[3], const float border[3], uint32_t seed);
/* the wall: dark damask paper above (repeats) */
uint8_t *ck_art_wallpaper(int n, const float rgb[3], uint32_t seed);

/* A pool ball's equirectangular texture (w = 2h), laid out as three.js's SphereGeometry maps it (row 0 the north pole):
 * num 0 the cue ball, 1-7 solids, 8 the eight, 9-15 stripes; colour rgb (linear). The number sits in a white circle on
 * the equator, twice, facing +x and -x; 6 and 9 carry the line under them. */
uint8_t *ck_art_pool_ball(int w, int h, int num, const float rgb[3]);
/* the direction a ball's number faces in its own frame (+x) */
#define CK_BALL_NUMBER_AXIS 0

/* A HUD chip of a ball: the ball's texture ray-traced as a lit, polished sphere seen face on with its number toward the
 * viewer, on a transparent square (premultiplied alpha not used: straight alpha) of size n. */
uint8_t *ck_art_ball_chip(const uint8_t *tex, int w, int h, int n);

#endif
