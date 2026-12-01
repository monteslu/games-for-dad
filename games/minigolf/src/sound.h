/* sound.h: the original's three sounds (clack, hole, laugh) and the menu's. */
#ifndef MINIGOLF_SOUND_H
#define MINIGOLF_SOUND_H

void mg_sound_init(void);
void mg_sound_clack(float volume, float pitch);
void mg_sound_hole(void);
void mg_sound_laugh(void);
/* the shell's menu sounds: 0 move, 1 select, 2 back */
void mg_sound_menu(int kind);

#endif
