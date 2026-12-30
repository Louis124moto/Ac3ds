#include "lzo1x.h"

#include <stdbool.h>

/* Clean-room bounds-checked LZO1X stream decoder.
 * Reference format specification: standard LZO1X bitstream format (M1/M2/M3/M4 opcodes). */

static ac3ds_lzo_status_t copy_match(uint8_t *dst,
                                     size_t dst_cap,
                                     size_t *op,
                                     size_t dist,
                                     size_t match_len) {
    if (dist == 0 || dist > *op) {
        return AC3DS_LZO_ERR_LOOKBEHIND;
    }
    if (match_len > dst_cap - *op) {
        return AC3DS_LZO_ERR_OUTPUT_OVERRUN;
    }
    size_t pos = *op;
    size_t ref = pos - dist;
    for (size_t i = 0; i < match_len; i++) {
        dst[pos + i] = dst[ref + i];
    }
    *op = pos + match_len;
    return AC3DS_LZO_OK;
}

static ac3ds_lzo_status_t read_ext_len(const uint8_t *src,
                                       size_t src_len,
                                       size_t *ip,
                                       size_t base,
                                       size_t *out_len) {
    size_t t = base;
    while (*ip < src_len && src[*ip] == 0u) {
        t += 255u;
        (*ip)++;
        if (t > src_len * 256u + 4096u) {
            return AC3DS_LZO_ERR_CORRUPT;
        }
    }
    if (*ip >= src_len) {
        return AC3DS_LZO_ERR_INPUT_OVERRUN;
    }
    *out_len = t + src[(*ip)++];
    return AC3DS_LZO_OK;
}

ac3ds_lzo_status_t ac3ds_lzo1x_decompress(const uint8_t *src,
                                          size_t src_len,
                                          uint8_t *dst,
                                          size_t dst_cap,
                                          size_t *out_len) {
    if (src == NULL || dst == NULL || out_len == NULL || src_len == 0) {
        return AC3DS_LZO_ERR_ARG;
    }

    size_t ip = 0;
    size_t op = 0;
    size_t t = 0;
    bool skip_first_lit = false;

    t = src[ip];
    if (t > 17u) {
        ip++;
        t -= 17u;
        if (t > dst_cap - op) {
            return AC3DS_LZO_ERR_OUTPUT_OVERRUN;
        }
        if (t > src_len - ip) {
            return AC3DS_LZO_ERR_INPUT_OVERRUN;
        }
        for (size_t i = 0; i < t; i++) {
            dst[op++] = src[ip++];
        }
        if (t < 4u) {
            skip_first_lit = true;
        }
    }

    for (;;) {
        if (!skip_first_lit) {
            if (ip >= src_len) {
                return AC3DS_LZO_ERR_INPUT_OVERRUN;
            }
            t = src[ip++];
            if (t < 16u) {
                size_t lit_len = 0;
                if (t == 0u) {
                    ac3ds_lzo_status_t st = read_ext_len(src, src_len, &ip, 15u, &lit_len);
                    if (st != AC3DS_LZO_OK) {
                        return st;
                    }
                } else {
                    lit_len = t;
                }
                lit_len += 3u;
                if (lit_len > dst_cap - op) {
                    return AC3DS_LZO_ERR_OUTPUT_OVERRUN;
                }
                if (lit_len > src_len - ip) {
                    return AC3DS_LZO_ERR_INPUT_OVERRUN;
                }
                for (size_t i = 0; i < lit_len; i++) {
                    dst[op++] = src[ip++];
                }
                if (ip >= src_len) {
                    return AC3DS_LZO_ERR_INPUT_OVERRUN;
                }
                t = src[ip++];
                if (t < 16u) {
                    if (ip >= src_len) {
                        return AC3DS_LZO_ERR_INPUT_OVERRUN;
                    }
                    size_t dist = 1u + 0x0800u + (t >> 2) + ((size_t)src[ip++] << 2);
                    ac3ds_lzo_status_t st = copy_match(dst, dst_cap, &op, dist, 3u);
                    if (st != AC3DS_LZO_OK) {
                        return st;
                    }
                    size_t trail = t & 3u;
                    if (trail != 0u) {
                        if (trail > dst_cap - op) {
                            return AC3DS_LZO_ERR_OUTPUT_OVERRUN;
                        }
                        if (trail > src_len - ip) {
                            return AC3DS_LZO_ERR_INPUT_OVERRUN;
                        }
                        for (size_t i = 0; i < trail; i++) {
                            dst[op++] = src[ip++];
                        }
                    } else {
                        continue;
                    }
                    skip_first_lit = true;
                    continue;
                }
            }
        } else {
            skip_first_lit = false;
            if (ip >= src_len) {
                return AC3DS_LZO_ERR_INPUT_OVERRUN;
            }
            t = src[ip++];
        }

        for (;;) {
            size_t match_len = 0;
            size_t dist = 0;

            if (t >= 64u) {
                /* M2 match */
                if (ip >= src_len) {
                    return AC3DS_LZO_ERR_INPUT_OVERRUN;
                }
                dist = 1u + ((t >> 2) & 7u) + ((size_t)src[ip++] << 3);
                match_len = (t >> 5) + 1u;
            } else if (t >= 32u) {
                /* M3 match */
                size_t len_part = t & 31u;
                if (len_part == 0u) {
                    ac3ds_lzo_status_t st = read_ext_len(src, src_len, &ip, 31u, &len_part);
                    if (st != AC3DS_LZO_OK) {
                        return st;
                    }
                }
                match_len = len_part + 2u;
                if (src_len - ip < 2u) {
                    return AC3DS_LZO_ERR_INPUT_OVERRUN;
                }
                uint8_t b0 = src[ip++];
                uint8_t b1 = src[ip++];
                t = b0;
                dist = 1u + ((size_t)b0 >> 2) + ((size_t)b1 << 6);
            } else if (t >= 16u) {
                /* M4 match or end-of-stream marker */
                size_t hi = (t & 8u) << 11;
                size_t len_part = t & 7u;
                if (len_part == 0u) {
                    ac3ds_lzo_status_t st = read_ext_len(src, src_len, &ip, 7u, &len_part);
                    if (st != AC3DS_LZO_OK) {
                        return st;
                    }
                }
                match_len = len_part + 2u;
                if (src_len - ip < 2u) {
                    return AC3DS_LZO_ERR_INPUT_OVERRUN;
                }
                uint8_t b0 = src[ip++];
                uint8_t b1 = src[ip++];
                t = b0;
                size_t lo = ((size_t)b0 >> 2) + ((size_t)b1 << 6);
                if (hi == 0u && lo == 0u) {
                    /* End-of-stream marker: 0x11 0x00 0x00 */
                    if (match_len != 3u) {
                        return AC3DS_LZO_ERR_CORRUPT;
                    }
                    *out_len = op;
                    return AC3DS_LZO_OK;
                }
                dist = 0x4000u + hi + lo;
            } else {
                /* M1 match */
                if (ip >= src_len) {
                    return AC3DS_LZO_ERR_INPUT_OVERRUN;
                }
                dist = 1u + (t >> 2) + ((size_t)src[ip++] << 2);
                match_len = 2u;
            }

            ac3ds_lzo_status_t st = copy_match(dst, dst_cap, &op, dist, match_len);
            if (st != AC3DS_LZO_OK) {
                return st;
            }

            size_t trail = t & 3u;
            if (trail == 0u) {
                break;
            }
            if (trail > dst_cap - op) {
                return AC3DS_LZO_ERR_OUTPUT_OVERRUN;
            }
            if (trail > src_len - ip) {
                return AC3DS_LZO_ERR_INPUT_OVERRUN;
            }
            for (size_t i = 0; i < trail; i++) {
                dst[op++] = src[ip++];
            }
            if (ip >= src_len) {
                return AC3DS_LZO_ERR_INPUT_OVERRUN;
            }
            t = src[ip++];
        }
    }
}
