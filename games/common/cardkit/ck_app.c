/* cardkit: the apps' shared input, camera and bot (ck_app.h). */
#include "ck_app.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cartwheel/core.h"
#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/shell.h"
#include "ck_input.h"

static cw_action A_LEFT, A_RIGHT, A_UP, A_DOWN, A_CONFIRM;
static bool ptr_last;
static float last_x = -1, last_y = -1;

void ck_app_input_init(void) {
  A_LEFT = cw_action_find("move_left"), A_RIGHT = cw_action_find("move_right");
  A_UP = cw_action_find("move_up"), A_DOWN = cw_action_find("move_down");
  A_CONFIRM = cw_action_find("confirm");
  if (A_LEFT < 0 || A_RIGHT < 0 || A_UP < 0 || A_DOWN < 0 || A_CONFIRM < 0)
    CW_FATAL("cardkit: the project's input map needs move_left, move_right, move_up, move_down and confirm");
}

static bool held(cw_action a) {
  for (int p = 0; p < 4; p++)
    if (cw_action_pressed(p, a)) return true;
  return false;
}

void ck_app_read(ck_frame_in *in) {
  memset(in, 0, sizeof *in);
  if (held(A_CONFIRM)) in->down |= CK_BIT(CK_BTN_A);
  if (held(A_LEFT)) in->down |= CK_BIT(CK_BTN_LEFT);
  if (held(A_RIGHT)) in->down |= CK_BIT(CK_BTN_RIGHT);
  if (held(A_UP)) in->down |= CK_BIT(CK_BTN_UP);
  if (held(A_DOWN)) in->down |= CK_BIT(CK_BTN_DOWN);
  if (in->down) ptr_last = false;
  const cw_raw_input *raw = cw_input_raw();
  in->ptr_x = last_x, in->ptr_y = last_y;
  if (!raw) return;
  int w = 1920, h = 1080;
  cw_window_size(&w, &h);
  float sx = 1920.0f / (float)(w > 0 ? w : 1920), sy = 1080.0f / (float)(h > 0 ? h : 1080);
  /* every finger and the mouse: the first that is down is the pointer (the originals polled all ten slots) */
  for (int i = 0; i < CW_MAX_TOUCHES; i++) {
    const cw_touch_state *t = &raw->touches[i];
    if (t->active || t->tapped) {
      in->ptr_down = true, in->ptr_x = t->x * sx, in->ptr_y = t->y * sy, in->ptr_moved = true;
      break;
    }
  }
  if (!in->ptr_down && raw->mouse_present && !raw->mouse_from_touch) {
    float mx = raw->mouse_x * sx, my = raw->mouse_y * sy;
    bool down = (raw->mouse_buttons & 1) || (raw->mouse_pressed & 1);
    if (down || fabsf(mx - last_x) > 2 || fabsf(my - last_y) > 2) in->ptr_moved = true;
    in->ptr_down = down, in->ptr_x = mx, in->ptr_y = my;
  }
  if (in->ptr_moved) ptr_last = true;
  last_x = in->ptr_x, last_y = in->ptr_y;
}

bool ck_app_pointer_last(void) { return ptr_last; }

/* ── the camera ── */
void ck_camera_set(cw_node cam, ck_view v) {
  float cp = cosf(v.pitch), sp = sinf(v.pitch);
  t3_vec3 eye = { v.target.x + sinf(v.yaw) * cp * v.dist, v.target.y + sp * v.dist, v.target.z + cosf(v.yaw) * cp * v.dist };
  cw_node3d_set_position(cam, eye);
  cw_node3d_look_at(cam, v.target, (t3_vec3){ 0, 1, 0 });
  cw_node_set(cam, "fov", cw_val_float(v.fov));
}
ck_view ck_view_lerp(ck_view a, ck_view b, float k) {
  return (ck_view){ { a.target.x + (b.target.x - a.target.x) * k, a.target.y + (b.target.y - a.target.y) * k,
                      a.target.z + (b.target.z - a.target.z) * k },
                    a.dist + (b.dist - a.dist) * k, a.pitch + (b.pitch - a.pitch) * k, a.yaw + (b.yaw - a.yaw) * k,
                    a.fov + (b.fov - a.fov) * k };
}
cw_rect ck_canvas(void) { return cw_rect_make(0, 0, 1920, 1080); }
cw_vec2 ck_screen(cw_node cam, t3_vec3 w) {
  float d;
  return cw_camera3d_world_to_screen(cam, ck_canvas(), w, &d);
}

static t3_vec3 qrot(t3_quat q, t3_vec3 v) {
  t3_vec3 u = { q.x, q.y, q.z };
  float s = q.w;
  float uv = u.x * v.x + u.y * v.y + u.z * v.z, uu = u.x * u.x + u.y * u.y + u.z * u.z;
  t3_vec3 c = { u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x };
  return (t3_vec3){ 2 * uv * u.x + (s * s - uu) * v.x + 2 * s * c.x, 2 * uv * u.y + (s * s - uu) * v.y + 2 * s * c.y,
                    2 * uv * u.z + (s * s - uu) * v.z + 2 * s * c.z };
}

cw_rect ck_card_screen(cw_node cam, ck_pose p) {
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (int i = 0; i < 4; i++) {
    t3_vec3 c = { (i & 1 ? 0.5f : -0.5f) * CK_CARD_W, 0, (i & 2 ? 0.5f : -0.5f) * CK_CARD_H };
    t3_vec3 r = qrot(p.rot, c);
    cw_vec2 s = ck_screen(cam, (t3_vec3){ p.pos.x + r.x, p.pos.y + r.y, p.pos.z + r.z });
    x0 = fminf(x0, s.x), y0 = fminf(y0, s.y), x1 = fmaxf(x1, s.x), y1 = fmaxf(y1, s.y);
  }
  return cw_rect_make(x0, y0, x1 - x0, y1 - y0);
}

/* ── the bot ── */
typedef struct { int kind, frames; uint32_t buttons; float x, y; } bot_step;
static struct { bot_step q[64]; int n, i, f, done; } BOT;

void ck_bot_push(int kind, int frames, uint32_t buttons, float x, float y) {
  if (BOT.i >= BOT.n) BOT.n = BOT.i = BOT.f = 0; /* drained: start the queue over */
  if (BOT.n >= 64) CW_FATAL("ck_bot: the queue is full");
  BOT.q[BOT.n++] = (bot_step){ kind, frames, buttons, x, y };
}
bool ck_bot_idle(void) { return BOT.i >= BOT.n; }
int ck_bot_steps_done(void) { return BOT.done; }

static void bot_filter(cw_raw_input *in, uint64_t frame, void *u) {
  (void)frame, (void)u;
  if (getenv("CK_BOT_OFF")) return; /* the play gates' control: the bot presses nothing */
  if (cw_debug_paused() && !cw_debug_steps_left()) return;
  in->touches[1].active = in->touches[1].tapped = false;
  in->mouse_buttons &= ~1u, in->mouse_pressed &= ~1u;
  if (BOT.i >= BOT.n) {
    BOT.n = BOT.i = BOT.f = 0;
    return;
  }
  bot_step *s = &BOT.q[BOT.i];
  int w = 1920, h = 1080;
  cw_window_size(&w, &h);
  float sx = (float)w / 1920.0f, sy = (float)h / 1080.0f;
  switch (s->kind) {
  case CK_BOT_PAD: in->pads[0].buttons |= s->buttons, in->pads[0].pressed |= BOT.f == 0 ? s->buttons : 0; break;
  case CK_BOT_TAP:
    in->touches[1].active = true, in->touches[1].tapped = BOT.f == 0;
    in->touches[1].x = s->x * sx, in->touches[1].y = s->y * sy;
    break;
  case CK_BOT_CLICK:
    in->mouse_x = s->x * sx, in->mouse_y = s->y * sy, in->mouse_buttons |= 1, in->mouse_present = true;
    if (BOT.f == 0) in->mouse_pressed |= 1;
    break;
  default: break;
  }
  if (++BOT.f >= s->frames) BOT.f = 0, BOT.i++, BOT.done++;
}

void ck_bot_install(void) { cw_set_raw_input_filter(bot_filter, NULL); }
