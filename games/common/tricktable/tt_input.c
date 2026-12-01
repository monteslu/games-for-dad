/* tt_input: see tt_input.h. */
#include "tt_input.h"

#include <string.h>

#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/platform.h"
#include "cartwheel/shell.h"

static cw_action ACT[TT_BTNS];

void tt_input_init(void)
{
  static const char *const NAMES[TT_BTNS] = {"left", "right", "up", "down", "ok"};
  for (int b = 0; b < TT_BTNS; b++) {
    ACT[b] = cw_action_find(NAMES[b]);
    if (ACT[b] < 0) CW_FATAL("tricktable: the project binds no action \"%s\" (assets/project.cwproj)", NAMES[b]);
  }
}

static void canvas_scale(float *sx, float *sy)
{
  int w, h;
  cw_window_size(&w, &h);
  *sx = 1920.0f / (float)(w > 0 ? w : 1920);
  *sy = 1080.0f / (float)(h > 0 ? h : 1080);
}

void tt_input_read(tt_input *in, tt_rng *rng)
{
  in->tick++;
  for (int b = 0; b < TT_BTNS; b++) {
    bool d = false;
    for (int p = 0; p < 4; p++) d |= cw_action_pressed(p, ACT[b]);
    bool edge = d && !in->down[b];
    if (edge && in->tick - in->last_edge[b] < TT_DEBOUNCE && in->last_edge[b]) edge = false;
    if (edge) {
      in->last_edge[b] = in->tick;
      tt_rng_stir(rng, in->tick, (uint32_t)b * 0x9E37u + 1);
      in->presses++;
    }
    in->edge[b] = edge;
    in->down[b] = d;
  }
  /* the pointer: the mouse's left button or any finger; a tap is the rising edge of "anything down" */
  in->tap = false;
  const cw_raw_input *raw = cw_input_raw();
  if (!raw) return;
  float sx, sy;
  canvas_scale(&sx, &sy);
  bool any = false;
  float x = 0, y = 0;
  bool fresh = false, mouse = false;
  if (raw->mouse_present && (raw->mouse_buttons & 1)) {
    any = true;
    x = raw->mouse_x * sx, y = raw->mouse_y * sy;
    fresh |= (raw->mouse_pressed & 1) != 0;
    mouse = true;
  }
  for (int i = 0; i < CW_MAX_TOUCHES; i++) {
    const cw_touch_state *t = &raw->touches[i];
    if (t->active || t->tapped) {
      if (!any || t->tapped) x = t->x * sx, y = t->y * sy, mouse = false;
      any = true;
      fresh |= t->tapped;
    }
  }
  if ((any && !in->ptr_was) || (fresh && !in->ptr_was)) {
    in->tap = true;
    in->tap_x = x, in->tap_y = y;
    in->tap_mouse = mouse;
    in->taps++;
    tt_rng_stir(rng, in->tick, 0x7a9u);
  }
  in->ptr_was = any;
}

bool tt_tapped(const tt_input *in, float x, float y, float w, float h)
{
  return in->tap && in->tap_x >= x && in->tap_x < x + w && in->tap_y >= y && in->tap_y < y + h;
}

/* ── the self-playing seat ── */

typedef struct { int kind, frames; uint32_t buttons; float x, y; } bot_step;
static struct { bot_step q[256]; int n, i, f; bool on; } BOT;

static void bot_filter(cw_raw_input *in, uint64_t frame, void *u)
{
  (void)frame, (void)u;
  if (cw_shell_screen_now() != CW_SHELL_PLAY) return;
  if (cw_debug_paused() && !cw_debug_steps_left()) return;
  in->touches[1].active = in->touches[1].tapped = false;
  in->mouse_buttons &= ~1u, in->mouse_pressed &= ~1u;
  if (BOT.i >= BOT.n) {
    BOT.n = BOT.i = BOT.f = 0;
    return;
  }
  bot_step *s = &BOT.q[BOT.i];
  int w, h;
  cw_window_size(&w, &h);
  float sx = (float)w / 1920.0f, sy = (float)h / 1080.0f;
  switch (s->kind) {
  case TT_BOT_PAD:
    in->pads[0].connected = true;
    in->pads[0].buttons |= s->buttons;
    in->pads[0].pressed |= BOT.f == 0 ? s->buttons : 0;
    break;
  case TT_BOT_TOUCH:
    in->touches[1].active = true, in->touches[1].tapped = BOT.f == 0;
    in->touches[1].x = s->x * sx, in->touches[1].y = s->y * sy;
    break;
  case TT_BOT_MOUSE:
    in->mouse_present = true, in->mouse_x = s->x * sx, in->mouse_y = s->y * sy, in->mouse_buttons |= 1;
    if (BOT.f == 0) in->mouse_pressed |= 1;
    break;
  default: break;
  }
  if (++BOT.f >= s->frames) BOT.f = 0, BOT.i++;
}

void tt_bot_install(void)
{
  BOT.on = true;
  cw_set_raw_input_filter(bot_filter, NULL);
}

void tt_bot_push(int kind, int frames, uint32_t pad_buttons, float x, float y)
{
  if (BOT.n >= 256) CW_FATAL("tricktable bot: the step queue is full");
  BOT.q[BOT.n++] = (bot_step){kind, frames < 1 ? 1 : frames, pad_buttons, x, y};
}

bool tt_bot_idle(void) { return BOT.i >= BOT.n; }

void tt_bot_press(int btn, int hold, int gap)
{
  static const int PAD[TT_BTNS] = {CW_PAD_LEFT, CW_PAD_RIGHT, CW_PAD_UP, CW_PAD_DOWN, CW_PAD_SOUTH};
  tt_bot_push(TT_BOT_PAD, hold, 1u << PAD[btn], 0, 0);
  tt_bot_push(TT_BOT_WAIT, gap, 0, 0, 0);
}

void tt_bot_tap(float x, float y, int gap)
{
  tt_bot_push(TT_BOT_TOUCH, 3, 0, x, y);
  tt_bot_push(TT_BOT_WAIT, gap, 0, 0, 0);
}

void tt_bot_click(float x, float y, int gap)
{
  tt_bot_push(TT_BOT_MOUSE, 3, 0, x, y);
  tt_bot_push(TT_BOT_WAIT, gap, 0, 0, 0);
}
