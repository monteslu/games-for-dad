/* cardkit: what each poker app shares around its rules: the frame's raw input as the rules read it (the d-pad and
 * confirm as down bits, the pointer as a tap and where it is), the camera rig that eases from the room's wide view
 * (the title) to the table (play), screen rectangles of cards in 3D for taps, and the self-playing bot's input queue
 * (the _auto apps play through the same raw input a person does: pad presses, taps on the screen, mouse clicks).
 *
 * Input actions (each game's assets/project.cwproj): move_left, move_right, move_up, move_down, confirm. */
#ifndef CK_APP_H
#define CK_APP_H

#include <stdbool.h>
#include <stdint.h>

#include "cartwheel/pick3d.h"
#include "cartwheel/platform.h"
#include "cartwheel/render2d.h"
#include "cartwheel/scene.h"
#include "ck_card.h"

typedef struct ck_frame_in {
  uint32_t down;       /* CK_BIT(CK_BTN_*) held this frame */
  bool ptr_down;       /* a mouse button or a finger is down (or went down and up within the frame) */
  float ptr_x, ptr_y;  /* canvas px (1920 x 1080) */
  bool ptr_moved;      /* the pointer moved or pressed this frame (the last device the player used) */
} ck_frame_in;

void ck_app_input_init(void);
void ck_app_read(ck_frame_in *in);
/* the device the player used last: true for a pointer (mouse or touch), false for the pad or keys */
bool ck_app_pointer_last(void);

/* the camera: looking at `target` from `dist` away, `pitch` radians down, fov degrees */
typedef struct ck_view { t3_vec3 target; float dist, pitch, yaw, fov; } ck_view;
void ck_camera_set(cw_node cam, ck_view v);
ck_view ck_view_lerp(ck_view a, ck_view b, float k);
cw_rect ck_canvas(void);
cw_vec2 ck_screen(cw_node cam, t3_vec3 world);
/* the bounding rectangle on screen of a card lying at pose p */
cw_rect ck_card_screen(cw_node cam, ck_pose p);

/* the bot (the _auto apps): a queue of steps fed into the raw input (CK_BOT_OFF=1: it presses nothing, a control) */
enum { CK_BOT_WAIT, CK_BOT_PAD, CK_BOT_TAP, CK_BOT_CLICK };
void ck_bot_install(void);                   /* the raw input filter; call in init */
void ck_bot_push(int kind, int frames, uint32_t pad_buttons, float x, float y);
bool ck_bot_idle(void);                      /* nothing queued: plan the next steps */
int ck_bot_steps_done(void);

#endif
