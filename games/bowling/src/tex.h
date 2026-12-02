/* bowling's painted surfaces, made at start up (no image files): RGBA8, sRGB, row 0 first. Each returns malloc'd
 * pixels the caller frees once the texture holds them.
 *
 *   lane      the boards from the foul line to the end of the deck: 39 boards across (u), the run along (v, 0 at the
 *             foul line). Maple at the front and on the deck, pine in between, as a real lane is laid; the dots, the
 *             seven arrows and the pin spots inlaid in dark wood.
 *   approach  the approach behind the foul line, wider than the lane (it runs under the gutters): its dots, and the
 *             foul line itself at the far end (v = 1).
 *   ball      the ball's cover, an equirectangular map: a swirled reactive shell, three finger holes.
 *   pin       a pin's lathe map (v up the pin's profile): lacquered white, the two red neck stripes.
 *   carpet    the floor behind the approach: a dark patterned carpet that repeats.
 *   panel     the masking panels over the pin decks: a deep-coloured abstract of arcs and stripes. */
#ifndef BOWLING_TEX_H
#define BOWLING_TEX_H

#include <stdbool.h>
#include <stdint.h>

#define BW_LANE_TEX_W 512
#define BW_LANE_TEX_H 4096
#define BW_APPROACH_TEX_W 512
#define BW_APPROACH_TEX_H 1024
#define BW_BALL_TEX_W 1024
#define BW_BALL_TEX_H 512
#define BW_PIN_TEX_W 64
#define BW_PIN_TEX_H 512
#define BW_CARPET_TEX 256
#define BW_PANEL_TEX_W 1024
#define BW_PANEL_TEX_H 256

/* where the lane's pictures sit, as fractions of the lane texture's run (the foul line is 0, the lane's far end 1) */
uint8_t *bw_tex_lane(void);
uint8_t *bw_tex_approach(void);
/* the ball's colours: 0 the player's (deep blue and violet), 1-4 the house balls on the return */
uint8_t *bw_tex_ball(int style);
uint8_t *bw_tex_pin(bool control_low);
uint8_t *bw_tex_carpet(void);
uint8_t *bw_tex_panel(int style);
/* the kickbacks' wood panelling (boards along v) */
#define BW_KICK_TEX_W 256
#define BW_KICK_TEX_H 1024
uint8_t *bw_tex_kick(void);

/* brushed metal for the gutters: streaks along v; the grey tint (sRGB), or with rough_map the roughness in green
 * (linear) */
#define BW_BRUSHED_TEX 256
uint8_t *bw_tex_brushed(bool rough_map);

/* the pin's profile, bottom to top: height over the pin's height (0..1) and radius over its belly radius */
#define BW_PIN_PROFILE_N 16
extern const float bw_pin_profile[BW_PIN_PROFILE_N][2];
/* the neck stripes, as heights over the pin's height. A regulation pin is 15 in tall, narrowest at its neck (about
 * 1.8 in across, 10 in up); the two red stripes wrap that narrow band, between about 9.5 and 10.75 in up, with a gap
 * between them: here 9.6-10.05 in and 10.3-10.7 in. tests/bowling-pin.mjs measures them on a rendered pin. */
#define BW_PIN_STRIPE_A0 0.640f
#define BW_PIN_STRIPE_A1 0.670f
#define BW_PIN_STRIPE_B0 0.687f
#define BW_PIN_STRIPE_B1 0.713f

#endif
