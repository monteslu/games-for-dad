/* stud: heads-up stud against the dealer (stud.h), the originals' love.update step for step. */
#include "stud.h"

#include <stdio.h>
#include <string.h>

int ck_poker_compare_n(const ck_card *a, int na, const ck_card *b, int nb);

#ifdef ST_STUD_BREAK
int st_stud_break = 0;
#endif
/* The originals' seven card showdown compared only the cards that MAKE each hand (bestCards kept the ringed ones),
 * so kickers never broke a tie: two pairs of kings pushed whatever rode with them. The architecture notes promise
 * full tiebreaker-aware showdowns, so the game compares the chosen five; the rules traces of the original set
 * this to replay its comparison (tests/poker-rules.mjs). */
int st_compat_contributing_only = 0;

enum { W_NONE, W_DECIDE_FACING, W_DECIDE_FREE, W_DEALER_OPENS, W_ADVANCE, W_DEALER_FOLDED, W_RESPONDS, W_AFTER_CHECK,
       W_SHOWDOWN_RESULT };

static void pause_for(st_game *g, int frames, int then) { g->wait = frames, g->after_wait = then; }

void st_init(st_game *g, int n, ck_host_random host, void *host_user) {
  memset(g, 0, sizeof *g);
  g->n = n;
  g->state = ST_IDLE;
  g->bankroll = ST_START_BANK;
  g->focus = 1;
  for (int i = 0; i < ST_MAX; i++) g->p[i].card = g->d[i].card = CK_NO_CARD;
  ck_input_init(&g->in);
  ck_rng_init(&g->rng);
  g->host = host;
  g->host_user = host_user;
}

bool st_dealer_hidden_slot(const st_game *g, int i) { return g->n == 5 ? i == 0 : (i == 0 || i == 1 || i == 6); }
bool st_player_hole_slot(const st_game *g, int i) { return st_dealer_hidden_slot(g, i); }

/* ── the deal ── */
enum { CB_NONE, CB_AFTER_DEAL };

static void fly(st_game *g, bool dealer, int i, bool face_up, double delay, int cb) {
  st_card *c = dealer ? &g->d[i] : &g->p[i];
  *c = (st_card){ .card = ck_deck_take(&g->deck), .flying = true, .to_face_up = face_up, .serial = c->serial };
  if (dealer) g->nd = i + 1 > g->nd ? i + 1 : g->nd;
  else g->np = i + 1 > g->np ? i + 1 : g->np;
  int tag = dealer ? ST_TAG_D(i) : ST_TAG_P(i);
  g->land_cb[tag] = cb;
  ck_tweens_add(&g->tw, tag, ST_DEAL_TIME + delay);
}

static void board_strength(const st_game *g, bool dealer, int out[2]) {
  const st_card *h = dealer ? g->d : g->p;
  int n = dealer ? g->nd : g->np;
  int from = g->n == 5 ? 1 : 2, to = g->n == 5 ? n : (n < 6 ? n : 6);
  bool seen[15] = { 0 };
  int pair = 0, high = 0;
  for (int i = from; i < to; i++) {
    if (g->n == 5 && dealer && !h[i].face_up) continue;
    int v = CK_RANK(h[i].card);
    if (seen[v]) pair = v > pair ? v : pair;
    seen[v] = true;
    if (v > high) high = v;
  }
  if (pair > 0) out[0] = 2, out[1] = pair;
  else out[0] = 1, out[1] = high;
}

static void dealer_has(const st_game *g, int *pair, int *high) {
  bool seen[15] = { 0 };
  *pair = *high = 0;
  for (int i = 0; i < g->nd; i++) {
    int v = CK_RANK(g->d[i].card);
    if (seen[v]) *pair = v > *pair ? v : *pair;
    seen[v] = true;
    if (v > *high) *high = v;
  }
}

static bool player_acts_first(const st_game *g) {
  int p[2], d[2];
  board_strength(g, false, p);
  board_strength(g, true, d);
  if (p[0] != d[0]) return p[0] > d[0];
  return p[1] >= d[1];
}

static void dealer_up_line(st_game *g) {
  int from = g->n == 5 ? 1 : 2, to = g->n == 5 ? g->nd : (g->nd < 6 ? g->nd : 6);
  bool seen[15] = { 0 };
  int best = 0, pair = 0, any = 0;
  for (int i = from; i < to; i++) {
    if (g->n == 5 && !g->d[i].face_up) continue;
    int v = CK_RANK(g->d[i].card);
    any++;
    if (seen[v]) pair = v;
    seen[v] = true;
    if (v > best) best = v;
  }
  if (!any) g->dealer_line[0] = 0;
  else if (pair) snprintf(g->dealer_line, sizeof g->dealer_line, "DEALER SHOWS A PAIR OF %sS", ck_rank_word(pair));
  else snprintf(g->dealer_line, sizeof g->dealer_line, "DEALER SHOWS %s HIGH", ck_rank_word(best));
}

static void build_menu(st_game *g, bool facing) {
  g->nmenu = 0;
  if (facing) {
    g->menu[g->nmenu++] = (st_item){ ST_ACT_CALL, g->pending_bet };
    if (!g->raised_this_street) g->menu[g->nmenu++] = (st_item){ ST_ACT_RAISE, ST_BET };
    g->menu[g->nmenu++] = (st_item){ ST_ACT_FOLD, 0 };
  } else {
    g->menu[g->nmenu++] = (st_item){ ST_ACT_CHECK, 0 };
    g->menu[g->nmenu++] = (st_item){ ST_ACT_BET, ST_BET };
    g->menu[g->nmenu++] = (st_item){ ST_ACT_FOLD, 0 };
  }
  g->focus = 1;
}

void st_item_label(const st_item *it, char *out, int cap) {
  switch (it->act) {
  case ST_ACT_CHECK: snprintf(out, (size_t)cap, "CHECK"); break;
  case ST_ACT_BET: snprintf(out, (size_t)cap, "BET  $%d", it->amount); break;
  case ST_ACT_CALL: snprintf(out, (size_t)cap, "CALL  $%d", it->amount); break;
  case ST_ACT_RAISE: snprintf(out, (size_t)cap, "RAISE  $%d", it->amount); break;
  default: snprintf(out, (size_t)cap, "FOLD"); break;
  }
}

static void after_deal(st_game *g) {
  if (g->n == 7 && g->street == 7) snprintf(g->dealer_line, sizeof g->dealer_line, "DOWN AND DIRTY");
  else dealer_up_line(g);
  if (player_acts_first(g)) g->state = ST_DECIDE, build_menu(g, false);
  else g->state = ST_DEALER_ACT, pause_for(g, 24, W_DEALER_OPENS);
}

static void landed(int tag, void *user) {
  st_game *g = user;
  bool dealer = tag >= 16;
  st_card *c = dealer ? &g->d[tag - 16] : &g->p[tag];
  c->flying = false;
  c->serial = ++g->serials;
  if (c->flipping) { /* the showdown's turn-over */
    c->flipping = false;
    c->face_up = true;
    g->sound_place++;
    return;
  }
  c->face_up = c->to_face_up;
  g->sound_deal++;
  int cb = g->land_cb[tag];
  g->land_cb[tag] = CB_NONE;
  if (cb == CB_AFTER_DEAL) after_deal(g);
}

static void start_hand(st_game *g) {
  if (g->bankroll < ST_BET) g->bankroll = ST_START_BANK, g->refill_msg = true, g->refills++;
  g->bankroll -= ST_BET;
  g->staked = ST_BET;
  g->mood = ST_MOOD_NONE;
  g->outcome = ST_OUT_NONE;
  g->result_text[0] = g->dealer_line[0] = 0;
  g->ring_p = g->ring_d = false;
  if (g->n == 7) g->action_line[0] = 0;
  g->face = ST_FACE_NORMAL;
  g->sound_shuffle++, g->sound_chips++;
  ck_deck_shuffled(&g->deck, &g->rng);
  g->have_deck = true;
  for (int i = 0; i < ST_MAX; i++) {
    g->p[i] = (st_card){ .card = CK_NO_CARD, .serial = g->p[i].serial };
    g->d[i] = (st_card){ .card = CK_NO_CARD, .serial = g->d[i].serial };
  }
  g->np = g->nd = 0;
  g->hands++;
  g->state = ST_DEALING;
  double s = ST_DEAL_STEP;
  if (g->n == 5) {
    g->street = 2;
    /* dealer hole (down), player 1 (up), dealer up, player 2 (up) */
    fly(g, true, 0, false, 0, CB_NONE);
    fly(g, false, 0, true, s, CB_NONE);
    fly(g, true, 1, true, s * 2, CB_NONE);
    fly(g, false, 1, true, s * 3, CB_AFTER_DEAL);
  } else {
    g->street = 3;
    /* third street: two down and one up each (the player sees his own down cards) */
    fly(g, true, 0, false, 0, CB_NONE);
    fly(g, false, 0, true, s, CB_NONE);
    fly(g, true, 1, false, s * 2, CB_NONE);
    fly(g, false, 1, true, s * 3, CB_NONE);
    fly(g, true, 2, true, s * 4, CB_NONE);
    fly(g, false, 2, true, s * 5, CB_AFTER_DEAL);
  }
}

static void next_street(st_game *g) {
  g->street++;
  g->state = ST_DEALING;
  int i = g->street - 1;
  bool up = g->n == 5 || g->street < 7; /* seventh street lands face down */
  fly(g, true, i, up, 0, CB_NONE);
  fly(g, false, i, true, ST_DEAL_STEP, CB_AFTER_DEAL);
}

static void dealer_opens(st_game *g) {
  int pair, high;
  dealer_has(g, &pair, &high);
  if (pair > 0 || high >= 13) {
    g->pending_bet = ST_BET;
    snprintf(g->action_line, sizeof g->action_line, "DEALER BETS $%d", ST_BET);
    g->sound_chips++;
    pause_for(g, 30, W_DECIDE_FACING);
  } else {
    snprintf(g->action_line, sizeof g->action_line, "DEALER CHECKS");
    pause_for(g, 30, W_DECIDE_FREE);
  }
}

static void dealer_responds(st_game *g, int amount) {
  int pair, high;
  dealer_has(g, &pair, &high);
  bool may_raise = pair >= 9 && !g->raised_this_street && amount == ST_BET;
#ifdef ST_STUD_BREAK
  if (st_stud_break == 1) may_raise = false;
#endif
  if (pair == 0 && high <= 11) {
    snprintf(g->action_line, sizeof g->action_line, "DEALER FOLDS");
    pause_for(g, 40, W_DEALER_FOLDED);
  } else if (may_raise) {
    g->raised_this_street = true;
    /* the raise costs the player nothing until he calls (charging here took the $5 twice in the original once) */
    snprintf(g->action_line, sizeof g->action_line, "DEALER RAISES $%d", ST_BET);
    g->sound_chips++;
    g->pending_bet = ST_BET;
    g->dealer_raises++;
#ifdef ST_STUD_BREAK
    if (st_stud_break == 2) g->bankroll -= ST_BET;
#endif
    pause_for(g, 34, W_DECIDE_FACING);
  } else {
    snprintf(g->action_line, sizeof g->action_line, "DEALER CALLS");
    g->sound_chips++;
    pause_for(g, 30, W_ADVANCE);
  }
}

static void advance_street(st_game *g) {
  g->pending_bet = 0;
  g->raised_this_street = false;
  g->action_line[0] = 0;
  g->state = g->street == g->n ? ST_SHOWDOWN : ST_STREET_DEAL;
}

static void end_hand(st_game *g) {
  g->state = ST_RESULT;
  g->confirm_held = true;
}

static void showdown_result(st_game *g) {
  ck_card ph[ST_MAX], dh[ST_MAX], pb[5], db[5];
  for (int i = 0; i < g->n; i++) ph[i] = g->p[i].card, dh[i] = g->d[i].card;
  uint8_t pm, dm;
  ck_hand pk = ck_poker_best5(ph, g->n, &pm, pb), dk = ck_poker_best5(dh, g->n, &dm, db);
  int cmp;
  if (g->n == 7 && st_compat_contributing_only) {
    ck_card pc[5], dc[5];
    int npc = 0, ndc = 0;
    for (int i = 0; i < 7; i++) {
      if (pm & (1u << i)) pc[npc++] = ph[i];
      if (dm & (1u << i)) dc[ndc++] = dh[i];
    }
    cmp = ck_poker_compare_n(pc, npc, dc, ndc);
  } else
    cmp = ck_poker_compare(pb, db);
  if (cmp > 0) {
    g->bankroll += g->staked * 2; /* the stake back and the dealer's match */
    g->face = ST_FACE_ANGRY;
    snprintf(g->result_text, sizeof g->result_text, "YOU WIN - %s!", ck_hand_name(pk));
    g->mood = ST_MOOD_WIN;
    g->outcome = ST_OUT_WIN;
    g->ring_p = true, g->win_p = pm;
    g->sound_win++, g->wins++;
  } else if (cmp < 0) {
    g->face = ST_FACE_SMIRK;
    snprintf(g->result_text, sizeof g->result_text, "DEALER WINS - %s", ck_hand_name(dk));
    g->mood = ST_MOOD_LOSS;
    g->outcome = ST_OUT_LOSS;
    g->ring_d = true, g->win_d = dm;
    g->losses++;
  } else {
    g->bankroll += g->staked; /* a push: the stake back */
    snprintf(g->result_text, sizeof g->result_text, "PUSH - %s", ck_hand_name(pk));
    g->outcome = ST_OUT_PUSH;
    g->ring_p = g->ring_d = true, g->win_p = pm, g->win_d = dm;
    g->pushes++;
  }
  end_hand(g);
}

static void showdown(st_game *g) {
  /* turn every hidden dealer card over, one after another */
  int k = 0;
  for (int i = 0; i < g->n; i++) {
    if (!st_dealer_hidden_slot(g, i)) continue;
    k++;
    st_card *c = &g->d[i];
    if (c->card == CK_NO_CARD || c->face_up) continue;
    c->flying = c->flipping = true;
    double dur = g->n == 5 ? 0.5 + (k - 1) * 0.3 : 0.45 + (k - 1) * 0.25;
    ck_tweens_add(&g->tw, ST_TAG_D(i), dur);
  }
  pause_for(g, 80, W_SHOWDOWN_RESULT);
}

static void fold(st_game *g) {
  g->face = ST_FACE_SMIRK;
  g->action_line[0] = 0;
  snprintf(g->result_text, sizeof g->result_text, "FOLDED");
  g->mood = ST_MOOD_LOSS;
  g->outcome = ST_OUT_FOLDED;
  g->dealer_line[0] = 0;
  g->folds++;
  end_hand(g);
}

static void run_wait(st_game *g, int what) {
  switch (what) {
  case W_DECIDE_FACING: g->state = ST_DECIDE, build_menu(g, true); break;
  case W_DECIDE_FREE: g->state = ST_DECIDE, build_menu(g, false); break;
  case W_DEALER_OPENS: dealer_opens(g); break;
  case W_ADVANCE: advance_street(g); break;
  case W_RESPONDS: dealer_responds(g, ST_BET); break;
  case W_AFTER_CHECK: { /* the dealer may bet behind a check */
    int pair, high;
    dealer_has(g, &pair, &high);
    if (pair > 0 || high >= 13) {
      g->pending_bet = ST_BET;
      snprintf(g->action_line, sizeof g->action_line, "DEALER BETS $%d", ST_BET);
      g->sound_chips++;
      pause_for(g, 30, W_DECIDE_FACING);
    } else {
      snprintf(g->action_line, sizeof g->action_line, "DEALER CHECKS");
      pause_for(g, 26, W_ADVANCE);
    }
    break;
  }
  case W_DEALER_FOLDED:
    g->bankroll += g->staked * 2; /* the pot to the player */
    g->face = ST_FACE_ANGRY;
    snprintf(g->result_text, sizeof g->result_text, "DEALER FOLDS - YOU WIN!");
    g->mood = ST_MOOD_WIN;
    g->outcome = ST_OUT_DEALER_FOLDS;
    g->sound_win++, g->dealer_folds++, g->wins++;
    end_hand(g);
    break;
  case W_SHOWDOWN_RESULT: showdown_result(g); break;
  default: break;
  }
}

void st_tick(st_game *g, uint32_t down, bool pointer_down, int target, double dt) {
  ck_input *in = &g->in;
  ck_input_read(in, down, pointer_down, target, &g->rng, g->host, g->host_user);
  ck_tweens_update(&g->tw, dt, landed, g);
  if (g->wait > 0) { /* the dealer thinking */
    if (--g->wait == 0 && g->after_wait) {
      int w = g->after_wait;
      g->after_wait = W_NONE;
      run_wait(g, w);
    }
    return;
  }
  if (g->state == ST_STREET_DEAL) {
    next_street(g);
    return;
  }
  if (g->state == ST_SHOWDOWN && !ck_tweens_busy(&g->tw)) {
    g->state = ST_SHOWDOWN_RUN;
    showdown(g);
    return;
  }
  if (g->state == ST_IDLE || g->state == ST_RESULT) {
    if (g->confirm_held) {
      if (!ck_input_confirm_down(in)) g->confirm_held = false;
    } else if (ck_input_confirm(in) || in->tap == ST_T_SLOT0) {
      g->refill_msg = false;
      start_hand(g);
    }
    return;
  }
  if (g->state != ST_DECIDE) return;
  if (in->edge[CK_BTN_LEFT] || in->edge[CK_BTN_UP])
    if (--g->focus < 1) g->focus = g->nmenu;
  if (in->edge[CK_BTN_RIGHT] || in->edge[CK_BTN_DOWN])
    if (++g->focus > g->nmenu) g->focus = 1;
  int tapped = 0;
  if (in->tap >= ST_T_SLOT0 && in->tap < ST_T_SLOT0 + g->nmenu) tapped = in->tap - ST_T_SLOT0 + 1;
  if (tapped) g->focus = tapped;
  if (!(ck_input_confirm(in) || tapped) || g->focus < 1 || g->focus > g->nmenu) return;
  st_act act = g->menu[g->focus - 1].act;
  g->actions++;
  /* instant feedback: the press shows (and sounds) the same frame, before the dealer thinks */
  if (act == ST_ACT_CHECK) snprintf(g->action_line, sizeof g->action_line, "YOU CHECK"), g->sound_place++;
  else if (act == ST_ACT_BET) snprintf(g->action_line, sizeof g->action_line, "YOU BET $%d", ST_BET);
  else if (act == ST_ACT_RAISE) snprintf(g->action_line, sizeof g->action_line, "YOU RAISE $%d", ST_BET);
  else if (act == ST_ACT_CALL) snprintf(g->action_line, sizeof g->action_line, "YOU CALL");
  if (act == ST_ACT_CHECK) {
    g->state = ST_DEALER_ACT;
    pause_for(g, 24, W_AFTER_CHECK);
  } else if (act == ST_ACT_BET || act == ST_ACT_RAISE) {
    g->bankroll -= g->pending_bet + ST_BET;
    g->staked += g->pending_bet + ST_BET;
    g->pending_bet = 0;
    g->sound_chips++;
    g->state = ST_DEALER_ACT;
    pause_for(g, 28, W_RESPONDS);
  } else if (act == ST_ACT_CALL) {
    g->bankroll -= g->pending_bet;
    g->staked += g->pending_bet;
    g->pending_bet = 0;
    g->sound_chips++;
    g->state = ST_DEALER_ACT;
    pause_for(g, 22, W_ADVANCE);
  } else
    fold(g);
}

float st_flight(const st_game *g, bool dealer, int i) {
  const st_card *c = dealer ? &g->d[i] : &g->p[i];
  return c->flying ? ck_tweens_progress(&g->tw, dealer ? ST_TAG_D(i) : ST_TAG_P(i)) : 1;
}
