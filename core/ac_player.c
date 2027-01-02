#include "ac_player.h"
#include <math.h>
#include <string.h>

#define CLIMB_MOVE_TIME 0.533f
#define CORNER_TIME 0.8f
#define SIDE_JUMP_TIME 1.0f
#define PULLUP_WALL_TIME 1.6f
#define PULLUP_FREE_TIME 2.6f
#define GRAB_TIME 0.667f
#define COS45 0.707f

void ac_player_init(ac_player *p, const float pos[3], float fx, float fy) {
    memset(p, 0, sizeof *p);
    p->body.x = pos[0], p->body.y = pos[1], p->body.z = pos[2];
    p->body.grounded = 1;
    float len = sqrtf(fx * fx + fy * fy);
    p->fx = len > 1e-5f ? fx / len : 1, p->fy = len > 1e-5f ? fy / len : 0;
    p->health = 100;
    p->fall_top = pos[2];
    memcpy(p->safe, pos, 12);
}

/* The game's table: strict thresholds, 200 (fatal) above 20 m, on a health of 100. */
int ac_fall_damage(float h) {
    if (h > 20) return 200;
    if (h > 18) return 160;
    if (h > 16) return 120;
    if (h > 14) return 80;
    if (h > 12) return 40;
    if (h > 10) return 20;
    if (h > 8) return 10;
    return 0;
}

static void begin_move(ac_player *p, ac_action action, const float to[3], float dur, float arc, ac_state next) {
    p->from[0] = p->body.x, p->from[1] = p->body.y, p->from[2] = p->body.z;
    memcpy(p->to, to, 12);
    p->t = 0, p->dur = dur, p->arc = arc;
    p->action = action, p->next = next, p->state = AC_ST_MOVE;
    p->body.vz = 0, p->body.grounded = 0;
}

/* Feet position of a hang from the hands at `hand` on a wall facing `n`. A wall below the hands gives the feet
 * something to rest on; without one the body hangs straight down. */
static void hang_root(ac_world *w, const float hand[3], const float n[2], float root[3], int *free_hang) {
    float a[3] = {hand[0] + n[0] * 0.4f, hand[1] + n[1] * 0.4f, hand[2] - 0.9f};
    float b[3] = {hand[0] - n[0] * 0.4f, hand[1] - n[1] * 0.4f, hand[2] - 0.9f};
    *free_hang = ac_world_ray(w, a, b) >= 1.0f;
    float out = *free_hang ? 0.01f : AC_HANG_OUT;
    root[0] = hand[0] + n[0] * out, root[1] = hand[1] + n[1] * out;
    root[2] = hand[2] - (*free_hang ? AC_FREE_HANG_DROP : AC_HANG_DROP);
}

static void move_to_hang(ac_player *p, ac_world *w, const ac_grab *g, ac_action action, float dur, float arc) {
    float root[3];
    hang_root(w, g->p, g->n, root, &p->free_hang);
    memcpy(p->hand, g->p, 12);
    p->normal[0] = g->n[0], p->normal[1] = g->n[1];
    p->fx = -g->n[0], p->fy = -g->n[1];
    begin_move(p, action, root, dur, arc, AC_ST_HANG);
}

static void let_go(ac_player *p) {
    p->state = AC_ST_AIR, p->action = AC_ACT_NONE;
    p->vx = p->normal[0] * 0.8f, p->vy = p->normal[1] * 0.8f;
    p->body.vz = 0, p->body.grounded = 0;
    p->fall_top = p->body.z;
    p->grab_block = 0.35f; /* do not catch the ledge that was just released */
}

static void turn_towards(ac_player *p, float dx, float dy, float rate, float dt) {
    float cur = atan2f(p->fy, p->fx), want = atan2f(dy, dx), d = want - cur;
    while (d > 3.14159265f) d -= 6.2831853f;
    while (d < -3.14159265f) d += 6.2831853f;
    float step = rate * dt;
    d = d > step ? step : d < -step ? -step : d;
    p->fx = cosf(cur + d), p->fy = sinf(cur + d);
}

static int ground_at(ac_world *w, float x, float y, float top, float bottom, float *z) {
    return ac_world_ground(w, x, y, top, bottom, z);
}

/* A drop ahead: nothing to step down onto just beyond the capsule. */
static int drop_ahead(const ac_player *p, ac_world *w, float dist) {
    float z;
    return !ground_at(w, p->body.x + p->fx * dist, p->body.y + p->fy * dist, p->body.z + AC_STEP_HEIGHT,
                      p->body.z - AC_SNAP_DOWN, &z);
}

/* Free-run jump: to a landing beyond the gap, else to a hold across it. */
static int jump_across(ac_player *p, ac_world *w, const ac_edges *edges) {
    /* a landing about as high as the take-off wins over the ground below the gap */
    static const float lowest[2] = {1.0f, AC_JUMP_DOWN};
    for (int pass = 0; pass < 2; pass++)
    for (float d = 1.5f; d <= AC_JUMP_AHEAD; d += 0.25f) {
        float x = p->body.x + p->fx * d, y = p->body.y + p->fy * d, z, z2;
        if (!ground_at(w, x, y, p->body.z + 1.0f, p->body.z - lowest[pass], &z)) continue;
        float lx = x + p->fx * 0.4f, ly = y + p->fy * 0.4f;
        if (!ground_at(w, lx, ly, z + 0.2f, z - 0.2f, &z2) || !ac_world_can_stand(w, lx, ly, z2)) continue;
        float to[3] = {lx, ly, z2};
        float mid_from[3] = {p->body.x, p->body.y, p->body.z + 1.5f}, mid_to[3] = {lx, ly, z2 + 1.5f};
        if (ac_world_ray(w, mid_from, mid_to) < 1.0f) break; /* a wall in between */
        float dur = d / AC_SPEED_RUN;
        begin_move(p, AC_ACT_JUMP, to, dur < 0.45f ? 0.45f : dur, 0.6f, AC_ST_GROUND);
        return 1;
    }
    for (float d = 1.5f; d <= 5.0f; d += 0.5f) {
        float target[3] = {p->body.x + p->fx * d, p->body.y + p->fy * d, p->body.z + 1.1f};
        float face[2] = {-p->fx, -p->fy};
        ac_grab g;
        if (!ac_edges_find(edges, target, 0.6f, p->body.z - 1.0f, p->body.z + 2.0f, face, COS45, &g)) continue;
        move_to_hang(p, w, &g, AC_ACT_JUMP, 0.7f, 0.5f);
        return 1;
    }
    return 0;
}

/* Climb down: from the ground onto the ledge underfoot or just ahead. */
static int drop_to_hang(ac_player *p, ac_world *w, const ac_edges *edges) {
    float target[3] = {p->body.x + p->fx * 0.4f, p->body.y + p->fy * 0.4f, p->body.z};
    ac_grab g;
    if (!ac_edges_find(edges, target, 1.0f, p->body.z - 0.3f, p->body.z + 0.3f, NULL, 0, &g)) return 0;
    float z;
    if (ground_at(w, g.p[0] + g.n[0] * 0.4f, g.p[1] + g.n[1] * 0.4f, g.p[2] + 0.2f, g.p[2] - 1.0f, &z)) return 0;
    move_to_hang(p, w, &g, AC_ACT_TO_HANG, 1.0f, 0.3f);
    return 1;
}

/* Something to climb in front: a low ledge is vaulted, a higher one is jumped to and held. */
static int climb_ahead(ac_player *p, ac_world *w, const ac_edges *edges) {
    float target[3] = {p->body.x + p->fx * 0.7f, p->body.y + p->fy * 0.7f, p->body.z + 2.0f};
    float face[2] = {-p->fx, -p->fy};
    ac_grab g;
    if (ac_edges_find(edges, target, 0.7f, p->body.z + AC_VAULT_HEIGHT + 0.01f, p->body.z + AC_GRAB_REACH, face, 0.5f,
                      &g)) {
        move_to_hang(p, w, &g, AC_ACT_GRAB, GRAB_TIME, 0.2f);
        return 1;
    }
    return ac_walker_jump(&p->body, w, p->fx, p->fy);
}

static int standing_room(ac_world *w, const float hand[3], const float n[2], float to[3]) {
    to[0] = hand[0] - n[0] * AC_PULLUP_IN, to[1] = hand[1] - n[1] * AC_PULLUP_IN;
    if (!ac_world_ground(w, to[0], to[1], hand[2] + 0.25f, hand[2] - 0.25f, &to[2])) return 0;
    return ac_world_can_stand(w, to[0], to[1], to[2]);
}

static void hang_update(ac_player *p, ac_world *w, const ac_edges *edges, const ac_input *in) {
    const float *h = p->hand, *n = p->normal;
    float r[2] = {-n[1], n[0]}; /* the character's right while facing the wall (-n) */
    ac_grab g;
    float to[3];
    if (in->down_pressed) { /* catch a lower hold if there is one, else let go */
        float target[3] = {h[0], h[1], h[2] - 1.0f};
        if (ac_edges_find(edges, target, 0.6f, h[2] - 2.6f, h[2] - 0.15f, n, COS45, &g))
            move_to_hang(p, w, &g, AC_ACT_CLIMB_DOWN, 0.5f, 0);
        else
            let_go(p);
        return;
    }
    if (in->sy > 0.5f || (in->high && in->up)) {
        float target[3] = {h[0], h[1], h[2] + 0.6f};
        if (ac_edges_find(edges, target, 0.5f, h[2] + 0.15f, h[2] + 1.3f, n, COS45, &g)) {
            move_to_hang(p, w, &g, AC_ACT_CLIMB_UP, CLIMB_MOVE_TIME, 0);
        } else if (standing_room(w, h, n, to)) {
            p->fx = -n[0], p->fy = -n[1];
            begin_move(p, AC_ACT_PULL_UP, to, p->free_hang ? PULLUP_FREE_TIME : PULLUP_WALL_TIME, 0, AC_ST_GROUND);
        }
        return;
    }
    if (in->sy < -0.5f) {
        float target[3] = {h[0], h[1], h[2] - 0.6f};
        if (ac_edges_find(edges, target, 0.5f, h[2] - 1.3f, h[2] - 0.15f, n, COS45, &g))
            move_to_hang(p, w, &g, AC_ACT_CLIMB_DOWN, CLIMB_MOVE_TIME, 0);
        return;
    }
    if (fabsf(in->sx) <= 0.5f) return;
    float side = in->sx > 0 ? 1.0f : -1.0f, rx = r[0] * side, ry = r[1] * side;
    /* straight on, then around an outer corner, into an inner one, and a side jump over a gap */
    const struct {
        float along, out, radius, nx, ny;
        ac_action action;
        float time;
    } tries[] = {
        {0.4f, 0, 0.45f, n[0], n[1], AC_ACT_SHIMMY, CLIMB_MOVE_TIME},
        {0.35f, -0.35f, 0.45f, rx, ry, AC_ACT_CORNER, CORNER_TIME},
        {0.3f, 0.35f, 0.45f, -rx, -ry, AC_ACT_CORNER, CORNER_TIME},
        {1.3f, 0, 0.5f, n[0], n[1], AC_ACT_SIDE_JUMP, SIDE_JUMP_TIME},
    };
    for (unsigned i = 0; i < sizeof tries / sizeof tries[0]; i++) {
        float target[3] = {h[0] + rx * tries[i].along + n[0] * tries[i].out,
                           h[1] + ry * tries[i].along + n[1] * tries[i].out, h[2]};
        float face[2] = {tries[i].nx, tries[i].ny};
        if (!ac_edges_find(edges, target, tries[i].radius, h[2] - 0.3f, h[2] + 0.3f, face, 0.8f, &g)) continue;
        float dx = g.p[0] - h[0], dy = g.p[1] - h[1];
        if (dx * dx + dy * dy < 0.15f * 0.15f) continue; /* the end of this hold */
        if (i == 0 && dx * rx + dy * ry < 0.1f) continue;
        move_to_hang(p, w, &g, tries[i].action, tries[i].time, tries[i].action == AC_ACT_SIDE_JUMP ? 0.25f : 0);
        return;
    }
}

static void land(ac_player *p, const ac_input *in) {
    float h = p->fall_top - p->body.z;
    p->last_fall = h;
    p->state = AC_ST_GROUND, p->action = AC_ACT_NONE;
    p->health -= ac_fall_damage(h);
    p->heal = 3.0f;
    if (p->health <= 0) {
        p->health = 0;
        p->state = AC_ST_DEAD;
        p->wait = 2.0f;
        p->vx = p->vy = 0;
    } else if (h > AC_HEAVY_FALL) { /* roll out of it when running, else recover on the spot */
        int roll = in->high && (in->dx || in->dy);
        p->action = roll ? AC_ACT_ROLL : AC_ACT_STUN;
        p->wait = roll ? 0.5f : 0.9f; /* durations not from the game */
    }
}

static void ground_update(ac_player *p, ac_world *w, const ac_edges *edges, const ac_input *in, float dt) {
    float push = sqrtf(in->dx * in->dx + in->dy * in->dy);
    if (push > 1) push = 1;
    int freerun = in->high && in->up && push > 0;
    if (p->wait > 0) { /* landing: a roll keeps going, a hard landing roots the feet */
        p->wait -= dt;
        if (p->action == AC_ACT_ROLL) {
            p->vx = p->fx * AC_SPEED_JOG, p->vy = p->fy * AC_SPEED_JOG;
        } else {
            p->vx = p->vy = 0;
        }
        if (p->wait <= 0) p->action = AC_ACT_NONE;
    } else {
        float want = 0;
        if (push > 0) {
            if (in->stealth) want = AC_SPEED_DISCREET;
            else if (!in->high) want = AC_SPEED_WALK * push;
            else if (in->up) want = AC_SPEED_SPRINT;
            else want = push < 0.75f ? AC_SPEED_JOG : AC_SPEED_RUN;
            turn_towards(p, in->dx, in->dy, in->up ? 2.6f : 4.0f, dt);
        }
        float speed = sqrtf(p->vx * p->vx + p->vy * p->vy);
        speed = want > speed ? fminf(want, speed + 6.0f * dt) : fmaxf(want, speed - 14.0f * dt);
        p->vx = p->fx * speed, p->vy = p->fy * speed;

        if (in->down_pressed && drop_to_hang(p, w, edges)) return;
        if (freerun && speed > AC_SPEED_WALK) {
            if (drop_ahead(p, w, 0.6f) && jump_across(p, w, edges)) return;
            float z, x = p->body.x + p->fx * 0.8f, y = p->body.y + p->fy * 0.8f;
            float a[3] = {p->body.x, p->body.y, p->body.z + 0.6f}, b[3] = {x, y, p->body.z + 0.6f};
            /* a wall or a raised ledge right ahead */
            if ((ac_world_ray(w, a, b) < 1.0f ||
                 ground_at(w, x, y, p->body.z + AC_VAULT_HEIGHT, p->body.z + AC_STEP_HEIGHT, &z)) &&
                climb_ahead(p, w, edges))
                goto climbing;
        } else if (in->up_pressed) {
            if (climb_ahead(p, w, edges)) goto climbing;
        }
        /* low profile does not walk off a ledge */
        if (!in->high && speed > 0 && drop_ahead(p, w, 0.45f)) {
            float z;
            if (!ground_at(w, p->body.x + p->fx * 0.45f, p->body.y + p->fy * 0.45f, p->body.z, p->body.z - 1.0f, &z))
                p->vx = p->vy = 0;
        }
    }
    ac_walker_step(&p->body, w, p->vx, p->vy, dt);
    if (p->body.grounded) {
        if (!drop_ahead(p, w, 0.5f)) p->safe[0] = p->body.x, p->safe[1] = p->body.y, p->safe[2] = p->body.z;
    } else {
        p->state = AC_ST_AIR;
        p->fall_top = p->body.z;
    }
    return;
climbing: /* a vault runs on the walker's own timer */
    if (p->state == AC_ST_GROUND && p->body.climb_time > 0) p->action = AC_ACT_PULL_UP;
    if (p->state == AC_ST_GROUND && !p->body.grounded && p->body.climb_time <= 0) {
        p->state = AC_ST_AIR; /* the plain hop */
        p->action = AC_ACT_JUMP;
        p->fall_top = p->body.z;
    }
}

static void air_update(ac_player *p, ac_world *w, const ac_edges *edges, const ac_input *in, float dt) {
    if ((in->up || in->down) && p->grab_block <= 0 && p->body.vz <= 0.5f) {
        float target[3] = {p->body.x + p->fx * 0.45f, p->body.y + p->fy * 0.45f, p->body.z + 1.8f};
        float face[2] = {-p->fx, -p->fy};
        ac_grab g;
        if (ac_edges_find(edges, target, 0.7f, p->body.z + 0.9f, p->body.z + 2.6f, face, 0.5f, &g)) {
            p->health -= ac_fall_damage(p->fall_top - p->body.z); /* a long fall still hurts the arms */
            if (p->health > 0) {
                p->fall_top = p->body.z;
                move_to_hang(p, w, &g, AC_ACT_GRAB, 0.25f, 0);
                return;
            }
        }
    }
    ac_walker_step(&p->body, w, p->vx, p->vy, dt);
    if (p->body.z > p->fall_top) p->fall_top = p->body.z;
    if (p->body.grounded) land(p, in);
}

void ac_player_update(ac_player *p, ac_world *w, const ac_edges *edges, const ac_input *in, float dt) {
    if (!(dt > 0)) return;
    if (dt > 0.1f) dt = 0.1f;
    if (p->grab_block > 0) p->grab_block -= dt;
    if (p->heal > 0) {
        p->heal -= dt;
    } else if (p->health > 0 && p->health < 100) { /* regeneration rate not from the game */
        p->health += 1;
        p->heal = 0.1f;
    }
    if (p->body.z < w->min[2] - 50) p->state = AC_ST_DEAD, p->wait = 0;
    switch (p->state) {
    case AC_ST_GROUND:
        if (p->body.climb_time > 0) { /* vault */
            ac_walker_step(&p->body, w, 0, 0, dt);
            if (p->body.climb_time <= 0) p->action = AC_ACT_NONE, p->vx = p->vy = 0;
            break;
        }
        ground_update(p, w, edges, in, dt);
        break;
    case AC_ST_AIR: air_update(p, w, edges, in, dt); break;
    case AC_ST_HANG: hang_update(p, w, edges, in); break;
    case AC_ST_MOVE: {
        p->t += dt;
        float s = fminf(p->t / p->dur, 1.0f), h = s, z = s;
        if (p->action == AC_ACT_PULL_UP) { /* rise first, then move over the edge */
            z = fminf(s / 0.65f, 1.0f);
            h = fmaxf(s - 0.65f, 0.0f) / 0.35f;
        } else if (p->action == AC_ACT_TO_HANG) { /* out over the edge, then down */
            h = fminf(s / 0.45f, 1.0f);
            z = fmaxf(s - 0.3f, 0.0f) / 0.7f;
        }
        p->body.x = p->from[0] + (p->to[0] - p->from[0]) * h;
        p->body.y = p->from[1] + (p->to[1] - p->from[1]) * h;
        p->body.z = p->from[2] + (p->to[2] - p->from[2]) * z + p->arc * 4 * s * (1 - s);
        if (s >= 1.0f) {
            p->state = p->next;
            p->action = AC_ACT_NONE;
            p->body.x = p->to[0], p->body.y = p->to[1], p->body.z = p->to[2];
            p->fall_top = p->body.z;
            p->body.grounded = p->next == AC_ST_GROUND;
            /* a free-run jump lands running; the other moves end still */
            if (p->next == AC_ST_GROUND && in->high && in->up)
                p->vx = p->fx * AC_SPEED_RUN, p->vy = p->fy * AC_SPEED_RUN;
            else
                p->vx = p->vy = 0;
        }
        break;
    }
    case AC_ST_DEAD:
        p->wait -= dt;
        if (p->wait <= 0) { /* back to the last safe spot */
            float safe[3] = {p->safe[0], p->safe[1], p->safe[2]};
            ac_player_init(p, safe, p->fx, p->fy);
        }
        break;
    }
}

const char *ac_player_status(const ac_player *p) {
    static const char *const act[] = {"", "jump", "grab", "shimmy", "corner", "side jump", "climb up", "climb down",
                                      "pull up", "climb down", "roll", "hard landing"};
    if (p->state == AC_ST_DEAD) return "dead";
    if (p->action != AC_ACT_NONE) return act[p->action];
    if (p->state == AC_ST_HANG) return p->free_hang ? "free hang" : "hang";
    if (p->state == AC_ST_AIR) return "fall";
    float speed = sqrtf(p->vx * p->vx + p->vy * p->vy);
    return speed < 0.1f ? "stand" : speed < 1.5f ? "discreet" : speed < 2.5f ? "walk" : speed < 5.6f ? "run" : "sprint";
}
