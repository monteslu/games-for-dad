/* pinochle: four-handed partnership pinochle in the card room. You (south) and PARTNER (north) against WEST and EAST:
 * 48 cards, bid for the contract, name trump, the pass (four across and four back), meld laid down and named for
 * you, then twelve tricks. First team to 1500.
 *
 * Shaped after spades on purpose (same seats, same controls, same room), because the point of a second trick game
 * is that it feels like the one already known. The rules, meld, scoring and CPU are rules.c (checked line for line
 * against the original Lua game); this file is the original's main.lua, state for state and frame for frame, drawn
 * in 3D (games/common/tricktable).
 *
 * Controls: left and right move the gold cursor, either confirm button bids, names, picks or plays. In the pass,
 * confirm picks a card (it rises with a PASS mark) and up sends the four. Cards you may not play are dimmed, never
 * hidden. Touch and mouse are an equal path everywhere: tap a card, then PLAY (or SEND); the big panels' thirds and
 * boxes take taps; any tap dismisses a result.
 *
 *   pinochle        the game
 *   pinochle_auto   the self-playing cart: a CPU plays your seat through the pad, the touch screen and the mouse
 *
 * Test switches (cw_test_env): TT_FAST=1 (0.28 of the time), PINOCHLE_SEED=<n>, TT_BOT_OFF=1 (the self-playing seat
 * presses nothing: its control), TT_TEST_ILLEGAL=1 and TT_TEST_FLOAT=1 (a forbidden card from a CPU, books hanging in the
 * air: the other controls of tests/tricks-play.mjs), BK_NO_HUD=1 (the room alone, for the launcher art). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardkit/bk_shell.h"
#include "cartwheel/debug.h"
#include "cartwheel/input.h"
#include "cartwheel/platform.h"
#include "cartwheel/project.h"
#include "cartwheel/prompt.h"
#include "cartwheel/render3d.h"
#include "cartwheel/scene_file.h"
#include "cartwheel/shell.h"
#include "rules.h"
#include "tt_flow.h"
#include "tt_hud.h"
#include "tt_input.h"
#include "tt_sound.h"
#include "tt_table.h"

#ifndef TT_AUTO
#define TT_AUTO 0
#endif

enum { S_IDLE = 1, S_DEALING, S_BID_WAIT, S_BID_PICK, S_TRUMP_PICK, S_MELD_SHOW, S_CPU_THINK, S_PLAY_PICK, S_ANIM_PLAY, S_TRICK_PAUSE,
       S_SWEEP, S_HAND_RESULT, S_GAME_OVER, S_PASS_PICK, S_PASS_WAIT };

static const cw_rect PLAY_BTN = {1540, 440, 220, 110};
static const cw_rect DEAL_BTN = {810, 500, 300, 96};
static const cw_rect BID_LEFT = {580, 250, 240, 300}, BID_RIGHT = {1100, 250, 240, 300};
static cw_rect trump_box(int i) { return cw_rect_make(560 + (float)i * 210, 380, 190, 200); }

#define NCARDS PN_DECK

static struct {
  pn_game g;
  tt_rng rng;
  tt_flow flow;
  tt_input in;
  int state;
  bool in_match, confirm_held;
  bool dealt[NCARDS];
  int deal_order[NCARDS];
  int landed;
  int8_t pile_seat[NCARDS], pile_book[NCARDS], pile_sub[NCARDS];
  bool piled[NCARDS];
  int books_taken[4];
  char announce[64];
  cw_color announce_c;
  int ring_seat;
  int bid_sel, suggested, trump_sel;
  bool pass_sel[PN_MAX_HAND];
  int pass_dir; /* 1 send (we are the partner), 2 return (we declared) */
  int legal[PN_MAX_HAND], nlegal, focus;
  int mood;
  int pending_pts, pending_team; /* the trick's points, shown from its pause (the original adds them there) */
  bool game_over_pending;
  int over_us, over_them, over_we_win;
  /* debug */
  int32_t d_state, d_tricks, d_hands, d_score[2], d_pad_plays, d_tap_plays, d_click_plays, d_plays, d_illegal, d_games, d_focus,
      d_bid_sel, d_presses, d_taps, d_low_contrast, d_sounds, d_passes, d_trumps_named, d_deals, d_meld[2], d_sizes_bad;
  uint32_t d_rng;
} G;

static int card_id(pn_card c) { return c.suit * 12 + (c.rank - 1) * 2 + (c.copy - 1); }
static int face_of(int id)
{
  static const int STD[7] = {0, 9, 11, 12, 13, 10, 14}; /* PN_9 .. PN_A as ranks 2..14 */
  int suit = id / 12, rank = (id % 12) / 2 + 1;
  return suit * 13 + STD[rank] - 2;
}

static void announce(const char *s, cw_color c)
{
  snprintf(G.announce, sizeof G.announce, "%s", s);
  G.announce_c = c;
}

static int count_sel(void)
{
  int n = 0;
  for (int i = 0; i < G.g.n[TT_SOUTH]; i++) n += G.pass_sel[i];
  return n;
}

/* ── the table ── */
static void sync_cards(void)
{
  int where[NCARDS], seat[NCARDS], slot[NCARDS], n[NCARDS], sub[NCARDS];
  for (int id = 0; id < NCARDS; id++) where[id] = TT_AT_DECK, seat[id] = 0, slot[id] = NCARDS - 1 - G.deal_order[id], n[id] = 0, sub[id] = 0;
  for (int s = 0; s < 4; s++)
    for (int i = 0; i < G.g.n[s]; i++) {
      int id = card_id(G.g.hand[s][i]);
      if (G.dealt[id]) where[id] = TT_AT_HAND, seat[id] = s, slot[id] = i, n[id] = G.g.n[s];
    }
  for (int k = 0; k < G.g.ntrick; k++) {
    int id = card_id(G.g.trick[k].card);
    where[id] = TT_AT_TRICK, seat[id] = G.g.trick[k].seat, slot[id] = k, n[id] = G.g.ntrick;
  }
  for (int id = 0; id < NCARDS; id++)
    if (G.piled[id]) where[id] = TT_AT_PILE, seat[id] = G.pile_seat[id], slot[id] = G.pile_book[id], sub[id] = G.pile_sub[id];
  for (int id = 0; id < NCARDS; id++) tt_table_put(id, where[id], seat[id], slot[id], n[id], sub[id]);
  /* the cursor (gold), the picks (lifted), the unplayable (dimmed), the trick's winner (blue) */
  int focus_id = -1;
  if (G.state == S_PLAY_PICK && G.nlegal) focus_id = card_id(G.g.hand[TT_SOUTH][G.legal[G.focus]]);
  if (G.state == S_PASS_PICK && G.focus < G.g.n[TT_SOUTH]) focus_id = card_id(G.g.hand[TT_SOUTH][G.focus]);
  for (int id = 0; id < NCARDS; id++) tt_table_lift(id, G.state == S_PLAY_PICK && id == focus_id), tt_table_dim(id, false);
  for (int i = 0; i < G.g.n[TT_SOUTH]; i++) {
    int id = card_id(G.g.hand[TT_SOUTH][i]);
    if (G.state == S_PASS_PICK && G.pass_sel[i]) tt_table_lift(id, true);
    if (G.state == S_PLAY_PICK) {
      bool ok = false;
      for (int k = 0; k < G.nlegal; k++) ok |= G.legal[k] == i;
      tt_table_dim(id, !ok);
    }
  }
  for (int id = 0; id < NCARDS; id++) {
    bool winner = false;
    if (G.ring_seat >= 0)
      for (int k = 0; k < G.g.ntrick; k++)
        if (G.g.trick[k].seat == G.ring_seat && card_id(G.g.trick[k].card) == id) winner = true;
    tt_table_ring(id, id == focus_id ? TT_RING_GOLD : winner ? TT_RING_BLUE : TT_RING_NONE);
  }
}

/* ── the hand ── */
static void advance_turn(int arg);
static void end_trick(void);
static void begin_return(int arg);
static void finish_pass(int arg);

static void lay_meld(void)
{
  pn_lay_meld(&G.g);
  G.announce[0] = 0;
  tt_sound_play(TT_SND_CHIPS, 0.7f);
  G.state = S_MELD_SHOW;
  G.confirm_held = true;
}

static void finish_pass(int arg)
{
  (void)arg;
  G.pass_dir = 0;
  memset(G.pass_sel, 0, sizeof G.pass_sel);
  G.announce[0] = 0;
  /* every hand must be back to twelve: a pass that dropped or doubled a card shows here, not mid-trick */
  for (int s = 0; s < 4; s++)
    if (G.g.n[s] != PN_HAND) {
      char line[48];
      snprintf(line, sizeof line, "PASS ERROR: SEAT %d HAS %d", s + 1, G.g.n[s]);
      announce(line, TT_LOSS);
      G.d_sizes_bad++;
    }
  lay_meld();
}

static void cpu_send(int arg)
{
  (void)arg;
  int partner = tt_partner(G.g.declarer), idx[PN_PASS_N];
  pn_choose_pass(G.g.hand[partner], G.g.n[partner], G.g.trump, idx);
  pn_pass_cards(&G.g, partner, G.g.declarer, idx);
  tt_sound_play(TT_SND_DEAL, 0.8f);
  G.d_passes++;
  begin_return(0);
}

static void begin_pass(int arg)
{
  (void)arg;
  memset(G.pass_sel, 0, sizeof G.pass_sel);
  int partner = tt_partner(G.g.declarer);
  if (partner == TT_SOUTH) {
    G.pass_dir = 1;
    G.announce[0] = 0;
    G.focus = 0;
    G.state = S_PASS_PICK;
  } else {
    G.pass_dir = 0;
    G.state = S_PASS_WAIT;
    char line[48];
    snprintf(line, sizeof line, "%s IS PASSING", tt_seat_name(partner));
    announce(line, TT_QUIET);
    tt_pause(&G.flow, 50, cpu_send, 0);
  }
}

static void cpu_return(int arg)
{
  (void)arg;
  int idx[PN_PASS_N];
  pn_choose_return(G.g.hand[G.g.declarer], G.g.n[G.g.declarer], G.g.trump, idx);
  pn_pass_cards(&G.g, G.g.declarer, tt_partner(G.g.declarer), idx);
  tt_sound_play(TT_SND_DEAL, 0.8f);
  G.d_passes++;
  finish_pass(0);
}

static void begin_return(int arg)
{
  (void)arg;
  memset(G.pass_sel, 0, sizeof G.pass_sel);
  if (G.g.declarer == TT_SOUTH) {
    G.pass_dir = 2;
    G.announce[0] = 0;
    pn_sort_hand(G.g.hand[TT_SOUTH], G.g.n[TT_SOUTH], G.g.trump);
    G.focus = 0;
    G.state = S_PASS_PICK;
  } else {
    G.pass_dir = 0;
    G.state = S_PASS_WAIT;
    char line[48];
    snprintf(line, sizeof line, "%s IS PASSING BACK", tt_seat_name(G.g.declarer));
    announce(line, TT_QUIET);
    tt_pause(&G.flow, 50, cpu_return, 0);
  }
}

static void after_bid(int arg)
{
  (void)arg;
  if (G.g.declarer == TT_SOUTH) {
    G.trump_sel = 0;
    G.state = S_TRUMP_PICK;
  } else {
    int d = G.g.declarer, trump = G.g.want_trump[d] >= 0 ? G.g.want_trump[d] : pn_best_trump(G.g.hand[d], G.g.n[d], NULL);
    pn_name_trump(&G.g, trump);
    G.d_trumps_named++;
    char line[48];
    snprintf(line, sizeof line, "%s NAMES %s", tt_seat_name(d), tt_suit_name(trump));
    announce(line, TT_WHITE);
    tt_sound_play(TT_SND_PLACE, 0.8f);
    tt_pause(&G.flow, 40, begin_pass, 0);
  }
}

static int human_suggestion(void)
{
  int suit;
  int s = pn_suggest_bid(G.g.hand[TT_SOUTH], G.g.n[TT_SOUTH], 0.0, G.g.high_bid, &suit);
  return s;
}

static void bid_pick_begin(int arg)
{
  (void)arg;
  int s = human_suggestion();
  G.suggested = s ? s : PN_MIN_BID;
  int floor_ = (G.g.high_bid ? G.g.high_bid : PN_MIN_BID - PN_BID_STEP) + PN_BID_STEP;
  G.bid_sel = G.suggested > floor_ ? G.suggested : floor_;
  G.state = S_BID_PICK;
}

static void bid_step(int i)
{
  int seat = pn_bid_order(i), suit = -1;
  int b = pn_suggest_bid(G.g.hand[seat], G.g.n[seat], PN_AGGRO[seat], G.g.high_bid, &suit);
  if (b) G.g.want_trump[seat] = suit;
  pn_bid(&G.g, seat, b);
  char line[48];
  if (b) snprintf(line, sizeof line, "%s BIDS %d", tt_seat_name(seat), b), announce(line, TT_WHITE);
  else snprintf(line, sizeof line, "%s PASSES", tt_seat_name(seat)), announce(line, TT_QUIET);
  tt_sound_play(TT_SND_PLACE, 0.7f);
  if (i + 1 < 3) tt_pause(&G.flow, 44, bid_step, i + 1);
  else tt_pause(&G.flow, 38, bid_pick_begin, 0);
}

static void begin_bidding(void)
{
  G.state = S_BID_WAIT;
  tt_pause(&G.flow, 44, bid_step, 0);
}

static void deal_land(int n)
{
  (void)n;
  G.landed++;
  if (G.landed % 4 == 0) tt_sound_play(TT_SND_DEAL, 0.8f);
  if (G.landed == NCARDS) begin_bidding();
}

/* four at a time, which is how pinochle is dealt: packets, not one card round the table twelve times */
static int dealt_card_at(int n)
{
  static const int SEAT[4] = {TT_WEST, TT_NORTH, TT_EAST, TT_SOUTH};
  int packet = n / 16, within = n % 16, seat = SEAT[within / 4], k = within % 4;
  return card_id(G.g.hand[seat][packet * 4 + k]);
}

static void deal_fly(int n)
{
  G.dealt[dealt_card_at(n)] = true;
  tt_after(&G.flow, 0.30f * 60.0f, deal_land, n);
}

static void start_hand(void)
{
  pn_card deck[PN_DECK], hands[4][PN_HAND];
  pn_new_deck(deck, &G.rng);
  int top = PN_DECK;
  for (int s = 0; s < 4; s++)
    for (int k = 0; k < PN_HAND; k++) hands[s][k] = deck[--top];
  pn_deal(&G.g, hands);
  memset(G.dealt, 0, sizeof G.dealt);
  memset(G.piled, 0, sizeof G.piled);
  memset(G.books_taken, 0, sizeof G.books_taken);
  for (int n = 0; n < NCARDS; n++) G.deal_order[dealt_card_at(n)] = n;
  G.announce[0] = 0;
  G.ring_seat = -1;
  G.mood = 0;
  G.landed = 0;
  G.nlegal = 0;
  G.pending_pts = 0;
  tt_sound_play(TT_SND_SHUFFLE, 1);
  G.state = S_DEALING;
  G.d_deals++;
  for (int n = 0; n < NCARDS; n++) tt_after(&G.flow, (float)(3 * n + 1), deal_fly, n);
}

static void play_landed(int seat)
{
  tt_sound_play(TT_SND_PLACE, 0.8f);
  if (G.g.ntrick == 4) end_trick();
  else {
    G.g.turn = tt_next(seat);
    advance_turn(0);
  }
}

static void play_card(int seat, int idx)
{
  if (G.g.ntrick == 0) G.announce[0] = 0;
  pn_play_card(&G.g, idx);
  if (G.g.ntrick < 4) G.g.turn = seat;
  G.state = S_ANIM_PLAY;
  G.d_plays++;
  tt_pause(&G.flow, 0.32f * 60.0f, play_landed, seat);
}

static void cpu_play(int seat)
{
  int idx = pn_bot_play(&G.g, seat);
  int legal[PN_MAX_HAND], nl = pn_legal_now(&G.g, legal);
  /* TT_TEST_ILLEGAL=1: the CPU plays a card the rules forbid when it holds one (the illegal-play check's control) */
  if (cw_test_env("TT_TEST_ILLEGAL"))
    for (int i = 0; i < G.g.n[seat]; i++) {
      bool legal_i = false;
      for (int k = 0; k < nl; k++) legal_i |= legal[k] == i;
      if (!legal_i) {
        idx = i;
        break;
      }
    }
  bool ok = false;
  for (int k = 0; k < nl; k++) ok |= legal[k] == idx;
  if (!ok) G.d_illegal++;
  play_card(seat, idx);
}

static void advance_turn(int arg)
{
  (void)arg;
  if (G.g.turn == TT_SOUTH) {
    G.nlegal = pn_legal_now(&G.g, G.legal);
    G.focus = 0;
    G.state = S_PLAY_PICK;
  } else {
    G.state = S_CPU_THINK;
    int lua = G.g.turn + 1;
    tt_pause(&G.flow, (float)(28 + (lua * 7) % 14), cpu_play, G.g.turn);
  }
}

static void score_hand(void)
{
  int dt = tt_team(G.g.declarer);
  int us = G.g.result[0].delta;
  G.mood = us > 0 ? 1 : us < 0 ? -1 : 0;
  if (us > 0) {
    tt_sound_play(TT_SND_WIN, 1);
    cw_input_rumble(0, 0.25f, 0.45f, 260);
  }
  int w = pn_winner(G.g.score, dt);
  G.game_over_pending = w >= 0;
  if (w >= 0) G.over_us = G.g.score[0], G.over_them = G.g.score[1], G.over_we_win = w == 0;
  G.state = S_HAND_RESULT;
  G.confirm_held = true;
  G.d_hands++;
}

static void sweep_done(int winner)
{
  (void)winner;
  pn_take_trick(&G.g);
  G.pending_pts = 0;
  G.ring_seat = -1;
  G.announce[0] = 0;
  if (pn_hand_over(&G.g)) score_hand();
  else tt_pause(&G.flow, 12, advance_turn, 0);
}

static void sweep_start(int winner)
{
  G.state = S_SWEEP;
  int book = G.books_taken[winner]++;
  for (int k = 0; k < G.g.ntrick; k++) {
    int id = card_id(G.g.trick[k].card);
    G.piled[id] = true, G.pile_seat[id] = (int8_t)winner, G.pile_book[id] = (int8_t)book, G.pile_sub[id] = (int8_t)k;
  }
  tt_pause(&G.flow, 0.28f * 60.0f, sweep_done, winner);
}

static void end_trick(void)
{
  int winner = G.g.trick[pn_winning_play(G.g.trick, G.g.ntrick, G.g.trump)].seat;
  G.ring_seat = winner;
  int pts = 0;
  for (int k = 0; k < G.g.ntrick; k++) pts += pn_counter(G.g.trick[k].card);
  if (G.g.tricks_played == PN_HAND - 1) pts += PN_LAST_TRICK;
  G.pending_pts = pts, G.pending_team = tt_team(winner);
  char line[48];
  if (pts > 0) snprintf(line, sizeof line, "%s %s  +%d", tt_seat_name(winner), winner == TT_SOUTH ? "TAKE IT" : "TAKES IT", pts);
  else snprintf(line, sizeof line, "%s %s", tt_seat_name(winner), winner == TT_SOUTH ? "TAKE IT" : "TAKES IT");
  announce(line, tt_team(winner) == 0 ? TT_WIN : TT_QUIET);
  tt_sound_play(TT_SND_CHIPS, 0.7f);
  G.state = S_TRICK_PAUSE;
  tt_pause(&G.flow, 58, sweep_start, winner);
}

static void send_pass(void)
{
  int idx[PN_PASS_N], k = 0;
  for (int i = 0; i < G.g.n[TT_SOUTH] && k < PN_PASS_N; i++)
    if (G.pass_sel[i]) idx[k++] = i;
  int other = G.pass_dir == 1 ? G.g.declarer : tt_partner(G.g.declarer);
  bool send = G.pass_dir == 1;
  pn_pass_cards(&G.g, TT_SOUTH, other, idx);
  memset(G.pass_sel, 0, sizeof G.pass_sel);
  G.focus = 0;
  tt_sound_play(TT_SND_DEAL, 0.8f);
  G.d_passes++;
  G.state = S_PASS_WAIT;
  tt_pause(&G.flow, 24, send ? begin_return : finish_pass, 0);
}

/* ── the self-playing seat (pinochle_auto) ── */
static int bot_turns;
static void bot_tap(float x, float y, int gap)
{
  if (bot_turns % 3 == 2) tt_bot_click(x, y, gap);
  else tt_bot_tap(x, y, gap);
}
static void bot_think(void)
{
  if (!TT_AUTO || cw_test_env("TT_BOT_OFF") || !tt_bot_idle() || G.flow.wait > 0) return;
  bool touch = bot_turns % 2 == 1;
  cw_vec2 play = cw_v2(PLAY_BTN.x + PLAY_BTN.w * 0.5f, PLAY_BTN.y + PLAY_BTN.h * 0.5f);
  switch (G.state) {
  case S_IDLE:
  case S_HAND_RESULT:
  case S_GAME_OVER:
  case S_MELD_SHOW:
    if (G.confirm_held) return;
    tt_bot_push(TT_BOT_WAIT, 40, 0, 0, 0);
    if (touch) bot_tap(G.state == S_IDLE ? DEAL_BTN.x + DEAL_BTN.w * 0.5f : 960, G.state == S_IDLE ? DEAL_BTN.y + DEAL_BTN.h * 0.5f : 700, 30);
    else tt_bot_press(TT_BTN_OK, 4, 30);
    bot_turns++;
    break;
  case S_BID_PICK: {
    int want = human_suggestion(), floor_ = pn_bid_floor(&G.g);
    int target = want ? want : floor_ - PN_BID_STEP; /* below the floor is the pass */
    if (target < floor_ - PN_BID_STEP) target = floor_ - PN_BID_STEP;
    int steps = (target - G.bid_sel) / PN_BID_STEP;
    tt_bot_push(TT_BOT_WAIT, 30, 0, 0, 0);
    for (int k = 0; k < (steps < 0 ? -steps : steps); k++) {
      if (touch) bot_tap(steps < 0 ? BID_LEFT.x + 100 : BID_RIGHT.x + 100, BID_LEFT.y + 150, 14);
      else tt_bot_press(steps < 0 ? TT_BTN_LEFT : TT_BTN_RIGHT, 3, 14);
    }
    if (touch) bot_tap(play.x, play.y, 30);
    else tt_bot_press(TT_BTN_OK, 3, 30);
    bot_turns++;
    break;
  }
  case S_TRUMP_PICK: {
    int want = pn_best_trump(G.g.hand[TT_SOUTH], G.g.n[TT_SOUTH], NULL);
    tt_bot_push(TT_BOT_WAIT, 30, 0, 0, 0);
    if (touch) {
      cw_rect b = trump_box(want);
      bot_tap(b.x + b.w * 0.5f, b.y + b.h * 0.5f, 14);
      bot_tap(play.x, play.y, 30);
    } else {
      for (int s = G.trump_sel; s != want; s = (s + 1) % 4) tt_bot_press(TT_BTN_RIGHT, 3, 14);
      tt_bot_press(TT_BTN_OK, 3, 30);
    }
    bot_turns++;
    break;
  }
  case S_PASS_PICK: {
    int idx[PN_PASS_N], n = G.g.n[TT_SOUTH];
    if (G.pass_dir == 1) pn_choose_pass(G.g.hand[TT_SOUTH], n, G.g.trump, idx);
    else pn_choose_return(G.g.hand[TT_SOUTH], n, G.g.trump, idx);
    tt_bot_push(TT_BOT_WAIT, 30, 0, 0, 0);
    int f = G.focus;
    for (int k = 0; k < PN_PASS_N; k++) {
      if (touch) {
        cw_rect r = tt_table_hand_rect(card_id(G.g.hand[TT_SOUTH][idx[k]]));
        bot_tap(r.x + 24, r.y + r.h * 0.6f, 16);
      } else {
        while (f != idx[k]) tt_bot_press(TT_BTN_RIGHT, 3, 13), f = (f + 1) % n;
        tt_bot_press(TT_BTN_OK, 3, 16);
      }
    }
    if (touch) bot_tap(play.x, play.y, 30);
    else tt_bot_press(TT_BTN_UP, 3, 30);
    bot_turns++;
    break;
  }
  case S_PLAY_PICK: {
    int want = pn_bot_play(&G.g, TT_SOUTH), pos = -1;
    for (int k = 0; k < G.nlegal; k++)
      if (G.legal[k] == want) pos = k;
    if (pos < 0) pos = 0, G.d_illegal++;
    tt_bot_push(TT_BOT_WAIT, 24, 0, 0, 0);
    if (touch) {
      cw_rect r = tt_table_hand_rect(card_id(G.g.hand[TT_SOUTH][G.legal[pos]]));
      bot_tap(r.x + 24, r.y + r.h * 0.5f, 16);
      bot_tap(play.x, play.y, 30);
    } else {
      for (int f = G.focus; f != pos; f = (f + 1) % G.nlegal) tt_bot_press(TT_BTN_RIGHT, 3, 14);
      tt_bot_press(TT_BTN_OK, 3, 30);
    }
    bot_turns++;
    break;
  }
  default: break;
  }
}

/* ── the tick ── */
static bool confirm_gate(void) /* the release-gated confirm of the result screens */
{
  if (G.confirm_held) {
    if (!tt_confirm_down(&G.in) && !tt_confirm(&G.in)) G.confirm_held = false;
    return false;
  }
  return true;
}

static void toggle_pass(int i)
{
  if (G.pass_sel[i]) {
    G.pass_sel[i] = false;
    tt_sound_play(TT_SND_PLACE, 0.4f);
  } else if (count_sel() < PN_PASS_N) {
    G.pass_sel[i] = true;
    tt_sound_play(TT_SND_PLACE, 0.6f);
  }
}

static void tick(void)
{
  tt_input_read(&G.in, &G.rng);
  bool tap = G.in.tap;
  bool held = tt_flow_tick(&G.flow);
  if (held) return;
  switch (G.state) {
  case S_IDLE:
  case S_HAND_RESULT:
  case S_GAME_OVER:
    if (!confirm_gate()) break;
    if (tt_confirm(&G.in) || (G.state == S_IDLE && tt_tapped(&G.in, DEAL_BTN.x, DEAL_BTN.y, DEAL_BTN.w, DEAL_BTN.h)) ||
        (G.state != S_IDLE && tap)) {
      G.confirm_held = true;
      if (G.state == S_GAME_OVER) {
        pn_game_new(&G.g);
        G.game_over_pending = false;
        G.mood = 0;
        G.state = S_IDLE;
        G.d_games++;
      } else if (G.state == S_HAND_RESULT && G.game_over_pending) {
        G.state = S_GAME_OVER;
      } else start_hand();
    }
    break;
  case S_MELD_SHOW:
    if (!confirm_gate()) break;
    if (tt_confirm(&G.in) || tap) {
      G.confirm_held = true;
      G.announce[0] = 0;
      G.g.leader = G.g.turn = G.g.declarer;
      advance_turn(0);
    }
    break;
  case S_BID_PICK: {
    int floor_ = pn_bid_floor(&G.g);
    if (G.in.edge[TT_BTN_LEFT]) G.bid_sel = G.bid_sel - PN_BID_STEP < floor_ - PN_BID_STEP ? floor_ - PN_BID_STEP : G.bid_sel - PN_BID_STEP;
    if (G.in.edge[TT_BTN_RIGHT]) G.bid_sel = G.bid_sel + PN_BID_STEP > 600 ? 600 : G.bid_sel + PN_BID_STEP;
    if (tap) {
      if (tt_tapped(&G.in, BID_LEFT.x, BID_LEFT.y, BID_LEFT.w, BID_LEFT.h)) {
        G.bid_sel = G.bid_sel - PN_BID_STEP < floor_ - PN_BID_STEP ? floor_ - PN_BID_STEP : G.bid_sel - PN_BID_STEP;
        tt_sound_play(TT_SND_PLACE, 0.4f);
      } else if (tt_tapped(&G.in, BID_RIGHT.x, BID_RIGHT.y, BID_RIGHT.w, BID_RIGHT.h)) {
        G.bid_sel = G.bid_sel + PN_BID_STEP > 600 ? 600 : G.bid_sel + PN_BID_STEP;
        tt_sound_play(TT_SND_PLACE, 0.4f);
      }
    }
    if (tt_confirm(&G.in) || tt_tapped(&G.in, PLAY_BTN.x, PLAY_BTN.y, PLAY_BTN.w, PLAY_BTN.h)) {
      bool had = G.g.declarer >= 0;
      if (G.bid_sel < floor_) {
        /* below the floor IS the pass: one control, two meanings, and the panel says so in words */
        pn_bid(&G.g, TT_SOUTH, 0);
        if (!had) {
          char line[64];
          snprintf(line, sizeof line, "EVERYONE PASSED - YOU TAKE IT AT %d", PN_MIN_BID);
          announce(line, TT_WHITE);
        } else announce("YOU PASS", TT_QUIET);
      } else {
        pn_bid(&G.g, TT_SOUTH, G.bid_sel);
        char line[32];
        snprintf(line, sizeof line, "YOU BID %d", G.bid_sel);
        announce(line, TT_WHITE);
      }
      tt_sound_play(TT_SND_PLACE, 0.8f);
      tt_pause(&G.flow, 30, after_bid, 0);
    }
    break;
  }
  case S_TRUMP_PICK:
    if (G.in.edge[TT_BTN_LEFT]) G.trump_sel = (G.trump_sel + 3) % 4;
    if (G.in.edge[TT_BTN_RIGHT]) G.trump_sel = (G.trump_sel + 1) % 4;
    if (tap)
      for (int i = 0; i < 4; i++) {
        cw_rect b = trump_box(i);
        if (tt_tapped(&G.in, b.x, b.y, b.w, b.h)) G.trump_sel = i, tt_sound_play(TT_SND_PLACE, 0.4f);
      }
    if (tt_confirm(&G.in) || tt_tapped(&G.in, PLAY_BTN.x, PLAY_BTN.y, PLAY_BTN.w, PLAY_BTN.h)) {
      pn_name_trump(&G.g, G.trump_sel);
      G.d_trumps_named++;
      char line[40];
      snprintf(line, sizeof line, "TRUMP IS %s", tt_suit_name(G.trump_sel));
      announce(line, TT_WHITE);
      tt_sound_play(TT_SND_PLACE, 0.8f);
      tt_pause(&G.flow, 30, begin_pass, 0);
    }
    break;
  case S_PASS_PICK: {
    int n = G.g.n[TT_SOUTH];
    if (G.in.edge[TT_BTN_LEFT]) G.focus = (G.focus + n - 1) % n;
    if (G.in.edge[TT_BTN_RIGHT]) G.focus = (G.focus + 1) % n;
    if (tt_confirm(&G.in)) toggle_pass(G.focus);
    bool ready = count_sel() == PN_PASS_N;
    bool send = ready && G.in.edge[TT_BTN_UP]; /* up sends: confirm is busy picking (the panel says so) */
    if (tap && !send) {
      if (ready && tt_tapped(&G.in, PLAY_BTN.x, PLAY_BTN.y, PLAY_BTN.w, PLAY_BTN.h)) send = true;
      else
        for (int i = n - 1; i >= 0; i--) {
          cw_rect r = tt_table_hand_rect(card_id(G.g.hand[TT_SOUTH][i]));
          if (tt_tapped(&G.in, r.x, r.y, r.w, r.h)) {
            G.focus = i;
            toggle_pass(i);
            break;
          }
        }
    }
    if (send) send_pass();
    break;
  }
  case S_PLAY_PICK:
    if (!G.nlegal) break;
    if (G.in.edge[TT_BTN_LEFT]) G.focus = (G.focus + G.nlegal - 1) % G.nlegal;
    if (G.in.edge[TT_BTN_RIGHT]) G.focus = (G.focus + 1) % G.nlegal;
    if (tap)
      for (int i = G.g.n[TT_SOUTH] - 1; i >= 0; i--) {
        cw_rect r = tt_table_hand_rect(card_id(G.g.hand[TT_SOUTH][i]));
        if (tt_tapped(&G.in, r.x, r.y, r.w, r.h)) {
          for (int k = 0; k < G.nlegal; k++)
            if (G.legal[k] == i) G.focus = k;
          break;
        }
      }
    if (tt_confirm(&G.in) || tt_tapped(&G.in, PLAY_BTN.x, PLAY_BTN.y, PLAY_BTN.w, PLAY_BTN.h)) {
      if (tt_confirm(&G.in)) G.d_pad_plays++;
      else if (G.in.tap_mouse) G.d_click_plays++;
      else G.d_tap_plays++;
      play_card(TT_SOUTH, G.legal[G.focus]);
    }
    break;
  default: break;
  }
}

/* ── the HUD ── */
static void seat_badge(int seat, float cx, float cy)
{
  char a[24];
  bool decl = G.g.declarer == seat && G.state != S_IDLE && G.state != S_DEALING;
  bool turn = (G.state == S_CPU_THINK || G.state == S_PLAY_PICK || G.state == S_ANIM_PLAY) && G.g.turn == seat;
  float w = 230, h = decl ? 92 : 56;
  cw_rect r = cw_rect_make(cx - w * 0.5f, cy - h * 0.5f, w, h);
  tt_plate(r, 0.86f);
  if (turn) cw_r2d_round_rect_lines(cw_rect_make(r.x - 4, r.y - 4, r.w + 8, r.h + 8), 24, 5, 8, TT_GOLD);
  tt_text(tt_seat_name(seat), r.x, r.y + 10, r.w, TT_CENTER, TT_FONT_SMALL, turn ? TT_GOLD : TT_DIM);
  if (decl) {
    snprintf(a, sizeof a, "BID %d", G.g.high_bid);
    tt_text(a, r.x, r.y + 48, r.w, TT_CENTER, TT_FONT_SMALL, TT_GOLD);
  }
}

static void meld_column(const char *label, const int *seats, int ns, float x)
{
  tt_text(label, x, 288, 400, TT_LEFT, TT_FONT_SMALL, TT_GOLD);
  float y = 326;
  int shown = 0;
  for (int k = 0; k < ns; k++) {
    const pn_meld_list *l = &G.g.meld[seats[k]];
    for (int i = 0; i < l->n; i++) {
      if (y >= 540) break;
      char nm[40], pts[16];
      pn_meld_name(&l->m[i], nm, sizeof nm);
      snprintf(pts, sizeof pts, "%d", l->m[i].pts);
      tt_text(nm, x, y, 340, TT_LEFT, TT_FONT_SMALL - 2, TT_WHITE);
      tt_text(pts, x, y, 360, TT_RIGHT, TT_FONT_SMALL - 2, TT_WIN);
      y += 34;
      shown++;
    }
  }
  if (!shown) tt_text("no meld", x, 326, 340, TT_LEFT, TT_FONT_SMALL - 2, TT_DIM);
}

static void hud(void)
{
  char line[96];
  tt_plate(cw_rect_make(36, 20, 440, G.g.trump >= 0 && G.state != S_MELD_SHOW ? 220 : 150), 0.88f);
  tt_text("PINOCHLE", 60, 32, 300, TT_LEFT, TT_FONT_SMALL, TT_DIM);
  snprintf(line, sizeof line, "US  %d", G.g.score[0]);
  tt_text(line, 60, 66, 400, TT_LEFT, TT_FONT_BIG, G.mood > 0 ? TT_WIN_RING : G.mood < 0 ? TT_LOSS : TT_WHITE);
  if (G.g.trump >= 0 && G.state != S_MELD_SHOW) {
    /* trump in the left gutter, under our score */
    tt_text("TRUMP", 60, 138, 200, TT_LEFT, TT_FONT_SMALL, TT_DIM);
    tt_pip(G.g.trump, 200, 154, 18);
    if (G.g.high_bid && G.g.declarer >= 0) {
      snprintf(line, sizeof line, "%s BID %d", tt_seat_name(G.g.declarer), G.g.high_bid);
      tt_text(line, 60, 180, 400, TT_LEFT, TT_FONT_SMALL, TT_DIM);
    }
  }
  tt_plate(cw_rect_make(1920 - 476, 20, 440, 150), 0.88f);
  snprintf(line, sizeof line, "FIRST TO %d", PN_GAME_TO);
  tt_text(line, 1920 - 460, 32, 400, TT_RIGHT, TT_FONT_SMALL, TT_DIM);
  snprintf(line, sizeof line, "THEM  %d", G.g.score[1]);
  tt_text(line, 1920 - 460, 66, 400, TT_RIGHT, TT_FONT_BIG, TT_QUIET);

  if (G.state == S_IDLE) {
    tt_plate(cw_rect_make(420, 380, 1080, 300), 0.9f);
    tt_text("YOU AND PARTNER AGAINST WEST AND EAST", 420, 410, 1080, TT_CENTER, TT_FONT_MID, TT_QUIET);
    tt_button("DEAL", DEAL_BTN, true);
    tt_prompt("{ok} deal", 960, 616, TT_FONT_SMALL, TT_DIM);
    return;
  }

  for (int s = 1; s < 4; s++) {
    cw_vec2 p = tt_table_seat_screen(s);
    seat_badge(s, p.x, p.y);
  }

  /* the pass marks: a gold PASS inside each picked card's own visible sliver */
  if (G.state == S_PASS_PICK)
    for (int i = 0; i < G.g.n[TT_SOUTH]; i++)
      if (G.pass_sel[i]) {
        cw_rect r = tt_table_hand_rect(card_id(G.g.hand[TT_SOUTH][i]));
        float bw = i + 1 < G.g.n[TT_SOUTH] ? tt_table_hand_rect(card_id(G.g.hand[TT_SOUTH][i + 1])).x - r.x : r.w;
        if (bw > r.w) bw = r.w;
        cw_rect b = cw_rect_make(r.x, r.y + r.h - 86, bw, 44);
        cw_r2d_rect(b, TT_GOLD);
        tt_text("PASS", b.x, b.y + 8, b.w, TT_CENTER, TT_FONT_SMALL - 6, TT_INK);
      }

  if (G.announce[0] && G.state != S_MELD_SHOW) {
    float w = tt_text_width(G.announce, TT_FONT_MID) + 80;
    tt_plate(cw_rect_make(960 - w * 0.5f, 212, w, 62), 0.86f);
    tt_text(G.announce, 0, 222, 1920, TT_CENTER, TT_FONT_MID, G.announce_c);
  }

  if (G.state == S_PASS_PICK) {
    int n = count_sel();
    bool ready = n == PN_PASS_N;
    tt_plate(cw_rect_make(560, 250, 800, 230), 0.92f);
    tt_text(G.pass_dir == 1 ? "PASS 4 TO YOUR PARTNER" : "PASS 4 BACK", 560, 268, 800, TT_CENTER, TT_FONT_MID, TT_WHITE);
    snprintf(line, sizeof line, "%d OF %d CHOSEN", n, PN_PASS_N);
    tt_text(line, 560, 316, 800, TT_CENTER, TT_FONT_BIG, ready ? TT_WIN : TT_QUIET);
    tt_text(G.pass_dir == 1 ? "send your trump and aces" : "send back what you cannot use", 560, 390, 800, TT_CENTER, TT_FONT_SMALL, TT_DIM);
    /* send is asked for now and stays; how to pick is a reminder (Settings > Show controls) */
    if (ready || cw_shell_prompts_shown()) tt_prompt(ready ? "{up} send" : "{ok} pick a card", 960, 430, TT_FONT_SMALL, ready ? TT_GOLD : TT_DIM);
    tt_button("SEND", PLAY_BTN, ready);
  } else if (G.state == S_PLAY_PICK) {
    tt_button("PLAY", PLAY_BTN, true);
  } else if (G.state == S_BID_PICK) {
    int floor_ = pn_bid_floor(&G.g);
    tt_plate(cw_rect_make(560, 250, 800, 300), 0.92f);
    if (G.g.declarer >= 0) snprintf(line, sizeof line, "HIGH BID %d BY %s", G.g.high_bid, tt_seat_name(G.g.declarer));
    else snprintf(line, sizeof line, "NO BID YET");
    tt_text(line, 560, 270, 800, TT_CENTER, TT_FONT_SMALL, TT_QUIET);
    if (G.bid_sel < floor_) tt_text("PASS", 560, 326, 800, TT_CENTER, TT_FONT_HUGE, TT_QUIET);
    else snprintf(line, sizeof line, "%d", G.bid_sel), tt_text(line, 560, 326, 800, TT_CENTER, TT_FONT_HUGE, TT_GOLD);
    tt_text("<", 600, 334, 220, TT_CENTER, TT_FONT_HUGE, TT_WHITE);
    tt_text(">", 1100, 334, 220, TT_CENTER, TT_FONT_HUGE, TT_WHITE);
    snprintf(line, sizeof line, "suggested %d", G.suggested);
    tt_text(line, 560, 446, 800, TT_CENTER, TT_FONT_SMALL, TT_QUIET);
    if (cw_shell_prompts_shown()) tt_prompt("{left|right} change    {ok} confirm", 960, 494, TT_FONT_SMALL, TT_DIM);
    tt_button("BID", PLAY_BTN, true);
  } else if (G.state == S_TRUMP_PICK) {
    tt_plate(cw_rect_make(500, 280, 920, 400), 0.92f);
    tt_text("NAME TRUMP", 500, 300, 920, TT_CENTER, TT_FONT_MID, TT_WHITE);
    for (int i = 0; i < 4; i++) {
      cw_rect b = trump_box(i);
      bool sel = i == G.trump_sel;
      cw_r2d_round_rect(b, 14, 8, cw_rgba(1, 1, 1, sel ? 0.16f : 0.06f));
      if (sel) cw_r2d_round_rect_lines(cw_rect_make(b.x - 8, b.y - 8, b.w + 16, b.h + 16), 18, 6, 8, TT_GOLD);
      tt_pip(i, b.x + b.w * 0.5f, b.y + 72, 46);
      tt_text(tt_suit_name(i), b.x, b.y + 140, b.w, TT_CENTER, TT_FONT_SMALL - 4, sel ? TT_GOLD : TT_DIM);
    }
    if (cw_shell_prompts_shown()) tt_prompt("{left|right} choose    {ok} confirm", 960, 616, TT_FONT_SMALL, TT_DIM);
    tt_button("OK", PLAY_BTN, true);
  } else if (G.state == S_MELD_SHOW) {
    tt_plate(cw_rect_make(300, 222, 1320, 420), 0.94f);
    tt_text("MELD", 300, 236, 1320, TT_CENTER, TT_FONT_MID, TT_WHITE);
    tt_text("TRUMP", 300, 238, 1010, TT_RIGHT, TT_FONT_SMALL - 4, TT_QUIET);
    tt_pip(G.g.trump, 1338, 254, 15);
    static const int YOU[1] = {TT_SOUTH}, PART[1] = {TT_NORTH}, THEM[2] = {TT_WEST, TT_EAST};
    meld_column("YOU", YOU, 1, 360);
    meld_column("PARTNER", PART, 1, 800);
    meld_column("THEM", THEM, 2, 1200);
    snprintf(line, sizeof line, "US %d", G.g.team_meld[0]);
    tt_text(line, 360, 552, 400, TT_LEFT, TT_FONT_MID, TT_WHITE);
    snprintf(line, sizeof line, "THEM %d", G.g.team_meld[1]);
    tt_text(line, 1160, 552, 380, TT_RIGHT, TT_FONT_MID, TT_QUIET);
    tt_prompt("{ok} play", 960, 596, TT_FONT_SMALL, TT_DIM);
  } else if (G.state == S_HAND_RESULT) {
    int dt = tt_team(G.g.declarer);
    bool made = G.g.result[dt].made;
    tt_plate(cw_rect_make(420, 220, 1080, 560), 0.94f);
    tt_text(made ? "CONTRACT MADE" : "SET", 420, 248, 1080, TT_CENTER, TT_FONT_BIG, made ? TT_WIN : TT_LOSS);
    snprintf(line, sizeof line, "%s BID %d IN %s", tt_seat_name(G.g.declarer), G.g.high_bid, tt_suit_name(G.g.trump));
    tt_text(line, 420, 326, 1080, TT_CENTER, TT_FONT_MID, TT_QUIET);
    tt_text("US", 700, 366, 300, TT_CENTER, TT_FONT_MID, TT_DIM);
    tt_text("THEM", 1060, 366, 300, TT_CENTER, TT_FONT_MID, TT_DIM);
    const char *rows[2] = {"MELD", "TRICKS"};
    int vals[2][2] = {{G.g.team_meld[0], G.g.team_meld[1]}, {G.g.team_tricks[0], G.g.team_tricks[1]}};
    float y = 410;
    for (int r = 0; r < 2; r++) {
      tt_text(rows[r], 480, y, 300, TT_LEFT, TT_FONT_MID, TT_QUIET);
      for (int t = 0; t < 2; t++) {
        snprintf(line, sizeof line, "%d", vals[r][t]);
        tt_text(line, t ? 1060 : 700, y, 300, TT_CENTER, TT_FONT_MID, TT_WHITE);
      }
      y += 46;
    }
    int d1 = G.g.result[0].delta, d2 = G.g.result[1].delta;
    tt_text("HAND", 480, y + 16, 300, TT_LEFT, TT_FONT_BIG, TT_QUIET);
    snprintf(line, sizeof line, "%s%d", d1 >= 0 ? "+" : "", d1);
    tt_text(line, 700, y + 16, 300, TT_CENTER, TT_FONT_BIG, d1 >= 0 ? TT_WIN : TT_LOSS);
    snprintf(line, sizeof line, "%s%d", d2 >= 0 ? "+" : "", d2);
    tt_text(line, 1060, y + 16, 300, TT_CENTER, TT_FONT_BIG, TT_WHITE);
    tt_prompt("{ok} deal again", 960, 726, TT_FONT_SMALL, TT_DIM);
  } else if (G.state == S_GAME_OVER) {
    tt_plate(cw_rect_make(460, 300, 1000, 420), 0.94f);
    tt_text(G.over_we_win ? "YOU WIN" : "THEY WIN", 460, 352, 1000, TT_CENTER, TT_FONT_HUGE, G.over_we_win ? TT_WIN : TT_QUIET);
    snprintf(line, sizeof line, "%d  -  %d", G.over_us, G.over_them);
    tt_text(line, 460, 480, 1000, TT_CENTER, TT_FONT_BIG, TT_WHITE);
    tt_prompt("{ok} a new game", 960, 616, TT_FONT_SMALL, TT_DIM);
  }

  /* the running story under our score: the trick, and the points taken */
  if (G.g.trump >= 0 && G.state != S_MELD_SHOW) {
    int t0 = G.g.team_tricks[0] + (G.pending_team == 0 ? G.pending_pts : 0);
    int t1 = G.g.team_tricks[1] + (G.pending_team == 1 ? G.pending_pts : 0);
    int k = G.g.tricks_played + 1 > PN_HAND ? PN_HAND : G.g.tricks_played + 1;
    tt_plate(cw_rect_make(1920 - 476, 180, 440, 96), 0.86f);
    snprintf(line, sizeof line, "TRICK %d OF %d", k, PN_HAND);
    tt_text(line, 1920 - 460, 190, 400, TT_RIGHT, TT_FONT_SMALL, TT_DIM);
    snprintf(line, sizeof line, "US %d   THEM %d", t0, t1);
    tt_text(line, 1920 - 460, 230, 400, TT_RIGHT, TT_FONT_SMALL, TT_WHITE);
  }
  bool my_turn = G.state == S_PLAY_PICK || G.state == S_BID_PICK || G.state == S_TRUMP_PICK || G.state == S_PASS_PICK;
  float ytop = G.g.trump >= 0 && G.state != S_MELD_SHOW ? 256 : 186;
  tt_plate(cw_rect_make(36, ytop, 170, 62), 0.86f);
  if (my_turn) cw_r2d_round_rect_lines(cw_rect_make(32, ytop - 4, 178, 70), 16, 5, 8, TT_GOLD);
  tt_text("YOU", 36, ytop + 10, 170, TT_CENTER, TT_FONT_MID, my_turn ? TT_GOLD : TT_WHITE);
  if (G.state == S_PLAY_PICK && cw_shell_prompts_shown()) { /* Settings > Show controls */
    tt_plate(cw_rect_make(1920 - 556, 290, 520, 62), 0.86f);
    tt_prompt("{left|right} choose    {ok} play", 1920 - 296, 304, TT_FONT_SMALL, TT_DIM);
  }
}

/* ── the shell ── */
static void start(int players, void *user)
{
  (void)players, (void)user;
  G.in_match = true;
  G.state = S_IDLE;
  /* the test switches, read as the match starts (a host sends them after the cart's first frame) */
  const char *sd = cw_test_env("PINOCHLE_SEED");
  if (sd) tt_rng_seed(&G.rng, (uint32_t)strtoul(sd, NULL, 10));
  G.flow.speed = cw_test_env("TT_FAST") ? 0.28f : 1.0f;
  tt_table_set_speed(G.flow.speed);
  G.confirm_held = true;
  pn_game_new(&G.g);
  for (int id = 0; id < NCARDS; id++) G.deal_order[id] = id;
  memset(G.dealt, 0, sizeof G.dealt);
  memset(G.piled, 0, sizeof G.piled);
  sync_cards();
}

static void shell_quit(void *user)
{
  (void)user;
  G.in_match = false;
}

static const char *const CREDIT_LINES[] = {
  "Pinochle from games-for-dad (github.com/monteslu/games-for-dad), rebuilt on cartwheel-engine. Code MIT.",
  "Card faces: Byron Knoll's vector playing cards, public domain (CC0).",
  "Sounds: Kenney's casino audio, CC0.",
  "Font: Atkinson Hyperlegible, Braille Institute of America, SIL Open Font License 1.1.",
  "The room, the table and the card backs are drawn by code in games/common/tricktable.",
  NULL,
};
static const bk_credits CREDITS = {.title = "Pinochle", .inspired_by = "", .lines = CREDIT_LINES};

static void how_to_play(cw_vec2 sz, void *user)
{
  (void)user;
  float w = sz.x * 0.8f, h = sz.y * 0.74f, x = (sz.x - w) * 0.5f, y = sz.y * 0.1f, s = sz.y / 1080.0f;
  cw_r2d_round_rect(cw_rect_make(x, y, w, h), 24 * s, 8, cw_rgba(0.035f, 0.045f, 0.04f, 0.96f));
  cw_r2d_round_rect_lines(cw_rect_make(x, y, w, h), 24 * s, 3 * s, 8, TT_GOLD);
  cw_text_style t = {.size = 56 * s, .color = TT_GOLD, .wrap_width = w, .align = CW_ALIGN_CENTER, .own_backdrop = true};
  cw_r2d_text(tt_font(), "How to play", cw_v2(x, y + 30 * s), &t);
  static const char *const L[] = {
    "You and your partner (across the table) against West and East. 48 cards: A 10 K Q J 9, two of each.",
    "Bid from 250 in tens; you bid last. The high bidder names trump.",
    "The pass: the bidder's partner sends four cards across, the bidder four back.",
    "Meld is found and scored for you. Then twelve tricks: aces, tens and kings count 10.",
    "Follow suit and beat the card winning if you can; void, you must trump. First to 1500.",
    "{left|right} choose    {ok} play, pick or confirm    {up} send the pass",
  };
  for (int i = 0; i < 6; i++)
    cw_prompt_text(tt_font(), L[i], -1, cw_v2(sz.x * 0.5f, y + (130 + 74 * (float)i) * s), 32 * s, i == 5 ? TT_GOLD : TT_WHITE, CW_ALIGN_CENTER);
}

static void menu_update(cw_shell_screen screen, void *user)
{
  (void)user;
  if (TT_AUTO && screen == CW_SHELL_TITLE && !G.in_match && cw_frame_index() >= 2) cw_shell_start(1);
}

static const bk_title TITLE = {.credits = &CREDITS, .how_to_play = how_to_play, .menu_update = menu_update};

/* ── the app ── */
static void publish(void)
{
  G.d_state = G.state, G.d_tricks = G.g.tricks_played, G.d_score[0] = G.g.score[0], G.d_score[1] = G.g.score[1];
  G.d_focus = G.focus, G.d_bid_sel = G.bid_sel, G.d_presses = G.in.presses, G.d_taps = G.in.taps, G.d_sounds = tt_sound_played();
  G.d_meld[0] = G.g.team_meld[0], G.d_meld[1] = G.g.team_meld[1], G.d_rng = G.rng.s;
}

static void init(void *user)
{
  (void)user;
  cw_project_load_input();
  tt_input_init();
  tt_hud_init();
  tt_rng_seed(&G.rng, 0x9E3779B9u);
  G.flow.speed = 1.0f;
  cw_shell_desc d = {.title = "PINOCHLE", .subtitle = "you and your partner against West and East", .start = start, .quit = shell_quit,
                     .font = tt_font(), .accent = TT_GOLD, .prompts_setting = true};
  static const char *const NAMES[4] = {"You"}; /* (the kit reads four names: the rest NULL, its defaults) */
  bk_lobby_desc(&d, 1, NAMES, NULL);
  bk_title_desc(&d, &TITLE);
  cw_shell_init(&d);
  tt_sound_init();
  cw_tree *tree = cw_scene_app_tree();
  cw_node world = cw_node_get(cw_tree_root(tree), "World");
  tt_table_init(tree, world, &(tt_table_desc){.ncards = NCARDS, .face_of = face_of, .back = 0x18305e, .back_ink = 0xd9c48a,
                                               .room = {.felt = 0x6c1a28, .leather = 0x3a2416, .chair_leather = 0x2a3a24}});
  for (int id = 0; id < NCARDS; id++) G.deal_order[id] = id;
  G.ring_seat = -1;
  G.g.trump = -1, G.g.declarer = -1;
  sync_cards();
  static const char *names[] = {"pn.state", "pn.tricks", "pn.hands", "pn.pad_plays", "pn.tap_plays", "pn.click_plays", "pn.plays",
                                "pn.illegal", "pn.games", "pn.focus", "pn.bid_sel", "pn.presses", "pn.taps", "hud.low_contrast",
                                "pn.sounds", "pn.passes", "pn.trumps_named", "pn.deals", "pn.sizes_bad"};
  int32_t *ptrs[] = {&G.d_state, &G.d_tricks, &G.d_hands, &G.d_pad_plays, &G.d_tap_plays, &G.d_click_plays, &G.d_plays, &G.d_illegal,
                     &G.d_games, &G.d_focus, &G.d_bid_sel, &G.d_presses, &G.d_taps, &G.d_low_contrast, &G.d_sounds, &G.d_passes,
                     &G.d_trumps_named, &G.d_deals, &G.d_sizes_bad};
  for (int i = 0; i < (int)(sizeof names / sizeof names[0]); i++) cw_debug_i32(names[i], ptrs[i]);
  cw_debug_field("pn.score", G.d_score, CW_DBG_I32, 2);
  cw_debug_field("pn.meld", G.d_meld, CW_DBG_I32, 2);
  cw_debug_u32("pn.rng", &G.d_rng);
  if (TT_AUTO) tt_bot_install();
}

static void fixed_update(void *user, double dt)
{
  (void)user, (void)dt;
  if (!cw_shell_update() || !G.in_match) {
    publish();
    return;
  }
  bot_think();
  tick();
  publish();
}

static void update(void *user, double dt)
{
  (void)user;
  if (G.in_match) sync_cards();
  tt_table_update((float)dt);
}

static void render(void *user, double alpha)
{
  (void)user, (void)alpha;
  if (G.in_match && (cw_shell_screen_now() == CW_SHELL_PLAY || cw_shell_screen_now() == CW_SHELL_PAUSE) && cw_shell_hud_shown() &&
      !bk_hud_hidden()) {
    cw_r2d_begin(&(cw_r2d_pass_desc){0});
    hud();
    cw_r2d_end();
    G.d_low_contrast = tt_hud_low_contrast();
  }
  cw_shell_draw();
}

cw_app_desc cw_main(int argc, char **argv)
{
  (void)argc, (void)argv;
  cw_scene_register_builtin_types();
  static cw_app_desc app = {.title = "Pinochle", .width = 1920, .height = 1080, .debug = true, .init = init, .fixed_update = fixed_update,
                            .update = update, .render = render, .touch_pointer = false};
  cw_project_apply_app(&app);
  app.save = cw_shell_save_region();
  app.save_size = cw_shell_save_region_size();
  return cw_scene_app("scenes/table.cwscene", &app);
}
