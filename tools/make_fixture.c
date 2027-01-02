/* Writes a SYNTHETIC .forge (no game data) used by the tests and as a demo scene on the console.
 * Host only; links liblzo2 for compression so the decoder is checked against the reference codec. */
#include "../core/ac_common.h"
#include <lzo/lzo1x.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct { uint8_t *d; size_t n, cap; } buf;
static void put(buf *b, const void *p, size_t n) {
    if (b->n + n > b->cap) {
        b->cap = (b->n + n) * 2;
        b->d = realloc(b->d, b->cap);
        if (!b->d) exit(1);
    }
    if (p) memcpy(b->d + b->n, p, n); else memset(b->d + b->n, 0, n);
    b->n += n;
}
static void u8(buf *b, unsigned v) { uint8_t x = (uint8_t)v; put(b, &x, 1); }
static void u16(buf *b, unsigned v) { u8(b, v); u8(b, v >> 8); }
static void u32(buf *b, uint32_t v) { u16(b, v); u16(b, v >> 16); }
static void f32(buf *b, float f) { uint32_t v; memcpy(&v, &f, 4); u32(b, v); }
static void set32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static void set64(uint8_t *p, uint64_t v) { set32(p, (uint32_t)v); set32(p + 4, (uint32_t)(v >> 32)); }

static void container(buf *out, const buf *raw) {
    enum { CHUNK = 0x4000 };
    size_t n = (raw->n + CHUNK - 1) / CHUNK;
    static uint8_t wrk[LZO1X_999_MEM_COMPRESS], packed[CHUNK * 2];
    buf body = {0};
    static const uint8_t magic[8] = {0x33, 0xAA, 0xFB, 0x57, 0x99, 0xFA, 0x04, 0x10};
    put(out, magic, 8);
    u16(out, 1); u8(out, 1); u32(out, 0); u16(out, (unsigned)n);
    for (size_t i = 0; i < n; i++) {
        size_t len = raw->n - i * CHUNK < CHUNK ? raw->n - i * CHUNK : CHUNK;
        lzo_uint plen = 0;
        if (lzo1x_999_compress(raw->d + i * CHUNK, len, packed, &plen, wrk) != LZO_E_OK) exit(1);
        const uint8_t *src = packed;
        if (plen >= len) plen = len, src = raw->d + i * CHUNK; /* stored chunk */
        u16(out, (unsigned)len); u16(out, (unsigned)plen);
        u32(&body, ac_adler32_init0(src, plen));
        put(&body, src, plen);
    }
    put(out, body.d, body.n);
    free(body.d);
}

typedef struct { buf toc, data; unsigned count; } pack;
static void resource(pack *p, uint32_t id, const char *cls, const char *name, const buf *payload) {
    size_t start = p->data.n;
    u32(&p->data, ac_crc32(cls));
    u32(&p->data, (uint32_t)payload->n);
    u32(&p->data, (uint32_t)strlen(name));
    put(&p->data, name, strlen(name));
    put(&p->data, payload->d, payload->n);
    u32(&p->toc, id);
    u32(&p->toc, (uint32_t)(p->data.n - start));
    p->count++;
}

enum { ID_MESH = 100, ID_LOD, ID_MATERIAL, ID_SET, ID_SPEC, ID_TEXTURE, ID_SHAPE, ID_SKINNED, ID_ENTITY = 1000 };

static void cube_mesh(buf *m, uint32_t id, int skinned) {
    static const int face[6][3][3] = { /* normal, u axis, v axis */
        {{1,0,0},{0,1,0},{0,0,1}}, {{-1,0,0},{0,-1,0},{0,0,1}}, {{0,1,0},{-1,0,0},{0,0,1}},
        {{0,-1,0},{1,0,0},{0,0,1}}, {{0,0,1},{1,0,0},{0,1,0}}, {{0,0,-1},{1,0,0},{0,-1,0}}};
    buf vb = {0}, ib = {0};
    for (int f = 0; f < 6; f++) {
        for (int c = 0; c < 4; c++) {
            int su = (c == 1 || c == 2) ? 1 : -1, sv = c >= 2 ? 1 : -1;
            /* position = q * |w| * 3.81481368e-6 ; with w=8192 and q=32 the half extent is 1 m.
             * Skinned: position = q / 2048 and the fourth value is not a scale. */
            for (int k = 0; k < 3; k++) u16(&vb, (unsigned)(uint16_t)(int16_t)((skinned ? 2048 : 32) * (face[f][0][k] + su * face[f][1][k] + sv * face[f][2][k])));
            u16(&vb, skinned ? 0 : 8192);
            for (int k = 0; k < 3; k++) u8(&vb, (unsigned)((face[f][0][k] + 1) * 127));
            u8(&vb, 0);
            u32(&vb, 0x7FFF7F7F); u32(&vb, 0xFFFFFFFF);
            u16(&vb, su > 0 ? 2048 : 0); u16(&vb, sv > 0 ? 0 : 2048);
            if (skinned) put(&vb, NULL, 8); /* bone indices and weights */
        }
        const int tri[6] = {0, 1, 2, 0, 2, 3};
        for (int k = 0; k < 6; k++) u16(&ib, (unsigned)(4 * f + tri[k]));
    }
    buf blob = {0};
    u32(&blob, 22); u32(&blob, skinned ? 32 : 24); u32(&blob, (uint32_t)vb.n); u32(&blob, (uint32_t)ib.n);
    u32(&blob, 0); u32(&blob, 0); u32(&blob, 1); u32(&blob, 1); u32(&blob, 0);
    put(&blob, vb.d, vb.n); put(&blob, ib.d, ib.n);
    u32(&blob, 4); u32(&blob, 0); u32(&blob, 24); u32(&blob, 0); u32(&blob, 12);
    u32(m, id); u32(m, ac_crc32("Mesh")); u32(m, 0); u32(m, 0); u32(m, skinned ? 1 : 0); u8(m, 0);
    put(m, NULL, skinned ? 23 : 5); /* skinned meshes keep bones before the compiled data */
    u32(m, ac_crc32("CompiledMesh")); u32(m, (uint32_t)blob.n); put(m, blob.d, blob.n);
    u32(m, 0); u32(m, 0); u32(m, 1); u32(m, ID_MATERIAL);
    free(vb.d); free(ib.d); free(blob.d);
}

static void checker_texture(buf *t) {
    u32(t, ID_TEXTURE); u32(t, ac_crc32("TextureMap")); u32(t, 64); u32(t, 64);
    put(t, NULL, 0x20 - t->n); u32(t, 1);
    put(t, NULL, 0x4F - t->n); u32(t, 16 * 16 * 8);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            int on = ((x / 4) ^ (y / 4)) & 1;
            unsigned c = y < 4 ? 0xF800 : on ? 0xE6F4 : 0x8B45; /* red top row marks orientation */
            u16(t, c); u16(t, c); u32(t, 0);
        }
}

static void entity(buf *e, uint32_t id, float x, float y, float z, float sx, float sy, float sz, uint32_t drawable) {
    float m[16] = {sx,0,0,0, 0,sy,0,0, 0,0,sz,0, x,y,z,1};
    u32(e, id); u32(e, ac_crc32("Entity"));
    for (int i = 0; i < 16; i++) f32(e, m[i]);
    u32(e, 0); u32(e, ac_crc32("Visual")); u8(e, 1); u32(e, drawable);
    put(e, NULL, 8);
    /* a solid rigid body using the unit box; the owning component is active */
    u32(e, ac_crc32("InertComponent")); u8(e, 1); put(e, NULL, 12);
    u32(e, ac_crc32("RigidBody")); put(e, NULL, 4);
    u32(e, ac_crc32("CollisionFilterInfo")); u32(e, 1); put(e, NULL, 4); u32(e, ID_SHAPE); put(e, NULL, 16);
    for (int i = 0; i < 16; i++) f32(e, i % 5 == 0 ? 1.0f : 0.0f);
}

static void box_shape(buf *b) {
    u32(b, ID_SHAPE); u32(b, ac_crc32("BoxShape"));
    f32(b, 1); f32(b, 1); f32(b, 1); u32(b, 0);
    for (int i = 0; i < 16; i++) f32(b, i % 5 == 0 ? 1.0f : 0.0f);
    u32(b, 0);
}

int main(int argc, char **argv) {
    if (argc < 2 || argc > 3) return fprintf(stderr, "usage: %s out.forge [pillars]\n", argv[0]), 2;
    int pillars = argc == 3 ? atoi(argv[2]) : 12;
    if (pillars < 1 || pillars > 4000) return fprintf(stderr, "pillars: 1..4000\n"), 2;
    if (lzo_init() != LZO_E_OK) return 1;
    pack p = {0}, shared = {0};
    buf b = {0};
#define RES(id, cls, name) do { resource(&p, id, cls, name, &b); b.n = 0; } while (0)
#define SHARED(id, cls, name) do { resource(&shared, id, cls, name, &b); b.n = 0; } while (0)
    cube_mesh(&b, ID_MESH, 0); RES(ID_MESH, "Mesh", "SyntheticCube");
    cube_mesh(&b, ID_SKINNED, 1); SHARED(ID_SKINNED, "Mesh", "SyntheticSkinnedCube");
    u32(&b, ID_LOD); u32(&b, ac_crc32("LODSelector")); u32(&b, 0);
    for (int k = 0; k < 5; k++) {
        u32(&b, 0); u32(&b, ac_crc32("LODDescriptor")); u32(&b, k ? 0 : ID_MESH); f32(&b, k ? 0.0f : 500.0f); f32(&b, 0); u8(&b, 0);
    }
    u16(&b, 0); RES(ID_LOD, "LODSelector", "SyntheticLOD");
    u32(&b, ID_MATERIAL); u32(&b, ac_crc32("Material")); u32(&b, 0); u32(&b, ID_SET); RES(ID_MATERIAL, "Material", "SyntheticMaterial");
    u32(&b, ID_SET); u32(&b, ac_crc32("TextureSet")); u32(&b, ID_SPEC); RES(ID_SET, "TextureSet", "SyntheticSet");
    u32(&b, ID_SPEC); u32(&b, ac_crc32("TextureMapSpec")); u32(&b, ID_TEXTURE); RES(ID_SPEC, "TextureMapSpec", "Synthetic_DiffuseMapSpec");
    checker_texture(&b); SHARED(ID_TEXTURE, "TextureMap", "Synthetic_Diffuse");
    box_shape(&b); SHARED(ID_SHAPE, "BoxShape", "SyntheticBox");
    entity(&b, ID_ENTITY, 0, 0, -1.5f, 12, 12, 0.5f, ID_MESH); RES(ID_ENTITY, "Entity", "Ground");
    for (int i = 0; i < pillars; i++) {
        char name[32];
        float a = (float)i * 0.5235988f, h = 1.0f + (float)(i % 3);
        snprintf(name, sizeof name, "Pillar_%02d", i);
        /* rings of twelve, 3 m apart */
        float ring = 8 + 3 * (float)(i / 12);
        entity(&b, ID_ENTITY + 1 + i, ring * cosf(a), ring * sinf(a), h - 1, 0.7f, 0.7f, h, i == 2 ? ID_SKINNED : i & 1 ? ID_LOD : ID_MESH);
        RES(ID_ENTITY + 1 + i, "Entity", name);
    }

    /* a climbing wall with holds every metre (unit cube scaled: centre, half extents) */
    entity(&b, ID_ENTITY + 5000, -4, 0, 2.0f, 0.5f, 2.0f, 3.0f, ID_MESH); RES(ID_ENTITY + 5000, "Entity", "Wall");
    for (int i = 1; i <= 5; i++) {
        char name[32];
        snprintf(name, sizeof name, "Hold_%d", i);
        entity(&b, ID_ENTITY + 5000 + i, -3.4f, 0, -1.0f + (float)i - 0.05f, 0.1f, 1.5f, 0.05f, ID_MESH);
        RES(ID_ENTITY + 5000 + i, "Entity", name);
    }

    const pack *packs[2] = {&p, &shared};
    static const char *const entry_name[2] = {"Synthetic_Test_Scene", "Synthetic_Shared"};
    buf out = {0};
    put(&out, "scimitar\0", 9); u32(&out, 25); put(&out, NULL, 8); put(&out, NULL, 0x40 - out.n);
    size_t fdh = out.n; put(&out, NULL, 0x28);
    size_t block = out.n; put(&out, NULL, 0x30);
    size_t index = out.n; put(&out, NULL, 2 * 16);
    size_t names = out.n; put(&out, NULL, 2 * 0xBC);
    set64(out.d + 0x0D, fdh);
    set64(out.d + fdh + 0x20, block);
    set32(out.d + block, 2); set64(out.d + block + 8, index); set64(out.d + block + 0x20, names);
    for (int i = 0; i < 2; i++) {
        size_t data = out.n; put(&out, NULL, 0x1B8);
        buf toc = {0};
        u16(&toc, packs[i]->count); put(&toc, packs[i]->toc.d, packs[i]->toc.n);
        container(&out, &toc);
        container(&out, &packs[i]->data);
        set64(out.d + index + 16 * i, data);
        set32(out.d + index + 16 * i + 8, 1 + i);
        set32(out.d + index + 16 * i + 12, (uint32_t)(out.n - data));
        memcpy(out.d + names + 0xBC * i + 0x2C, entry_name[i], strlen(entry_name[i]));
        free(toc.d);
    }
    FILE *f = fopen(argv[1], "wb");
    if (!f || fwrite(out.d, 1, out.n, f) != out.n || fclose(f)) return perror(argv[1]), 1;
    printf("%s: %zu bytes, %u resources\n", argv[1], out.n, p.count + shared.count);
    return 0;
}
