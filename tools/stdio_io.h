#ifndef STDIO_IO_H
#define STDIO_IO_H
#include "../core/ac_common.h"
#include <stdio.h>
static int stdio_read(void *ctx, uint64_t off, void *dst, size_t n) {
    return fseeko(ctx, (off_t)off, SEEK_SET) || fread(dst, 1, n, ctx) != n;
}
static int stdio_open(ac_io *io, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f || fseeko(f, 0, SEEK_END)) return -1;
    *io = (ac_io){f, stdio_read, (uint64_t)ftello(f)};
    return 0;
}
#endif
