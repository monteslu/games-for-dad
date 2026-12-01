/* tt_hud: the trick games' words and panels over the card room. One face (Atkinson Hyperlegible Bold, made for
 * low-vision readers), the originals' type scale (88 / 56 / 34 / 30 px at 1080 lines) and their one meaning per
 * colour: gold the cursor, blue the cards that won, green a win, red the score after a losing hand, white neutral.
 *
 * Everything sits on a plate of its own (a dark glass panel with a thin gold edge), never straight on the room, so
 * it reads at 4.5:1 or better whatever the lamp lights behind it. Suit pips are drawn, never typed (the font has no
 * suit glyphs). */
#ifndef TT_HUD_H
#define TT_HUD_H

#include <stdbool.h>

#include "cartwheel/render2d.h"

#define TT_FONT_HUGE 88.0f
#define TT_FONT_BIG 56.0f
#define TT_FONT_MID 36.0f
#define TT_FONT_SMALL 30.0f

extern const cw_color TT_GOLD, TT_WHITE, TT_INK, TT_WIN, TT_WIN_RING, TT_LOSS, TT_QUIET, TT_DIM, TT_PANEL;

void tt_hud_init(void);
cw_font tt_font(void);

enum { TT_LEFT, TT_CENTER, TT_RIGHT };
/* text in a box `w` wide starting at x (aligned in it), its top at y; returns its width */
float tt_text(const char *s, float x, float y, float w, int align, float size, cw_color c);
float tt_text_width(const char *s, float size);
/* a line of words with button prompts ({ok}, {left|right}) centred on x */
void tt_prompt(const char *s, float cx, float y, float size, cw_color c);

/* a dark glass plate with a gold edge; `alpha` its opacity (0.9 for panels) */
void tt_plate(cw_rect r, float alpha);
/* the originals' big button: gold with ink letters when live, dark when not */
void tt_button(const char *label, cw_rect r, bool live);
/* a suit's pip, centred on (cx, cy), r its half height, in the suit's own colour (red, or near white on dark) */
void tt_pip(int suit, float cx, float cy, float r);

/* debug: texts drawn last frame below 4.5:1 against their plate (the kit's audit measures the frame too) */
int tt_hud_low_contrast(void);

#endif
