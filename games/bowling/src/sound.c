/* bowling's sounds (sound.h) */
#include "sound.h"

#include "cartwheel/audio.h"
#include "cartwheel/core.h"

static const char *const FILES[SND_COUNT] = { "sounds/clack.ogg", "sounds/gutter.ogg", "sounds/pinclack.ogg", "sounds/pinhit.ogg",
                                              "sounds/roll.ogg", "sounds/spare.ogg", "sounds/strike.ogg" };
static cw_sound S[SND_COUNT];
static cw_voice roll;
int bw_sound_count[SND_COUNT];

void bw_sound_init(void) {
  for (int i = 0; i < SND_COUNT; i++) {
    S[i] = cw_sound_load(FILES[i], &(cw_sound_desc){ .max_voices = i == SND_PINCLACK ? 6 : 2 });
    if (CW_HANDLE_IS_NULL(S[i])) CW_FATAL("bowling: no sound %s", FILES[i]);
  }
}

void bw_sound_play(bw_snd s, float volume, float pitch) {
  bw_sound_count[s]++;
  cw_voice v = cw_audio_play(S[s], &(cw_play_desc){ .volume = volume, .pitch = pitch });
  if (s == SND_ROLL) roll = v;
}

void bw_sound_stop(bw_snd s) {
  if (s == SND_ROLL) cw_voice_stop(roll, 0.12f);
}
