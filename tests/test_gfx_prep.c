#include "../src/dxt_decode.h"
#include "../src/pica_tex.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_dxt1_modes(void) {
    /* c0 = 0xF800 (red), c1 = 0x001F (blue), c0 > c1 -> 4-color opaque mode */
    uint8_t blk_opaque[8] = {0x00, 0xF8, 0x1F, 0x00, 0xE4, 0x00, 0x00, 0x00};
    uint8_t rgba[64];
    ac3ds_dxt1_decode_block(blk_opaque, rgba);
    /* px0=idx0 (red), px1=idx1 (blue), px2=idx2 (2/3 red + 1/3 blue), px3=idx3 */
    assert(rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0 && rgba[3] == 255);
    assert(rgba[4] == 0 && rgba[5] == 0 && rgba[6] == 255 && rgba[7] == 255);
    assert(rgba[8] == 170 && rgba[9] == 0 && rgba[10] == 85 && rgba[11] == 255);
    assert(rgba[12] == 85 && rgba[13] == 0 && rgba[14] == 170 && rgba[15] == 255);

    /* c0 = 0x001F <= c1 = 0xF800 -> 3-color + transparent mode (idx3 == alpha 0) */
    uint8_t blk_alpha[8] = {0x1F, 0x00, 0x00, 0xF8, 0xE4, 0x00, 0x00, 0x00};
    ac3ds_dxt1_decode_block(blk_alpha, rgba);
    assert(rgba[11] == 255); /* idx2 opaque midpoint */
    assert(rgba[15] == 0);   /* idx3 transparent */

    /* Reject non-multiple-of-4 dimensions */
    assert(!ac3ds_dxt1_decode(blk_opaque, sizeof(blk_opaque), 6, 4, rgba, sizeof(rgba)));
}

static void test_dxt5_alpha_and_full(void) {
    /* a0=210 > a1=70 -> 8-entry ramp; pixel 0=idx0(210), pixel 1=idx1(70), pixel 2=idx2(190) */
    uint8_t blk[16];
    memset(blk, 0, sizeof(blk));
    blk[0] = 210;
    blk[1] = 70;
    /* 3-bit indices: px0=0 (bits 0..2), px1=1 (bits 3..5), px2=2 (bits 6..8) */
    uint32_t abits = (0u) | (1u << 3) | (2u << 6);
    blk[2] = (uint8_t)(abits & 0xFFu);
    blk[3] = (uint8_t)((abits >> 8) & 0xFFu);
    /* Solid green color block */
    blk[8] = 0xE0;
    blk[9] = 0x07;
    blk[10] = 0xE0;
    blk[11] = 0x07;

    uint8_t rgba[64];
    assert(ac3ds_dxt5_decode(blk, sizeof(blk), 4, 4, rgba, sizeof(rgba)));
    assert(rgba[1] == 255 && rgba[3] == 210);
    assert(rgba[5] == 255 && rgba[7] == 70);
    assert(rgba[9] == 255 && rgba[11] == 190);
}

static void test_pica_swizzle(void) {
    assert(ac3ds_pica_is_valid_dim(8) && ac3ds_pica_is_valid_dim(256) && ac3ds_pica_is_valid_dim(1024));
    assert(!ac3ds_pica_is_valid_dim(0) && !ac3ds_pica_is_valid_dim(12) && !ac3ds_pica_is_valid_dim(2048));

    assert(ac3ds_pica_morton_8x8(0, 0) == 0);
    assert(ac3ds_pica_morton_8x8(1, 0) == 1);
    assert(ac3ds_pica_morton_8x8(0, 1) == 2);
    assert(ac3ds_pica_morton_8x8(1, 1) == 3);
    assert(ac3ds_pica_morton_8x8(7, 7) == 63);

    /* 8x8 test image with marker pixel at (1, 1) = RGBA(10, 20, 30, 40) */
    uint8_t src[8 * 8 * 4];
    uint8_t dst[8 * 8 * 4];
    memset(src, 0, sizeof(src));
    size_t idx = (1u * 8u + 1u) * 4u;
    src[idx + 0] = 10;
    src[idx + 1] = 20;
    src[idx + 2] = 30;
    src[idx + 3] = 40;

    assert(ac3ds_pica_swizzle_rgba8(src, sizeof(src), 8, 8, false, dst, sizeof(dst)));
    /* Morton(1,1) == 3 -> ABGR order (40, 30, 20, 10) */
    assert(dst[3 * 4 + 0] == 40);
    assert(dst[3 * 4 + 1] == 30);
    assert(dst[3 * 4 + 2] == 20);
    assert(dst[3 * 4 + 3] == 10);

    /* With flip_y=true, src(1,1) lands at dst(1,6) -> Morton(1,6) */
    uint32_t m_flip = ac3ds_pica_morton_8x8(1, 6);
    assert(ac3ds_pica_swizzle_rgba8(src, sizeof(src), 8, 8, true, dst, sizeof(dst)));
    assert(dst[m_flip * 4 + 0] == 40 && dst[m_flip * 4 + 3] == 10);
}

int main(void) {
    test_dxt1_modes();
    test_dxt5_alpha_and_full();
    test_pica_swizzle();
    printf("test_gfx_prep: ALL PASSED\n");
    return 0;
}
