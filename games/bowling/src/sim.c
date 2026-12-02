/* bowling's simulation, ported from the original Lua game's buildAlley, newPin, placeBall, throw, the hook in
 * love.update, countDown, clearDeadwood and resetPins. What is new: the gutters are real channels the ball drops into
 * (the original's were flat boxes the oversized ball rode the edge of), kickbacks stand beside the deck as a real
 * alley's do, and the pinsetter works: a sweep, a table that lifts what stands and a rake that carries the deadwood
 * into the pit, all kinematic bodies pushing real pins. */
#include "sim.h"

#include <math.h>
#include <string.h>

#include "bowl.h"
#include "shot.h"

#define U(px) ((px) / BW_PPM)          /* px to simulated metres */
#define P(m) ((m) * BW_PPM)            /* and back */

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float smooth(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }

/* the gutter's channel: a circular trough under each side of the lane (bowl.h keeps the original's flat GUTTER_W for
 * the record; the channel is what the ball and pins meet) */
#define GW BW_GUT_W                      /* channel width, px */
#define G_R BW_GUT_R                     /* its radius */
#define G_DEPTH BW_GUT_DEPTH             /* its bottom below the lane */
#define CAP_H BW_CAP_H                   /* the capping beside it, above the lane */
#define CAP_HW (BW_CAP_W * 0.5f)
#define KICK_H 380.0f                   /* the kickbacks beside the deck */
#define KICK_Z0 (BW_PIN_ROW_Z - 150.0f)

static cw_shape3d_def def_with(float friction, float rest, float roll, float density) {
  cw_shape3d_def sd = cw_shape3d_default_def();
  sd.material.friction = friction, sd.material.restitution = rest, sd.material.rolling_resistance = roll;
  sd.density = density;
  return sd;
}

static void box(cw_body3d b, const cw_shape3d_def *sd, float cx, float cy, float cz, float hx, float hy, float hz) {
  cw_shape3d_box(b, sd, (t3_vec3){ U(hx), U(hy), U(hz) }, cw_xform3_at(U(cx), U(cy), U(cz)));
}

/* one side's channel as flat strips along z, each a thin box tangent to the arc */
static void channel(cw_body3d b, const cw_shape3d_def *sd, float side, float z0, float z1) {
  float cx = side * (BW_LANE_W * 0.5f + GW * 0.5f), cy = G_R - G_DEPTH;
  float half_span = asinf((GW * 0.5f) / G_R);
  const int N = 9;
  float zc = (z0 + z1) * 0.5f, hz = (z1 - z0) * 0.5f;
  for (int i = 0; i < N; i++) {
    float a0 = -half_span + 2 * half_span * (float)i / N, a1 = -half_span + 2 * half_span * (float)(i + 1) / N;
    float am = (a0 + a1) * 0.5f;
    /* a point on the arc below the centre: angle 0 is straight down */
    float px = cx + sinf(am) * G_R, py = cy - cosf(am) * G_R;
    float chord = 2 * G_R * sinf((a1 - a0) * 0.5f);
    const float th = 8;
    /* push the strip outward by half its thickness so its inner face is the arc */
    float nx = -sinf(am), ny = cosf(am); /* the inward normal (toward the centre) */
    float bx = px - nx * th * 0.5f, by = py - ny * th * 0.5f;
    t3_quat q = { 0, 0, sinf(am * 0.5f), cosf(am * 0.5f) }; /* rotate about z by am */
    cw_shape3d_box(b, sd, (t3_vec3){ U(chord * 0.5f + 1), U(th * 0.5f), U(hz) },
                   (cw_xform3){ { U(bx), U(by), U(zc) }, q });
  }
}

static void build_alley(bw_sim *s) {
  cw_body3d_def bd = cw_body3d_default_def();
  bd.type = CW_BODY_STATIC;
  cw_body3d a = cw_body3d_create(s->world, &bd);
  cw_shape3d_def sd = def_with(BW_LANE_FRICTION, 0, 0, 1); /* the original's static surfaces: Box3D's default material */

  /* the lane: a thin box whose top is y = 0, from the foul line to the end of the deck */
  float lane_mid = (BW_FOUL_Z + BW_LANE_LEN) * 0.5f, lane_half = (BW_LANE_LEN - BW_FOUL_Z) * 0.5f;
  box(a, &sd, 0, -20, lane_mid, BW_LANE_W * 0.5f, 20, lane_half);
  /* the approach behind the foul line (the ball never goes there, but a pin might) */
  box(a, &sd, 0, -20, BW_FOUL_Z * 0.5f - 400, BW_LANE_W * 0.5f + GW + 40, 20, BW_FOUL_Z * 0.5f + 400);

  for (int k = 0; k < 2; k++) {
    float side = k ? 1.0f : -1.0f;
    channel(a, &sd, side, BW_FOUL_Z, BW_LANE_LEN);
    /* the capping beyond the channel (the original's outer wall: the ball cannot leave the building) */
    box(a, &sd, side * (BW_LANE_W * 0.5f + GW + CAP_HW), (CAP_H - G_DEPTH) * 0.5f - 6, lane_mid, CAP_HW, (CAP_H + G_DEPTH) * 0.5f + 6, lane_half);
    /* the kickbacks: tall side walls beside the deck and the pit that pins rattle off */
    float kz0 = KICK_Z0, kz1 = BW_DECK_END_Z + BW_PIT_LEN;
    box(a, &sd, side * (BW_LANE_W * 0.5f + GW + CAP_HW), (KICK_H - BW_PIT_DEPTH) * 0.5f, (kz0 + kz1) * 0.5f, CAP_HW,
        (KICK_H + BW_PIT_DEPTH) * 0.5f, (kz1 - kz0) * 0.5f);
  }

  /* THE PIT: the floor falls away behind the deck into a well, so pins that fly off the back are gone */
  float pit_mid = BW_DECK_END_Z + BW_PIT_LEN * 0.5f;
  box(a, &sd, 0, -BW_PIT_DEPTH, pit_mid, BW_LANE_W * 0.5f + GW, 20, BW_PIT_LEN * 0.5f);
  /* the backstop at its far end, padded: what reaches it drops instead of rebounding */
  cw_shape3d_def pad = def_with(0.9f, 0.02f, 0, 1);
  box(a, &pad, 0, -BW_PIT_DEPTH * 0.5f + 60, BW_DECK_END_Z + BW_PIT_LEN, BW_LANE_W * 0.5f + GW, BW_PIT_DEPTH * 0.5f + 160, 24);
}

/* A pin: six stacked hulls on one dynamic body (a flat base it tips over and stays down on), the real USBC profile
 * divided through by the belly radius */
static void make_pin_shapes(cw_body3d b) {
  const float H = BW_PIN_H, R = BW_PIN_R;
  const float r_base = R * 0.472f, r_belly = R, r_neck = R * 0.377f, r_head = R * 0.590f;
  /* height, bottom radius, top radius, centre (all over H or px) */
  const float sec[6][4] = {
    { H * 0.10f, r_base, r_base, -H * 0.45f },
    { H * 0.20f, r_base, r_belly, -H * 0.30f },
    { H * 0.16f, r_belly, r_belly * 0.96f, -H * 0.12f },
    { H * 0.28f, r_belly * 0.96f, r_neck, H * 0.10f },
    { H * 0.16f, r_neck, r_head, H * 0.32f },
    { H * 0.10f, r_head, r_head * 0.62f, H * 0.45f },
  };
  cw_shape3d_def sd = def_with(BW_PIN_FRICTION, BW_PIN_REST, 0, BW_PIN_DENSITY * 1000);
#ifdef BOWLING_NO_PIN_ACTION
  sd.group = -1; /* the pin-action check's control: pins pass through each other, so only what the ball touches falls */
#endif
  t3_vec3 pts[BW_PIN_SEG * 2];
  for (int k = 0; k < 6; k++) {
    float h = sec[k][0], r0 = sec[k][1], r1 = sec[k][2], c = sec[k][3];
    for (int i = 0; i < BW_PIN_SEG; i++) {
      float a = (float)i / BW_PIN_SEG * 6.2831853f;
      pts[i] = (t3_vec3){ U(cosf(a) * r0), U(c - h * 0.5f), U(sinf(a) * r0) };
      pts[BW_PIN_SEG + i] = (t3_vec3){ U(cosf(a) * r1), U(c + h * 0.5f), U(sinf(a) * r1) };
    }
    cw_shape3d_hull(b, &sd, pts, BW_PIN_SEG * 2);
  }
}

static cw_xform3 at_px(float x, float y, float z) { return cw_xform3_at(U(x), U(y), U(z)); }

static void pin_set_dynamic(bw_pin *p, cw_xform3 x) {
  cw_body3d_set_type(p->body, CW_BODY_DYNAMIC);
  cw_body3d_set_transform(p->body, x);
  cw_body3d_set_velocity(p->body, (t3_vec3){ 0, 0, 0 });
  cw_body3d_set_angular_velocity(p->body, (t3_vec3){ 0, 0, 0 });
}

static void pin_park(bw_pin *p) {
  /* out of play: kinematic and still, far under the floor (the view hides a parked pin) */
  cw_body3d_set_type(p->body, CW_BODY_KINEMATIC);
  cw_body3d_set_transform(p->body, at_px(p->x, -900, p->z));
  cw_body3d_set_velocity(p->body, (t3_vec3){ 0, 0, 0 });
  cw_body3d_set_angular_velocity(p->body, (t3_vec3){ 0, 0, 0 });
  p->parked = true, p->lifted = false;
}

void bw_sim_build(bw_sim *s) {
  memset(s, 0, sizeof *s);
  cw_world3d_def wd = cw_world3d_default_def();
  wd.gravity = (t3_vec3){ 0, -BW_GRAVITY, 0 };
  wd.substeps = BW_SUBSTEPS;
  wd.workers = 1; /* ten pins and a ball: the calling thread (the same bits either way) */
  s->world = cw_world3d_create(&wd);
  build_alley(s);

  cw_body3d_def bd = cw_body3d_default_def();
  bd.type = CW_BODY_DYNAMIC;
  bd.linear_damping = BW_PIN_LIN_DAMP, bd.angular_damping = BW_PIN_ANG_DAMP;
  for (int i = 0; i < 10; i++) {
    bw_pin *p = &s->pins[i];
    bw_pin_spot(i, &p->x, &p->z);
    bd.position = (t3_vec3){ U(p->x), U(BW_PIN_H * 0.5f), U(p->z) };
    p->body = cw_body3d_create(s->world, &bd);
    make_pin_shapes(p->body);
  }

  bd.position = (t3_vec3){ 0, U(BW_BALL_R), U(BW_FOUL_Z + BW_BALL_R) };
  bd.linear_damping = BW_BALL_LIN_DAMP, bd.angular_damping = BW_BALL_ANG_DAMP;
  bd.bullet = true;
  s->ball = cw_body3d_create(s->world, &bd);
  cw_shape3d_def bs = def_with(BW_BALL_FRICTION, BW_BALL_REST, BW_BALL_ROLL, BW_BALL_DENSITY * 1000);
  cw_shape3d_sphere(s->ball, &bs, (t3_vec3){ 0, 0, 0 }, U(BW_BALL_R));

  /* the rake: a kinematic bar across the deck, parked high until a cycle needs it */
  cw_body3d_def rd = cw_body3d_default_def();
  rd.type = CW_BODY_KINEMATIC;
  rd.position = (t3_vec3){ 0, U(900), U(BW_PIN_ROW_Z) };
  s->rake = cw_body3d_create(s->world, &rd);
  cw_shape3d_def rs = def_with(0.3f, 0.1f, 0, 1);
  cw_shape3d_box(s->rake, &rs, (t3_vec3){ U(BW_LANE_W * 0.5f + GW - 4), U(30), U(10) }, cw_xform3_identity());
  s->sweep_y = 420, s->table_y = 520, s->rake_z = BW_PIN_ROW_Z - 80;
  bw_sim_place_ball(s);
}

void bw_sim_destroy(bw_sim *s) {
  if (cw_world3d_valid(s->world)) cw_world3d_destroy(s->world);
  memset(s, 0, sizeof *s);
}

void bw_sim_place_ball(bw_sim *s) {
  cw_body3d_set_transform(s->ball, at_px(0, BW_BALL_R, BW_FOUL_Z + BW_BALL_R));
  cw_body3d_set_velocity(s->ball, (t3_vec3){ 0, 0, 0 });
  cw_body3d_set_angular_velocity(s->ball, (t3_vec3){ 0, 0, 0 });
  s->rolling = false, s->settle_t = 0, s->throw_spin = 0;
  s->hit_rack = s->in_gutter = false;
  s->prev_standing = bw_sim_standing(s);
}

void bw_sim_throw(bw_sim *s, float vx, float vz, float throw_spin) {
  if (s->cycling) bw_sim_finish_cycle(s);
  cw_body3d_set_velocity(s->ball, (t3_vec3){ U(vx), 0, U(vz) });
  /* the original releases the ball with the curve's side roll about the line of the lane */
  float roll = s->hook_control == BW_HOOK_PUSH_ONLY ? 0 : -throw_spin * BW_MAX_SPIN;
  /* a throw too slow to skid to the pins carries less side roll (bowl.h, the curve always follows the meter) */
  if (s->hook_control != BW_HOOK_ORIGINAL_LOW) roll *= powf(fminf(1, bw_hook_afford(sqrtf(vx * vx + vz * vz), BW_FOUL_Z + BW_BALL_R)), BW_HOOK_ROLL_SPIN);
  cw_body3d_set_angular_velocity(s->ball, (t3_vec3){ 0, 0, roll });
  s->throw_spin = throw_spin;
  s->hook_rolling = false;
  s->rolling = true, s->settle_t = 0;
  s->hit_rack = s->in_gutter = false;
  s->prev_standing = bw_sim_standing(s);
}

static bool pin_upright(const bw_pin *p, float *py) {
  cw_xform3 x = cw_body3d_transform(p->body);
  float uy = 1 - 2 * (x.q.x * x.q.x + x.q.z * x.q.z);
  *py = P(x.p.y);
  return uy >= BW_DOWN_TILT && *py > BW_PIN_H * 0.3f;
}

int bw_sim_standing(const bw_sim *s) {
  int n = 0;
  for (int i = 0; i < 10; i++) {
    float py;
    if (!s->pins[i].parked && pin_upright(&s->pins[i], &py)) n++;
  }
  return n;
}

int bw_sim_count_down(bw_sim *s) {
  int n = 0;
  for (int i = 0; i < 10; i++) {
    bw_pin *p = &s->pins[i];
    if (!p->down) {
      float py;
      bool up = !p->parked && pin_upright(p, &py);
      cw_xform3 x = cw_body3d_transform(p->body);
      bool moved = fabsf(P(x.p.x) - p->x) > BW_PIN_R || fabsf(P(x.p.z) - p->z) > BW_PIN_R;
      if (!up || moved) p->down = true;
    }
    if (p->down) n++;
  }
  return n;
}

static void step_cycle(bw_sim *s, float dt);

bool bw_sim_step(bw_sim *s, float dt) {
  s->ev_hit_rack = s->ev_gutter = false;
  s->ev_pins_fell = 0;
  s->steps++;
  bool ended = false;
  if (s->rolling && s->throw_spin != 0) {
    /* THE HOOK BITES, before the step, every step, while the ball is on the boards */
    cw_xform3 b = cw_body3d_transform(s->ball);
    float f = (P(b.p.z) - BW_FOUL_Z) / (BW_PIN_ROW_Z - BW_FOUL_Z);
    float spin = 0, acc = 0;
    bool bites = false;
    if (P(b.p.y) > -40) {
      if (s->hook_control == BW_HOOK_PUSH_ONLY) acc = bw_hook_force_only(s->throw_spin, f), bites = acc != 0;
      else if ((bites = bw_hook(s->throw_spin, f, &spin, &acc))) {
        /* can the ball afford the skid to the head pin? (bowl.h) Past the head pin it stays as it was. */
        float k = 1;
        if (s->hook_control != BW_HOOK_ORIGINAL_LOW && P(b.p.z) < BW_PIN_ROW_Z) k = bw_hook_afford(P(cw_body3d_velocity(s->ball).z), P(b.p.z));
        if (k < 1) s->hook_rolling = true;
        if (!s->hook_rolling) cw_body3d_set_angular_velocity(s->ball, (t3_vec3){ 0, 0, spin }); /* the skid, the original's */
        else acc *= powf(fmaxf(0, fminf(1, k)), BW_HOOK_ROLL_PUSH);                                 /* rolling: the push alone */
      }
    }
    if (bites) {
      float m = cw_body3d_mass(s->ball);
      cw_body3d_apply_force(s->ball, (t3_vec3){ U(acc) * m, 0, 0 }, NULL);
    }
  }
  step_cycle(s, dt);
  cw_world3d_step(s->world, dt);

  if (s->rolling) {
    t3_vec3 v = cw_body3d_velocity(s->ball);
    float speed = P(sqrtf(v.x * v.x + v.y * v.y + v.z * v.z));
    float bx, by, bz;
    bw_sim_ball_pos(s, &bx, &by, &bz);
    /* the gutter: the ball has left the boards and dropped into the channel */
    if (!s->in_gutter && fabsf(bx) > BW_LANE_W * 0.5f + 12 && by < BW_BALL_R * 0.6f && bz < BW_PIN_ROW_Z) {
      s->in_gutter = true;
      s->ev_gutter = true;
    }
    /* the crash, once, when the ball reaches the rack */
    if (!s->hit_rack && !s->in_gutter && bz > BW_PIN_ROW_Z - BW_PIN_SPACING) {
      s->hit_rack = true;
      s->ev_hit_rack = true;
      s->ev_hit_speed = speed;
    }
    int standing = bw_sim_standing(s);
    if (standing < s->prev_standing && s->hit_rack) s->ev_pins_fell = s->prev_standing - standing;
    s->prev_standing = standing;

    /* everything has stopped (a pin knocked out of the world is in free fall and does not count) */
    bool moving = speed > BW_STILL_BALL;
    if (!moving)
      for (int i = 0; i < 10; i++) {
        const bw_pin *p = &s->pins[i];
        if (p->parked) continue;
        cw_xform3 x = cw_body3d_transform(p->body);
        if (P(x.p.y) <= -400) continue;
        t3_vec3 pv = cw_body3d_velocity(p->body);
        if (P(sqrtf(pv.x * pv.x + pv.y * pv.y + pv.z * pv.z)) > BW_STILL_PIN) { moving = true; break; }
      }
    if (moving) s->settle_t = 0;
    else {
      /* a beat of stillness, so a pin teetering back upright is not counted as down */
      s->settle_t += dt;
      if (s->settle_t > BW_SETTLE_S) ended = true;
    }
    if (bz > BW_LANE_LEN + 20 || by < -600) s->settle_t += dt * 2;
    if (ended) s->rolling = false;
  }
  return ended;
}

/* ── the pinsetter ─────────────────────────────────────────────────────── */

#define SWEEP_UP 420.0f
#define SWEEP_DOWN 26.0f
#define TABLE_UP 520.0f
#define LIFT 230.0f
#define RAKE_Z0 (BW_PIN_ROW_Z - 80.0f)
#define RAKE_Z1 (BW_DECK_END_Z + 300.0f)

void bw_sim_begin_cycle(bw_sim *s, bw_rack kind) {
  if (s->cycling) bw_sim_finish_cycle(s);
  if (kind == BW_RACK_DONE) kind = BW_RACK_NEW; /* the game is over: the rack is cleared and reset for the next */
  s->cycling = true, s->cycle_t = 0, s->cycle_kind = kind;
  for (int i = 0; i < 10; i++) {
    bw_pin *p = &s->pins[i];
    p->lifted = false;
    if (kind == BW_RACK_CLEAR_DEADWOOD && !p->down && !p->parked) {
      cw_xform3 x = cw_body3d_transform(p->body);
      p->lifted = true, p->lift_x = P(x.p.x), p->lift_z = P(x.p.z);
    }
  }
}

static void place_table_pins(bw_sim *s, float h, float dt, bool teleport) {
  for (int i = 0; i < 10; i++) {
    bw_pin *p = &s->pins[i];
    if (!p->lifted) continue;
    cw_xform3 x = at_px(p->lift_x, BW_PIN_H * 0.5f + 0.5f + h, p->lift_z);
    if (teleport) cw_body3d_set_transform(p->body, x);
    else cw_body3d_set_target(p->body, x, dt);
  }
}

static void end_cycle(bw_sim *s) {
  for (int i = 0; i < 10; i++) {
    bw_pin *p = &s->pins[i];
    if (p->lifted) {
      pin_set_dynamic(p, at_px(p->lift_x, BW_PIN_H * 0.5f + 0.5f, p->lift_z));
      p->lifted = false;
    } else if (p->down && !p->parked) pin_park(p);
  }
  cw_body3d_set_transform(s->rake, at_px(0, 900, RAKE_Z0));
  s->cycling = false;
  s->sweep_y = SWEEP_UP, s->table_y = TABLE_UP, s->rake_z = RAKE_Z0;
}

/* each phase of the cycle as [start, end] seconds */
static float phase(float t, float a, float b) { return smooth((t - a) / (b - a)); }

static void step_cycle(bw_sim *s, float dt) {
  if (!s->cycling) return;
  float t = s->cycle_t += dt;
  bool fresh = s->cycle_kind == BW_RACK_NEW;
  /* the sweep drops in front of the deck first and rises last */
  s->sweep_y = SWEEP_UP + (SWEEP_DOWN - SWEEP_UP) * phase(t, 0.0f, 0.30f) * (1 - phase(t, 2.10f, 2.40f));
  if (!fresh) {
    /* the table comes down over what stands, takes it and lifts it clear of the rake */
    float down = phase(t, 0.25f, 0.55f), up = phase(t, 0.60f, 0.85f), lower = phase(t, 1.70f, 2.05f), rise = phase(t, 2.05f, 2.30f);
    s->table_y = TABLE_UP + (BW_PIN_H + 6 - TABLE_UP) * down + LIFT * (up - lower) + (TABLE_UP - BW_PIN_H - 6) * rise;
    if (t >= 0.55f) {
      bool first = t - dt < 0.55f;
      for (int i = 0; i < 10; i++)
        if (s->pins[i].lifted && first) cw_body3d_set_type(s->pins[i].body, CW_BODY_KINEMATIC);
      if (t < 2.05f) place_table_pins(s, LIFT * (up - lower), dt, false);
      else if (t - dt < 2.05f)
        for (int i = 0; i < 10; i++)
          if (s->pins[i].lifted) {
            pin_set_dynamic(&s->pins[i], at_px(s->pins[i].lift_x, BW_PIN_H * 0.5f + 0.5f, s->pins[i].lift_z));
            s->pins[i].lifted = false;
          }
    }
  }
  /* the rake: down onto the deck in front of the spots, back through the pit, up and home */
  float r0 = fresh ? 0.30f : 0.85f, r1 = r0 + 0.75f;
  float rz = RAKE_Z0 + (RAKE_Z1 - RAKE_Z0) * phase(t, r0, r1);
  float ry = t < r0 - 0.15f ? 900 : t < r1 + 0.05f ? 30 + 900 * (1 - phase(t, r0 - 0.15f, r0)) : 900;
  if (t >= r0 - 0.15f && t < r1 + 0.05f) cw_body3d_set_target(s->rake, at_px(0, ry, rz), dt);
  else cw_body3d_set_transform(s->rake, at_px(0, 900, RAKE_Z0));
  s->rake_z = rz;
  if (fresh) {
    /* the swept rack is parked, and the table sets ten new pins on their spots */
    float down = phase(t, 1.25f, 1.85f), rise = phase(t, 1.95f, 2.25f);
    s->table_y = TABLE_UP + (BW_PIN_H + 6 - TABLE_UP) * down + (TABLE_UP - BW_PIN_H - 6) * rise;
    if (t >= 1.15f && t - dt < 1.15f)
      for (int i = 0; i < 10; i++) {
        bw_pin *p = &s->pins[i];
        cw_body3d_set_type(p->body, CW_BODY_KINEMATIC);
        p->lift_x = p->x, p->lift_z = p->z, p->lifted = true, p->parked = false, p->down = false;
        cw_body3d_set_transform(p->body, at_px(p->x, BW_PIN_H * 0.5f + 0.5f + (TABLE_UP - BW_PIN_H - 6), p->z));
        cw_body3d_set_velocity(p->body, (t3_vec3){ 0, 0, 0 });
        cw_body3d_set_angular_velocity(p->body, (t3_vec3){ 0, 0, 0 });
      }
    if (t >= 1.15f && t < 1.90f) place_table_pins(s, (TABLE_UP - BW_PIN_H - 6) * (1 - down), dt, false);
    if (t >= 1.90f && t - dt < 1.90f)
      for (int i = 0; i < 10; i++) {
        bw_pin *p = &s->pins[i];
        pin_set_dynamic(p, at_px(p->x, BW_PIN_H * 0.5f + 0.5f, p->z));
        p->lifted = false;
      }
  }
  if (t >= BW_CYCLE_S) end_cycle(s);
}

void bw_sim_reset_rack(bw_sim *s) {
  for (int i = 0; i < 10; i++) {
    bw_pin *p = &s->pins[i];
    pin_set_dynamic(p, at_px(p->x, BW_PIN_H * 0.5f, p->z));
    p->down = p->parked = p->lifted = false;
  }
  cw_body3d_set_transform(s->rake, at_px(0, 900, RAKE_Z0));
  s->cycling = false;
  s->sweep_y = SWEEP_UP, s->table_y = TABLE_UP, s->rake_z = RAKE_Z0;
}

void bw_sim_finish_cycle(bw_sim *s) {
  if (!s->cycling) return;
  if (s->cycle_kind == BW_RACK_NEW) {
    bw_sim_reset_rack(s);
    return;
  }
  end_cycle(s);
}

void bw_sim_ball_pos(const bw_sim *s, float *x, float *y, float *z) {
  cw_xform3 b = cw_body3d_transform(s->ball);
  *x = P(b.p.x), *y = P(b.p.y), *z = P(b.p.z);
}

float bw_sim_ball_speed(const bw_sim *s) {
  t3_vec3 v = cw_body3d_velocity(s->ball);
  return P(sqrtf(v.x * v.x + v.y * v.y + v.z * v.z));
}

cw_xform3 bw_sim_pin_xform(const bw_sim *s, int i) { return cw_body3d_transform(s->pins[i].body); }
