/* tt_sound: the card room's sounds, Kenney's CC0 casino one-shots as the originals played them: a deal is a slide,
 * a card on the table a place, the shuffle, chips for a book taken and the stack for a win. A random take of each
 * so repeats are not robotic. */
#ifndef TT_SOUND_H
#define TT_SOUND_H

enum { TT_SND_DEAL, TT_SND_PLACE, TT_SND_SHUFFLE, TT_SND_CHIPS, TT_SND_WIN, TT_SND_COUNT };

void tt_sound_init(void);
void tt_sound_play(int which, float volume);
int tt_sound_played(void); /* debug: sounds started */

#endif
