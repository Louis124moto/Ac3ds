#include "ac_assets.h"
#include <math.h>
#include <stdlib.h>

/* ---- static Mesh ------------------------------------------------------------------------- */

ac_err ac_mesh_parse(const uint8_t *d, size_t n, ac_mesh *m) {
    memset(m, 0, sizeof *m);
    if (n < 34 || ac_rd32(d + 4) != ac_crc32("Mesh")) return AC_E_FORMAT;
    uint32_t cat = ac_rd32(d + 8);
    /* skinned meshes and inline sub-objects are not handled yet */
    if ((cat != 0 && cat != 4) || ac_rd32(d + 12) || ac_rd32(d + 16)) return AC_E_UNSUPPORTED;
    if (d[20] != 0 || ac_rd32(d + 26) != ac_crc32("CompiledMesh")) return AC_E_UNSUPPORTED;
    size_t size = ac_rd32(d + 30);
    if (size < 36 || size > n - 34) return AC_E_FORMAT;
    const uint8_t *blob = d + 34;
    if (ac_rd32(blob) != 22 || ac_rd32(blob + 4) != AC_VERTEX_STRIDE) return AC_E_UNSUPPORTED;
    size_t vb = ac_rd32(blob + 8), ib = ac_rd32(blob + 12);
    uint32_t count = ac_rd32(blob + 24);
    if (vb % AC_VERTEX_STRIDE || ib % 6 || count > 256 || ac_rd32(blob + 28) > count) return AC_E_FORMAT;
    if (count > AC_MAX_SECTIONS) return AC_E_UNSUPPORTED;
    if (vb > size - 36 || ib > size - 36 - vb || 20u * count > size - 36 - vb - ib) return AC_E_FORMAT;
    m->vertices = blob + 36;
    m->indices = blob + 36 + vb;
    m->nverts = (uint32_t)(vb / AC_VERTEX_STRIDE);
    m->nindices = (uint32_t)(ib / 2);
    /* meshes with more than 65535 vertices use 32-bit indices, which PICA200 cannot draw */
    if (m->nverts > 0xFFFF) return AC_E_UNSUPPORTED;
    for (uint32_t i = 0; i < m->nindices; i++)
        if (ac_rd16(m->indices + 2 * i) >= m->nverts) return AC_E_FORMAT;
    const uint8_t *tables = blob + 36 + vb + ib;
    size_t tail = 34 + size;
    if (tail + 12 + 4u * count > n || ac_rd32(d + tail + 8) != count) return AC_E_FORMAT;
    for (uint32_t k = 0; k < count; k++) {
        const uint8_t *t = tables + 20 * k;
        if (ac_rd32(t) != 4) return AC_E_UNSUPPORTED; /* triangle list */
        uint32_t first = ac_rd32(t + 12), tris = ac_rd32(t + 16);
        if (first > m->nindices || tris > (m->nindices - first) / 3) return AC_E_FORMAT;
        m->sections[k] = (ac_section){first, tris, ac_rd32(d + tail + 12 + 4 * k)};
    }
    m->nsections = count;
    return AC_OK;
}

/* ---- TextureMap --------------------------------------------------------------------------- */

static uint64_t chain_size(uint32_t w, uint32_t h, uint32_t block, uint32_t mips) {
    uint64_t total = 0;
    for (uint32_t i = 0; i < mips; i++) {
        total += (uint64_t)((w + 3) / 4) * ((h + 3) / 4) * block;
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
    return total;
}

ac_err ac_texture_parse(const uint8_t *d, size_t n, ac_texture *t) {
    if (n < 0x24) return AC_E_FORMAT;
    uint32_t w = ac_rd32(d + 8), h = ac_rd32(d + 12), mips = ac_rd32(d + 0x20);
    if (!w || w > 4096 || !h || h > 4096 || !mips || mips > 13) return AC_E_FORMAT;
    size_t off = 0;
    uint32_t block = 0;
    /* the size field normally sits at 0x4F; otherwise search the header */
    for (uint32_t b = 8; b <= 16 && !block; b += 8)
        if (n >= 0x53 && ac_rd32(d + 0x4F) == chain_size(w, h, b, mips)) off = 0x4F, block = b;
    for (uint32_t b = 8; b <= 16 && !block; b += 8)
        for (size_t o = 0x20; o < 0x100 && o + 4 < n; o++)
            if (ac_rd32(d + o) == chain_size(w, h, b, mips)) { off = o, block = b; break; }
    if (!block) return AC_E_UNSUPPORTED;
    if (off + 4 + chain_size(w, h, block, mips) > n) return AC_E_FORMAT;
    *t = (ac_texture){w, h, mips, block == 16, d + off + 4};
    return AC_OK;
}

static void rgb565_split(uint16_t c, int *r, int *g, int *b) {
    *r = ((c >> 11) & 31) * 255 / 31;
    *g = ((c >> 5) & 63) * 255 / 63;
    *b = (c & 31) * 255 / 31;
}

/* Decode one 4x4 block to RGBA8. */
static void decode_block(const uint8_t *b, int bc3, uint8_t px[16][4]) {
    const uint8_t *col = bc3 ? b + 8 : b;
    uint16_t c0 = ac_rd16(col), c1 = ac_rd16(col + 2);
    int p[4][4], r0, g0, b0, r1, g1, b1;
    rgb565_split(c0, &r0, &g0, &b0);
    rgb565_split(c1, &r1, &g1, &b1);
    int e0[3] = {r0, g0, b0}, e1[3] = {r1, g1, b1};
    int four = bc3 || c0 > c1;
    for (int k = 0; k < 3; k++) {
        p[0][k] = e0[k];
        p[1][k] = e1[k];
        p[2][k] = four ? (2 * e0[k] + e1[k]) / 3 : (e0[k] + e1[k]) / 2;
        p[3][k] = four ? (e0[k] + 2 * e1[k]) / 3 : 0;
    }
    p[0][3] = p[1][3] = p[2][3] = 255;
    p[3][3] = four ? 255 : 0;
    uint32_t bits = ac_rd32(col + 4);
    for (int i = 0; i < 16; i++)
        for (int k = 0; k < 4; k++) px[i][k] = (uint8_t)p[(bits >> (2 * i)) & 3][k];
    if (bc3) {
        int a[8] = {b[0], b[1]};
        if (a[0] > a[1])
            for (int k = 1; k < 7; k++) a[k + 1] = ((7 - k) * a[0] + k * a[1]) / 7;
        else {
            for (int k = 1; k < 5; k++) a[k + 1] = ((5 - k) * a[0] + k * a[1]) / 5;
            a[6] = 0;
            a[7] = 255;
        }
        uint64_t ab = ac_rd32(b + 2) | (uint64_t)ac_rd16(b + 6) << 32;
        for (int i = 0; i < 16; i++) px[i][3] = (uint8_t)a[(ab >> (3 * i)) & 7];
    }
}

static int is_pot(uint32_t v) { return v && !(v & (v - 1)); }

ac_err ac_texture_to_pica(const ac_texture *t, uint32_t max_dim, uint16_t *out, ac_tiled_info *info) {
    static const uint8_t morton[8] = {0, 1, 4, 5, 16, 17, 20, 21};
    uint32_t w = t->width, h = t->height, level = 0, block = t->bc3 ? 16 : 8;
    const uint8_t *src = t->blocks;
    if (!is_pot(w) || !is_pot(h)) return AC_E_UNSUPPORTED;
    while ((w > max_dim || h > max_dim) && level + 1 < t->mips) {
        src += (size_t)((w + 3) / 4) * ((h + 3) / 4) * block;
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        level++;
    }
    /* PICA200 textures are 8..1024 texels per side */
    if (w < 8 || h < 8 || w > 1024 || h > 1024 || w > max_dim || h > max_dim) return AC_E_UNSUPPORTED;
    info->width = (uint16_t)w;
    info->height = (uint16_t)h;
    info->rgba4 = t->bc3;
    if (!out) return AC_OK;
    for (uint32_t by = 0; by < h / 4; by++) {
        for (uint32_t bx = 0; bx < w / 4; bx++) {
            uint8_t px[16][4];
            decode_block(src + (size_t)(by * (w / 4) + bx) * block, t->bc3, px);
            for (uint32_t i = 0; i < 16; i++) {
                uint32_t x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                uint32_t at = ((y & ~7u) * w) + ((x & ~7u) * 8) + morton[x & 7] + 2u * morton[y & 7];
                const uint8_t *c = px[i];
                out[at] = t->bc3 ? (uint16_t)((c[0] >> 4) << 12 | (c[1] >> 4) << 8 | (c[2] >> 4) << 4 | c[3] >> 4)
                                 : (uint16_t)((c[0] >> 3) << 11 | (c[1] >> 2) << 5 | c[2] >> 3);
            }
        }
    }
    return AC_OK;
}

/* ---- Material -> diffuse TextureMap ------------------------------------------------------- */

static const ac_resource *find_in(ac_pack *p, ac_pack *shared, uint32_t id, ac_pack **owner) {
    const ac_resource *r = ac_pack_by_id(p, id);
    *owner = p;
    if (!r && shared) { r = ac_pack_by_id(shared, id); *owner = shared; }
    return r;
}

uint32_t ac_material_diffuse(ac_pack *p, ac_pack *shared, uint32_t material_id) {
    ac_pack *mo, *so, *to;
    uint32_t result = 0;
    const ac_resource *mat = find_in(p, shared, material_id, &mo);
    if (!mat || mat->class_hash != ac_crc32("Material")) return 0;
    uint8_t *mb = ac_pack_load(mo, mat, NULL);
    if (!mb || mat->payload_size < 16) { free(mb); return 0; }
    const ac_resource *set = find_in(p, shared, ac_rd32(mb + 12), &so);
    free(mb);
    if (!set || set->class_hash != ac_crc32("TextureSet")) return 0;
    uint8_t *sb = ac_pack_load(so, set, NULL);
    if (!sb) return 0;
    for (uint32_t o = 8; o + 4 <= set->payload_size && !result; o += 4) {
        const ac_resource *spec = find_in(p, shared, ac_rd32(sb + o), &to);
        if (!spec || spec->class_hash != ac_crc32("TextureMapSpec") || !strstr(spec->name, "Diffuse")) continue;
        uint8_t *tb = ac_pack_load(to, spec, NULL);
        if (tb && spec->payload_size >= 4) result = ac_rd32(tb + spec->payload_size - 4);
        free(tb);
    }
    free(sb);
    return result;
}

/* ---- entities ----------------------------------------------------------------------------- */

int ac_entity_placement(const uint8_t *b, size_t n, float m[16]) {
    if (n < 72) return 0;
    for (int i = 0; i < 16; i++) {
        m[i] = ac_rdf(b + 8 + 4 * i);
        if (!isfinite(m[i])) return 0;
    }
    if (fabsf(m[3]) > 1e-4f || fabsf(m[7]) > 1e-4f || fabsf(m[11]) > 1e-4f || fabsf(m[15] - 1) > 1e-4f) return 0;
    m[3] = m[7] = m[11] = 0;
    m[15] = 1;
    return 1;
}

static ac_err push(ac_scene *s, const ac_object *o) {
    if (s->count == s->cap) {
        uint32_t cap = s->cap ? s->cap * 2 : 64;
        ac_object *g = realloc(s->objects, cap * sizeof *g);
        if (!g) return AC_E_NOMEM;
        s->objects = g;
        s->cap = cap;
    }
    s->objects[s->count++] = *o;
    return AC_OK;
}

typedef struct {
    ac_scene *s;
    ac_pack *p;
} scene_loader;

static ac_err entity_body(void *ctx, const uint8_t *b, size_t n) {
    ac_scene *s = ((scene_loader *)ctx)->s;
    ac_pack *p = ((scene_loader *)ctx)->p;
    ac_object o;
    memset(&o, 0, sizeof o);
    s->entities++;
    uint32_t visual = ac_crc32("Visual"), drawable = 0;
    for (size_t v = 8; v + 9 <= n; v++)
        if (ac_rd32(b + v) == visual) {
            if (b[v + 4] == 1) drawable = ac_rd32(b + v + 5);
            break;
        }
    if (!drawable || !ac_entity_placement(b, n, o.m)) { s->without_visual++; return AC_OK; }
    const ac_resource *r = ac_pack_by_id(p, drawable);
    if (r && r->class_hash == ac_crc32("Mesh")) {
        o.mesh[0] = drawable;
        o.distance[0] = 1e9f;
    } else if (r && r->class_hash == ac_crc32("LODSelector")) {
        ac_err e;
        uint8_t *d = ac_pack_load(p, r, &e);
        if (!d) return e;
        uint32_t lodd = ac_crc32("LODDescriptor");
        int ok = r->payload_size >= 12 + 5 * 21;
        for (int k = 0; ok && k < 4; k++) {
            const uint8_t *q = d + 12 + 21 * k;
            if (ac_rd32(q + 4) != lodd) ok = 0;
            else o.mesh[k] = ac_rd32(q + 8), o.distance[k] = ac_rdf(q + 12);
        }
        free(d);
        if (!ok) { s->unsupported++; return AC_OK; }
    } else { /* cloth, particles, lights, or a mesh stored in another cell */
        s->unsupported++;
        return AC_OK;
    }
    return push(s, &o);
}

ac_err ac_for_each_entity(ac_pack *p, ac_entity_fn fn, void *ctx) {
    uint32_t entity = ac_crc32("Entity"), group = ac_crc32("EntityGroup");
    for (uint32_t i = 0; i < p->count; i++) {
        const ac_resource *r = &p->res[i];
        if (r->class_hash != entity && r->class_hash != group) continue;
        ac_err e;
        uint8_t *d = ac_pack_load(p, r, &e);
        if (!d) return e;
        size_t n = r->payload_size, start = 0;
        if (r->class_hash == group) {
            /* the group body, then each inline member `{u32 id, u32 Entity}` */
            for (size_t q = 8; !e && q + 4 <= n; q++)
                if (ac_rd32(d + q) == entity && q - 4 > start) {
                    e = fn(ctx, d + start, q - 4 - start);
                    start = q - 4;
                }
        }
        if (!e) e = fn(ctx, d + start, n - start);
        free(d);
        if (e) return e;
    }
    return AC_OK;
}

ac_err ac_scene_load(ac_scene *s, ac_pack *p) {
    scene_loader l = {s, p};
    memset(s, 0, sizeof *s);
    ac_err e = ac_for_each_entity(p, entity_body, &l);
    if (e) ac_scene_free(s);
    return e;
}

void ac_scene_free(ac_scene *s) {
    free(s->objects);
    memset(s, 0, sizeof *s);
}

uint32_t ac_object_lod(const ac_object *o, float distance) {
    uint32_t last = 0;
    for (int k = 0; k < 4; k++) {
        if (!(o->distance[k] > 0)) continue;
        last = o->mesh[k];
        if (distance <= o->distance[k]) return o->mesh[k];
    }
    return last;
}
