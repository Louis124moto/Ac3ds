#ifndef AC3DS_GUEST_MEM_H
#define AC3DS_GUEST_MEM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AC3DS_MAX_GUEST_REGIONS 16
#define AC3DS_DEFAULT_MEM_BUDGET (96ULL * 1024ULL * 1024ULL)

#define AC3DS_MEM_READ  (1u << 0)
#define AC3DS_MEM_WRITE (1u << 1)
#define AC3DS_MEM_EXEC  (1u << 2)
#define AC3DS_MEM_RW    (AC3DS_MEM_READ | AC3DS_MEM_WRITE)
#define AC3DS_MEM_RWX   (AC3DS_MEM_READ | AC3DS_MEM_WRITE | AC3DS_MEM_EXEC)

typedef struct ac3ds_guest_region {
    const char *name;
    uint32_t guest_base;
    uint32_t size;
    uint32_t perms;
    uint8_t *host_ptr;
} ac3ds_guest_region_t;

typedef struct ac3ds_guest_mem {
    ac3ds_guest_region_t regions[AC3DS_MAX_GUEST_REGIONS];
    size_t region_count;
    uint64_t budget_bytes;
    uint64_t used_bytes;
    uint64_t peak_bytes;
} ac3ds_guest_mem_t;

void ac3ds_guest_mem_init(ac3ds_guest_mem_t *mem, uint64_t budget_bytes);

/* Registers a caller-backed guest virtual region.
 * Rejects NULL host_ptr, zero size, 32-bit address wraparound, overlaps,
 * region-table overflow, or exceeding budget_bytes. */
int ac3ds_guest_mem_map(ac3ds_guest_mem_t *mem,
                        const char *name,
                        uint32_t guest_base,
                        uint32_t size,
                        uint32_t perms,
                        uint8_t *host_ptr);

/* Resolves [guest_addr, guest_addr + len) checking bounds and required perms.
 * Returns host pointer or NULL on violation. */
uint8_t *ac3ds_guest_mem_translate(const ac3ds_guest_mem_t *mem,
                                   uint32_t guest_addr,
                                   uint32_t len,
                                   uint32_t req_perms);

bool ac3ds_guest_mem_read8(const ac3ds_guest_mem_t *mem, uint32_t addr, uint8_t *out);
bool ac3ds_guest_mem_read16_le(const ac3ds_guest_mem_t *mem, uint32_t addr, uint16_t *out);
bool ac3ds_guest_mem_read32_le(const ac3ds_guest_mem_t *mem, uint32_t addr, uint32_t *out);
bool ac3ds_guest_mem_read64_le(const ac3ds_guest_mem_t *mem, uint32_t addr, uint64_t *out);

bool ac3ds_guest_mem_write8(ac3ds_guest_mem_t *mem, uint32_t addr, uint8_t val);
bool ac3ds_guest_mem_write16_le(ac3ds_guest_mem_t *mem, uint32_t addr, uint16_t val);
bool ac3ds_guest_mem_write32_le(ac3ds_guest_mem_t *mem, uint32_t addr, uint32_t val);
bool ac3ds_guest_mem_write64_le(ac3ds_guest_mem_t *mem, uint32_t addr, uint64_t val);

bool ac3ds_guest_mem_copy_in(ac3ds_guest_mem_t *mem, uint32_t guest_dst, const void *host_src, uint32_t len);
bool ac3ds_guest_mem_copy_out(const ac3ds_guest_mem_t *mem, void *host_dst, uint32_t guest_src, uint32_t len);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_GUEST_MEM_H */
