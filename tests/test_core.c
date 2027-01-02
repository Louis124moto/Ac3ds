/* Tests of the portable core. With HAVE_LZO (host) the LZO1X decoder is also compared to liblzo2. */
#include "../core/ac_collide.h"
#include "../core/ac_player.h"
#include "../core/ac_log.h"
#include "../tools/stdio_io.h"
#include <math.h>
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

/* axis-aligned box as 12 triangles */
static void add_box(ac_world *w, float x0, float y0, float z0, float x1, float y1, float z1) {
    static const uint8_t idx[36] = {0,2,3,0,3,1, 4,5,7,4,7,6, 0,1,5,0,5,4, 2,6,7,2,7,3, 0,4,6,0,6,2, 1,3,7,1,7,5};
    for (int i = 0; i < 36; i += 3) {
        float v[3][3];
        for (int k = 0; k < 3; k++) {
            int c = idx[i + k];
            v[k][0] = c & 1 ? x1 : x0;
            v[k][1] = c & 2 ? y1 : y0;
            v[k][2] = c & 4 ? z1 : z0;
        }
        CHECK(ac_world_add(w, (const float (*)[3])v) == AC_OK);
    }
}

static void walk(ac_walker *p, ac_world *w, float vx, float vy, float seconds) {
    for (int i = 0; i < (int)(seconds * 60); i++) ac_walker_step(p, w, vx, vy, 1.0f / 60);
}

static uint32_t note_total, note_kinds;
static void count_note(void *ctx, const char *text, uint32_t count) {
    (void)ctx;
    CHECK(strlen(text) < 112);
    note_kinds++;
    note_total += count;
}

static void test_notes(void) {
    ac_note_reset();
    for (int i = 0; i < 200; i++) ac_note("kind %d", i % 60);
    ac_note("%0200d", 1);
    uint32_t dropped = ac_note_each(count_note, NULL);
    CHECK(note_kinds == 48 && note_total + dropped == 201);
    ac_note_reset();
    note_kinds = 0;
    CHECK(!ac_note_each(count_note, NULL) && !note_kinds);
}

static void test_climb(void) {
    ac_world w = {0};
    add_box(&w, -10, -30, -1, 40, 30, 0);   /* floor */
    add_box(&w, 2, -2, 0, 5, 2, 1.0f);      /* mountable */
    add_box(&w, 2, 4, 0, 5, 8, 2.5f);       /* climbable */
    add_box(&w, 2, 10, 0, 5, 14, 4.0f);     /* out of reach */
    add_box(&w, 2, 16, 0, 5, 20, 2.5f);     /* climbable, but... */
    add_box(&w, 2, 16, 3.5f, 5, 20, 3.7f);  /* ...no room to stand on it */
    add_box(&w, 2, 22, 2.0f, 5, 26, 2.2f);  /* platform with a roof over the start */
    add_box(&w, -1, 22, 2.4f, 2, 26, 2.6f);
    CHECK(ac_world_build(&w) == AC_OK);

    ac_walker p = {.x = 1.4f, .y = 0, .grounded = 1};
    CHECK(ac_walker_jump(&p, &w, 1, 0) && p.climb_time == AC_VAULT_TIME);
    CHECK(!ac_walker_jump(&p, &w, 1, 0)); /* busy */
    walk(&p, &w, -5, 0, 0.5f); /* the stick does nothing until the climb is over */
    CHECK(p.x >= 1.4f && p.climb_time > 0);
    walk(&p, &w, 0, 0, 0.2f);
    CHECK(p.grounded && p.x > 2.2f && fabsf(p.z - 1.0f) < 1e-3f);
    p = (ac_walker){.x = 1.4f, .y = 6, .grounded = 1};
    CHECK(ac_walker_jump(&p, &w, 1, 0) && p.climb_time == AC_CLIMB_TIME);
    walk(&p, &w, 0, 0, 1.0f);
    CHECK(fabsf(p.x - 1.4f) < 1e-4f && p.z > 1.0f); /* rising along the wall */
    walk(&p, &w, 0, 0, 1.5f);
    CHECK(p.grounded && p.x > 2.3f && fabsf(p.z - 2.5f) < 1e-3f);
    const float blocked[3] = {12, 18, 24};
    for (int i = 0; i < 3; i++) {
        p = (ac_walker){.x = 1.4f, .y = blocked[i], .grounded = 1};
        CHECK(!ac_walker_jump(&p, &w, 1, 0) && p.vz == AC_JUMP_SPEED);
    }
    /* a plain hop: about 1 m, then back down; nothing to do in mid-air without a ledge */
    p = (ac_walker){.x = 10, .grounded = 1};
    ac_walker_jump(&p, &w, 1, 0);
    float top = 0;
    for (int i = 0; i < 120; i++) {
        ac_walker_step(&p, &w, 0, 0, 1.0f / 60);
        if (p.z > top) top = p.z;
        if (i == 10) CHECK(!ac_walker_jump(&p, &w, 0, 0));
    }
    CHECK(top > 0.9f && top < 1.1f && p.grounded && fabsf(p.z) < 1e-3f);
    /* caught while falling past it */
    p = (ac_walker){.x = 1.4f, .y = 6, .z = 1.0f, .vz = -2};
    CHECK(ac_walker_jump(&p, &w, 1, 0));
    walk(&p, &w, 0, 0, 2.5f);
    CHECK(p.grounded && fabsf(p.z - 2.5f) < 1e-3f);
    ac_world_free(&w);
}

static void play(ac_player *p, ac_world *w, const ac_edges *e, ac_input in, float seconds) {
    for (int i = 0; i < (int)(seconds * 60); i++) {
        ac_player_update(p, w, e, &in, 1.0f / 60);
        in.up_pressed = in.down_pressed = 0;
    }
}

static void test_player(void) {
    ac_world w = {0};
    add_box(&w, -20, -20, -1, 40, 20, 0);          /* floor */
    add_box(&w, 4, -3, 0, 7, 3, 2.5f);             /* block with a grabbable top */
    add_box(&w, 12, -3, 0, 13, 3, 6.0f);           /* tall wall ... */
    for (int i = 1; i <= 5; i++)                   /* ... with holds every metre */
        add_box(&w, 11.8f, -2, i - 0.1f, 12, 2, (float)i);
    add_box(&w, -15, -2, 0, -12, 2, 3);            /* two roofs with a 3 m gap */
    add_box(&w, -9, -2, 0, -6, 2, 3);
    add_box(&w, 20, 5, 0, 23, 8, 12);              /* high tower */
    CHECK(ac_world_build(&w) == AC_OK);
    ac_edges e = {0};
    CHECK(ac_edges_from_world(&e, &w) == AC_OK);
    CHECK(e.count > 0);
    ac_grab g;
    float probe[3] = {4, 0, 2.5f};
    CHECK(ac_edges_find(&e, probe, 0.3f, 2.4f, 2.6f, NULL, 0, &g) && g.n[0] < -0.9f);

    ac_player p;
    float at[3] = {2, 0, 0};
    ac_player_init(&p, at, 1, 0);
    /* jump to a high ledge, hang, shimmy, pull up */
    play(&p, &w, &e, (ac_input){.dx = 1}, 1.5f);
    CHECK(p.state == AC_ST_GROUND && p.body.x < 3.7f);
    play(&p, &w, &e, (ac_input){.up_pressed = 1}, 1.0f);
    CHECK(p.state == AC_ST_HANG && !p.free_hang);
    CHECK(fabsf(p.body.z - (2.5f - AC_HANG_DROP)) < 0.05f && fabsf(p.body.x - (4 - AC_HANG_OUT)) < 0.05f);
    float y0 = p.hand[1];
    play(&p, &w, &e, (ac_input){.sx = 1}, 1.2f);
    CHECK(p.state != AC_ST_AIR && p.hand[1] < y0 - 0.5f); /* facing +x, right is -y */
    play(&p, &w, &e, (ac_input){.sx = 1}, 6.0f);          /* to the end and around the corner */
    CHECK(p.hand[0] > 4.2f && p.normal[1] < -0.9f);
    play(&p, &w, &e, (ac_input){0}, 1.5f);
    play(&p, &w, &e, (ac_input){.sy = 1}, 3.0f);
    CHECK(p.state == AC_ST_GROUND && fabsf(p.body.z - 2.5f) < 0.05f);

    /* climb down: R+A at the edge, then A again to let go */
    float top[3] = {4.6f, 0, 2.5f};
    ac_player_init(&p, top, -1, 0);
    play(&p, &w, &e, (ac_input){.high = 1, .down = 1, .down_pressed = 1}, 1.5f);
    CHECK(p.state == AC_ST_HANG && p.normal[0] < -0.9f);
    play(&p, &w, &e, (ac_input){.down_pressed = 1}, 1.5f);
    CHECK(p.state == AC_ST_GROUND && p.body.z < 0.05f && p.health == 100);

    /* climbing a tall wall hold by hold */
    float foot[3] = {10.8f, 0, 0};
    ac_player_init(&p, foot, 1, 0);
    play(&p, &w, &e, (ac_input){.up_pressed = 1}, 1.0f);
    CHECK(p.state == AC_ST_HANG && fabsf(p.hand[2] - 2) < 1.05f);
    play(&p, &w, &e, (ac_input){.sy = 1}, 8.0f);
    CHECK(p.state == AC_ST_GROUND && fabsf(p.body.z - 6) < 0.05f);

    /* free-run over the gap; low profile stops at the edge instead */
    float roof[3] = {-14, 0, 3};
    ac_player_init(&p, roof, 1, 0);
    play(&p, &w, &e, (ac_input){.dx = 1}, 3.0f);
    CHECK(p.state == AC_ST_GROUND && p.body.z > 2.9f && p.body.x < -11.6f);
    ac_player_init(&p, roof, 1, 0);
    play(&p, &w, &e, (ac_input){.dx = 1, .high = 1, .up = 1}, 1.6f);
    CHECK(p.body.z > 2.5f && p.body.x > -9.2f);

    /* high profile without parkour runs off the edge and lands hard */
    ac_player_init(&p, roof, 0, 1);
    play(&p, &w, &e, (ac_input){.dy = 1, .high = 1}, 3.0f);
    CHECK(p.state == AC_ST_GROUND && p.body.z < 0.05f && p.health == 100 && fabsf(p.last_fall - 3) < 0.1f);

    /* falls: damage and death, then back to the last safe spot */
    CHECK(ac_fall_damage(8) == 0 && ac_fall_damage(9) == 10 && ac_fall_damage(21) >= 100);
    float high[3] = {21.5f, 6.5f, 12};
    ac_player_init(&p, high, 1, 0);
    play(&p, &w, &e, (ac_input){.dx = 1, .high = 1}, 4.0f);
    CHECK(p.state == AC_ST_GROUND && fabsf(p.last_fall - 12) < 0.1f && p.health <= 80 && p.health >= 60);
    ac_player_init(&p, high, 1, 0);
    p.fall_top = 40;
    p.state = AC_ST_AIR;
    p.body.grounded = 0;
    p.body.z = 12.1f;
    play(&p, &w, &e, (ac_input){0}, 0.5f);
    CHECK(p.state == AC_ST_DEAD);
    play(&p, &w, &e, (ac_input){0}, 2.5f);
    CHECK(p.state == AC_ST_GROUND && p.health == 100);

    /* discreet walk */
    float flat[3] = {0, -10, 0};
    ac_player_init(&p, flat, 1, 0);
    play(&p, &w, &e, (ac_input){.dx = 1, .stealth = 1}, 2.0f);
    CHECK(p.body.x > 1.5f && p.body.x < 2.6f);
    ac_edges_free(&e);
    ac_world_free(&w);
}

static void test_guidance(void) {
    uint8_t d[256];
    size_t n = 0;
#define B(x) d[n++] = (uint8_t)(x)
#define W(x) do { uint32_t v_ = (x); for (int i_ = 0; i_ < 4; i_++) B(v_ >> (8 * i_)); } while (0)
#define F(x) do { float f_ = (x); uint32_t u_; memcpy(&u_, &f_, 4); W(u_); } while (0)
#define H(x) do { float m_ = ((x) + 163.84f) / 0.005f; uint16_t q_ = (uint16_t)(m_ + 0.5f); B(q_); B(q_ >> 8); } while (0)
    W(1); W(ac_crc32("GuidanceSystem")); B(1); W(1);
    W(2); W(ac_crc32("GuidanceObject")); B(1); W(1); W(0); W(1);
    F(0); F(0); F(1); F(0); /* top */
    F(-1); F(0); F(0); F(0); /* wall */
    W(6); H(0); H(-1); H(2); H(0); H(1); H(2);
    W(3); W(ac_crc32("EdgeFilter"));
    for (int i = 0; i < 7; i++) B(0);
    F(0); F(0); F(0); B(1);
    float place[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 10, 20, 0, 1};
    ac_edges e = {0};
    CHECK(ac_guidance_parse(d, n, place, &e) == AC_OK && e.count == 1);
    CHECK(e.count == 1 && fabsf(e.e[0].a[0] - 10) < 0.01f && fabsf(e.e[0].a[1] - 19) < 0.01f &&
          fabsf(e.e[0].b[2] - 2) < 0.01f && e.e[0].n[0] < -0.99f);
    for (size_t cut = 0; cut < n; cut++) {
        uint8_t *c = malloc(cut ? cut : 1);
        memcpy(c, d, cut);
        ac_edges x = {0};
        (void)ac_guidance_parse(c, cut, place, &x); /* ASan: no read past the end */
        ac_edges_free(&x);
        free(c);
    }
    ac_edges_free(&e);
#undef B
#undef W
#undef F
#undef H
}

static void test_walker(void) {
    ac_world w = {0};
    add_box(&w, -20, -20, -1, 40, 20, 0);        /* floor, top at 0 */
    add_box(&w, 4, -2, 0, 6, 2, 0.3f);           /* a step */
    add_box(&w, 10, -20, 0, 10.1f, 20, 3);       /* a thin wall */
    add_box(&w, -10, -2, 0, -8, 2, 1.0f);        /* too high to step on */
    add_box(&w, -20, 8, 1.2f, 0, 10, 1.4f);      /* a low beam, below head height */
    float ramp[3][3] = {{15, -20, 0}, {17, -20, 6}, {15, 20, 0}}; /* 72 degrees: a wall */
    CHECK(ac_world_add(&w, (const float (*)[3])ramp) == AC_OK);
    CHECK(ac_world_build(&w) == AC_OK);

    ac_walker p = {.x = 0, .y = 0, .z = 0, .vz = 0, .grounded = 1};
    walk(&p, &w, 3, 0, 1.6f);
    CHECK(p.grounded && p.x > 4.5f && fabsf(p.z - 0.3f) < 1e-3f); /* stepped up */
    walk(&p, &w, 3, 0, 1.0f);
    CHECK(p.grounded && p.x > 6.5f && fabsf(p.z) < 1e-3f); /* followed the drop */
    walk(&p, &w, AC_SPEED_SPRINT, 0, 3);
    CHECK(fabsf(p.x - (10 - AC_PLAYER_RADIUS)) < 0.02f);
    walk(&p, &w, AC_SPEED_SPRINT, AC_SPEED_WALK, 1);
    CHECK(p.y > 1.5f && p.x < 10); /* slides along the wall */

    p = (ac_walker){.x = -4, .y = 0, .z = 0, .vz = 0, .grounded = 1};
    walk(&p, &w, -3, 0, 3);
    CHECK(fabsf(p.x - (-8 + AC_PLAYER_RADIUS)) < 0.02f && fabsf(p.z) < 1e-3f);
    p = (ac_walker){.x = -4, .y = 6, .z = 0, .vz = 0, .grounded = 1};
    walk(&p, &w, 0, 3, 3);
    CHECK(p.y < 8);

    /* a fast frame cannot cross the wall */
    p = (ac_walker){.x = 8, .y = -5, .z = 0, .vz = 0, .grounded = 1};
    ac_walker_step(&p, &w, 40, 0, 0.1f);
    CHECK(p.x < 10);
    /* falling from height lands on the floor */
    p = (ac_walker){.x = 0, .y = -5, .z = 30, .vz = 0, .grounded = 0};
    walk(&p, &w, 0, 0, 4);
    CHECK(p.grounded && fabsf(p.z) < 1e-3f);
    /* off the edge of the world it keeps falling, with no crash */
    p = (ac_walker){.x = 100, .y = 100, .z = 0, .vz = 0, .grounded = 1};
    walk(&p, &w, 0, 0, 1);
    CHECK(!p.grounded && p.z < -3);

    float pos[3];
    CHECK(ac_world_spawn(&w, 500, 500, pos) && pos[0] < 41);
    /* never inside a solid: the block at x -10..-8 has its bottom face on the floor */
    CHECK(ac_world_spawn(&w, -9, 0, pos));
    CHECK(!(pos[0] > -10 && pos[0] < -8 && pos[1] > -2 && pos[1] < 2 && pos[2] < 0.5f));
    float z;
    CHECK(!ac_world_ground(&w, 0, 0, -5, -9, &z));
    ac_world_free(&w);

    ac_world e = {0};
    CHECK(ac_world_build(&e) == AC_OK && !ac_world_spawn(&e, 0, 0, pos) && !ac_world_ground(&e, 0, 0, 9, -9, &z));
    ac_world_free(&e);
}

typedef struct { int tris; float lo[3], hi[3]; } bounds;
static ac_err grow(void *ctx, const float v[3][3]) {
    bounds *b = ctx;
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++) {
            if (v[i][k] < b->lo[k]) b->lo[k] = v[i][k];
            if (v[i][k] > b->hi[k]) b->hi[k] = v[i][k];
        }
    b->tris++;
    return AC_OK;
}

typedef struct { uint8_t d[1024]; size_t n; } bytes;
static void w32(bytes *b, uint32_t v) { for (int i = 0; i < 4; i++) b->d[b->n++] = (uint8_t)(v >> (8 * i)); }
static void wf(bytes *b, float f) { uint32_t v; memcpy(&v, &f, 4); w32(b, v); }
static void wm(bytes *b, float tz) { for (int i = 0; i < 16; i++) wf(b, i == 14 ? tz : i % 5 == 0 ? 1.0f : 0.0f); }

static void check_shape(const bytes *s, int tris, float lo_z, float hi_z) {
    bounds b = {0, {1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}};
    CHECK(ac_shape_parse(s->d, s->n, grow, &b) == AC_OK);
    CHECK(b.tris == tris && fabsf(b.lo[2] - lo_z) < 1e-3f && fabsf(b.hi[2] - hi_z) < 1e-3f);
    for (size_t n = 0; n + 4 < s->n; n++) { /* truncations never read past the end */
        uint8_t *cut = malloc(n ? n : 1);
        memcpy(cut, s->d, n);
        bounds c = b;
        ac_shape_parse(cut, n, grow, &c);
        free(cut);
    }
    for (int it = 0; it < 2000; it++) {
        uint8_t *bad = malloc(s->n);
        memcpy(bad, s->d, s->n);
        bad[rnd() % s->n] ^= (uint8_t)(1u << (rnd() % 8));
        bounds c = b;
        ac_shape_parse(bad, s->n, grow, &c);
        free(bad);
    }
}

static void test_shapes(void) {
    bytes cap = {{0}, 0};
    w32(&cap, 1), w32(&cap, ac_crc32("CapsuleShape"));
    const float c[9] = {0, 0, 0, 1, 0, 0, 2, 1, 0.5f};
    for (int i = 0; i < 9; i++) wf(&cap, c[i]);
    w32(&cap, 0);
    check_shape(&cap, 80, -0.5f, 2.5f);

    bytes list = {{0}, 0};
    w32(&list, 2), w32(&list, ac_crc32("ListShape")), w32(&list, 2);
    for (int i = 0; i < 2; i++) {
        list.d[list.n++] = 0;
        memcpy(list.d + list.n, cap.d, cap.n);
        list.n += cap.n;
    }
    w32(&list, 0);
    check_shape(&list, 160, -0.5f, 2.5f);

    bytes hull = {{0}, 0}; /* unit cube hull, lifted by 5 */
    w32(&hull, 3), w32(&hull, ac_crc32("BarrelShape"));
    wm(&hull, 5);
    w32(&hull, 6);
    for (int i = 0; i < 6; i++) {
        for (int k = 0; k < 3; k++) wf(&hull, k == i / 2 ? (i & 1 ? -1.0f : 1.0f) : 0.0f);
        wf(&hull, -0.5f);
    }
    w32(&hull, 8);
    for (int i = 0; i < 8; i++) {
        for (int k = 0; k < 3; k++) wf(&hull, i >> k & 1 ? 0.5f : -0.5f);
        wf(&hull, 0);
    }
    w32(&hull, 0);
    check_shape(&hull, 12, 4.5f, 5.5f);

    bytes mesh = {{0}, 0}; /* one triangle */
    w32(&mesh, 4), w32(&mesh, ac_crc32("MeshShape")), w32(&mesh, 3);
    const float v[12] = {0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 3, 0};
    for (int i = 0; i < 12; i++) wf(&mesh, v[i]);
    w32(&mesh, 0); /* no MOPP */
    for (int i = 0; i < 4; i++) w32(&mesh, 0);
    w32(&mesh, 3);
    const uint8_t idx[6] = {0, 0, 1, 0, 2, 0};
    memcpy(mesh.d + mesh.n, idx, 6);
    mesh.n += 6;
    check_shape(&mesh, 1, 1, 3);
}

/* a mesh with more vertices than u16 can address, as the merged distant meshes are */
static void test_wide_mesh(void) {
    const uint32_t nv = 70002, tris = nv / 3, ib = tris * 12, vb = nv * 24;
    const uint32_t size = 36 + vb + ib + 20, n = 34 + size + 16;
    uint8_t *d = calloc(1, n);
#define P32(off, v) do { uint32_t x_ = (v); size_t at_ = (off); for (int b_ = 0; b_ < 4; b_++) d[at_ + b_] = (uint8_t)(x_ >> (8 * b_)); } while (0)
    P32(4, ac_crc32("Mesh"));
    P32(26, ac_crc32("CompiledMesh"));
    P32(30, size);
    uint32_t blob = 34;
    P32(blob, 22); P32(blob + 4, 24); P32(blob + 8, vb); P32(blob + 12, ib); P32(blob + 24, 1);
    for (uint32_t i = 0; i < nv; i++) P32(blob + 36 + 24 * i, i); /* tag each vertex */
    for (uint32_t i = 0; i < nv; i++) P32(blob + 36 + vb + 4 * i, nv - 1 - i);
    uint32_t table = blob + 36 + vb + ib;
    P32(table, 4); P32(table + 16, tris);
    P32(34 + size + 8, 1); P32(34 + size + 12, 7);
    ac_mesh m;
    CHECK(ac_mesh_parse(d, n, &m) == AC_OK && m.index_size == 4 && m.nindices == nv);
    ac_draw_mesh draw;
    CHECK(ac_mesh_batch(&m, AC_MAX_BATCH_VERTS, &draw) == AC_OK && draw.nsections == 2 && draw.nindices == nv);
    for (uint32_t k = 0; k < draw.nsections; k++)
        for (uint32_t i = draw.sections[k].first; i < draw.sections[k].first + 3 * draw.sections[k].tris; i++) {
            uint32_t v = draw.sections[k].base + draw.indices[i];
            CHECK(draw.sections[k].material == 7 && ac_rd32(draw.vertices + 24 * v) == nv - 1 - i);
        }
    ac_draw_mesh_free(&draw);
#undef P32
    free(d);
}

static void test_fixture(const char *path) {
    ac_io io;
    ac_forge f;
    ac_pack p;
    ac_scene s;
    ac_err e;
    CHECK(!stdio_open(&io, path));
    CHECK(ac_forge_open(&f, io) == AC_OK);
    CHECK(f.count == 2);
    int idx = ac_forge_find(&f, "Synthetic_Test_Scene");
    CHECK(idx == 0 && ac_forge_find(&f, "nope") < 0);
    CHECK(ac_forge_verify_entry(&f, 0) == AC_OK);
    CHECK(ac_pack_open(&p, &f, 0) == AC_OK);
    CHECK(p.count == 24);
    static ac_library lib;
    ac_library_init(&lib, &f);
    CHECK(ac_forge_verify_entry(&f, 1) == AC_OK);
    CHECK(!ac_pack_by_id(&p, 105));
    ac_pack *owner;
    CHECK(!ac_pack_resolve(&p, 105, &owner)); /* no library yet */
    p.library = &lib;
    CHECK(!ac_pack_resolve(&p, 999999, &owner) && !ac_pack_resolve(&p, 0, &owner));

    const ac_resource *r = ac_pack_by_id(&p, 100);
    CHECK(r && r->class_hash == ac_crc32("Mesh") && !strcmp(r->name, "SyntheticCube"));
    uint8_t *d = ac_pack_load(&p, r, &e);
    ac_mesh m;
    CHECK(d && ac_mesh_parse(d, r->payload_size, &m) == AC_OK);
    CHECK(m.nverts == 24 && m.nindices == 36 && m.nsections == 1 && m.sections[0].tris == 12 && m.stride == 24);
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
    r = ac_pack_resolve(&p, 107, &owner);
    CHECK(r && owner != &p && !strcmp(r->name, "SyntheticSkinnedCube"));
    d = ac_pack_load(owner, r, &e);
    CHECK(d && ac_mesh_parse(d, r->payload_size, &m) == AC_OK && m.stride == 32 && m.nverts == 24 && m.index_size == 2);
    ac_draw_mesh draw;
    CHECK(ac_mesh_batch(&m, AC_MAX_BATCH_VERTS, &draw) == AC_OK);
    CHECK(draw.stride == 32 && draw.nverts == 24 && draw.nindices == 36 && draw.nsections == 1);
    CHECK(ac_rd16(draw.vertices + 6) == AC_SKINNED_SCALE_W);
    /* same cube size as the static one: |x| * w * 3.81481368e-6 = 1 m */
    CHECK(fabsf(fabsf((float)(int16_t)ac_rd16(draw.vertices)) * 128 * 3.81481368e-6f - 1) < 1e-3f);
    ac_draw_mesh_free(&draw);
    /* cutting into small batches keeps every triangle's corners */
    for (uint32_t limit = 3; limit <= 24; limit += 7) {
        CHECK(ac_mesh_batch(&m, limit, &draw) == AC_OK && draw.nindices == 36);
        uint32_t tris = 0;
        for (uint32_t k = 0; k < draw.nsections; k++) {
            const ac_section *q = &draw.sections[k];
            CHECK(q->first == 3 * tris);
            for (uint32_t i = q->first; i < q->first + 3 * q->tris; i++) {
                uint32_t v = q->base + draw.indices[i], src = ac_rd16(m.indices + 2 * i);
                CHECK(draw.indices[i] < limit && v < draw.nverts);
                CHECK(!memcmp(draw.vertices + v * 32, m.vertices + src * 32, 6));
            }
            tris += q->tris;
        }
        CHECK(tris == 12);
        ac_draw_mesh_free(&draw);
    }
    free(d);

    CHECK(ac_material_diffuse(&p, 102) == 105);
    r = ac_pack_resolve(&p, 105, &owner);
    CHECK(r && owner != &p);
    d = ac_pack_load(owner, r, &e);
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
    CHECK(s.count == 19 && s.entities == 19 && !s.unsupported && !s.without_visual);
    if (s.count == 13) {
        CHECK(s.objects[0].m[0] == 12 && s.objects[0].m[14] == -1.5f);
        CHECK(ac_object_lod(&s.objects[2], 10) == 100);   /* through the LODSelector */
        CHECK(ac_object_lod(&s.objects[2], 9000) == 100); /* last level beyond its range */
    }
    ac_scene_free(&s);
    ac_world w;
    CHECK(ac_world_load(&w, &p) == AC_OK);
    CHECK(w.bodies == 19 && !w.failed_shapes && w.count == 19 * 12);
    float z = 0;
    CHECK(ac_world_ground(&w, 0, 0, 50, -50, &z) && fabsf(z + 1.0f) < 1e-4f); /* top of the ground slab */
    float sp[3];
    CHECK(ac_world_spawn(&w, -8, 0, sp)); /* a pillar stands there: its top or clear ground */
    CHECK(!(fabsf(sp[0] + 8) < 0.7f && fabsf(sp[1]) < 0.7f && sp[2] < 0.5f));
    ac_walker walker = {.x = 0, .y = 0, .z = 2.0f, .vz = 0, .grounded = 0};
    for (int i = 0; i < 120; i++) ac_walker_step(&walker, &w, 0, 0, 1.0f / 60);
    CHECK(walker.grounded && fabsf(walker.z + 1.0f) < 1e-3f);
    for (int i = 0; i < 600; i++) ac_walker_step(&walker, &w, AC_SPEED_RUN, 0, 1.0f / 60);
    CHECK(walker.x > 6 && walker.x < 8 - 0.7f - AC_PLAYER_RADIUS + 0.02f); /* stopped by the first pillar */
    ac_world_free(&w);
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
    CHECK(ac_forge_verify_entry(&g, 1) == AC_E_CHECKSUM);
    ac_forge_close(&g);
    for (size_t len = 0; len < n; len += 7) { /* truncated archives never crash */
        if (ac_forge_open(&g, (ac_io){tmp, stdio_read, len}) != AC_OK) continue;
        CHECK(ac_forge_verify_entry(&g, 0) != AC_OK || (g.count > 1 && ac_forge_verify_entry(&g, 1) != AC_OK));
        ac_library cut;
        ac_library_init(&cut, &g); /* indexing a truncated archive must not crash */
        ac_pack none = {0};
        none.library = &cut;
        ac_pack *o;
        const ac_resource *q = ac_pack_resolve(&none, 105, &o);
        if (q) free(ac_pack_load(o, q, NULL));
        ac_library_close(&cut);
        ac_forge_close(&g);
    }
    fclose(tmp);
    ac_library_close(&lib);
    ac_pack_close(&p);
    ac_forge_close(&f);
    fclose(io.ctx);
}

int main(int argc, char **argv) {
    test_hashes();
#ifdef HAVE_LZO
    test_lzo();
#endif
    test_walker();
    test_climb();
    test_player();
    test_guidance();
    test_notes();
    test_shapes();
    test_wide_mesh();
    test_fixture(argc > 1 ? argv[1] : "build/fixture.forge");
    printf("%d checks, %d failures\n", checks, fails);
    return fails != 0;
}
