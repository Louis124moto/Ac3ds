#include "forge_v25.h"

#include <string.h>

static const uint8_t FORGE_MAGIC[9] = {'s', 'c', 'i', 'm', 'i', 't', 'a', 'r', '\0'};

#define FORGE_HEADER_SIZE     0x1Du
#define FORGE_FDH_SIZE        0x28u
#define FORGE_BLOCK_HDR_SIZE  0x30u
#define FORGE_INDEX_REC_SIZE  16u
#define FORGE_NAME_REC_SIZE   0xBCu
#define FORGE_NAME_OFFSET     0x2Cu
#define FORGE_NAME_FIELD_LEN  0x80u
#define FORGE_MAX_BLOCKS      256u
#define FORGE_MAX_BLOCK_COUNT 262144u

static uint32_t rd_u32_le(const uint8_t *b) {
    return (uint32_t)b[0] |
           ((uint32_t)b[1] << 8) |
           ((uint32_t)b[2] << 16) |
           ((uint32_t)b[3] << 24);
}

static uint64_t rd_u64_le(const uint8_t *b) {
    uint64_t v = 0;
    for (size_t i = 0; i < 8; i++) {
        v |= ((uint64_t)b[i]) << (i * 8u);
    }
    return v;
}

static bool read_at(FILE *fp, uint64_t offset, uint64_t file_size, uint8_t *out, size_t len) {
    if (offset > file_size || (uint64_t)len > (file_size - offset)) {
        return false;
    }
    if (fseek(fp, (long)offset, SEEK_SET) != 0) {
        return false;
    }
    return fread(out, 1, len, fp) == len;
}

ac3ds_forge_status_t ac3ds_forge_v25_iterate(FILE *fp,
                                             ac3ds_forge_entry_cb cb,
                                             void *user_ctx,
                                             uint32_t *out_count) {
    if (fp == NULL) {
        return AC3DS_FORGE_ERR_ARG;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        return AC3DS_FORGE_ERR_IO;
    }
    long raw_size = ftell(fp);
    if (raw_size < 0) {
        return AC3DS_FORGE_ERR_IO;
    }
    uint64_t file_size = (uint64_t)raw_size;

    uint8_t hdr[FORGE_HEADER_SIZE];
    if (!read_at(fp, 0, file_size, hdr, sizeof(hdr))) {
        return AC3DS_FORGE_ERR_CORRUPT;
    }
    if (memcmp(hdr, FORGE_MAGIC, sizeof(FORGE_MAGIC)) != 0) {
        return AC3DS_FORGE_ERR_MAGIC;
    }
    uint32_t version = rd_u32_le(hdr + 9);
    if (version != AC3DS_FORGE_V25_VERSION) {
        return AC3DS_FORGE_ERR_VERSION;
    }

    uint64_t fdh_off = rd_u64_le(hdr + 0x0D);
    uint8_t fdh[FORGE_FDH_SIZE];
    if (!read_at(fp, fdh_off, file_size, fdh, sizeof(fdh))) {
        return AC3DS_FORGE_ERR_CORRUPT;
    }

    uint64_t block_off = rd_u64_le(fdh + 0x20);
    uint32_t visited = 0;
    uint32_t blocks_seen = 0;

    while (block_off != 0 && block_off != UINT64_MAX) {
        if (++blocks_seen > FORGE_MAX_BLOCKS) {
            return AC3DS_FORGE_ERR_CORRUPT;
        }

        uint8_t blk[FORGE_BLOCK_HDR_SIZE];
        if (!read_at(fp, block_off, file_size, blk, sizeof(blk))) {
            return AC3DS_FORGE_ERR_CORRUPT;
        }

        int32_t signed_count = (int32_t)rd_u32_le(blk + 0x00);
        uint64_t index_off = rd_u64_le(blk + 0x08);
        uint64_t next_off = rd_u64_le(blk + 0x10);
        uint64_t names_off = rd_u64_le(blk + 0x20);

        if (signed_count > 0) {
            uint32_t count = (uint32_t)signed_count;
            if (count > FORGE_MAX_BLOCK_COUNT) {
                return AC3DS_FORGE_ERR_CORRUPT;
            }
            for (uint32_t i = 0; i < count; i++) {
                uint8_t idx_rec[FORGE_INDEX_REC_SIZE];
                uint8_t name_rec[FORGE_NAME_REC_SIZE];
                uint64_t ir_off = index_off + ((uint64_t)i * FORGE_INDEX_REC_SIZE);
                uint64_t nr_off = names_off + ((uint64_t)i * FORGE_NAME_REC_SIZE);

                if (!read_at(fp, ir_off, file_size, idx_rec, sizeof(idx_rec)) ||
                    !read_at(fp, nr_off, file_size, name_rec, sizeof(name_rec))) {
                    return AC3DS_FORGE_ERR_CORRUPT;
                }

                ac3ds_forge_entry_t e;
                memset(&e, 0, sizeof(e));
                e.index = visited;
                e.offset = rd_u64_le(idx_rec + 0);
                e.file_id = rd_u32_le(idx_rec + 8);
                e.size = rd_u32_le(idx_rec + 12);

                const uint8_t *raw_name = name_rec + FORGE_NAME_OFFSET;
                size_t nlen = 0;
                while (nlen < FORGE_NAME_FIELD_LEN && raw_name[nlen] != '\0') {
                    e.name[nlen] = (char)raw_name[nlen];
                    nlen++;
                }
                e.name[nlen] = '\0';

                visited++;
                if (cb != NULL && !cb(&e, user_ctx)) {
                    if (out_count != NULL) {
                        *out_count = visited;
                    }
                    return AC3DS_FORGE_OK;
                }
            }
        }

        block_off = next_off;
    }

    if (out_count != NULL) {
        *out_count = visited;
    }
    return AC3DS_FORGE_OK;
}
