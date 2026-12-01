/* cardkit: input edges and tweens (ck_input.h). */
#include "ck_input.h"

#include <string.h>

#ifdef CK_INPUT_BREAK
extern int ck_debounce_break; /* the rules traces' control: no debounce */
#endif

void ck_input_init(ck_input *in) {
  memset(in, 0, sizeof *in);
  for (int b = 0; b < CK_BTNS; b++) in->last_edge[b] = -100;
  in->last_tap = -100;
  in->tap = CK_TAP_NONE;
}

void ck_input_read(ck_input *in, uint32_t down, bool pointer_down, int target, ck_rng *rng, ck_host_random host,
                   void *user) {
  in->frame++;
  in->down = down;
  for (int b = 0; b < CK_BTNS; b++) {
    bool d = (down & CK_BIT(b)) != 0;
    bool edge = d && !in->prev[b];
    bool bounce = in->frame - in->last_edge[b] < CK_DEBOUNCE;
#ifdef CK_INPUT_BREAK
    if (ck_debounce_break) bounce = false;
#endif
    if (edge && bounce) edge = false; /* inhumanly fast: a bounce */
    if (edge) {
      in->last_edge[b] = in->frame;
      ck_rng_stir(rng, in->frame, host(user));
    }
    in->edge[b] = edge;
    in->prev[b] = d;
  }
  in->tap = CK_TAP_NONE;
  if (pointer_down && !in->ptr_prev && in->frame - in->last_tap >= CK_DEBOUNCE) {
    in->tap = target;
    in->last_tap = in->frame;
    ck_rng_stir(rng, in->frame, host(user));
  }
  in->ptr_prev = pointer_down;
}

void ck_tweens_clear(ck_tweens *tw) { tw->n = 0; }

void ck_tweens_add(ck_tweens *tw, int tag, double dur) {
  if (tw->n < CK_TWEENS_MAX) tw->a[tw->n++] = (ck_tween){ tag, 0, dur };
}

void ck_tweens_update(ck_tweens *tw, double dt, ck_tween_done done, void *user) {
  for (int i = tw->n - 1; i >= 0; i--) {
    ck_tween *a = &tw->a[i];
    a->t += dt;
    if (a->t >= a->dur) {
      int tag = a->tag;
      memmove(&tw->a[i], &tw->a[i + 1], (size_t)(tw->n - i - 1) * sizeof tw->a[0]);
      tw->n--;
      if (done) done(tag, user);
    }
  }
}

float ck_ease_out(float t) {
  if (t < 0) t = 0;
  if (t > 1) t = 1;
  float u = 1 - t;
  return 1 - u * u * u;
}

float ck_tweens_progress(const ck_tweens *tw, int tag) {
  for (int i = 0; i < tw->n; i++)
    if (tw->a[i].tag == tag) return ck_ease_out((float)(tw->a[i].t / tw->a[i].dur));
  return 1;
}
