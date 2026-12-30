#ifndef AC3DS_WIN32_FS_H
#define AC3DS_WIN32_FS_H

#include "guest_vfs.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AC3DS_WIN32_MAX_HANDLES     32
#define AC3DS_WIN32_INVALID_HANDLE  0u

/* Win32 access flags (subset used by AC1 file streaming & saves). */
#define AC3DS_GENERIC_READ          0x80000000u
#define AC3DS_GENERIC_WRITE         0x40000000u

/* Win32 creation disposition values. */
#define AC3DS_CREATE_ALWAYS         2u
#define AC3DS_OPEN_EXISTING         3u
#define AC3DS_OPEN_ALWAYS           4u

/* Win32 seek origins. */
#define AC3DS_FILE_BEGIN            0u
#define AC3DS_FILE_CURRENT          1u
#define AC3DS_FILE_END              2u

/* Win32 error codes. */
#define AC3DS_ERROR_SUCCESS             0u
#define AC3DS_ERROR_FILE_NOT_FOUND      2u
#define AC3DS_ERROR_ACCESS_DENIED       5u
#define AC3DS_ERROR_INVALID_HANDLE      6u
#define AC3DS_ERROR_INVALID_PARAMETER   87u
#define AC3DS_ERROR_TOO_MANY_OPEN_FILES 4u

typedef uint32_t ac3ds_handle_t;

typedef struct ac3ds_win32_slot {
    bool in_use;
    bool writable;
    FILE *fp;
    uint32_t generation;
} ac3ds_win32_slot_t;

typedef struct ac3ds_win32_fs {
    ac3ds_vfs_roots_t roots;
    ac3ds_win32_slot_t slots[AC3DS_WIN32_MAX_HANDLES];
    uint32_t last_error;
} ac3ds_win32_fs_t;

void ac3ds_win32_fs_init(ac3ds_win32_fs_t *fs, ac3ds_vfs_roots_t roots);
void ac3ds_win32_fs_shutdown(ac3ds_win32_fs_t *fs);

ac3ds_handle_t ac3ds_win32_create_file(ac3ds_win32_fs_t *fs,
                                       const char *win_path,
                                       uint32_t desired_access,
                                       uint32_t creation_disposition);

bool ac3ds_win32_close_handle(ac3ds_win32_fs_t *fs, ac3ds_handle_t h);

bool ac3ds_win32_read_file(ac3ds_win32_fs_t *fs,
                           ac3ds_handle_t h,
                           void *buf,
                           uint32_t to_read,
                           uint32_t *out_read);

/* Synchronous overlapped-offset read (used by Gear::AsynchDevice `.forge` streaming).
 * Preserves the handle's current sequential file position. */
bool ac3ds_win32_read_at(ac3ds_win32_fs_t *fs,
                         ac3ds_handle_t h,
                         uint64_t offset,
                         void *buf,
                         uint32_t to_read,
                         uint32_t *out_read);

bool ac3ds_win32_write_file(ac3ds_win32_fs_t *fs,
                            ac3ds_handle_t h,
                            const void *buf,
                            uint32_t to_write,
                            uint32_t *out_written);

bool ac3ds_win32_seek(ac3ds_win32_fs_t *fs,
                      ac3ds_handle_t h,
                      int64_t distance,
                      uint32_t move_method,
                      uint64_t *out_new_pos);

bool ac3ds_win32_get_file_size(ac3ds_win32_fs_t *fs,
                               ac3ds_handle_t h,
                               uint64_t *out_size);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_WIN32_FS_H */
