/* cardkit: sounds (ck_sound.h), as the originals' sounds.lua groups them. */
#include "ck_sound.h"

#include <stdint.h>

#include "cartwheel/audio.h"
#include "cartwheel/core.h"
#include "cartwheel/debug.h"

static const char *const FILES[CK_SNDS][3] = {
  { "sounds/card-slide-1.ogg", "sounds/card-slide-2.ogg", "sounds/card-slide-3.ogg" },
  { "sounds/card-place-1.ogg", "sounds/card-place-2.ogg", NULL },
  { "sounds/card-shuffle.ogg", NULL, NULL },
  { "sounds/chips-handle-1.ogg", NULL, NULL },
  { "sounds/chips-stack-1.ogg", NULL, NULL },
};
static cw_sound SND[CK_SNDS][3];
static int NV[CK_SNDS];
static int32_t played;
static uint32_t pick = 0x2545f491u;

void ck_sound_init(void) {
  if (NV[0]) return;
  for (int s = 0; s < CK_SNDS; s++)
    for (int i = 0; i < 3 && FILES[s][i]; i++) {
      SND[s][i] = cw_sound_load(FILES[s][i], NULL);
      if (!SND[s][i].id) CW_FATAL("cardkit: %s did not load", FILES[s][i]);
      NV[s] = i + 1;
    }
  cw_debug_i32("ck.sounds", &played);
}

void ck_sound_play(ck_snd s, float volume) {
  if (!NV[s]) return;
  pick ^= pick << 13, pick ^= pick >> 17, pick ^= pick << 5; /* the variant only: never the shuffle's generator */
  cw_audio_play(SND[s][pick % (uint32_t)NV[s]], &(cw_play_desc){ .volume = volume > 0 ? volume : 1 });
  played++;
}

int ck_sound_count(void) { return played; }
