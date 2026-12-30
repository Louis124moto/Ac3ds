#ifndef AC3DS_DXT_DECODE_H
#define AC3DS_DXT_DECODE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Clean-room DXT1 (BC1) and DXT5 (BC3) software decoders to linear RGBA8888.
 * Needed because the New 3DS PICA200 GPU has no native DXT/BC texture support
 * (see docs/REUSE_ANALYSIS.md §3.3). Zero heap allocation, strict bounds checks. */

/* Decodes a single 8-byte DXT1 block into a 4x4 RGBA8888 array (64 bytes). */
void ac3ds_dxt1_decode_block(const uint8_t block[8], uint8_t out_rgba[64]);

/* Decodes a single 16-byte DXT5 block into a 4x4 RGBA8888 array (64 bytes). */
void ac3ds_dxt5_decode_block(const uint8_t block[16], uint8_t out_rgba[64]);

/* Decodes a full DXT1 texture (width x height) into dst_rgba (width * height * 4 bytes).
 * Width and height must be non-zero multiples of 4. Returns true on success. */
bool ac3ds_dxt1_decode(const uint8_t *src,
                       size_t src_len,
                       uint32_t width,
                       uint32_t height,
                       uint8_t *dst_rgba,
                       size_t dst_len);

/* Decodes a full DXT5 texture (width x height) into dst_rgba (width * height * 4 bytes).
 * Width and height must be non-zero multiples of 4. Returns true on success. */
bool ac3ds_dxt5_decode(const uint8_t *src,
                       size_t src_len,
                       uint32_t width,
                       uint32_t height,
                       uint8_t *dst_rgba,
                       size_t dst_len);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_DXT_DECODE_H */
