#include "dxt_decode.h"

#include <string.h>

static uint16_t rd_u16_le(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void unpack_rgb565(uint16_t c, uint8_t rgb[3]) {
    uint8_t r5 = (uint8_t)((c >> 11) & 0x1Fu);
    uint8_t g6 = (uint8_t)((c >> 5) & 0x3Fu);
    uint8_t b5 = (uint8_t)(c & 0x1Fu);
    rgb[0] = (uint8_t)((r5 << 3) | (r5 >> 2));
    rgb[1] = (uint8_t)((g6 << 2) | (g6 >> 4));
    rgb[2] = (uint8_t)((b5 << 3) | (b5 >> 2));
}

static void decode_color_block(const uint8_t block[8], bool allow_transparent, uint8_t out_rgba[64]) {
    uint16_t c0 = rd_u16_le(block + 0);
    uint16_t c1 = rd_u16_le(block + 2);
    uint32_t bits = rd_u32_le(block + 4);

    uint8_t palette[4][4];
    unpack_rgb565(c0, palette[0]);
    palette[0][3] = 255u;
    unpack_rgb565(c1, palette[1]);
    palette[1][3] = 255u;

    if (c0 > c1 || !allow_transparent) {
        for (int i = 0; i < 3; i++) {
            palette[2][i] = (uint8_t)((2u * palette[0][i] + palette[1][i]) / 3u);
            palette[3][i] = (uint8_t)((palette[0][i] + 2u * palette[1][i]) / 3u);
        }
        palette[2][3] = 255u;
        palette[3][3] = 255u;
    } else {
        for (int i = 0; i < 3; i++) {
            palette[2][i] = (uint8_t)((palette[0][i] + palette[1][i]) / 2u);
            palette[3][i] = 0u;
        }
        palette[2][3] = 255u;
        palette[3][3] = 0u;
    }

    for (size_t i = 0; i < 16; i++) {
        uint32_t idx = (bits >> (i * 2u)) & 0x03u;
        out_rgba[i * 4u + 0u] = palette[idx][0];
        out_rgba[i * 4u + 1u] = palette[idx][1];
        out_rgba[i * 4u + 2u] = palette[idx][2];
        out_rgba[i * 4u + 3u] = palette[idx][3];
    }
}

void ac3ds_dxt1_decode_block(const uint8_t block[8], uint8_t out_rgba[64]) {
    decode_color_block(block, true, out_rgba);
}

void ac3ds_dxt5_decode_block(const uint8_t block[16], uint8_t out_rgba[64]) {
    uint8_t a0 = block[0];
    uint8_t a1 = block[1];
    uint8_t alpha[8];
    alpha[0] = a0;
    alpha[1] = a1;

    if (a0 > a1) {
        for (int i = 0; i < 6; i++) {
            alpha[2 + i] = (uint8_t)(((6 - i) * (uint32_t)a0 + (1 + i) * (uint32_t)a1) / 7u);
        }
    } else {
        for (int i = 0; i < 4; i++) {
            alpha[2 + i] = (uint8_t)(((4 - i) * (uint32_t)a0 + (1 + i) * (uint32_t)a1) / 5u);
        }
        alpha[6] = 0u;
        alpha[7] = 255u;
    }

    uint64_t abits = 0;
    for (int i = 0; i < 6; i++) {
        abits |= ((uint64_t)block[2 + i]) << (i * 8);
    }

    decode_color_block(block + 8, false, out_rgba);

    for (size_t i = 0; i < 16; i++) {
        uint32_t aidx = (uint32_t)((abits >> (i * 3u)) & 0x07u);
        out_rgba[i * 4u + 3u] = alpha[aidx];
    }
}

static bool decode_full(const uint8_t *src,
                        size_t src_len,
                        uint32_t width,
                        uint32_t height,
                        size_t block_bytes,
                        bool is_dxt5,
                        uint8_t *dst_rgba,
                        size_t dst_len) {
    if (src == NULL || dst_rgba == NULL || width == 0 || height == 0) {
        return false;
    }
    if ((width % 4u) != 0 || (height % 4u) != 0) {
        return false;
    }

    uint64_t blocks_x = width / 4u;
    uint64_t blocks_y = height / 4u;
    uint64_t need_src = blocks_x * blocks_y * (uint64_t)block_bytes;
    uint64_t need_dst = (uint64_t)width * (uint64_t)height * 4ULL;
    if (need_src > (uint64_t)src_len || need_dst > (uint64_t)dst_len) {
        return false;
    }

    uint8_t tile[64];
    size_t src_off = 0;
    for (uint32_t by = 0; by < height; by += 4u) {
        for (uint32_t bx = 0; bx < width; bx += 4u) {
            if (is_dxt5) {
                ac3ds_dxt5_decode_block(src + src_off, tile);
            } else {
                ac3ds_dxt1_decode_block(src + src_off, tile);
            }
            src_off += block_bytes;

            for (uint32_t py = 0; py < 4u; py++) {
                size_t dst_row = ((size_t)(by + py) * width + bx) * 4u;
                memcpy(dst_rgba + dst_row, tile + (py * 16u), 16u);
            }
        }
    }
    return true;
}

bool ac3ds_dxt1_decode(const uint8_t *src,
                       size_t src_len,
                       uint32_t width,
                       uint32_t height,
                       uint8_t *dst_rgba,
                       size_t dst_len) {
    return decode_full(src, src_len, width, height, 8u, false, dst_rgba, dst_len);
}

bool ac3ds_dxt5_decode(const uint8_t *src,
                       size_t src_len,
                       uint32_t width,
                       uint32_t height,
                       uint8_t *dst_rgba,
                       size_t dst_len) {
    return decode_full(src, src_len, width, height, 16u, true, dst_rgba, dst_len);
}
