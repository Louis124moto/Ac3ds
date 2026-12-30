#include "guest_vfs.h"
#include "installer_plan.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static bool starts_with_ci(const char *s, const char *prefix) {
    while (*prefix != '\0') {
        if (*s == '\0') {
            return false;
        }
        if (tolower((unsigned char)*s) != tolower((unsigned char)*prefix)) {
            return false;
        }
        s++;
        prefix++;
    }
    return true;
}

static size_t normalize_slashes(const char *src, char *dst, size_t dst_size) {
    size_t len = 0;
    bool prev_slash = false;
    for (const char *p = src; *p != '\0'; p++) {
        char ch = (*p == '\\') ? '/' : *p;
        if (ch == '/' && prev_slash) {
            continue;
        }
        if (len + 1 >= dst_size) {
            return 0;
        }
        dst[len++] = ch;
        prev_slash = (ch == '/');
    }
    dst[len] = '\0';
    return len;
}

bool ac3ds_vfs_resolve(const ac3ds_vfs_roots_t *roots,
                       const char *win_path,
                       char *out_path,
                       size_t out_size,
                       ac3ds_vfs_resolved_t *out_info) {
    if (roots == NULL || win_path == NULL || out_path == NULL || out_size == 0) {
        return false;
    }

    char norm[512];
    if (normalize_slashes(win_path, norm, sizeof(norm)) == 0) {
        return false;
    }

    /* Strip optional leading "./" */
    const char *rel = norm;
    while (rel[0] == '.' && rel[1] == '/') {
        rel += 2;
    }

    ac3ds_vfs_target_t target = AC3DS_VFS_DATA;
    bool writable = false;
    const char *base_root = roots->data_root;

    if (starts_with_ci(rel, "c:/ac1data/")) {
        target = AC3DS_VFS_SAVES;
        writable = true;
        base_root = roots->saves_root;
        rel += strlen("c:/ac1data/");
    } else if (starts_with_ci(rel, "c:/ac1cache/")) {
        target = AC3DS_VFS_CACHE;
        writable = true;
        base_root = roots->cache_root;
        rel += strlen("c:/ac1cache/");
    } else if (starts_with_ci(rel, "c:/program files/ubisoft/assassin's creed/")) {
        rel += strlen("c:/program files/ubisoft/assassin's creed/");
    } else if (starts_with_ci(rel, "c:/program files (x86)/ubisoft/assassin's creed/")) {
        rel += strlen("c:/program files (x86)/ubisoft/assassin's creed/");
    } else if (starts_with_ci(rel, "c:/gog games/assassin's creed/")) {
        rel += strlen("c:/gog games/assassin's creed/");
    } else if (isalpha((unsigned char)rel[0]) && rel[1] == ':' && rel[2] == '/') {
        rel += 3;
    } else if (isalpha((unsigned char)rel[0]) && rel[1] == ':') {
        /* Drive-relative path like "C:foo" is ambiguous/unsafe */
        return false;
    }

    if (base_root == NULL || !ac3ds_is_valid_relpath(rel)) {
        return false;
    }

    int wn = snprintf(out_path, out_size, "%s/%s", base_root, rel);
    if (wn < 0 || (size_t)wn >= out_size) {
        out_path[0] = '\0';
        return false;
    }

    if (out_info != NULL) {
        out_info->target = target;
        out_info->writable = writable;
    }
    return true;
}
