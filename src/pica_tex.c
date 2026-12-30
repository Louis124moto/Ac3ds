#include "pica_tex.h"

/* Standard PICA200 8x8 Morton (Z-order) interleaving of 3-bit coordinates (x, y). */
uint32_t ac3ds_pica_morton_8x8(uint32_t x, uint32_t y) {
    uint32_t lx = x & 7u;
    uint32_t ly = y & 7u;
    return ((lx & 1u)) |
           ((ly & 1u) << 1) |
           ((lx & 2u) << 1) |
           ((ly & 2u) << 2) |
           ((lx & 4u) << 2) |
           ((ly & 4u) << 3);
}

bool ac3ds_pica_is_valid_dim(uint32_t v) {
    return (v >= 8u && v <= 1024u) && ((v & (v - 1u)) == 0u);
}

bool ac3ds_pica_swizzle_rgba8(const uint8_t *src_rgba,
                              size_t src_len,
                              uint32_t width,
                              uint32_t height,
                              bool flip_y,
                              uint8_t *dst_pica,
                              size_t dst_len) {
    if (src_rgba == NULL || dst_pica == NULL) {
        return false;
    }
    if (!ac3ds_pica_is_valid_dim(width) || !ac3ds_pica_is_valid_dim(height)) {
        return false;
    }

    uint64_t need = (uint64_t)width * (uint64_t)height * 4ULL;
    if (need > (uint64_t)src_len || need > (uint64_t)dst_len) {
        return false;
    }

    const uint32_t tiles_per_row = width / 8u;
    for (uint32_t y = 0; y < height; y++) {
        uint32_t sy = flip_y ? (height - 1u - y) : y;
        uint32_t ty = y / 8u;
        uint32_t ly = y & 7u;

        for (uint32_t x = 0; x < width; x++) {
            uint32_t tx = x / 8u;
            uint32_t lx = x & 7u;

            size_t src_off = ((size_t)sy * width + x) * 4u;
            uint32_t tile_idx = ty * tiles_per_row + tx;
            size_t dst_off = ((size_t)tile_idx * 64u + ac3ds_pica_morton_8x8(lx, ly)) * 4u;

            /* RGBA -> ABGR byte order (PICA200 GPU_RGBA8) */
            dst_pica[dst_off + 0u] = src_rgba[src_off + 3u]; /* A */
            dst_pica[dst_off + 1u] = src_rgba[src_off + 2u]; /* B */
            dst_pica[dst_off + 2u] = src_rgba[src_off + 1u]; /* G */
            dst_pica[dst_off + 3u] = src_rgba[src_off + 0u]; /* R */
        }
    }
    return true;
}
