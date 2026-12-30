#ifndef AC3DS_SHA256_H
#define AC3DS_SHA256_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AC3DS_SHA256_DIGEST_SIZE 32
#define AC3DS_SHA256_HEX_SIZE    65

typedef struct ac3ds_sha256_ctx {
    uint32_t state[8];
    uint64_t bit_count;
    uint8_t buffer[64];
    size_t buffer_len;
} ac3ds_sha256_ctx_t;

void ac3ds_sha256_init(ac3ds_sha256_ctx_t *ctx);
void ac3ds_sha256_update(ac3ds_sha256_ctx_t *ctx, const uint8_t *data, size_t len);
void ac3ds_sha256_final(ac3ds_sha256_ctx_t *ctx, uint8_t digest[AC3DS_SHA256_DIGEST_SIZE]);
void ac3ds_sha256_to_hex(const uint8_t digest[AC3DS_SHA256_DIGEST_SIZE], char hex[AC3DS_SHA256_HEX_SIZE]);

/* Streams a file using a caller-provided buffer (no heap allocation).
 * Returns 0 on success, -1 on I/O or argument error. */
int ac3ds_sha256_file(const char *path,
                      uint8_t *io_buf,
                      size_t io_buf_size,
                      char out_hex[AC3DS_SHA256_HEX_SIZE]);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_SHA256_H */
