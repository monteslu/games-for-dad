/* tt_sound: see tt_sound.h. */
#include "tt_sound.h"

#include "cartwheel/audio.h"
#include "cartwheel/core.h"
#include "cartwheel/shell.h"

static const char *const FILES[TT_SND_COUNT][3] = {
  {"sounds/card-slide-1.ogg", "sounds/card-slide-2.ogg", "sounds/card-slide-3.ogg"},
  {"sounds/card-place-1.ogg", "sounds/card-place-2.ogg", NULL},
  {"sounds/card-shuffle.ogg", NULL, NULL},
  {"sounds/chips-handle-1.ogg", NULL, NULL},
  {"sounds/chips-stack-1.ogg", NULL, NULL},
};
static cw_sound S[TT_SND_COUNT][3];
static int N[TT_SND_COUNT], played;
static uint32_t pick = 0x2545F491u;

void tt_sound_init(void)
{
  for (int k = 0; k < TT_SND_COUNT; k++)
    for (int i = 0; i < 3 && FILES[k][i]; i++) {
      S[k][i] = cw_sound_load(FILES[k][i], NULL);
      if (!S[k][i].id) CW_FATAL("tricktable: %s did not load", FILES[k][i]);
      N[k] = i + 1;
    }
}

void tt_sound_play(int which, float volume)
{
  if (which < 0 || which >= TT_SND_COUNT || !N[which]) return;
  pick ^= pick << 13, pick ^= pick >> 17, pick ^= pick << 5; /* the take: not the shuffle's generator */
  cw_audio_play(S[which][pick % (uint32_t)N[which]], &(cw_play_desc){.bus = cw_shell_sfx_bus(), .volume = volume});
  played++;
}

int tt_sound_played(void) { return played; }
