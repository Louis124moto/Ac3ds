#include "ac_guide.h"
#include "ac_log.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define GUIDE_LEDGE 1u
#define GUIDE_BEAM 2u
#define MAX_EDGES 200000u

ac_err ac_edges_add(ac_edges *s, const float a[3], const float b[3], float nx, float ny) {
    float len = sqrtf(nx * nx + ny * ny);
    if (!(len > 1e-4f)) return AC_OK;
    if (s->count == s->cap) {
        if (s->cap >= MAX_EDGES) return AC_E_NOMEM;
        uint32_t cap = s->cap ? s->cap * 2 : 256;
        ac_edge *e = realloc(s->e, cap * sizeof *e);
        if (!e) return AC_E_NOMEM;
        s->e = e, s->cap = cap;
    }
    ac_edge *e = &s->e[s->count++];
    memcpy(e->a, a, 12);
    memcpy(e->b, b, 12);
    e->n[0] = nx / len, e->n[1] = ny / len;
    return AC_OK;
}

void ac_edges_free(ac_edges *s) {
    free(s->e);
    memset(s, 0, sizeof *s);
}

static void transform(const float m[16], const float v[3], float w, float out[3]) {
    for (int r = 0; r < 3; r++) out[r] = m[r] * v[0] + m[4 + r] * v[1] + m[8 + r] * v[2] + m[12 + r] * w;
}

ac_err ac_guidance_parse(const uint8_t *d, size_t n, const float place[16], ac_edges *out) {
    /* component: id, class, active, count, then 53 bytes per GuidanceObject */
    if (n < 13 || ac_rd32(d + 4) != ac_crc32("GuidanceSystem")) return AC_E_FORMAT;
    int active = d[8];
    uint32_t count = ac_rd32(d + 9);
    size_t p = 13;
    if (count > 0x3fff || (n - p) / 53 < count) return AC_E_FORMAT;
    const uint8_t *objects = d + p;
    p += (size_t)count * 53;
    if (n - p < 4) return AC_E_FORMAT;
    uint32_t coords = ac_rd32(d + p);
    p += 4;
    if (coords % 3 || coords > 0x3fff * 3u || (n - p) / 2 < coords) return AC_E_FORMAT;
    const uint8_t *verts = d + p;
    uint32_t nverts = coords / 3;
    p += (size_t)coords * 2;
    /* EdgeFilter: id, class, 7 flags, 3 floats, check flag */
    if (n - p < 8 + 7 + 12 + 1 || ac_rd32(d + p + 4) != ac_crc32("EdgeFilter")) return AC_E_FORMAT;
    int check = d[p + 8 + 7 + 12];
    uint32_t hash = ac_crc32("GuidanceObject");
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *o = objects + (size_t)i * 53;
        if (ac_rd32(o + 4) != hash) return AC_E_FORMAT;
        int enabled = o[8];
        uint32_t type = ac_rd32(o + 9), v0 = ac_rd32(o + 13), v1 = ac_rd32(o + 17);
        if (v0 >= nverts || v1 >= nverts) return AC_E_FORMAT;
        if (!active || (!enabled && check) || (type != GUIDE_LEDGE && type != GUIDE_BEAM)) continue;
        float end[2][3], nrm[2][3];
        for (int k = 0; k < 2; k++) {
            float local[3];
            for (int c = 0; c < 3; c++)
                local[c] = (float)ac_rd16(verts + 6u * (k ? v1 : v0) + 2u * (uint32_t)c) * 0.005f - 163.84f;
            transform(place, local, 1, end[k]);
            for (int c = 0; c < 3; c++) local[c] = ac_rdf(o + 21 + 16 * k + 4 * c);
            transform(place, local, 0, nrm[k]);
        }
        /* one face is the top, the other the wall: the wall normal is the flatter one */
        const float *wall = fabsf(nrm[0][2]) < fabsf(nrm[1][2]) ? nrm[0] : nrm[1];
        const float *top = wall == nrm[0] ? nrm[1] : nrm[0];
        if (!(fabsf(wall[0]) + fabsf(wall[1]) > 0.3f) || !(fabsf(top[2]) > 0.5f)) continue;
        ac_err e = ac_edges_add(out, end[0], end[1], wall[0], wall[1]);
        if (e) return e;
    }
    return AC_OK;
}

typedef struct {
    ac_edges *s;
} loader;

static ac_err entity_guidance(void *ctx, const uint8_t *body, size_t n) {
    loader *l = ctx;
    float place[16];
    uint32_t marker = ac_crc32("GuidanceSystem");
    if (!ac_entity_placement(body, n, place)) return AC_OK;
    for (size_t p = 4; p + 4 <= n; p++) {
        if (ac_rd32(body + p) != marker) continue;
        ac_err e = ac_guidance_parse(body + p - 4, n - p + 4, place, l->s);
        if (e == AC_E_NOMEM) return e;
        if (e) ac_note("guidance: component not understood");
    }
    return AC_OK;
}

/* A walkable triangle's side is a ledge when nothing continues beyond it. */
ac_err ac_edges_from_world(ac_edges *s, ac_world *w) {
    s->derived = 1;
    for (uint32_t i = 0; i < w->count; i++) {
        const ac_tri *t = &w->tris[i];
        if (fabsf(t->n[2]) < AC_MIN_GROUND_Z) continue;
        for (int k = 0; k < 3; k++) {
            const float *a = t->v[k], *b = t->v[(k + 1) % 3], *c = t->v[(k + 2) % 3];
            float dx = b[0] - a[0], dy = b[1] - a[1], len = sqrtf(dx * dx + dy * dy);
            if (len < 0.2f) continue;
            float nx = dy / len, ny = -dx / len;
            if (nx * (c[0] - a[0]) + ny * (c[1] - a[1]) > 0) nx = -nx, ny = -ny;
            float mx = (a[0] + b[0]) / 2, my = (a[1] + b[1]) / 2, mz = (a[2] + b[2]) / 2, h;
            if (ac_world_ground(w, mx + nx * 0.1f, my + ny * 0.1f, mz + 0.3f, mz - 0.5f, &h)) continue;
            /* a solid's underside: its top is just above */
            if (ac_world_ground(w, mx - nx * 0.05f, my - ny * 0.05f, mz + 0.6f, mz + 0.02f, &h)) continue;
            ac_err e = ac_edges_add(s, a, b, nx, ny);
            if (e) return e;
        }
    }
    return AC_OK;
}

ac_err ac_edges_load(ac_edges *s, ac_pack *p, ac_world *w) {
    memset(s, 0, sizeof *s);
    loader l = {s};
    ac_err e = ac_for_each_entity(p, entity_guidance, &l);
    if (!e && !s->count) e = ac_edges_from_world(s, w);
    if (e) ac_edges_free(s);
    return e;
}

int ac_edges_find(const ac_edges *s, const float target[3], float radius, float zlo, float zhi, const float face[2],
                  float min_dot, ac_grab *out) {
    float best = 1e30f;
    for (uint32_t i = 0; i < s->count; i++) {
        const ac_edge *e = &s->e[i];
        if (face && e->n[0] * face[0] + e->n[1] * face[1] < min_dot) continue;
        float dx = e->b[0] - e->a[0], dy = e->b[1] - e->a[1], len2 = dx * dx + dy * dy;
        if (len2 < 1e-6f) continue;
        float t = ((target[0] - e->a[0]) * dx + (target[1] - e->a[1]) * dy) / len2;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        float q[3] = {e->a[0] + dx * t, e->a[1] + dy * t, e->a[2] + (e->b[2] - e->a[2]) * t};
        if (q[2] < zlo || q[2] > zhi) continue;
        float hx = q[0] - target[0], hy = q[1] - target[1], h = sqrtf(hx * hx + hy * hy);
        if (h > radius) continue;
        float score = h + 0.25f * fabsf(q[2] - target[2]);
        if (score < best) {
            best = score;
            memcpy(out->p, q, 12);
            out->n[0] = e->n[0], out->n[1] = e->n[1];
        }
    }
    return best < 1e30f;
}
