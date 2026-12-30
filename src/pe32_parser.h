#ifndef AC3DS_PE32_PARSER_H
#define AC3DS_PE32_PARSER_H

#include "guest_mem.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AC3DS_PE32_MAX_SECTIONS 16
#define AC3DS_PE32_MACHINE_I386 0x014Cu

typedef enum ac3ds_pe32_status {
    AC3DS_PE32_OK = 0,
    AC3DS_PE32_ERR_ARG = -1,
    AC3DS_PE32_ERR_TRUNCATED = -2,
    AC3DS_PE32_ERR_MAGIC = -3,
    AC3DS_PE32_ERR_MACHINE = -4,
    AC3DS_PE32_ERR_OPTIONAL = -5,
    AC3DS_PE32_ERR_SECTIONS = -6
} ac3ds_pe32_status_t;

typedef struct ac3ds_pe32_section {
    char name[9];
    uint32_t virtual_address;
    uint32_t virtual_size;
    uint32_t raw_offset;
    uint32_t raw_size;
    uint32_t characteristics;
    uint32_t guest_perms;
} ac3ds_pe32_section_t;

typedef struct ac3ds_pe32_info {
    uint32_t image_base;
    uint32_t size_of_image;
    uint32_t size_of_headers;
    uint32_t entry_rva;
    uint32_t num_sections;
    ac3ds_pe32_section_t sections[AC3DS_PE32_MAX_SECTIONS];
} ac3ds_pe32_info_t;

/* Parses a PE32/I386 header and section table from a memory buffer.
 * Zero heap allocation, strict bounds checking against `buf_size`. */
ac3ds_pe32_status_t ac3ds_pe32_parse(const uint8_t *buf,
                                     size_t buf_size,
                                     ac3ds_pe32_info_t *out);

/* Copies a parsed section's raw bytes into a mapped guest memory region,
 * zero-filling any trailing BSS space (virtual_size > raw_size). */
bool ac3ds_pe32_load_section(const uint8_t *pe_buf,
                             size_t pe_size,
                             const ac3ds_pe32_info_t *info,
                             uint32_t section_index,
                             ac3ds_guest_mem_t *guest_mem);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_PE32_PARSER_H */
