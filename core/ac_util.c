/* crc32, adler32 and LZO1X. The LZO1X decoder is a C port of the one in
 * Banned445/AC1-Movement-Rewritten src/assets/forge.rs (MIT, see THIRD_PARTY_NOTICES.md). */
#include "ac_common.h"

const char *ac_strerror(ac_err e) {
    static const char *const s[] = {"ok", "read error / truncated file", "unexpected format",
                                    "checksum mismatch", "corrupt compressed data",
                                    "out of memory", "unsupported data"};
    return (unsigned)e < sizeof s / sizeof *s ? s[e] : "unknown error";
}

uint32_t ac_crc32(const char *s) {
    uint32_t c = 0xFFFFFFFFu;
    for (; *s; s++) {
        c ^= (uint8_t)*s;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}

uint32_t ac_adler32_init0(const uint8_t *d, size_t n) {
    uint32_t a = 0, b = 0;
    while (n) {
        size_t k = n < 5552 ? n : 5552;
        n -= k;
        while (k--) { a += *d++; b += a; }
        a %= 65521;
        b %= 65521;
    }
    return b << 16 | a;
}

ac_err ac_lzo1x(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_len) {
    const uint8_t *ip = src, *const ie = src + src_len;
    uint8_t *op = dst, *const oe = dst + dst_len;
    size_t t, cnt, dist, state = 0;

#define NEED_IN(n) do { if ((size_t)(ie - ip) < (size_t)(n)) return AC_E_LZO; } while (0)
#define NEED_OUT(n) do { if ((size_t)(oe - op) < (size_t)(n)) return AC_E_LZO; } while (0)
#define GET(v) do { NEED_IN(1); (v) = *ip++; } while (0)
#define LITERALS(n) do { NEED_IN(n); NEED_OUT(n); memcpy(op, ip, (n)); op += (n); ip += (n); } while (0)
#define RUN_LEN(v, low, mask) do {                                   \
        (v) = (low);                                                 \
        if (!(v)) {                                                  \
            (v) = (mask);                                            \
            for (;;) {                                               \
                NEED_IN(1);                                          \
                if (*ip) break;                                      \
                (v) += 255; ip++;                                    \
                if ((v) > dst_len) return AC_E_LZO;                  \
            }                                                        \
            (v) += *ip++;                                            \
        }                                                            \
    } while (0)

    GET(t);
    if (t > 17) {
        size_t n = t - 17;
        LITERALS(n);
        state = n >= 4 ? 4 : n;
        GET(t);
    }
    for (;;) {
        size_t lo, hi;
        if (t >= 64) {
            cnt = (t >> 5) + 1;
            GET(hi);
            dist = ((t >> 2) & 7) + (hi << 3) + 1;
        } else if (t >= 32) {
            RUN_LEN(cnt, t & 31, 31);
            cnt += 2;
            GET(lo);
            GET(hi);
            dist = ((hi << 8 | lo) >> 2) + 1;
            t = lo;
        } else if (t >= 16) {
            size_t high = (t & 8) << 11;
            RUN_LEN(cnt, t & 7, 7);
            cnt += 2;
            GET(lo);
            GET(hi);
            dist = high + ((hi << 8 | lo) >> 2);
            if (!dist) break; /* end of stream */
            dist += 16384;
            t = lo;
        } else if (state == 0) {
            size_t n;
            RUN_LEN(n, t, 15);
            n += 3;
            LITERALS(n);
            state = 4;
            GET(t);
            continue;
        } else {
            GET(hi);
            cnt = state < 4 ? 2 : 3;
            dist = (t >> 2) + (hi << 2) + (state < 4 ? 1 : 2049);
        }
        if (dist > (size_t)(op - dst)) return AC_E_LZO;
        NEED_OUT(cnt);
        {
            const uint8_t *m = op - dist;
            if (dist >= cnt) {
                memcpy(op, m, cnt);
                op += cnt;
            } else {
                while (cnt--) *op++ = *m++;
            }
        }
        state = t & 3;
        LITERALS(state);
        GET(t);
    }
    return op == oe ? AC_OK : AC_E_LZO;
#undef NEED_IN
#undef NEED_OUT
#undef GET
#undef LITERALS
#undef RUN_LEN
}
