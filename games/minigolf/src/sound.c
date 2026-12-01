/* sound.c: the original cart's sounds, played on the shell's effects bus (sound.h). */
#include "sound.h"

#include "cartwheel/audio.h"
#include "cartwheel/shell.h"

static cw_sound clack, hole, laugh;

void mg_sound_init(void) {
  clack = cw_sound_load("sounds/clack.ogg", NULL);
  hole = cw_sound_load("sounds/hole.ogg", NULL);
  laugh = cw_sound_load("sounds/laugh.ogg", NULL);
  if (CW_HANDLE_IS_NULL(clack) || CW_HANDLE_IS_NULL(hole) || CW_HANDLE_IS_NULL(laugh)) CW_FATAL("minigolf: a sound did not load");
}

static void play(cw_sound s, float vol, float pitch) {
  cw_audio_play(s, &(cw_play_desc){ .bus = cw_shell_sfx_bus(), .volume = vol, .pitch = pitch > 0 ? pitch : 1 });
}

void mg_sound_clack(float volume, float pitch) { play(clack, volume, pitch); }
void mg_sound_hole(void) { play(hole, 0.9f, 1); }
void mg_sound_laugh(void) { play(laugh, 0.7f, 1); }
void mg_sound_menu(int kind) { play(clack, kind == 0 ? 0.25f : 0.4f, kind == 0 ? 1.3f : kind == 2 ? 0.85f : 1.1f); }
