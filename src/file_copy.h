#ifndef AC3DS_FILE_COPY_H
#define AC3DS_FILE_COPY_H

#include "sha256.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ac3ds_copy_status {
    AC3DS_COPY_OK = 0,
    AC3DS_COPY_ERR_ARG = -1,
    AC3DS_COPY_ERR_IO = -2,
    AC3DS_COPY_ERR_HASH_MISMATCH = -3,
    AC3DS_COPY_ERR_CANCELLED = -4
} ac3ds_copy_status_t;

/* Called after each chunk is written. Return false to cancel cleanly. */
typedef bool (*ac3ds_copy_progress_fn)(uint64_t bytes_done, void *user_ctx);

typedef struct ac3ds_copy_result {
    ac3ds_copy_status_t status;
    uint64_t bytes_written;
    char sha256_hex[AC3DS_SHA256_HEX_SIZE];
} ac3ds_copy_result_t;

/* Copies `src_path` to `dst_path` using `staging_path` and a caller-supplied buffer.
 * Computes streaming SHA-256 during copy. If `expected_sha256` is non-NULL and non-empty,
 * verifies the hash (case-insensitive) BEFORE renaming `staging_path` -> `dst_path`.
 * On hash mismatch, cancel, or I/O error, removes `staging_path` and leaves `dst_path` untouched. */
ac3ds_copy_result_t ac3ds_copy_and_verify_file(const char *src_path,
                                               const char *staging_path,
                                               const char *dst_path,
                                               const char *expected_sha256,
                                               uint8_t *io_buf,
                                               size_t io_buf_size,
                                               ac3ds_copy_progress_fn progress,
                                               void *user_ctx);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_FILE_COPY_H */
