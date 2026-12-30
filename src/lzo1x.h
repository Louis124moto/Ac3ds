#ifndef AC3DS_LZO1X_H
#define AC3DS_LZO1X_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ac3ds_lzo_status {
    AC3DS_LZO_OK = 0,
    AC3DS_LZO_ERR_ARG = -1,
    AC3DS_LZO_ERR_INPUT_OVERRUN = -2,
    AC3DS_LZO_ERR_OUTPUT_OVERRUN = -3,
    AC3DS_LZO_ERR_LOOKBEHIND = -4,
    AC3DS_LZO_ERR_CORRUPT = -5
} ac3ds_lzo_status_t;

/* Clean-room, strictly bounds-checked LZO1X-1 decompressor (zero heap allocation).
 * Never reads beyond src + src_len or writes beyond dst + dst_cap.
 * On success writes decoded byte count to *out_len and returns AC3DS_LZO_OK. */
ac3ds_lzo_status_t ac3ds_lzo1x_decompress(const uint8_t *src,
                                          size_t src_len,
                                          uint8_t *dst,
                                          size_t dst_cap,
                                          size_t *out_len);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_LZO1X_H */
