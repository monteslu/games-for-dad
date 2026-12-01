/* Eight Ball's rules: 8-ball as far as it serves the player, ported from the original's rules.lua.
 *
 * Deliberate departures from the tournament rule book, each for the same reason (the player is on a couch with a
 * pad, the TV across the room, and nothing may punish what they could not see coming):
 *
 *   CALLED POCKETS ARE NOT REQUIRED. Any legal pocketing counts.
 *   NO "BEHIND THE HEAD STRING" RESTRICTION after a break scratch. Ball in hand is ball in hand.
 *   THE BREAK CANNOT LOSE. The 8 on the break is a re-rack, never a loss.
 *   SLOP COUNTS AND ALMOST NOTHING IS A FOUL. The only foul is a scratch (the white went in a hole), the one foul a
 *   player can see. Hitting the wrong group first, missing everything, no rail: you lose the turn, nothing more.
 *
 * What is still real: groups are assigned by the first ball pocketed, the table is open until then, a player clears
 * their group before the 8, and putting the 8 down early (or scratching on it) loses the game.
 *
 * Pure: no physics, no rendering. Units are the original's table pixels. */
#ifndef EB_RULES_H
#define EB_RULES_H

#include <stdbool.h>

enum { EB_NONE = 0, EB_SOLIDS = 1, EB_STRIPES = 2, EB_EIGHT = 3 };
enum { EB_PLAYER = 0, EB_CPU = 1 };

/* the group of ball n: 1-7 solids, 9-15 stripes, 8 the eight, 0 (the cue ball) none */
int eb_group_of(int n);
/* balls of a group still on the table (pocketed[n] for n = 0..15) */
int eb_remaining(const bool pocketed[16], int group);
/* a player may shoot at the 8 only once their whole group is gone */
bool eb_on_eight(const bool pocketed[16], int group);
/* the legal target for a seat now: EB_NONE (open table), its group, or EB_EIGHT */
int eb_target_group(const int groups[2], const bool pocketed[16], int seat);
/* is num a legal first contact for this seat (the rules no longer foul on it, the bot and the aim hint use it) */
bool eb_legal_first(const int groups[2], const bool pocketed[16], int seat, int num);

/* what physically happened during a shot */
typedef struct eb_shot {
  int first_hit;        /* first object ball the cue ball touched, -1 none */
  int pocketed[16];     /* the balls that fell, in order (never the cue ball) */
  int npocketed;
  bool cue_scratched;   /* the cue ball fell */
  bool rail_after;      /* any ball hit a cushion after first contact */
  bool is_break;
  int off_table[16];
  int noff;
} eb_shot;

typedef struct eb_verdict {
  bool foul, lose, win, cont, rerack;
  int assigned;         /* a group just became the shooter's (EB_NONE if not) */
  const char *reason;   /* for the on-screen message, or NULL */
} eb_verdict;

/* Judges a completed shot. pocketed[] is the table AFTER the shot (the balls this shot sank already marked), as the
 * original reads state.balls. */
eb_verdict eb_judge(const int groups[2], const bool pocketed[16], int seat, const eb_shot *s);

#endif
