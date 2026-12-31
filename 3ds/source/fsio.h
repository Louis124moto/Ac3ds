#ifndef FSIO_H
#define FSIO_H
#include "ac_common.h"
/* ac_io on the SD card or RomFS. FS service reads take 64-bit offsets, stdio on 3DS does not. */
int fsio_open(ac_io *io, const char *path); /* "sdmc:/..." or "romfs:/..." */
void fsio_close(ac_io *io);
#endif
