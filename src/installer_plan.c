#include "installer_plan.h"

#include <ctype.h>
#include <stddef.h>
#include <string.h>

static bool add_u64_checked(uint64_t a, uint64_t b, uint64_t *out) {
    if (a > UINT64_MAX - b) {
        return false;
    }
    *out = a + b;
    return true;
}

ac3ds_space_plan_t ac3ds_estimate_space(ac3ds_install_mode_t mode,
                                        uint64_t available_bytes,
                                        uint64_t missing_bytes,
                                        uint64_t max_single_file_bytes,
                                        uint64_t margin_bytes) {
    ac3ds_space_plan_t plan;
    plan.available_bytes = available_bytes;
    plan.required_bytes = 0;
    plan.margin_bytes = margin_bytes;
    plan.overflow = false;
    plan.fits = false;

    if (mode == AC3DS_INSTALL_MOVE) {
        plan.required_bytes = margin_bytes;
        plan.fits = (available_bytes >= plan.required_bytes);
        return plan;
    }

    uint64_t total = 0;
    if (!add_u64_checked(missing_bytes, max_single_file_bytes, &total) ||
        !add_u64_checked(total, margin_bytes, &total)) {
        plan.overflow = true;
        plan.required_bytes = UINT64_MAX;
        plan.fits = false;
        return plan;
    }

    plan.required_bytes = total;
    plan.fits = (available_bytes >= total);
    return plan;
}

bool ac3ds_verify_exe_metadata(uint64_t size_bytes, const char *sha256_hex) {
    if (size_bytes != AC3DS_TARGET_EXE_SIZE || sha256_hex == NULL) {
        return false;
    }

    const char *expected = AC3DS_TARGET_EXE_SHA256;
    size_t i = 0;
    while (expected[i] != '\0' && sha256_hex[i] != '\0') {
        if (tolower((unsigned char)sha256_hex[i]) != expected[i]) {
            return false;
        }
        i++;
    }
    return expected[i] == '\0' && sha256_hex[i] == '\0';
}

bool ac3ds_is_valid_relpath(const char *relpath) {
    if (relpath == NULL || relpath[0] == '\0') {
        return false;
    }
    if (relpath[0] == '/' || relpath[0] == '\\') {
        return false;
    }

    const char *seg_start = relpath;
    for (const char *p = relpath; ; p++) {
        if (*p == '\\') {
            return false;
        }
        if (*p == '/' || *p == '\0') {
            size_t seg_len = (size_t)(p - seg_start);
            if (seg_len == 0) {
                return false;
            }
            if (seg_len == 1 && seg_start[0] == '.') {
                return false;
            }
            if (seg_len == 2 && seg_start[0] == '.' && seg_start[1] == '.') {
                return false;
            }
            if (*p == '\0') {
                break;
            }
            seg_start = p + 1;
        }
    }
    return true;
}
