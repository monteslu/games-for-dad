/* cardkit: the originals' card and chip one-shots (Kenney's CC0 casino sounds), a random variant each time so a
 * repeat never sounds mechanical. */
#ifndef CK_SOUND_H
#define CK_SOUND_H

typedef enum { CK_SND_DEAL, CK_SND_PLACE, CK_SND_SHUFFLE, CK_SND_CHIPS, CK_SND_WIN, CK_SNDS } ck_snd;

void ck_sound_init(void);
void ck_sound_play(ck_snd s, float volume);
/* sounds played so far (debug field ck.sounds) */
int ck_sound_count(void);

#endif
