#include "fsio.h"
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct { Handle h; FILE *f; } fsio;

static int read_handle(void *ctx, uint64_t off, void *dst, size_t n) {
    fsio *s = ctx;
    if (s->f) return fseek(s->f, (long)off, SEEK_SET) || fread(dst, 1, n, s->f) != n;
    uint8_t *p = dst;
    while (n) {
        u32 got = 0;
        if (R_FAILED(FSFILE_Read(s->h, &got, off, p, (u32)n)) || !got) return 1;
        p += got;
        off += got;
        n -= got;
    }
    return 0;
}

int fsio_open(ac_io *io, const char *path) {
    fsio *s = calloc(1, sizeof *s);
    u64 size = 0;
    if (!s) return -1;
    if (!strncmp(path, "sdmc:", 5)) {
        if (R_FAILED(FSUSER_OpenFileDirectly(&s->h, ARCHIVE_SDMC, fsMakePath(PATH_EMPTY, ""),
                                             fsMakePath(PATH_ASCII, path + 5), FS_OPEN_READ, 0))) {
            free(s);
            return -1;
        }
        if (R_FAILED(FSFILE_GetSize(s->h, &size))) {
            FSFILE_Close(s->h);
            free(s);
            return -1;
        }
    } else {
        s->f = fopen(path, "rb");
        if (!s->f || fseek(s->f, 0, SEEK_END)) {
            if (s->f) fclose(s->f);
            free(s);
            return -1;
        }
        size = (u64)ftell(s->f);
    }
    *io = (ac_io){s, read_handle, size};
    return 0;
}

void fsio_close(ac_io *io) {
    fsio *s = io->ctx;
    if (!s) return;
    if (s->f) fclose(s->f); else FSFILE_Close(s->h);
    free(s);
    io->ctx = NULL;
}
