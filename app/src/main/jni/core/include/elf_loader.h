#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <utility>

struct Elf64_Ehdr {
    uint8_t  e_ident[16];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
} __attribute__((packed));

struct Elf64_Phdr {
    uint32_t p_type;
    uint32_t p_flags;
    uint64_t p_offset;
    uint64_t p_vaddr;
    uint64_t p_paddr;
    uint64_t p_filesz;
    uint64_t p_memsz;
    uint64_t p_align;
} __attribute__((packed));

struct Elf64_Shdr {
    uint32_t sh_name;
    uint32_t sh_type;
    uint64_t sh_flags;
    uint64_t sh_addr;
    uint64_t sh_offset;
    uint64_t sh_size;
    uint32_t sh_link;
    uint32_t sh_info;
    uint64_t sh_addralign;
    uint64_t sh_entsize;
} __attribute__((packed));

struct Elf64_Sym {
    uint32_t st_name;
    uint8_t  st_info;
    uint8_t  st_other;
    uint16_t st_shndx;
    uint64_t st_value;
    uint64_t st_size;
} __attribute__((packed));

struct Elf64_Rela {
    uint64_t r_offset;
    uint64_t r_info;
    int64_t  r_addend;
} __attribute__((packed));

#define ELF64_R_SYM(info)   ((info) >> 32)
#define ELF64_R_TYPE(info)  ((uint32_t)(info))

#define R_AARCH64_NONE        0
#define R_AARCH64_ABS64       257
#define R_AARCH64_ABS32       258
#define R_AARCH64_PREL32      261
#define R_AARCH64_PREL64      262
#define R_AARCH64_GLOB_DAT    1025
#define R_AARCH64_JUMP_SLOT   1026
#define R_AARCH64_RELATIVE    1027
#define R_AARCH64_TLS_TPREL64 1030
#define R_AARCH64_TLSDESC     1031

#define PT_LOAD    1
#define PT_DYNAMIC 2
#define PT_TLS     7

#define DT_NULL          0
#define DT_NEEDED        1
#define DT_PLTRELSZ      2
#define DT_PLTGOT        3
#define DT_HASH          4
#define DT_STRTAB        5
#define DT_SYMTAB        6
#define DT_RELA          7
#define DT_RELASZ        8
#define DT_RELAENT       9
#define DT_STRSZ         10
#define DT_SYMENT        11
#define DT_INIT          12
#define DT_FINI          13
#define DT_SONAME        14
#define DT_REL           17
#define DT_RELSZ         18
#define DT_JMPREL        23
#define DT_INIT_ARRAY    25
#define DT_FINI_ARRAY    26
#define DT_INIT_ARRAYSZ  27
#define DT_FINI_ARRAYSZ  28

struct Segment {
    uint64_t vaddr;
    uint64_t memsz;
    uint64_t filesz;
    uint64_t offset;
    uint32_t flags;
    void*    host_addr;
};

struct LoadedImage {
    std::string       path;
    std::vector<uint8_t> file_data;
    Elf64_Ehdr        ehdr;
    std::vector<Elf64_Phdr> phdrs;
    std::vector<Elf64_Shdr> shdrs;
    std::vector<Segment>    segments;
    std::vector<std::pair<int64_t,int64_t>> dynamic;

    uint64_t  dyn_strtab   = 0;
    uint64_t  dyn_symtab   = 0;
    uint64_t  dyn_rela     = 0;
    uint64_t  dyn_relasz   = 0;
    uint64_t  dyn_jmprel   = 0;
    uint64_t  dyn_pltrelsz = 0;
    uint64_t  dyn_init_array = 0;
    uint64_t  dyn_init_arraysz = 0;

    uint64_t  load_base = 0;
    bool      loaded    = false;

    const char* dyn_str(uint32_t off) const;
    const Elf64_Sym* dyn_sym(uint32_t idx) const;
};

bool elf_read_file(const char* path, LoadedImage& out);
bool elf_parse(LoadedImage& img);
bool elf_map_segments(LoadedImage& img);
bool elf_apply_relocations(LoadedImage& img,
                           void* (*resolve_symbol)(const char* name, uint32_t sym_idx));
void elf_dump_summary(const LoadedImage& img);
void elf_unload(LoadedImage& img);

// ============================================================
//  Multi-ELF support: load a secondary ELF (e.g. nnSdk.nss)
//  at a fixed base address, apply relocations.
//
//  resolve_symbol accepts (name, sym_idx) and returns target address
//  for PLT binding. Optional: can be nullptr to just bind to 0.
//
//  Returns true on success.
// ============================================================
bool elf_load_library(const char* path,
                      uint64_t base_hint,
                      LoadedImage& out,
                      void* (*resolve_symbol)(const char* name, uint32_t sym_idx));

// Run all ctors in .init_array (called after relocations)
void elf_run_init_array(const LoadedImage& img);

extern uint64_t g_main_base;
extern uint64_t g_main_end;
extern uint64_t g_sdk_base;
extern uint64_t g_sdk_end;
