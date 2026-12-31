/* Tests of the portable core. With HAVE_LZO (host) the LZO1X decoder is also compared to liblzo2. */
#include "../core/ac_assets.h"
#include "../tools/stdio_io.h"
#include <stdlib.h>
#ifdef HAVE_LZO
#include <lzo/lzo1x.h>
#endif

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint32_t rng = 0x12345678;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

static void test_hashes(void) {
    CHECK(ac_crc32("Mesh") == 0x415D9568u);
    CHECK(ac_crc32("CompiledMesh") == 0xFC9E1595u);
    CHECK(ac_crc32("Bone") == 0x95741049u);
}

#ifdef HAVE_LZO
static void test_lzo(void) {
    static uint8_t wrk[LZO1X_999_MEM_COMPRESS], in[80000], packed[100000], out[80000];
    CHECK(lzo_init() == LZO_E_OK);
    for (int it = 0; it < 600; it++) {
        size_t n = 1 + rnd() % (it % 10 ? 4000 : sizeof in);
        /* mix of runs, short and long back-references and random literals */
        for (size_t i = 0; i < n;) {
            size_t len = 1 + rnd() % (rnd() % 7 ? 12 : 3000);
            int mode = rnd() % 3;
            size_t back = i ? 1 + rnd() % (i < 49000 ? i : 49000) : 0;
            for (; len && i < n; len--, i++)
                in[i] = mode == 0 || !back ? (uint8_t)rnd() : mode == 1 ? in[i - back] : in[i - 1];
        }
        lzo_uint plen = 0;
        int r = it & 1 ? lzo1x_999_compress(in, n, packed, &plen, wrk) : lzo1x_1_compress(in, n, packed, &plen, wrk);
        CHECK(r == LZO_E_OK);
        CHECK(ac_lzo1x(packed, plen, out, n) == AC_OK && !memcmp(in, out, n));
        CHECK(ac_lzo1x(packed, plen, out, n - 1) != AC_OK);
        /* damaged input must be rejected or produce bytes, never crash (run under ASan) */
        for (int k = 0; k < 40; k++) {
            size_t len = rnd() % (plen + 1);
            uint8_t *d = malloc(len ? len : 1), *o = malloc(n);
            memcpy(d, packed, len);
            if (len) d[rnd() % len] ^= (uint8_t)(1u << (rnd() % 8));
            (void)ac_lzo1x(d, len, o, n);
            free(d);
            free(o);
        }
    }
}
#endif

static void test_fixture(const char *path) {
    ac_io io;
    ac_forge f;
    ac_pack p;
    ac_scene s;
    ac_err e;
    CHECK(!stdio_open(&io, path));
    CHECK(ac_forge_open(&f, io) == AC_OK);
    CHECK(f.count == 1);
    int idx = ac_forge_find(&f, "Synthetic_Test_Scene");
    CHECK(idx == 0 && ac_forge_find(&f, "nope") < 0);
    CHECK(ac_forge_verify_entry(&f, 0) == AC_OK);
    CHECK(ac_pack_open(&p, &f, 0) == AC_OK);
    CHECK(p.count == 19);

    const ac_resource *r = ac_pack_by_id(&p, 100);
    CHECK(r && r->class_hash == ac_crc32("Mesh") && !strcmp(r->name, "SyntheticCube"));
    uint8_t *d = ac_pack_load(&p, r, &e);
    ac_mesh m;
    CHECK(d && ac_mesh_parse(d, r->payload_size, &m) == AC_OK);
    CHECK(m.nverts == 24 && m.nindices == 36 && m.nsections == 1 && m.sections[0].tris == 12);
    for (size_t n = 0; n < r->payload_size; n++) { /* every truncation is rejected */
        uint8_t *cut = malloc(n ? n : 1);
        memcpy(cut, d, n);
        CHECK(ac_mesh_parse(cut, n, &m) != AC_OK);
        free(cut);
    }
    for (int it = 0; it < 4000; it++) { /* bit flips: no out-of-bounds access */
        uint8_t *bad = malloc(r->payload_size);
        memcpy(bad, d, r->payload_size);
        bad[rnd() % r->payload_size] ^= (uint8_t)(1u << (rnd() % 8));
        if (ac_mesh_parse(bad, r->payload_size, &m) == AC_OK)
            for (uint32_t i = 0; i < m.nindices; i++) CHECK(ac_rd16(m.indices + 2 * i) < m.nverts);
        free(bad);
    }
    free(d);

    CHECK(ac_material_diffuse(&p, NULL, 102) == 105);
    r = ac_pack_by_id(&p, 105);
    d = ac_pack_load(&p, r, &e);
    ac_texture t;
    ac_tiled_info info;
    static uint16_t tiled[64 * 64];
    CHECK(d && ac_texture_parse(d, r->payload_size, &t) == AC_OK && t.width == 64 && !t.bc3);
    CHECK(ac_texture_to_pica(&t, 256, tiled, &info) == AC_OK && info.width == 64 && !info.rgba4);
    CHECK(tiled[0] == 0xF800);             /* first texel: red marker row */
    CHECK(tiled[63 * 64 + 63] != 0xF800);  /* last texel: checker */
    CHECK(ac_texture_to_pica(&t, 32, NULL, &info) == AC_E_UNSUPPORTED); /* no smaller mip */
    free(d);

    CHECK(ac_scene_load(&s, &p) == AC_OK);
    CHECK(s.count == 13 && s.entities == 13 && !s.unsupported && !s.without_visual);
    if (s.count == 13) {
        CHECK(s.objects[0].m[0] == 12 && s.objects[0].m[14] == -1.5f);
        CHECK(ac_object_lod(&s.objects[2], 10) == 100);   /* through the LODSelector */
        CHECK(ac_object_lod(&s.objects[2], 9000) == 100); /* last level beyond its range */
    }
    ac_scene_free(&s);
    /* reading entities must not decompress the same chunks over and over */
    CHECK(p.data.decodes <= 2 * p.data.nchunks);
    printf("chunks: %u, decompressions: %u\n", (unsigned)p.data.nchunks, (unsigned)p.data.decodes);

    /* a flipped bit in the last chunk is caught by its checksum */
    FILE *in = fopen(path, "rb");
    static uint8_t copy[65536];
    size_t n = fread(copy, 1, sizeof copy, in);
    fclose(in);
    copy[n - 1] ^= 1;
    FILE *tmp = tmpfile();
    CHECK(fwrite(copy, 1, n, tmp) == n);
    ac_forge g;
    CHECK(ac_forge_open(&g, (ac_io){tmp, stdio_read, n}) == AC_OK);
    CHECK(ac_forge_verify_entry(&g, 0) == AC_E_CHECKSUM);
    ac_forge_close(&g);
    for (size_t len = 0; len < n; len += 7) { /* truncated archives never crash */
        if (ac_forge_open(&g, (ac_io){tmp, stdio_read, len}) != AC_OK) continue;
        CHECK(ac_forge_verify_entry(&g, 0) != AC_OK);
        ac_forge_close(&g);
    }
    fclose(tmp);
    ac_pack_close(&p);
    ac_forge_close(&f);
    fclose(io.ctx);
}

int main(int argc, char **argv) {
    test_hashes();
#ifdef HAVE_LZO
    test_lzo();
#endif
    test_fixture(argc > 1 ? argv[1] : "build/fixture.forge");
    printf("%d checks, %d failures\n", checks, fails);
    return fails != 0;
}
