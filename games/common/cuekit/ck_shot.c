/* The cue games' shot (ck_shot.h): the original's aim-and-pull code, shared by both games. */
#include "ck_shot.h"

#include <math.h>
#include <string.h>

void ck_shot_reset(ck_shot *s, double angle) {
  memset(s, 0, sizeof *s);
  s->angle = angle;
  s->arm_drag = true;
}

void ck_shot_begin(ck_shot *s) {
  s->pull = 0;
  s->dragging = false;
}

void ck_shot_next(ck_shot *s) {
  s->dragging = false;
}

void ck_shot_disarm(ck_shot *s) {
  s->dragging = false;
  s->arm_drag = false;
}

void ck_shot_tick(ck_shot *s, const ck_shot_tuning *t, const ck_shot_input *in, double bx, double bz) {
  s->fired = false, s->need_pull = false;
  double a = t->aim_step * t->aim_sign;
  if (in->held_left) s->angle += a;
  if (in->held_right) s->angle -= a;
  if (in->edge_left) s->angle += a;
  if (in->edge_right) s->angle -= a;
  /* held, not tapped, so a shaky thumb cannot overshoot in one press */
  if (in->held_down) s->pull += t->pull_step;
  if (in->held_up) s->pull -= t->pull_step;
  if (in->edge_down) s->pull += t->pull_step;
  if (in->edge_up) s->pull -= t->pull_step;
  /* a drag counts only once the screen has been released since this phase began: a finger left over from the last
   * tap must not read as an aim already under way */
  if (!in->ptr_down) s->arm_drag = true;
  if (in->ptr_down && s->arm_drag) {
    /* measured on the cloth, so the shot is simply the opposite of the drag, whatever the camera does */
    if (in->ptr_on_cloth) {
      double dx = in->ptr_x - bx, dz = in->ptr_z - bz, d = sqrt(dx * dx + dz * dz);
      if (d > t->drag_dead) {
        s->angle = atan2(-dz, -dx);
        s->pull = fmin(s->pull_max, d);
        s->dragging = true;
      }
    }
  } else if (s->dragging) {
    /* the finger lifted: strike with whatever was pulled back */
    s->dragging = false;
    if (s->pull > t->min_pull) {
      s->fired = true, s->fire_angle = s->angle, s->fire_power = s->pull / s->pull_max;
      s->drag_strikes++;
    } else s->pull = 0;
  }
  if (s->pull < 0) s->pull = 0;
  if (s->pull > s->pull_max) s->pull = s->pull_max;
  if (!s->fired && in->confirm && !in->woke) {
    if (s->pull > t->min_pull) {
      s->fired = true, s->fire_angle = s->angle, s->fire_power = s->pull / s->pull_max;
      s->pad_strikes++;
    } else s->need_pull = true;
  }
}

void ck_stick_color(double power, float rgb[3]) {
  static const float NEAR[3] = { 254 / 255.0f, 232 / 255.0f, 214 / 255.0f }, FAR[3] = { 1, 0, 0 };
  float p = (float)(power < 0 ? 0 : power > 1 ? 1 : power);
  for (int i = 0; i < 3; i++) rgb[i] = NEAR[i] + (FAR[i] - NEAR[i]) * p;
}
