#include "ac_log.h"
#include "ac_collide.h"
#include <math.h>
#include <stdlib.h>

#define MAX_TRIS 400000u
#define LARGE_CELLS 64u
#define MAIN_CHARACTER_MASK 0x01c222e7f89abfull /* layers the player's proxy collides with */

/* ---- triangles and grid ------------------------------------------------------------------ */

static float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void sub3(float *r, const float *a, const float *b) { for (int k = 0; k < 3; k++) r[k] = a[k] - b[k]; }
static void cross3(float *r, const float *a, const float *b) {
    r[0] = a[1] * b[2] - a[2] * b[1];
    r[1] = a[2] * b[0] - a[0] * b[2];
    r[2] = a[0] * b[1] - a[1] * b[0];
}

ac_err ac_world_add(ac_world *w, const float v[3][3]) {
    ac_tri t;
    memcpy(t.v, v, sizeof t.v);
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++)
            if (!isfinite(t.v[i][k]) || fabsf(t.v[i][k]) > 1e5f) return AC_OK;
    float e1[3], e2[3];
    sub3(e1, t.v[1], t.v[0]);
    sub3(e2, t.v[2], t.v[0]);
    cross3(t.n, e1, e2);
    float len = sqrtf(dot3(t.n, t.n));
    if (!(len > 1e-6f)) return AC_OK;
    for (int k = 0; k < 3; k++) t.n[k] /= len;
    if (w->count == w->cap) {
        if (w->count >= MAX_TRIS) return AC_E_NOMEM;
        uint32_t cap = w->cap ? w->cap * 2 : 256;
        ac_tri *g = realloc(w->tris, cap * sizeof *g);
        if (!g) return AC_E_NOMEM;
        w->tris = g;
        w->cap = cap;
    }
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++) {
            if ((!w->count && !i) || t.v[i][k] < w->min[k]) w->min[k] = t.v[i][k];
            if ((!w->count && !i) || t.v[i][k] > w->max[k]) w->max[k] = t.v[i][k];
        }
    w->tris[w->count++] = t;
    return AC_OK;
}

static uint32_t cell_of(float v, float origin, float cell, uint32_t n) {
    float c = (v - origin) / cell;
    if (!(c > 0)) return 0;
    return c >= (float)(n - 1) ? n - 1 : (uint32_t)c;
}

static void tri_cells(const ac_world *w, const ac_tri *t, uint32_t r[4]) {
    float lo[2], hi[2];
    for (int k = 0; k < 2; k++) {
        lo[k] = fminf(t->v[0][k], fminf(t->v[1][k], t->v[2][k]));
        hi[k] = fmaxf(t->v[0][k], fmaxf(t->v[1][k], t->v[2][k]));
    }
    r[0] = cell_of(lo[0], w->ox, w->cell, w->nx);
    r[1] = cell_of(hi[0], w->ox, w->cell, w->nx);
    r[2] = cell_of(lo[1], w->oy, w->cell, w->ny);
    r[3] = cell_of(hi[1], w->oy, w->cell, w->ny);
}

ac_err ac_world_build(ac_world *w) {
    w->cell = 4.0f;
    w->ox = w->min[0];
    w->oy = w->min[1];
    float ex = w->max[0] - w->min[0], ey = w->max[1] - w->min[1];
    while (ex / w->cell >= 255 || ey / w->cell >= 255) w->cell *= 2;
    w->nx = (uint32_t)(ex / w->cell) + 1;
    w->ny = (uint32_t)(ey / w->cell) + 1;
    size_t cells = (size_t)w->nx * w->ny;
    w->start = calloc(cells + 1, sizeof *w->start);
    w->stamp = calloc(w->count ? w->count : 1, sizeof *w->stamp);
    w->large = malloc((w->count ? w->count : 1) * sizeof *w->large);
    if (!w->start || !w->stamp || !w->large) return AC_E_NOMEM;
    uint32_t total = 0, r[4];
    for (uint32_t i = 0; i < w->count; i++) {
        tri_cells(w, &w->tris[i], r);
        if ((r[1] - r[0] + 1) * (r[3] - r[2] + 1) > LARGE_CELLS) {
            w->large[w->nlarge++] = i;
            continue;
        }
        for (uint32_t y = r[2]; y <= r[3]; y++)
            for (uint32_t x = r[0]; x <= r[1]; x++) w->start[y * w->nx + x]++, total++;
    }
    w->items = malloc((total ? total : 1) * sizeof *w->items);
    if (!w->items) return AC_E_NOMEM;
    for (size_t c = 1; c <= cells; c++) w->start[c] += w->start[c - 1];
    for (uint32_t i = 0; i < w->count; i++) {
        tri_cells(w, &w->tris[i], r);
        if ((r[1] - r[0] + 1) * (r[3] - r[2] + 1) > LARGE_CELLS) continue;
        for (uint32_t y = r[2]; y <= r[3]; y++)
            for (uint32_t x = r[0]; x <= r[1]; x++) w->items[--w->start[y * w->nx + x]] = i;
    }
    return AC_OK;
}

void ac_world_free(ac_world *w) {
    free(w->tris);
    free(w->start);
    free(w->items);
    free(w->large);
    free(w->stamp);
    memset(w, 0, sizeof *w);
}

typedef struct {
    ac_world *w;
    uint32_t r[4], x, y, k, big;
} tri_iter;

static tri_iter query_begin(ac_world *w, float x0, float x1, float y0, float y1) {
    tri_iter it = {w, {0, 0, 0, 0}, 0, 0, 0, 0};
    if (!w->start) return it;
    it.r[0] = cell_of(x0, w->ox, w->cell, w->nx);
    it.r[1] = cell_of(x1, w->ox, w->cell, w->nx);
    it.r[2] = cell_of(y0, w->oy, w->cell, w->ny);
    it.r[3] = cell_of(y1, w->oy, w->cell, w->ny);
    it.x = it.r[0];
    it.y = it.r[2];
    it.k = w->start[it.y * w->nx + it.x];
    if (!++w->query) {
        memset(w->stamp, 0, w->count * sizeof *w->stamp);
        w->query = 1;
    }
    return it;
}

/* Each candidate triangle once. */
static const ac_tri *query_next(tri_iter *it) {
    ac_world *w = it->w;
    if (!w->start) return NULL;
    if (it->big < w->nlarge) return &w->tris[w->large[it->big++]];
    while (it->y <= it->r[3]) {
        uint32_t c = it->y * w->nx + it->x;
        while (it->k < w->start[c + 1]) {
            uint32_t i = w->items[it->k++];
            if (w->stamp[i] != w->query) {
                w->stamp[i] = w->query;
                return &w->tris[i];
            }
        }
        if (++it->x > it->r[1]) it->x = it->r[0], it->y++;
        if (it->y <= it->r[3]) it->k = w->start[it->y * w->nx + it->x];
    }
    return NULL;
}

/* z of the triangle's plane under (x, y), if (x, y) is inside its footprint */
static int vertical_hit(const ac_tri *t, float x, float y, float *z) {
    const float *a = t->v[0], *b = t->v[1], *c = t->v[2];
    float d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1]);
    if (fabsf(d) < 1e-9f) return 0;
    float u = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / d;
    float v = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / d;
    if (u < -1e-4f || v < -1e-4f || u + v > 1.0001f) return 0;
    *z = u * a[2] + v * b[2] + (1 - u - v) * c[2];
    return 1;
}

int ac_world_ground(ac_world *w, float x, float y, float top, float bottom, float *z) {
    int found = 0;
    tri_iter it = query_begin(w, x, x, y, y);
    for (const ac_tri *t; (t = query_next(&it));) {
        float h;
        if (fabsf(t->n[2]) < AC_MIN_GROUND_Z || !vertical_hit(t, x, y, &h)) continue;
        if (h <= top && h >= bottom && (!found || h > *z)) *z = h, found = 1;
    }
    return found;
}

/* ---- shapes ------------------------------------------------------------------------------ */

typedef struct {
    const uint8_t *d;
    size_t n;
    ac_tri_fn emit;
    void *ctx;
} shape_reader;

static ac_err tri(const shape_reader *s, const float *a, const float *b, const float *c) {
    float v[3][3];
    memcpy(v[0], a, 12);
    memcpy(v[1], b, 12);
    memcpy(v[2], c, 12);
    return s->emit(s->ctx, v);
}

static void transform(float out[3], const float m[16], const float p[3]) {
    for (int k = 0; k < 3; k++) out[k] = m[k] * p[0] + m[4 + k] * p[1] + m[8 + k] * p[2] + m[12 + k];
}

static void vec3_at(float v[3], const uint8_t *d) { for (int k = 0; k < 3; k++) v[k] = ac_rdf(d + 4 * k); }

/* {id, class, u32 n, n * vec4, u32 mopp, mopp bytes, 16 bytes, u32 nindices, u16 indices...} */
static ac_err mesh_shape(const shape_reader *s, const uint8_t *d, size_t n) {
    if (n < 12) return AC_E_FORMAT;
    size_t nv = ac_rd32(d + 8);
    if (nv > (n - 12) / 16) return AC_E_FORMAT;
    size_t p = 12 + 16 * nv;
    if (p + 4 > n) return AC_E_FORMAT;
    size_t mopp = ac_rd32(d + p);
    if (mopp > n - p - 4) return AC_E_FORMAT;
    p += 4 + mopp + 16;
    if (p + 4 > n) return AC_E_FORMAT;
    size_t count = ac_rd32(d + p);
    if (count % 3 || count > (n - p - 4) / 2) return AC_E_FORMAT;
    const uint8_t *ib = d + p + 4;
    for (size_t i = 0; i < count; i += 3) {
        float v[3][3];
        for (int k = 0; k < 3; k++) {
            uint32_t j = ac_rd16(ib + 2 * (i + k));
            if (j >= nv) return AC_E_FORMAT;
            vec3_at(v[k], d + 12 + 16 * (size_t)j);
        }
        ac_err e = s->emit(s->ctx, v);
        if (e) return e;
    }
    return AC_OK;
}

/* {id, class, half extents (12), 4 bytes, matrix (64), material} */
static ac_err box_shape(const shape_reader *s, const uint8_t *d, size_t n) {
    static const uint8_t idx[36] = {0,2,3,0,3,1, 4,5,7,4,7,6, 0,1,5,0,5,4, 2,6,7,2,7,3, 0,4,6,0,6,2, 1,3,7,1,7,5};
    if (n < 88) return AC_E_FORMAT;
    float half[3], m[16], v[8][3];
    vec3_at(half, d + 8);
    for (int k = 0; k < 16; k++) m[k] = ac_rdf(d + 24 + 4 * k);
    for (int k = 0; k < 3; k++) half[k] = fmaxf(half[k], 0.025f);
    for (int i = 0; i < 8; i++) {
        float p[3] = {i & 1 ? half[0] : -half[0], i & 2 ? half[1] : -half[1], i & 4 ? half[2] : -half[2]};
        transform(v[i], m, p);
    }
    for (int i = 0; i < 36; i += 3) {
        ac_err e = tri(s, v[idx[i]], v[idx[i + 1]], v[idx[i + 2]]);
        if (e) return e;
    }
    return AC_OK;
}

typedef struct { float angle; uint16_t i; } corner;
static int by_angle(const void *a, const void *b) {
    float x = ((const corner *)a)->angle, y = ((const corner *)b)->angle;
    return (x > y) - (x < y);
}

/* Convex hull: {id, class, matrix, u32 n, n * plane, u32 m, m * vec4, material}. Faces are rebuilt from the
 * vertices lying on each plane. */
static ac_err barrel_shape(const shape_reader *s, const uint8_t *d, size_t n, size_t *used) {
    if (n < 76) return AC_E_FORMAT;
    uint32_t np = ac_rd32(d + 72);
    if (np > 256 || 76 + 16 * (size_t)np + 4 > n) return AC_E_FORMAT;
    size_t q = 76 + 16 * (size_t)np;
    uint32_t nv = ac_rd32(d + q);
    if (nv > 256 || q + 4 + 16 * (size_t)nv + 4 > n) return AC_E_FORMAT;
    *used = q + 4 + 16 * (size_t)nv + 4;
    float m[16];
    for (int k = 0; k < 16; k++) m[k] = ac_rdf(d + 8 + 4 * k);
    float (*v)[3] = malloc((nv ? nv : 1) * sizeof *v);
    corner *ring = malloc((nv ? nv : 1) * sizeof *ring);
    ac_err e = v && ring ? AC_OK : AC_E_NOMEM;
    for (uint32_t i = 0; !e && i < nv; i++) vec3_at(v[i], d + q + 4 + 16 * (size_t)i);
    for (uint32_t f = 0; !e && f < np; f++) {
        float nrm[3], dist = ac_rdf(d + 88 + 16 * (size_t)f), c[3] = {0, 0, 0};
        vec3_at(nrm, d + 76 + 16 * (size_t)f);
        uint32_t on = 0;
        for (uint32_t i = 0; i < nv; i++)
            if (fabsf(dot3(nrm, v[i]) + dist) < 2e-3f) {
                ring[on++].i = (uint16_t)i;
                for (int k = 0; k < 3; k++) c[k] += v[i][k];
            }
        if (on < 3) continue;
        for (int k = 0; k < 3; k++) c[k] /= (float)on;
        float u[3], side[3], r[3];
        sub3(u, v[ring[0].i], c);
        cross3(side, nrm, u);
        for (uint32_t i = 0; i < on; i++) {
            sub3(r, v[ring[i].i], c);
            ring[i].angle = atan2f(dot3(r, side), dot3(r, u));
        }
        qsort(ring, on, sizeof *ring, by_angle);
        for (uint32_t i = 1; !e && i + 1 < on; i++) {
            float a[3], b[3], cc[3];
            transform(a, m, v[ring[0].i]);
            transform(b, m, v[ring[i].i]);
            transform(cc, m, v[ring[i + 1].i]);
            e = tri(s, a, b, cc);
        }
    }
    free(v);
    free(ring);
    return e;
}

/* {id, class, vec4 a, vec4 b, f32 radius, material}: triangulated as an 8-sided capsule. */
static ac_err capsule_shape(const shape_reader *s, const uint8_t *d, size_t n) {
    enum { SIDES = 8 };
    if (n < 48) return AC_E_FORMAT;
    float a[3], b[3], r = ac_rdf(d + 40), axis[3], u[3], v[3];
    vec3_at(a, d + 8);
    vec3_at(b, d + 24);
    if (!(r > 0 && r < 1000)) return AC_E_FORMAT;
    sub3(axis, b, a);
    float len = sqrtf(dot3(axis, axis));
    for (int k = 0; k < 3; k++) axis[k] = len > 1e-5f ? axis[k] / len : (k == 2);
    float other[3] = {fabsf(axis[0]) < 0.9f, fabsf(axis[0]) >= 0.9f, 0};
    cross3(u, axis, other);
    len = sqrtf(dot3(u, u));
    for (int k = 0; k < 3; k++) u[k] /= len;
    cross3(v, axis, u);
    static const float along[6] = {-1, -0.7071f, 0, 0, 0.7071f, 1}, radial[6] = {0, 0.7071f, 1, 1, 0.7071f, 0};
    float ring[6][SIDES][3];
    for (int j = 0; j < 6; j++)
        for (int i = 0; i < SIDES; i++) {
            float t = (float)i * 6.2831853f / SIDES;
            for (int k = 0; k < 3; k++)
                ring[j][i][k] = (j < 3 ? a[k] : b[k]) + axis[k] * along[j] * r + (u[k] * cosf(t) + v[k] * sinf(t)) * radial[j] * r;
        }
    for (int j = 0; j < 5; j++)
        for (int i = 0; i < SIDES; i++) {
            int i2 = (i + 1) % SIDES;
            ac_err e = tri(s, ring[j][i], ring[j][i2], ring[j + 1][i2]);
            if (!e) e = tri(s, ring[j][i], ring[j + 1][i2], ring[j + 1][i]);
            if (e) return e;
        }
    return AC_OK;
}

static ac_err shape_at(const shape_reader *s, const uint8_t *d, size_t n, int depth, size_t *used) {
    if (n < 12) return AC_E_FORMAT;
    uint32_t cls = ac_rd32(d + 4);
    *used = n;
    if (cls == ac_crc32("MeshShape")) return depth ? AC_E_UNSUPPORTED : mesh_shape(s, d, n);
    if (cls == ac_crc32("BoxShape")) { *used = 92; return box_shape(s, d, n); }
    if (cls == ac_crc32("BarrelShape")) return barrel_shape(s, d, n, used);
    if (cls == ac_crc32("CapsuleShape")) { *used = 48; return capsule_shape(s, d, n); }
    if (cls != ac_crc32("ListShape") || depth >= 4) return AC_E_UNSUPPORTED;
    /* {id, class, u32 count, count * (u8 0, inline shape), u32} */
    uint32_t count = ac_rd32(d + 8);
    if (count > 256) return AC_E_FORMAT;
    size_t p = 12;
    for (uint32_t i = 0; i < count; i++) {
        size_t child = 0;
        if (p >= n || d[p]) return AC_E_FORMAT;
        ac_err e = shape_at(s, d + p + 1, n - p - 1, depth + 1, &child);
        if (e) return e;
        if (child > n - p - 1) return AC_E_FORMAT;
        p += 1 + child;
    }
    *used = p + 4;
    return AC_OK;
}

ac_err ac_shape_parse(const uint8_t *d, size_t n, ac_tri_fn emit, void *ctx) {
    shape_reader s = {d, n, emit, ctx};
    size_t used = 0;
    return shape_at(&s, d, n, 0, &used);
}

/* ---- rigid bodies of a pack --------------------------------------------------------------- */

typedef struct {
    ac_world *w;
    ac_pack *p;
    float m[16];
} loader;

static ac_err emit_world(void *ctx, const float v[3][3]) {
    loader *l = ctx;
    float t[3][3];
    for (int i = 0; i < 3; i++) transform(t[i], l->m, v[i]);
    return ac_world_add(l->w, (const float (*)[3])t);
}

static ac_err entity_collision(void *ctx, const uint8_t *b, size_t n) {
    loader *l = ctx;
    uint32_t rigid = ac_crc32("RigidBody"), filter = ac_crc32("CollisionFilterInfo");
    uint32_t inert = ac_crc32("InertComponent"), component = ac_crc32("RigidBodyComponent");
    float place[16];
    if (!ac_entity_placement(b, n, place)) return AC_OK;
    for (size_t p = 72; p + 104 <= n; p++) {
        if (ac_rd32(b + p) != rigid || ac_rd32(b + p + 8) != filter) continue;
        /* an inactive owning component is another state of the entity: no collision */
        uint32_t owner = ac_rd32(b + p - 17);
        if ((owner == inert || owner == component) && !b[p - 13]) continue;
        uint32_t layer = ac_rd32(b + p + 12) & 0x3f, id = ac_rd32(b + p + 20);
        if (!id || (layer && !(MAIN_CHARACTER_MASK >> layer & 1))) continue;
        float rb[16];
        for (int k = 0; k < 16; k++) rb[k] = ac_rdf(b + p + 40 + 4 * k);
        if (rb[3] != 0 || rb[7] != 0 || rb[11] != 0 || rb[15] != 1) continue;
        for (int c = 0; c < 4; c++)
            for (int r = 0; r < 4; r++)
                l->m[4 * c + r] = place[r] * rb[4 * c] + place[4 + r] * rb[4 * c + 1] + place[8 + r] * rb[4 * c + 2] +
                                  place[12 + r] * rb[4 * c + 3];
        ac_pack *owner_pack;
        const ac_resource *r = ac_pack_resolve(l->p, id, &owner_pack);
        if (!r) {
            ac_note("shape: id found in no entry");
            l->w->failed_shapes++;
            continue;
        }
        ac_err e;
        uint32_t size = r->payload_size, cls = r->class_hash;
        uint8_t *d = ac_pack_load(owner_pack, r, &e);
        if (!d) return e;
        e = ac_shape_parse(d, size, emit_world, l);
        free(d);
        if (e == AC_E_NOMEM) return e;
        if (e) {
            ac_note("shape: class %08lx: %s", (unsigned long)cls, ac_strerror(e));
            l->w->failed_shapes++;
        } else l->w->bodies++;
    }
    return AC_OK;
}

ac_err ac_world_load(ac_world *w, ac_pack *p) {
    loader l = {w, p, {0}};
    memset(w, 0, sizeof *w);
    ac_err e = ac_for_each_entity(p, entity_collision, &l);
    if (!e) e = ac_world_build(w);
    if (e) ac_world_free(w);
    return e;
}

/* ---- character --------------------------------------------------------------------------- */

/* closest point of a triangle to p (Ericson, Real-Time Collision Detection 5.1.5) */
static void closest_point(const ac_tri *t, const float p[3], float q[3]) {
    const float *a = t->v[0], *b = t->v[1], *c = t->v[2];
    float ab[3], ac[3], ap[3], bp[3], cp[3];
    sub3(ab, b, a), sub3(ac, c, a), sub3(ap, p, a);
    float d1 = dot3(ab, ap), d2 = dot3(ac, ap);
    if (d1 <= 0 && d2 <= 0) { memcpy(q, a, 12); return; }
    sub3(bp, p, b);
    float d3 = dot3(ab, bp), d4 = dot3(ac, bp);
    if (d3 >= 0 && d4 <= d3) { memcpy(q, b, 12); return; }
    float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) {
        float s = d1 / (d1 - d3);
        for (int k = 0; k < 3; k++) q[k] = a[k] + s * ab[k];
        return;
    }
    sub3(cp, p, c);
    float d5 = dot3(ab, cp), d6 = dot3(ac, cp);
    if (d6 >= 0 && d5 <= d6) { memcpy(q, c, 12); return; }
    float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) {
        float s = d2 / (d2 - d6);
        for (int k = 0; k < 3; k++) q[k] = a[k] + s * ac[k];
        return;
    }
    float va = d3 * d6 - d5 * d4;
    if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) {
        float s = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        for (int k = 0; k < 3; k++) q[k] = b[k] + s * (c[k] - b[k]);
        return;
    }
    float inv = 1.0f / (va + vb + vc);
    for (int k = 0; k < 3; k++) q[k] = a[k] + ab[k] * vb * inv + ac[k] * vc * inv;
}

/* Push the capsule (spheres from `low` to the head) out of walls and ceilings. */
static void depenetrate(ac_walker *p, ac_world *w, float low) {
    const float r = AC_PLAYER_RADIUS, high = AC_PLAYER_HEIGHT - AC_PLAYER_RADIUS;
    int spheres = 1 + (int)ceilf((high - low) / (r * 0.75f));
    for (int iter = 0; iter < 4; iter++) {
        int moved = 0;
        tri_iter it = query_begin(w, p->x - r, p->x + r, p->y - r, p->y + r);
        for (const ac_tri *t; (t = query_next(&it));) {
            float zlo = fminf(t->v[0][2], fminf(t->v[1][2], t->v[2][2]));
            float zhi = fmaxf(t->v[0][2], fmaxf(t->v[1][2], t->v[2][2]));
            if (zlo > p->z + AC_PLAYER_HEIGHT || zhi < p->z + low - r) continue;
            for (int s = 0; s < spheres; s++) {
                float c[3] = {p->x, p->y, p->z + low + (high - low) * (spheres > 1 ? (float)s / (float)(spheres - 1) : 0)};
                float q[3], d[3];
                closest_point(t, c, q);
                sub3(d, c, q);
                float len2 = dot3(d, d);
                if (len2 >= r * r) continue;
                float len = sqrtf(len2), push = r - len;
                if (len > 1e-5f) for (int k = 0; k < 3; k++) d[k] /= len;
                else memcpy(d, t->n, sizeof d);
                if (d[2] >= AC_MIN_GROUND_Z) continue; /* support: the ground probe places the feet */
                if (d[2] > -0.3f) { /* wall or steep slope: slide horizontally, never climb it */
                    float h = sqrtf(d[0] * d[0] + d[1] * d[1]);
                    if (h < 1e-5f) continue;
                    p->x += d[0] / h * push;
                    p->y += d[1] / h * push;
                } else { /* ceiling */
                    p->x += d[0] * push;
                    p->y += d[1] * push;
                    p->z += d[2] * push;
                    if (p->vz > 0) p->vz = 0;
                }
                moved = 1;
            }
        }
        if (!moved) break;
    }
}

/* highest walkable surface under the feet's footprint */
static int support(ac_world *w, const ac_walker *p, float top, float bottom, float *z) {
    static const float off[5][2] = {{0, 0}, {0.2f, 0}, {-0.2f, 0}, {0, 0.2f}, {0, -0.2f}};
    int found = 0;
    for (int i = 0; i < 5; i++) {
        float h;
        if (ac_world_ground(w, p->x + off[i][0], p->y + off[i][1], top, bottom, &h) && (!found || h > *z))
            *z = h, found = 1;
    }
    return found;
}

void ac_walker_step(ac_walker *p, ac_world *w, float vx, float vy, float dt) {
    if (!(dt > 0)) return;
    if (dt > 0.1f) dt = 0.1f;
    if (p->climb_time > 0) { /* hands first: rise, then move over the edge */
        p->climb_t += dt;
        float t = fminf(p->climb_t / p->climb_time, 1.0f);
        float up = fminf(t / 0.65f, 1.0f), over = fmaxf(t - 0.65f, 0.0f) / 0.35f;
        p->x = p->from[0] + (p->to[0] - p->from[0]) * over;
        p->y = p->from[1] + (p->to[1] - p->from[1]) * over;
        p->z = p->from[2] + (p->to[2] - p->from[2]) * up;
        if (t >= 1.0f) {
            p->x = p->to[0], p->y = p->to[1], p->z = p->to[2];
            p->climb_time = 0;
            p->grounded = 1;
        }
        return;
    }
    float speed = sqrtf(vx * vx + vy * vy);
    float fall = fabsf(p->vz) + AC_GRAVITY * dt;
    /* sub-steps shorter than the radius, so thin walls are not crossed */
    int n = 1 + (int)(fmaxf(speed, fall) * dt / 0.15f);
    if (n > 40) n = 40;
    float h = dt / (float)n;
    for (int i = 0; i < n; i++) {
        float z;
        p->x += vx * h;
        p->y += vy * h;
        depenetrate(p, w, p->grounded ? AC_STEP_HEIGHT + AC_PLAYER_RADIUS : AC_PLAYER_RADIUS);
        if (p->grounded) {
            if (support(w, p, p->z + AC_STEP_HEIGHT, p->z - AC_SNAP_DOWN, &z)) {
                p->z = z;
                p->vz = 0;
                continue;
            }
            p->grounded = 0;
        }
        p->vz -= AC_GRAVITY * h;
        float next = p->z + p->vz * h;
        if (p->vz <= 0 && support(w, p, p->z + 0.05f, next, &z)) {
            p->z = z;
            p->vz = 0;
            p->grounded = 1;
        } else {
            p->z = next;
        }
    }
}

/* open sky and no wall in the capsule. The sky test keeps the start point out of solids, whose bottom faces
 * also pass the slope test and whose walls can be further apart than the capsule is wide. */
static int can_stand(ac_world *w, float x, float y, float z) {
    float h;
    if (support(w, &(ac_walker){.x = x, .y = y, .z = z, .vz = 0, .grounded = 1}, w->max[2] + 1, z + 0.05f, &h)) return 0;
    ac_walker p = {.x = x, .y = y, .z = z, .vz = 0, .grounded = 1};
    depenetrate(&p, w, AC_STEP_HEIGHT + AC_PLAYER_RADIUS);
    return p.x == x && p.y == y && p.z == z;
}

int ac_world_spawn(ac_world *w, float x, float y, float pos[3]) {
    /* the ground under the point, else the nearest walkable triangle's centre */
    float z, best = 0;
    int found = 0;
    if (w->count && ac_world_ground(w, x, y, w->max[2] + 1, w->min[2] - 1, &z) && can_stand(w, x, y, z)) {
        pos[0] = x, pos[1] = y, pos[2] = z;
        return 1;
    }
    for (uint32_t i = 0; i < w->count; i++) {
        const ac_tri *t = &w->tris[i];
        if (fabsf(t->n[2]) < AC_MIN_GROUND_Z) continue;
        float c[3];
        for (int k = 0; k < 3; k++) c[k] = (t->v[0][k] + t->v[1][k] + t->v[2][k]) / 3;
        float d = (c[0] - x) * (c[0] - x) + (c[1] - y) * (c[1] - y);
        if ((!found || d < best) && can_stand(w, c[0], c[1], c[2]))
            best = d, found = 1, pos[0] = c[0], pos[1] = c[1], pos[2] = c[2];
    }
    return found;
}

/* any surface over the capsule's footprint with z in (low, high) */
static int covered(ac_world *w, float x, float y, float low, float high) {
    static const float off[5][2] = {{0, 0}, {0.25f, 0}, {-0.25f, 0}, {0, 0.25f}, {0, -0.25f}};
    for (int i = 0; i < 5; i++) {
        float px = x + off[i][0], py = y + off[i][1], h;
        tri_iter it = query_begin(w, px, px, py, py);
        for (const ac_tri *t; (t = query_next(&it));)
            if (vertical_hit(t, px, py, &h) && h > low && h < high) return 1;
    }
    return 0;
}

int ac_world_can_stand(ac_world *w, float x, float y, float z) {
    float h;
    if (!ac_world_ground(w, x, y, z + 0.2f, z - 0.2f, &h)) return 0;
    if (covered(w, x, y, h + 0.15f, h + AC_PLAYER_HEIGHT)) return 0;
    ac_walker p = {.x = x, .y = y, .z = h, .grounded = 1};
    depenetrate(&p, w, AC_STEP_HEIGHT + AC_PLAYER_RADIUS);
    return fabsf(p.x - x) < 0.05f && fabsf(p.y - y) < 0.05f;
}

float ac_world_ray(ac_world *w, const float from[3], const float to[3]) {
    float dir[3], best = 1.0f;
    sub3(dir, to, from);
    tri_iter it = query_begin(w, fminf(from[0], to[0]), fmaxf(from[0], to[0]), fminf(from[1], to[1]),
                              fmaxf(from[1], to[1]));
    for (const ac_tri *t; (t = query_next(&it));) { /* Moller-Trumbore, both windings */
        float e1[3], e2[3], s[3];
        sub3(e1, t->v[1], t->v[0]), sub3(e2, t->v[2], t->v[0]), sub3(s, from, t->v[0]);
        float p[3] = {dir[1] * e2[2] - dir[2] * e2[1], dir[2] * e2[0] - dir[0] * e2[2], dir[0] * e2[1] - dir[1] * e2[0]};
        float det = dot3(e1, p);
        if (fabsf(det) < 1e-8f) continue;
        float u = dot3(s, p) / det;
        if (u < 0 || u > 1) continue;
        float q[3] = {s[1] * e1[2] - s[2] * e1[1], s[2] * e1[0] - s[0] * e1[2], s[0] * e1[1] - s[1] * e1[0]};
        float v = dot3(dir, q) / det;
        if (v < 0 || u + v > 1) continue;
        float f = dot3(e2, q) / det;
        if (f >= 0 && f < best) best = f;
    }
    return best;
}

int ac_walker_jump(ac_walker *p, ac_world *w, float fx, float fy) {
    if (p->climb_time > 0) return 0;
    float len = sqrtf(fx * fx + fy * fy);
    if (len > 1e-5f) {
        fx /= len, fy /= len;
        for (float d = AC_PLAYER_RADIUS + 0.1f; d <= AC_PLAYER_RADIUS + 0.75f; d += 0.15f) {
            float h;
            if (!ac_world_ground(w, p->x + fx * d, p->y + fy * d, p->z + AC_LEDGE_REACH, p->z + AC_STEP_HEIGHT, &h))
                continue;
            float tx = p->x + fx * (d + AC_PULLUP_IN - 0.1f), ty = p->y + fy * (d + AC_PULLUP_IN - 0.1f), th;
            /* the same ledge continues where the climb ends */
            if (!ac_world_ground(w, tx, ty, h + 0.15f, h - 0.15f, &th)) continue;
            /* room to stand there (a solid's underside also has a walkable slope, hence the 4 m), and
             * nothing overhead on the way up */
            if (covered(w, tx, ty, th + 0.05f, th + 4.0f) ||
                covered(w, p->x, p->y, p->z + AC_PLAYER_HEIGHT * 0.9f, th + AC_PLAYER_HEIGHT))
                continue;
            ac_walker there = {.x = tx, .y = ty, .z = th};
            depenetrate(&there, w, AC_STEP_HEIGHT + AC_PLAYER_RADIUS);
            if (fabsf(there.x - tx) > 0.05f || fabsf(there.y - ty) > 0.05f) continue;
            p->from[0] = p->x, p->from[1] = p->y, p->from[2] = p->z;
            p->to[0] = there.x, p->to[1] = there.y, p->to[2] = th;
            p->climb_t = 0;
            p->climb_time = th - p->z <= AC_VAULT_HEIGHT ? AC_VAULT_TIME : AC_CLIMB_TIME;
            p->vz = 0;
            p->grounded = 0;
            return 1;
        }
    }
    if (p->grounded) {
        p->vz = AC_JUMP_SPEED;
        p->grounded = 0;
    }
    return 0;
}
