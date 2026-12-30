#ifndef AC3DS_GUEST_VFS_H
#define AC3DS_GUEST_VFS_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AC3DS_DEFAULT_DATA_ROOT  "sdmc:/3ds/Ac3ds/data"
#define AC3DS_DEFAULT_SAVES_ROOT "sdmc:/3ds/Ac3ds/saves"
#define AC3DS_DEFAULT_CACHE_ROOT "sdmc:/3ds/Ac3ds/cache"

typedef struct ac3ds_vfs_roots {
    const char *data_root;
    const char *saves_root;
    const char *cache_root;
} ac3ds_vfs_roots_t;

typedef enum ac3ds_vfs_target {
    AC3DS_VFS_DATA = 0,
    AC3DS_VFS_SAVES = 1,
    AC3DS_VFS_CACHE = 2
} ac3ds_vfs_target_t;

typedef struct ac3ds_vfs_resolved {
    ac3ds_vfs_target_t target;
    bool writable;
} ac3ds_vfs_resolved_t;

/* Translates a Win32 AC1 path (absolute or relative, '\' or '/') to a 3DS SD path.
 * - `C:\AC1Data\...` -> saves_root/... (writable)
 * - `C:\AC1Cache\...` -> cache_root/... (writable)
 * - `C:\...\Assassin's Creed\...`, `D:\...`, or relative paths -> data_root/... (read-only)
 * Rejects path traversal ('..'), drive escapes, empty paths, and buffer truncation. */
bool ac3ds_vfs_resolve(const ac3ds_vfs_roots_t *roots,
                       const char *win_path,
                       char *out_path,
                       size_t out_size,
                       ac3ds_vfs_resolved_t *out_info);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_GUEST_VFS_H */
