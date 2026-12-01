/* tt_flow: the originals' two timers, frame-counted (one tick = one frame at 60 Hz): `pause(frames, fn)` holds the
 * game's input and calls fn when it runs out (only one at a time), and `after(frames, fn)` fires a one-shot
 * alongside (the deal's stagger). Both scale with the speed (a test switch plays at 0.28 as the originals' FAST did).
 * Header-only; one per game. */
#ifndef TT_FLOW_H
#define TT_FLOW_H

#include <math.h>

typedef void (*tt_fn)(int arg);

typedef struct tt_flow {
  float speed;
  int wait;
  tt_fn after_wait;
  int wait_arg;
  struct { int t; tt_fn fn; int arg; } sched[64];
  int nsched;
} tt_flow;

static inline int tt_frames(const tt_flow *f, float frames)
{
  int n = (int)floorf(frames * f->speed);
  return n < 1 ? 1 : n;
}
static inline void tt_pause(tt_flow *f, float frames, tt_fn fn, int arg)
{
  f->wait = tt_frames(f, frames);
  f->after_wait = fn;
  f->wait_arg = arg;
}
static inline void tt_after(tt_flow *f, float frames, tt_fn fn, int arg)
{
  if (f->nsched >= 64) return;
  f->sched[f->nsched].t = tt_frames(f, frames);
  f->sched[f->nsched].fn = fn;
  f->sched[f->nsched].arg = arg;
  f->nsched++;
}
/* run one tick of the one-shots; true while a pause holds the game */
static inline bool tt_flow_tick(tt_flow *f)
{
  for (int i = f->nsched - 1; i >= 0; i--)
    if (--f->sched[i].t <= 0) {
      tt_fn fn = f->sched[i].fn;
      int arg = f->sched[i].arg;
      for (int j = i; j < f->nsched - 1; j++) f->sched[j] = f->sched[j + 1];
      f->nsched--;
      fn(arg);
    }
  if (f->wait > 0) {
    if (--f->wait == 0 && f->after_wait) {
      tt_fn fn = f->after_wait;
      f->after_wait = NULL;
      fn(f->wait_arg);
    }
    return true;
  }
  return false;
}

#endif
