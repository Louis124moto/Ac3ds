/* Portable core shared by the 3DS application, the host tools and the tests. */
#ifndef AC_COMMON_H
#define AC_COMMON_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef enum {
    AC_OK = 0,
    AC_E_IO,          /* read failed or file truncated */
    AC_E_FORMAT,      /* structure does not match the expected format */
    AC_E_CHECKSUM,    /* chunk checksum mismatch */
    AC_E_LZO,         /* corrupt compressed stream */
    AC_E_NOMEM,
    AC_E_UNSUPPORTED  /* valid data this code does not handle */
} ac_err;

const char *ac_strerror(ac_err e);

/* Positional reads with 64-bit offsets (game archives may exceed 2 GiB). */
typedef struct {
    void *ctx;
    int (*read)(void *ctx, uint64_t off, void *dst, size_t n); /* 0 on success */
    uint64_t size;
} ac_io;

static inline uint16_t ac_rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static inline uint32_t ac_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static inline uint64_t ac_rd64(const uint8_t *p) { return ac_rd32(p) | (uint64_t)ac_rd32(p + 4) << 32; }
static inline float ac_rdf(const uint8_t *p) {
    uint32_t u = ac_rd32(p);
    float f;
    memcpy(&f, &u, 4);
    return f;
}

uint32_t ac_crc32(const char *s);                     /* engine class/property name hash */
uint32_t ac_adler32_init0(const uint8_t *d, size_t n); /* container chunk checksum */

/* LZO1X block decompression; succeeds only if exactly dst_len bytes are produced. */
ac_err ac_lzo1x(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_len);
#endif
