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
/* Triangles of every solid rigid body of the pack's entities (shapes may live in `shared`). Builds the grid. */
ac_err ac_world_load(ac_world *w, ac_pack *p, ac_pack *shared);
void ac_world_free(ac_world *w);
/* Highest walkable surface under (x, y) with z in [bottom, top]. */
int ac_world_ground(ac_world *w, float x, float y, float top, float bottom, float *z);
/* A standing place near (x, y); returns 0 if the world has no walkable surface. */
int ac_world_spawn(ac_world *w, float x, float y, float pos[3]);

/* One collision shape resource, as local-space triangles. */
typedef ac_err (*ac_tri_fn)(void *ctx, const float v[3][3]);
ac_err ac_shape_parse(const uint8_t *d, size_t n, ac_tri_fn emit, void *ctx);

typedef struct {
    float x, y, z, vz; /* feet */
    int grounded;
} ac_walker;

/* (vx, vy): wanted horizontal velocity in m/s. */
void ac_walker_step(ac_walker *p, ac_world *w, float vx, float vy, float dt);
#endif
