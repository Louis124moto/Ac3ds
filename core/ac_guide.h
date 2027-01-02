/* Grab edges: what the hands can hold. The game stores them as GuidanceSystem components; where an
 * archive has none (the synthetic scene), ledges are derived from the collision geometry instead.
 * The stream layout follows Banned445/AC1-Movement-Rewritten (MIT), src/assets/world.rs. */
#ifndef AC_GUIDE_H
#define AC_GUIDE_H
#include "ac_collide.h"

typedef struct {
    float a[3], b[3];
    float n[2]; /* unit, horizontal, away from the wall */
} ac_edge;

typedef struct {
    ac_edge *e;
    uint32_t count, cap;
    int derived; /* built from collision geometry, not read from the archive */
} ac_edges;

ac_err ac_edges_add(ac_edges *s, const float a[3], const float b[3], float nx, float ny);
/* `d` starts at the component's object id; `place` is the owning entity's column-major placement. */
ac_err ac_guidance_parse(const uint8_t *d, size_t n, const float place[16], ac_edges *out);
/* GuidanceSystem edges of the pack's entities, else edges derived from `w`. */
ac_err ac_edges_load(ac_edges *s, ac_pack *p, ac_world *w);
ac_err ac_edges_from_world(ac_edges *s, ac_world *w);
void ac_edges_free(ac_edges *s);

typedef struct {
    float p[3], n[2];
} ac_grab;

/* The edge point closest to `target` (horizontal distance, then height) within `radius` and [zlo, zhi].
 * `face` (may be NULL) keeps only edges whose normal is within `min_dot` of it. */
int ac_edges_find(const ac_edges *s, const float target[3], float radius, float zlo, float zhi, const float face[2],
                  float min_dot, ac_grab *out);
#endif
