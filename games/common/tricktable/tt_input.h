/* tt_input: the family's controls for the trick games. The whole scheme is the d-pad and one confirm, and BOTH the
 * south and the east face buttons confirm (the project binds the action `ok` to both). Edges are found here from
 * the actions' down state on every pad, never from a host's "was pressed": a 9-tick (150 ms) debounce per button
 * swallows contact bounce and host flaps, and every press stirs the shuffle with its tick number. A pointer press
 * (the mouse or any finger) is a tap at a canvas point (1920 x 1080), with its own edge.
 *
 * The self-playing cart (TT_AUTO) presses the same buttons and taps the same points through the raw input
 * (tt_bot_*), so the auto cart exercises the pad and the touch paths a person uses. */
#ifndef TT_INPUT_H
#define TT_INPUT_H

#include <stdbool.h>
#include <stdint.h>

#include "tt_cards.h"

enum { TT_BTN_LEFT, TT_BTN_RIGHT, TT_BTN_UP, TT_BTN_DOWN, TT_BTN_OK, TT_BTNS };
#define TT_DEBOUNCE 9

typedef struct tt_input {
  uint32_t tick;
  bool down[TT_BTNS], edge[TT_BTNS];
  uint32_t last_edge[TT_BTNS];
  bool ptr_was;
  bool tap;          /* a pointer press landed this tick */
  bool tap_mouse;    /* ... and it was the mouse (else a finger) */
  float tap_x, tap_y; /* canvas units (1920 x 1080) */
  int presses, taps;  /* counts, for the debug fields */
} tt_input;

void tt_input_init(void);                   /* finds the actions (call after cw_project_load_input) */
void tt_input_read(tt_input *in, tt_rng *rng); /* once per tick */
static inline bool tt_confirm(const tt_input *in) { return in->edge[TT_BTN_OK]; }
static inline bool tt_confirm_down(const tt_input *in) { return in->down[TT_BTN_OK]; }
bool tt_tapped(const tt_input *in, float x, float y, float w, float h);

/* ── the self-playing seat: a queue of presses and taps fed through the raw input ── */
enum { TT_BOT_WAIT, TT_BOT_PAD, TT_BOT_TOUCH, TT_BOT_MOUSE };
void tt_bot_install(void);                       /* registers the raw input filter */
void tt_bot_push(int kind, int frames, uint32_t pad_buttons, float x, float y); /* canvas units for taps */
bool tt_bot_idle(void);                          /* nothing queued */
void tt_bot_press(int btn, int hold, int gap);   /* a pad press of a TT_BTN_*, then a gap */
void tt_bot_tap(float x, float y, int gap);      /* a finger tap at a canvas point, then a gap */
void tt_bot_click(float x, float y, int gap);    /* a mouse click */

#endif
