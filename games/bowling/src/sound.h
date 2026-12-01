/* bowling's sounds: the original game's own (synthesized for it) and the clack it inherited from the minigolf game
 * (games/bowling/CREDITS). The roll is pitched by the throw's speed and cut when the ball arrives or drops into the
 * channel; the crash fires once a ball, the scatter follows the standing pins (as the original did). */
#ifndef BOWLING_SOUND_H
#define BOWLING_SOUND_H

typedef enum { SND_CLACK, SND_GUTTER, SND_PINCLACK, SND_PINHIT, SND_ROLL, SND_SPARE, SND_STRIKE, SND_COUNT } bw_snd;

void bw_sound_init(void);
void bw_sound_play(bw_snd s, float volume, float pitch);
void bw_sound_stop(bw_snd s); /* the roll */
/* sounds started so far, by kind (debug fields: the audio check reads them) */
extern int bw_sound_count[SND_COUNT];

#endif
