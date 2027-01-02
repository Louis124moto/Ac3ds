/* The movable character: high and low profile, free-run, jumps, grabbing ledges, hanging, shimmying,
 * climbing between holds, climbing down and falls. Controls are abstract here; the app maps them.
 * Dimensions, speeds, turn rates, hang offsets and the fall table are the values recovered by
 * Banned445/AC1-Movement-Rewritten (MIT); the state machine is a much smaller one of our own. */
#ifndef AC_PLAYER_H
#define AC_PLAYER_H
#include "ac_guide.h"

typedef enum { AC_ST_GROUND, AC_ST_AIR, AC_ST_HANG, AC_ST_MOVE, AC_ST_DEAD } ac_state;

typedef enum {
    AC_ACT_NONE, AC_ACT_JUMP, AC_ACT_GRAB, AC_ACT_SHIMMY, AC_ACT_CORNER, AC_ACT_SIDE_JUMP, AC_ACT_CLIMB_UP,
    AC_ACT_CLIMB_DOWN, AC_ACT_PULL_UP, AC_ACT_TO_HANG, AC_ACT_ROLL, AC_ACT_STUN
} ac_action;

typedef struct {
    float dx, dy; /* wanted direction on the ground, world space, length 0..1 */
    float sx, sy; /* raw stick: right and up, used while hanging */
    int high;     /* high profile (R) */
    int up;       /* parkour up held (B): with `high`, free-run */
    int up_pressed;
    int down;     /* parkour down held (A) */
    int down_pressed;
    int stealth;  /* discreet walk (L) */
} ac_input;

typedef struct {
    ac_walker body;
    ac_state state;
    ac_action action;
    float fx, fy;  /* unit facing */
    float vx, vy;  /* horizontal velocity */
    float hand[3], normal[2]; /* while hanging or moving to a hang */
    int free_hang;
    float from[3], to[3], t, dur, arc;
    ac_state next;
    float wait;    /* landing recovery or time dead */
    float fall_top, last_fall, safe[3];
    int health;
    float heal, grab_block;
} ac_player;

#define AC_SPEED_DISCREET 1.2f /* not from the game */
#define AC_HANG_DROP 1.1f
#define AC_HANG_OUT 0.5f
#define AC_FREE_HANG_DROP 2.4f
#define AC_GRAB_REACH 3.0f
#define AC_JUMP_AHEAD 8.0f
#define AC_JUMP_DOWN 3.0f
#define AC_HEAVY_FALL 3.0f

void ac_player_init(ac_player *p, const float pos[3], float fx, float fy);
void ac_player_update(ac_player *p, ac_world *w, const ac_edges *edges, const ac_input *in, float dt);
/* Damage of a fall of `height` metres (100 kills). */
int ac_fall_damage(float height);
const char *ac_player_status(const ac_player *p);
#endif
