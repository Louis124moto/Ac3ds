#ifndef AC3DS_FORGE_V25_H
#define AC3DS_FORGE_V25_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Clean-room read-only AC1 `.forge` v25 archive header/index reader.
 * Format facts documented in docs/REUSE_ANALYSIS.md and MIT reference
 * Banned445/AC1-Movement-Rewritten (no copyrighted data embedded). */

#define AC3DS_FORGE_V25_VERSION          25u
#define AC3DS_FORGE_V25_COMPRESSED_MAGIC 0x1004FA9957FBAA33ULL
#define AC3DS_FORGE_V25_MAX_NAME         128

typedef enum ac3ds_forge_status {
    AC3DS_FORGE_OK = 0,
    AC3DS_FORGE_ERR_ARG = -1,
    AC3DS_FORGE_ERR_IO = -2,
    AC3DS_FORGE_ERR_MAGIC = -3,
    AC3DS_FORGE_ERR_VERSION = -4,
    AC3DS_FORGE_ERR_CORRUPT = -5
} ac3ds_forge_status_t;

typedef struct ac3ds_forge_entry {
    uint32_t index;
    uint64_t offset;
    uint32_t file_id;
    uint32_t size;
    char name[AC3DS_FORGE_V25_MAX_NAME + 1];
} ac3ds_forge_entry_t;

/* Called once per parsed entry. Return false to stop iteration early. */
typedef bool (*ac3ds_forge_entry_cb)(const ac3ds_forge_entry_t *entry, void *user_ctx);

/* Validates the `.forge` v25 header and streams every index entry to `cb`.
 * Bounded memory: reads one entry pair at a time (no giant table allocations).
 * `out_count` (optional) receives the number of entries visited. */
ac3ds_forge_status_t ac3ds_forge_v25_iterate(FILE *fp,
                                             ac3ds_forge_entry_cb cb,
                                             void *user_ctx,
                                             uint32_t *out_count);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_FORGE_V25_H */
