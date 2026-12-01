/* cardkit: the poker games' HUD over the 3D room, at 1920 x 1080 canvas pixels: huge type (Atkinson Hyperlegible
 * Bold), dark panels it sits on (every colour here reads at 4.5:1 or better on the panel), the gold buttons, the
 * money row, the dealer's portrait. One meaning per colour, as in the originals: gold the cursor and the money
 * you bet, blue the cards that won, green good news, a soft red the bankroll after a loss. */
#ifndef CK_HUD_H
#define CK_HUD_H

#include <stdbool.h>

#include "cartwheel/render2d.h"

#define CK_W 1920.0f
#define CK_H 1080.0f

extern const cw_color CK_GOLD, CK_WIN, CK_WINRING, CK_LOSS, CK_QUIET, CK_WHITE, CK_DIM, CK_INK, CK_PANEL;

/* text with a soft shadow; returns its width. align: CW_ALIGN_LEFT / CENTER / RIGHT about x */
float ck_text(const char *s, float x, float y, float size, cw_color c, cw_text_align align);
float ck_text_width(const char *s, float size);
/* a line holding button prompts ({confirm}), centred on x */
void ck_prompt(const char *s, float x, float y, float size, cw_color c);
/* a dark rounded panel (alpha 0..1 eases it in) with a fine gold edge */
void ck_panel(cw_rect r, float alpha);
/* the originals' button: focused = gold with ink, else deep green with pale words; `press` 0..1 sinks it */
void ck_button(const char *label, cw_rect r, bool focused, float alpha);
/* the money row along the bottom: BANKROLL (white, blue after a win, soft red after a loss), BET, and WIN or POT */
typedef enum { CK_MOOD_NONE, CK_MOOD_WIN, CK_MOOD_LOSS } ck_mood;
void ck_money_row(int bankroll, int bet, int win, int pot, ck_mood mood, float right_edge);
/* the dealer's portrait in a brass frame; face 0 normal, 1 smirk, 2 angry */
void ck_dealer_portrait(cw_rect r, int face);
bool ck_hit(cw_rect r, float x, float y, float pad);

#endif
