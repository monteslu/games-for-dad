/* cardkit: clay poker chips (39 mm across, 3.3 mm thick, in table units), stacked. A stack is one mesh: a cylinder
 * whose rim wears a chip's stripes once per chip and whose top wears the chip's face, so a tall stack costs what a
 * single chip does. A pile shows an amount of money as stacks of $100 (black), $25 (green) and $5 (red), in a row.
 *
 *   ck_pile p; ck_pile_init(&p, parent, at, 0.0f);
 *   ck_pile_set(&p, 1000);              // stacks for $1000, rebuilt only when the amount changes */
#ifndef CK_CHIPS_H
#define CK_CHIPS_H

#include "cartwheel/render3d.h"
#include "cartwheel/scene.h"

#define CK_CHIP_R 0.195f
#define CK_CHIP_T 0.033f
#define CK_STACK_MAX 20
#define CK_PILE_STACKS 12
enum { CK_CHIP_5, CK_CHIP_25, CK_CHIP_100, CK_CHIP_KINDS };

int ck_chip_value(int kind);
/* a stack of `count` chips (0: hidden) standing on its node's origin */
cw_node ck_stack_new(cw_node parent, const char *name, int kind, int count);
void ck_stack_set(cw_node stack, int kind, int count);

typedef struct ck_pile {
  cw_node root;
  cw_node stack[CK_PILE_STACKS];
  int kind[CK_PILE_STACKS], count[CK_PILE_STACKS];
  int amount;
  float spacing;   /* between stacks (0.42) */
  bool cluster;    /* a pot: stacks in a loose cluster instead of a row */
  int per_row;     /* > 0: a block centred on the origin, this many stacks a row, the rows toward +z */
  int max_stacks;  /* > 0: at most this many stacks; a bigger amount makes them taller (up to CK_STACK_MAX chips) */
  int ground[CK_PILE_STACKS], ground_root; /* their grounding entries (ck_ground.h) */
} ck_pile;
void ck_pile_init(ck_pile *p, cw_node parent, t3_vec3 at, float yaw);
void ck_pile_set(ck_pile *p, int amount);
/* a pile in the air (chips flying to the pot) is left out of the grounding check */
void ck_pile_grounded(ck_pile *p, bool on);
/* the amount a player's pile shows: `amount`, or CK_TEST_BANK=<dollars> (a look check of a big stack, the rules
 * untouched) */
int ck_pile_shown(int amount);
/* how many chips a pile of `amount` shows of each kind (the breakdown ck_pile_set uses) */
void ck_pile_breakdown(int amount, int out[CK_CHIP_KINDS]);

#endif
