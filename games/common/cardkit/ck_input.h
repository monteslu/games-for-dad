/* cardkit: the family's input idiom (the originals' readEdges / readTaps), pure C so the rules run headless and
 * replay the originals' traces.
 *
 * The whole control scheme is the d-pad and one confirm: south AND east both confirm (CK_BTN_A, CK_BTN_B).
 * Edges are found here from the raw down state, never from a host's "was pressed": a 9-frame (150 ms) debounce
 * per button swallows contact bounce and host flaps, and every press edge stirs the shuffle with its frame
 * number. A pointer press is a tap: its own edge, its own 9-frame window, and it stirs too. The game resolves
 * WHAT the pointer is on (a card, a button) before the tick and passes it as `target`.
 *
 *   ck_input in; ck_input_init(&in);
 *   each 60 Hz tick: ck_input_read(&in, down_bits, pointer_down, target, &rng, host, user);
 *   then: in.edge[CK_BTN_LEFT], ck_input_confirm(&in), in.tap (the tapped target, or CK_TAP_NONE) */
#ifndef CK_INPUT_H
#define CK_INPUT_H

#include <stdbool.h>
#include <stdint.h>

#include "ck_cards.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { CK_BTN_A, CK_BTN_B, CK_BTN_LEFT, CK_BTN_RIGHT, CK_BTN_UP, CK_BTN_DOWN, CK_BTNS };
#define CK_BIT(b) (1u << (b))
#define CK_DEBOUNCE 9
#define CK_TAP_NONE (-1000) /* no tap this frame */
#define CK_TAP_MISS (-1)    /* a tap on nothing (it still stirs and still takes the tap window) */

typedef uint32_t (*ck_host_random)(void *user); /* 1..2^30 */

typedef struct ck_input {
  int64_t frame;
  uint32_t down;                       /* this frame's raw state */
  bool edge[CK_BTNS];
  bool prev[CK_BTNS];
  int64_t last_edge[CK_BTNS];
  bool ptr_prev;
  int64_t last_tap;
  int tap;                             /* the target tapped this frame, CK_TAP_MISS, or CK_TAP_NONE */
} ck_input;

void ck_input_init(ck_input *in);
void ck_input_read(ck_input *in, uint32_t down, bool pointer_down, int target, ck_rng *rng, ck_host_random host,
                   void *user);
static inline bool ck_input_confirm(const ck_input *in) { return in->edge[CK_BTN_A] || in->edge[CK_BTN_B]; }
static inline bool ck_input_confirm_down(const ck_input *in) {
  return (in->down & (CK_BIT(CK_BTN_A) | CK_BIT(CK_BTN_B))) != 0;
}

/* The originals' anim.lua: tweens that run t up by dt and finish when t >= dur, an ease-out cubic between. The
 * rules keep only WHEN a motion ends (it gates the state machine); the view reads each tween's progress to place
 * the card in 3D. Finished tweens report in the originals' order (newest first). */
#define CK_TWEENS_MAX 32
typedef struct ck_tween { int tag; double t, dur; } ck_tween;
typedef struct ck_tweens { ck_tween a[CK_TWEENS_MAX]; int n; } ck_tweens;
typedef void (*ck_tween_done)(int tag, void *user);
void ck_tweens_clear(ck_tweens *tw);
void ck_tweens_add(ck_tweens *tw, int tag, double dur);
void ck_tweens_update(ck_tweens *tw, double dt, ck_tween_done done, void *user);
static inline bool ck_tweens_busy(const ck_tweens *tw) { return tw->n > 0; }
/* the eased progress 0..1 of the tween with this tag (1 when none runs) */
float ck_tweens_progress(const ck_tweens *tw, int tag);
float ck_ease_out(float t);

#ifdef __cplusplus
}
#endif
#endif
