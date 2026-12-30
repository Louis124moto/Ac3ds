#include "win32_fs.h"

#include <string.h>

static ac3ds_handle_t make_handle(uint32_t slot_idx, uint32_t generation) {
    return ((generation & 0xFFFFu) << 16) | (slot_idx + 1u);
}

static ac3ds_win32_slot_t *lookup_slot(ac3ds_win32_fs_t *fs, ac3ds_handle_t h) {
    if (fs == NULL || h == AC3DS_WIN32_INVALID_HANDLE) {
        return NULL;
    }
    uint32_t idx_plus1 = h & 0xFFFFu;
    uint32_t gen = (h >> 16) & 0xFFFFu;
    if (idx_plus1 == 0u || idx_plus1 > AC3DS_WIN32_MAX_HANDLES) {
        return NULL;
    }
    ac3ds_win32_slot_t *s = &fs->slots[idx_plus1 - 1u];
    if (!s->in_use || (s->generation & 0xFFFFu) != gen || s->fp == NULL) {
        return NULL;
    }
    return s;
}

void ac3ds_win32_fs_init(ac3ds_win32_fs_t *fs, ac3ds_vfs_roots_t roots) {
    if (fs == NULL) {
        return;
    }
    memset(fs, 0, sizeof(*fs));
    fs->roots = roots;
    for (uint32_t i = 0; i < AC3DS_WIN32_MAX_HANDLES; i++) {
        fs->slots[i].generation = 1u;
    }
}

void ac3ds_win32_fs_shutdown(ac3ds_win32_fs_t *fs) {
    if (fs == NULL) {
        return;
    }
    for (uint32_t i = 0; i < AC3DS_WIN32_MAX_HANDLES; i++) {
        if (fs->slots[i].in_use && fs->slots[i].fp != NULL) {
            fclose(fs->slots[i].fp);
        }
        fs->slots[i].in_use = false;
        fs->slots[i].fp = NULL;
    }
}

ac3ds_handle_t ac3ds_win32_create_file(ac3ds_win32_fs_t *fs,
                                       const char *win_path,
                                       uint32_t desired_access,
                                       uint32_t creation_disposition) {
    if (fs == NULL || win_path == NULL) {
        return AC3DS_WIN32_INVALID_HANDLE;
    }

    char host_path[512];
    ac3ds_vfs_resolved_t info;
    if (!ac3ds_vfs_resolve(&fs->roots, win_path, host_path, sizeof(host_path), &info)) {
        fs->last_error = AC3DS_ERROR_ACCESS_DENIED;
        return AC3DS_WIN32_INVALID_HANDLE;
    }

    bool wants_write = (desired_access & AC3DS_GENERIC_WRITE) != 0u;
    if (wants_write && !info.writable) {
        fs->last_error = AC3DS_ERROR_ACCESS_DENIED;
        return AC3DS_WIN32_INVALID_HANDLE;
    }

    uint32_t slot_idx = AC3DS_WIN32_MAX_HANDLES;
    for (uint32_t i = 0; i < AC3DS_WIN32_MAX_HANDLES; i++) {
        if (!fs->slots[i].in_use) {
            slot_idx = i;
            break;
        }
    }
    if (slot_idx == AC3DS_WIN32_MAX_HANDLES) {
        fs->last_error = AC3DS_ERROR_TOO_MANY_OPEN_FILES;
        return AC3DS_WIN32_INVALID_HANDLE;
    }

    FILE *fp = NULL;
    if (creation_disposition == AC3DS_OPEN_EXISTING) {
        fp = fopen(host_path, wants_write ? "r+b" : "rb");
    } else if (creation_disposition == AC3DS_CREATE_ALWAYS) {
        if (!info.writable) {
            fs->last_error = AC3DS_ERROR_ACCESS_DENIED;
            return AC3DS_WIN32_INVALID_HANDLE;
        }
        fp = fopen(host_path, "w+b");
    } else if (creation_disposition == AC3DS_OPEN_ALWAYS) {
        fp = fopen(host_path, wants_write ? "r+b" : "rb");
        if (fp == NULL && wants_write) {
            fp = fopen(host_path, "w+b");
        }
    } else {
        fs->last_error = AC3DS_ERROR_INVALID_PARAMETER;
        return AC3DS_WIN32_INVALID_HANDLE;
    }

    if (fp == NULL) {
        fs->last_error = AC3DS_ERROR_FILE_NOT_FOUND;
        return AC3DS_WIN32_INVALID_HANDLE;
    }

    ac3ds_win32_slot_t *s = &fs->slots[slot_idx];
    s->in_use = true;
    s->writable = wants_write;
    s->fp = fp;
    s->generation = (s->generation + 1u) & 0xFFFFu;
    if (s->generation == 0u) {
        s->generation = 1u;
    }

    fs->last_error = AC3DS_ERROR_SUCCESS;
    return make_handle(slot_idx, s->generation);
}

bool ac3ds_win32_close_handle(ac3ds_win32_fs_t *fs, ac3ds_handle_t h) {
    ac3ds_win32_slot_t *s = lookup_slot(fs, h);
    if (s == NULL) {
        if (fs != NULL) {
            fs->last_error = AC3DS_ERROR_INVALID_HANDLE;
        }
        return false;
    }
    fclose(s->fp);
    s->fp = NULL;
    s->in_use = false;
    s->writable = false;
    fs->last_error = AC3DS_ERROR_SUCCESS;
    return true;
}

bool ac3ds_win32_read_file(ac3ds_win32_fs_t *fs,
                           ac3ds_handle_t h,
                           void *buf,
                           uint32_t to_read,
                           uint32_t *out_read) {
    ac3ds_win32_slot_t *s = lookup_slot(fs, h);
    if (s == NULL) {
        if (fs != NULL) fs->last_error = AC3DS_ERROR_INVALID_HANDLE;
        return false;
    }
    if (buf == NULL && to_read > 0u) {
        fs->last_error = AC3DS_ERROR_INVALID_PARAMETER;
        return false;
    }
    size_t n = (to_read > 0u) ? fread(buf, 1, to_read, s->fp) : 0u;
    if (out_read != NULL) {
        *out_read = (uint32_t)n;
    }
    if (ferror(s->fp)) {
        clearerr(s->fp);
        fs->last_error = AC3DS_ERROR_INVALID_PARAMETER;
        return false;
    }
    fs->last_error = AC3DS_ERROR_SUCCESS;
    return true;
}

bool ac3ds_win32_read_at(ac3ds_win32_fs_t *fs,
                         ac3ds_handle_t h,
                         uint64_t offset,
                         void *buf,
                         uint32_t to_read,
                         uint32_t *out_read) {
    ac3ds_win32_slot_t *s = lookup_slot(fs, h);
    if (s == NULL) {
        if (fs != NULL) fs->last_error = AC3DS_ERROR_INVALID_HANDLE;
        return false;
    }
    if (buf == NULL && to_read > 0u) {
        fs->last_error = AC3DS_ERROR_INVALID_PARAMETER;
        return false;
    }
    long saved = ftell(s->fp);
    if (saved < 0 || fseek(s->fp, (long)offset, SEEK_SET) != 0) {
        fs->last_error = AC3DS_ERROR_INVALID_PARAMETER;
        return false;
    }
    size_t n = (to_read > 0u) ? fread(buf, 1, to_read, s->fp) : 0u;
    bool io_err = ferror(s->fp) != 0;
    if (io_err) {
        clearerr(s->fp);
    }
    fseek(s->fp, saved, SEEK_SET);
    if (out_read != NULL) {
        *out_read = (uint32_t)n;
    }
    fs->last_error = io_err ? AC3DS_ERROR_INVALID_PARAMETER : AC3DS_ERROR_SUCCESS;
    return !io_err;
}

bool ac3ds_win32_write_file(ac3ds_win32_fs_t *fs,
                            ac3ds_handle_t h,
                            const void *buf,
                            uint32_t to_write,
                            uint32_t *out_written) {
    ac3ds_win32_slot_t *s = lookup_slot(fs, h);
    if (s == NULL) {
        if (fs != NULL) fs->last_error = AC3DS_ERROR_INVALID_HANDLE;
        return false;
    }
    if (!s->writable) {
        fs->last_error = AC3DS_ERROR_ACCESS_DENIED;
        return false;
    }
    if (buf == NULL && to_write > 0u) {
        fs->last_error = AC3DS_ERROR_INVALID_PARAMETER;
        return false;
    }
    size_t n = (to_write > 0u) ? fwrite(buf, 1, to_write, s->fp) : 0u;
    if (out_written != NULL) {
        *out_written = (uint32_t)n;
    }
    if (n != to_write) {
        fs->last_error = AC3DS_ERROR_ACCESS_DENIED;
        return false;
    }
    fs->last_error = AC3DS_ERROR_SUCCESS;
    return true;
}

bool ac3ds_win32_seek(ac3ds_win32_fs_t *fs,
                      ac3ds_handle_t h,
                      int64_t distance,
                      uint32_t move_method,
                      uint64_t *out_new_pos) {
    ac3ds_win32_slot_t *s = lookup_slot(fs, h);
    if (s == NULL) {
        if (fs != NULL) fs->last_error = AC3DS_ERROR_INVALID_HANDLE;
        return false;
    }
    int origin = SEEK_SET;
    if (move_method == AC3DS_FILE_BEGIN) {
        origin = SEEK_SET;
    } else if (move_method == AC3DS_FILE_CURRENT) {
        origin = SEEK_CUR;
    } else if (move_method == AC3DS_FILE_END) {
        origin = SEEK_END;
    } else {
        fs->last_error = AC3DS_ERROR_INVALID_PARAMETER;
        return false;
    }
    if (fseek(s->fp, (long)distance, origin) != 0) {
        fs->last_error = AC3DS_ERROR_INVALID_PARAMETER;
        return false;
    }
    long pos = ftell(s->fp);
    if (pos < 0) {
        fs->last_error = AC3DS_ERROR_INVALID_PARAMETER;
        return false;
    }
    if (out_new_pos != NULL) {
        *out_new_pos = (uint64_t)pos;
    }
    fs->last_error = AC3DS_ERROR_SUCCESS;
    return true;
}

bool ac3ds_win32_get_file_size(ac3ds_win32_fs_t *fs,
                               ac3ds_handle_t h,
                               uint64_t *out_size) {
    ac3ds_win32_slot_t *s = lookup_slot(fs, h);
    if (s == NULL || out_size == NULL) {
        if (fs != NULL) {
            fs->last_error = (s == NULL) ? AC3DS_ERROR_INVALID_HANDLE : AC3DS_ERROR_INVALID_PARAMETER;
        }
        return false;
    }
    long saved = ftell(s->fp);
    if (saved < 0 || fseek(s->fp, 0, SEEK_END) != 0) {
        fs->last_error = AC3DS_ERROR_INVALID_PARAMETER;
        return false;
    }
    long end = ftell(s->fp);
    fseek(s->fp, saved, SEEK_SET);
    if (end < 0) {
        fs->last_error = AC3DS_ERROR_INVALID_PARAMETER;
        return false;
    }
    *out_size = (uint64_t)end;
    fs->last_error = AC3DS_ERROR_SUCCESS;
    return true;
}
