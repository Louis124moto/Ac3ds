#include "pe32_parser.h"

#include <string.h>

#define IMAGE_SCN_MEM_EXECUTE 0x20000000u
#define IMAGE_SCN_MEM_READ    0x40000000u
#define IMAGE_SCN_MEM_WRITE   0x80000000u

static uint16_t rd_u16_le(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint32_t chars_to_perms(uint32_t ch) {
    uint32_t perms = 0;
    if (ch & IMAGE_SCN_MEM_READ) {
        perms |= AC3DS_MEM_READ;
    }
    if (ch & IMAGE_SCN_MEM_WRITE) {
        perms |= AC3DS_MEM_WRITE;
    }
    if (ch & IMAGE_SCN_MEM_EXECUTE) {
        perms |= AC3DS_MEM_EXEC;
    }
    return perms;
}

ac3ds_pe32_status_t ac3ds_pe32_parse(const uint8_t *buf,
                                     size_t buf_size,
                                     ac3ds_pe32_info_t *out) {
    if (buf == NULL || out == NULL) {
        return AC3DS_PE32_ERR_ARG;
    }
    memset(out, 0, sizeof(*out));

    if (buf_size < 0x40u) {
        return AC3DS_PE32_ERR_TRUNCATED;
    }
    if (buf[0] != 'M' || buf[1] != 'Z') {
        return AC3DS_PE32_ERR_MAGIC;
    }

    uint32_t pe_off = rd_u32_le(buf + 0x3Cu);
    if ((uint64_t)pe_off + 24ULL > (uint64_t)buf_size) {
        return AC3DS_PE32_ERR_TRUNCATED;
    }
    const uint8_t *pe = buf + pe_off;
    if (pe[0] != 'P' || pe[1] != 'E' || pe[2] != 0 || pe[3] != 0) {
        return AC3DS_PE32_ERR_MAGIC;
    }

    const uint8_t *coff = pe + 4;
    uint16_t machine = rd_u16_le(coff + 0);
    if (machine != AC3DS_PE32_MACHINE_I386) {
        return AC3DS_PE32_ERR_MACHINE;
    }

    uint16_t num_sections = rd_u16_le(coff + 2);
    uint16_t opt_size = rd_u16_le(coff + 16);
    if (opt_size < 96u) {
        return AC3DS_PE32_ERR_OPTIONAL;
    }
    if ((uint64_t)pe_off + 24ULL + (uint64_t)opt_size > (uint64_t)buf_size) {
        return AC3DS_PE32_ERR_TRUNCATED;
    }

    const uint8_t *opt = coff + 20;
    uint16_t opt_magic = rd_u16_le(opt + 0);
    if (opt_magic != 0x010Bu) { /* PE32 */
        return AC3DS_PE32_ERR_OPTIONAL;
    }

    out->entry_rva = rd_u32_le(opt + 16);
    out->image_base = rd_u32_le(opt + 28);
    out->size_of_image = rd_u32_le(opt + 56);
    out->size_of_headers = rd_u32_le(opt + 60);

    if (num_sections == 0 || num_sections > AC3DS_PE32_MAX_SECTIONS) {
        return AC3DS_PE32_ERR_SECTIONS;
    }

    uint64_t sec_table_off = (uint64_t)pe_off + 24ULL + (uint64_t)opt_size;
    if (sec_table_off + ((uint64_t)num_sections * 40ULL) > (uint64_t)buf_size) {
        return AC3DS_PE32_ERR_TRUNCATED;
    }

    out->num_sections = num_sections;
    for (uint32_t i = 0; i < num_sections; i++) {
        const uint8_t *sh = buf + sec_table_off + ((uint64_t)i * 40ULL);
        ac3ds_pe32_section_t *s = &out->sections[i];
        memcpy(s->name, sh, 8);
        s->name[8] = '\0';
        s->virtual_size = rd_u32_le(sh + 8);
        s->virtual_address = rd_u32_le(sh + 12);
        s->raw_size = rd_u32_le(sh + 16);
        s->raw_offset = rd_u32_le(sh + 20);
        s->characteristics = rd_u32_le(sh + 36);
        s->guest_perms = chars_to_perms(s->characteristics);
    }

    return AC3DS_PE32_OK;
}

bool ac3ds_pe32_load_section(const uint8_t *pe_buf,
                             size_t pe_size,
                             const ac3ds_pe32_info_t *info,
                             uint32_t section_index,
                             ac3ds_guest_mem_t *guest_mem) {
    if (pe_buf == NULL || info == NULL || guest_mem == NULL ||
        section_index >= info->num_sections) {
        return false;
    }

    const ac3ds_pe32_section_t *s = &info->sections[section_index];
    uint64_t guest_va = (uint64_t)info->image_base + (uint64_t)s->virtual_address;
    if (guest_va > 0xFFFFFFFFULL) {
        return false;
    }

    uint32_t span = (s->virtual_size > s->raw_size) ? s->virtual_size : s->raw_size;
    if (span == 0) {
        return true;
    }

    /* Require write permission during loader staging via translate with READ|WRITE
     * (note: caller maps backing buffer as RW during load, or uses separate loader map). */
    uint8_t *dst = ac3ds_guest_mem_translate(guest_mem, (uint32_t)guest_va, span, AC3DS_MEM_WRITE);
    if (dst == NULL) {
        return false;
    }

    if (s->raw_size > 0) {
        if ((uint64_t)s->raw_offset + (uint64_t)s->raw_size > (uint64_t)pe_size) {
            return false;
        }
        memcpy(dst, pe_buf + s->raw_offset, s->raw_size);
    }
    if (span > s->raw_size) {
        memset(dst + s->raw_size, 0, span - s->raw_size);
    }
    return true;
}
