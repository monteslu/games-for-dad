/* The cue games' sounds, all synthesised at load: the click of two phenolic balls (bright, short, a little different
 * each time), a cushion's soft thump, a ball dropping into a leather pocket and rattling home, the leather tip's tock
 * on the strike, glass chimes for merges (pitched by tier), a warm chord for a win, and the menu's ticks. Losses make
 * no sad noise. Positions pan across the stereo field (x in -1..1). */
#ifndef CK_SOUND_H
#define CK_SOUND_H

void ck_sound_init(void);
void ck_sound_click(float volume, float pan);
void ck_sound_cushion(float volume, float pan);
void ck_sound_pocket(float volume, float pan);
void ck_sound_strike(float volume, float pan);
/* a glass merge, tier 1..7 (higher tiers ring higher and longer) */
void ck_sound_merge(int tier, float volume, float pan);
/* the board cleared: a big bell chord */
void ck_sound_clear(void);
void ck_sound_win(void);
/* the menus: 0 move, 1 select, 2 back */
void ck_sound_menu(int kind);

#endif
