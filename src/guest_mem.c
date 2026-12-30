#include "guest_mem.h"

#include <string.h>

void ac3ds_guest_mem_init(ac3ds_guest_mem_t *mem, uint64_t budget_bytes) {
    if (mem == NULL) {
        return;
    }
    memset(mem, 0, sizeof(*mem));
    mem->budget_bytes = budget_bytes;
}

static bool ranges_overlap(uint64_t a_start, uint64_t a_end, uint64_t b_start, uint64_t b_end) {
    return (a_start < b_end) && (b_start < a_end);
}

int ac3ds_guest_mem_map(ac3ds_guest_mem_t *mem,
                        const char *name,
                        uint32_t guest_base,
                        uint32_t size,
                        uint32_t perms,
                        uint8_t *host_ptr) {
    if (mem == NULL || host_ptr == NULL || size == 0) {
        return -1;
    }
    if (mem->region_count >= AC3DS_MAX_GUEST_REGIONS) {
        return -1;
    }

    uint64_t start = (uint64_t)guest_base;
    uint64_t end = start + (uint64_t)size;
    if (end > 0x100000000ULL) {
        return -1;
    }

    if (mem->used_bytes > mem->budget_bytes ||
        (uint64_t)size > (mem->budget_bytes - mem->used_bytes)) {
        return -1;
    }

    for (size_t i = 0; i < mem->region_count; i++) {
        uint64_t r_start = (uint64_t)mem->regions[i].guest_base;
        uint64_t r_end = r_start + (uint64_t)mem->regions[i].size;
        if (ranges_overlap(start, end, r_start, r_end)) {
            return -1;
        }
    }

    ac3ds_guest_region_t *r = &mem->regions[mem->region_count++];
    r->name = (name != NULL) ? name : "unnamed";
    r->guest_base = guest_base;
    r->size = size;
    r->perms = perms;
    r->host_ptr = host_ptr;

    mem->used_bytes += (uint64_t)size;
    if (mem->used_bytes > mem->peak_bytes) {
        mem->peak_bytes = mem->used_bytes;
    }
    return 0;
}

uint8_t *ac3ds_guest_mem_translate(const ac3ds_guest_mem_t *mem,
                                   uint32_t guest_addr,
                                   uint32_t len,
                                   uint32_t req_perms) {
    if (mem == NULL) {
        return NULL;
    }

    uint64_t start = (uint64_t)guest_addr;
    uint64_t end = start + (uint64_t)len;
    if (end > 0x100000000ULL) {
        return NULL;
    }

    for (size_t i = 0; i < mem->region_count; i++) {
        const ac3ds_guest_region_t *r = &mem->regions[i];
        uint64_t r_start = (uint64_t)r->guest_base;
        uint64_t r_end = r_start + (uint64_t)r->size;
        if (start >= r_start && end <= r_end) {
            if ((r->perms & req_perms) != req_perms) {
                return NULL;
            }
            return r->host_ptr + (size_t)(start - r_start);
        }
    }
    return NULL;
}

bool ac3ds_guest_mem_read8(const ac3ds_guest_mem_t *mem, uint32_t addr, uint8_t *out) {
    uint8_t *p = ac3ds_guest_mem_translate(mem, addr, 1u, AC3DS_MEM_READ);
    if (p == NULL || out == NULL) {
        return false;
    }
    *out = *p;
    return true;
}

bool ac3ds_guest_mem_read16_le(const ac3ds_guest_mem_t *mem, uint32_t addr, uint16_t *out) {
    uint8_t *p = ac3ds_guest_mem_translate(mem, addr, 2u, AC3DS_MEM_READ);
    if (p == NULL || out == NULL) {
        return false;
    }
    *out = (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
    return true;
}

bool ac3ds_guest_mem_read32_le(const ac3ds_guest_mem_t *mem, uint32_t addr, uint32_t *out) {
    uint8_t *p = ac3ds_guest_mem_translate(mem, addr, 4u, AC3DS_MEM_READ);
    if (p == NULL || out == NULL) {
        return false;
    }
    *out = (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
    return true;
}

bool ac3ds_guest_mem_read64_le(const ac3ds_guest_mem_t *mem, uint32_t addr, uint64_t *out) {
    uint8_t *p = ac3ds_guest_mem_translate(mem, addr, 8u, AC3DS_MEM_READ);
    if (p == NULL || out == NULL) {
        return false;
    }
    uint64_t v = 0;
    for (size_t i = 0; i < 8; i++) {
        v |= ((uint64_t)p[i]) << (i * 8u);
    }
    *out = v;
    return true;
}

bool ac3ds_guest_mem_write8(ac3ds_guest_mem_t *mem, uint32_t addr, uint8_t val) {
    uint8_t *p = ac3ds_guest_mem_translate(mem, addr, 1u, AC3DS_MEM_WRITE);
    if (p == NULL) {
        return false;
    }
    *p = val;
    return true;
}

bool ac3ds_guest_mem_write16_le(ac3ds_guest_mem_t *mem, uint32_t addr, uint16_t val) {
    uint8_t *p = ac3ds_guest_mem_translate(mem, addr, 2u, AC3DS_MEM_WRITE);
    if (p == NULL) {
        return false;
    }
    p[0] = (uint8_t)(val & 0xFFu);
    p[1] = (uint8_t)((val >> 8) & 0xFFu);
    return true;
}

bool ac3ds_guest_mem_write32_le(ac3ds_guest_mem_t *mem, uint32_t addr, uint32_t val) {
    uint8_t *p = ac3ds_guest_mem_translate(mem, addr, 4u, AC3DS_MEM_WRITE);
    if (p == NULL) {
        return false;
    }
    p[0] = (uint8_t)(val & 0xFFu);
    p[1] = (uint8_t)((val >> 8) & 0xFFu);
    p[2] = (uint8_t)((val >> 16) & 0xFFu);
    p[3] = (uint8_t)((val >> 24) & 0xFFu);
    return true;
}

bool ac3ds_guest_mem_write64_le(ac3ds_guest_mem_t *mem, uint32_t addr, uint64_t val) {
    uint8_t *p = ac3ds_guest_mem_translate(mem, addr, 8u, AC3DS_MEM_WRITE);
    if (p == NULL) {
        return false;
    }
    for (size_t i = 0; i < 8; i++) {
        p[i] = (uint8_t)((val >> (i * 8u)) & 0xFFu);
    }
    return true;
}

bool ac3ds_guest_mem_copy_in(ac3ds_guest_mem_t *mem, uint32_t guest_dst, const void *host_src, uint32_t len) {
    if (host_src == NULL && len > 0) {
        return false;
    }
    uint8_t *p = ac3ds_guest_mem_translate(mem, guest_dst, len, AC3DS_MEM_WRITE);
    if (p == NULL) {
        return false;
    }
    if (len > 0) {
        memcpy(p, host_src, len);
    }
    return true;
}

bool ac3ds_guest_mem_copy_out(const ac3ds_guest_mem_t *mem, void *host_dst, uint32_t guest_src, uint32_t len) {
    if (host_dst == NULL && len > 0) {
        return false;
    }
    uint8_t *p = ac3ds_guest_mem_translate(mem, guest_src, len, AC3DS_MEM_READ);
    if (p == NULL) {
        return false;
    }
    if (len > 0) {
        memcpy(host_dst, p, len);
    }
    return true;
}
