#ifndef AC3DS_PICA_TEX_H
#define AC3DS_PICA_TEX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Clean-room PICA200 8x8 Morton (Z-order) tile swizzler.
 * Converts linear RGBA8888 (top-to-bottom) to PICA200 tiled ABGR8888
 * (GPU_RGBA8 byte order: A, B, G, R in memory). Zero heap allocation. */

/* Computes the PICA200 Morton tile offset (in pixels, 0..63) for (x, y) inside an 8x8 tile. */
uint32_t ac3ds_pica_morton_8x8(uint32_t x, uint32_t y);

/* Returns true if v is a power of two within [8..1024] (PICA200 hardware texture range). */
bool ac3ds_pica_is_valid_dim(uint32_t v);

/* Swizzles linear RGBA8888 -> PICA200 tiled ABGR8888.
 * If flip_y is true, flips rows vertically to match PICA200 bottom-left UV origin. */
bool ac3ds_pica_swizzle_rgba8(const uint8_t *src_rgba,
                              size_t src_len,
                              uint32_t width,
                              uint32_t height,
                              bool flip_y,
                              uint8_t *dst_pica,
                              size_t dst_len);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_PICA_TEX_H */
