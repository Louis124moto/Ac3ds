/* Static world collision and a walking character.
 * Shape formats, component layout and the character's dimensions come from
 * Banned445/AC1-Movement-Rewritten (MIT); the solver here is a small one written for ARM11. */
#ifndef AC_COLLIDE_H
#define AC_COLLIDE_H
#include "ac_assets.h"

#define AC_PLAYER_RADIUS 0.4f
#define AC_PLAYER_HEIGHT 1.8f
#define AC_PLAYER_EYE 1.65f
#define AC_STEP_HEIGHT 0.37f  /* lower obstacles pass under the grounded capsule */
#define AC_SNAP_DOWN 0.58f    /* the feet follow drops up to this */
#define AC_MIN_GROUND_Z 0.6f  /* cos 53 deg: steeper surfaces cannot be walked on */
#define AC_GRAVITY 9.8f
#define AC_SPEED_WALK 1.90f
#define AC_SPEED_JOG 3.54f
#define AC_SPEED_RUN 5.12f
#define AC_SPEED_SPRINT 6.28f
#define AC_LEDGE_REACH 3.0f     /* highest ledge above the feet that the standing jump reaches */
#define AC_VAULT_HEIGHT 1.2f    /* lower ledges are mounted directly */
#define AC_PULLUP_IN 0.5f       /* the climb ends this far inside the ledge */
#define AC_VAULT_TIME 0.6f
#define AC_CLIMB_TIME 2.2f      /* jump up (0.6 s) and wall pull-up (1.6 s) */
#define AC_JUMP_SPEED 4.43f     /* not from the game: rises 1 m */

typedef struct {
    float v[3][3], n[3]; /* world space, Z up; n is unit length, either winding */
} ac_tri;

typedef struct {
    ac_tri *tris;
    uint32_t count, cap;
    float min[3], max[3];
    /* uniform XY grid */
    float cell, ox, oy;
    uint32_t nx, ny, *start, *items, *large, nlarge, *stamp, query;
    /* loading statistics */
    uint32_t bodies, failed_shapes;
} ac_world;

ac_err ac_world_add(ac_world *w, const float v[3][3]); /* degenerate triangles are dropped */
ac_err ac_world_build(ac_world *w);                    /* call once after the last add */
/* Triangles of every solid rigid body of the pack's entities. Builds the grid. */
ac_err ac_world_load(ac_world *w, ac_pack *p);
void ac_world_free(ac_world *w);
/* Highest walkable surface under (x, y) with z in [bottom, top]. */
int ac_world_ground(ac_world *w, float x, float y, float top, float bottom, float *z);
/* First triangle crossed by the segment: fraction in [0, 1] of the way, or 1 when clear. */
float ac_world_ray(ac_world *w, const float from[3], const float to[3]);
/* Whether the capsule can stand with its feet at (x, y, z): ground there and nothing overhead. */
int ac_world_can_stand(ac_world *w, float x, float y, float z);
/* A standing place near (x, y); returns 0 if the world has no walkable surface. */
int ac_world_spawn(ac_world *w, float x, float y, float pos[3]);

/* One collision shape resource, as local-space triangles. */
typedef ac_err (*ac_tri_fn)(void *ctx, const float v[3][3]);
ac_err ac_shape_parse(const uint8_t *d, size_t n, ac_tri_fn emit, void *ctx);

typedef struct {
    float x, y, z, vz; /* feet */
    int grounded;
    /* a ledge climb in progress while climb_time > 0 */
    float climb_t, climb_time, from[3], to[3];
} ac_walker;

/* Facing (fx, fy): climbs the ledge in front if one is within reach, else hops when on the ground.
 * Calling it again while airborne catches a ledge. Returns 1 when a climb starts. */
int ac_walker_jump(ac_walker *p, ac_world *w, float fx, float fy);
/* (vx, vy): wanted horizontal velocity in m/s, ignored during a climb. */
void ac_walker_step(ac_walker *p, ac_world *w, float vx, float vy, float dt);
#endif
