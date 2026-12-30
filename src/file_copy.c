#include "file_copy.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static bool hex_equal_ci(const char *a, const char *b) {
    size_t i = 0;
    while (a[i] != '\0' && b[i] != '\0') {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) {
            return false;
        }
        i++;
    }
    return a[i] == '\0' && b[i] == '\0';
}

ac3ds_copy_result_t ac3ds_copy_and_verify_file(const char *src_path,
                                               const char *staging_path,
                                               const char *dst_path,
                                               const char *expected_sha256,
                                               uint8_t *io_buf,
                                               size_t io_buf_size,
                                               ac3ds_copy_progress_fn progress,
                                               void *user_ctx) {
    ac3ds_copy_result_t res;
    memset(&res, 0, sizeof(res));
    res.status = AC3DS_COPY_ERR_ARG;

    if (src_path == NULL || staging_path == NULL || dst_path == NULL ||
        io_buf == NULL || io_buf_size == 0) {
        return res;
    }

    FILE *src = fopen(src_path, "rb");
    if (src == NULL) {
        res.status = AC3DS_COPY_ERR_IO;
        return res;
    }

    FILE *dst = fopen(staging_path, "wb");
    if (dst == NULL) {
        fclose(src);
        res.status = AC3DS_COPY_ERR_IO;
        return res;
    }

    ac3ds_sha256_ctx_t ctx;
    ac3ds_sha256_init(&ctx);

    for (;;) {
        size_t n = fread(io_buf, 1, io_buf_size, src);
        if (n > 0) {
            if (fwrite(io_buf, 1, n, dst) != n) {
                fclose(src);
                fclose(dst);
                remove(staging_path);
                res.status = AC3DS_COPY_ERR_IO;
                return res;
            }
            ac3ds_sha256_update(&ctx, io_buf, n);
            res.bytes_written += (uint64_t)n;
            if (progress != NULL && !progress(res.bytes_written, user_ctx)) {
                fclose(src);
                fclose(dst);
                remove(staging_path);
                res.status = AC3DS_COPY_ERR_CANCELLED;
                return res;
            }
        }
        if (n < io_buf_size) {
            if (ferror(src)) {
                fclose(src);
                fclose(dst);
                remove(staging_path);
                res.status = AC3DS_COPY_ERR_IO;
                return res;
            }
            break;
        }
    }

    fclose(src);
    if (fflush(dst) != 0 || ferror(dst) || fclose(dst) != 0) {
        remove(staging_path);
        res.status = AC3DS_COPY_ERR_IO;
        return res;
    }

    uint8_t digest[AC3DS_SHA256_DIGEST_SIZE];
    ac3ds_sha256_final(&ctx, digest);
    ac3ds_sha256_to_hex(digest, res.sha256_hex);

    if (expected_sha256 != NULL && expected_sha256[0] != '\0' &&
        !hex_equal_ci(res.sha256_hex, expected_sha256)) {
        remove(staging_path);
        res.status = AC3DS_COPY_ERR_HASH_MISMATCH;
        return res;
    }

    remove(dst_path);
    if (rename(staging_path, dst_path) != 0) {
        remove(staging_path);
        res.status = AC3DS_COPY_ERR_IO;
        return res;
    }

    res.status = AC3DS_COPY_OK;
    return res;
}
