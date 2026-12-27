#include "elf_loader.h"
#include "log.h"
#include "ac2_paths.h"

uint64_t g_main_base = 0x80000000ULL;
uint64_t g_main_end  = 0x84000000ULL;
uint64_t g_sdk_base  = 0x50000000ULL;
uint64_t g_sdk_end   = 0x51000000ULL;

#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <errno.h>

// Fallback resolver (defined in hle.cpp) — used when resolve_symbol returns null
extern "C" void* hle_resolve_fallback(const char* name);

bool elf_read_file(const char* path, LoadedImage& out) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) { LOGE("open(%s): %s", path, strerror(errno)); return false; }
    struct stat st;
    if (fstat(fd, &st) < 0) { LOGE("fstat: %s", strerror(errno)); close(fd); return false; }
    out.file_data.resize(st.st_size);
    size_t total = 0;
    while (total < (size_t)st.st_size) {
        ssize_t n = read(fd, out.file_data.data() + total, st.st_size - total);
        if (n <= 0) { LOGE("read: %s", strerror(errno)); close(fd); return false; }
        total += n;
    }
    close(fd);
    out.path = path;
    LOGI("Read %s: %zu bytes", path, total);
    return true;
}

bool elf_parse(LoadedImage& img) {
    auto& f = img.file_data;
    if (f.size() < sizeof(Elf64_Ehdr)) { LOGE("File too small"); return false; }
    memcpy(&img.ehdr, f.data(), sizeof(Elf64_Ehdr));
    if (img.ehdr.e_ident[0] != 0x7f || img.ehdr.e_ident[1] != 'E' ||
        img.ehdr.e_ident[2] != 'L'  || img.ehdr.e_ident[3] != 'F') {
        LOGE("Not an ELF file"); return false;
    }
    if (img.ehdr.e_machine != 0xB7) {
        LOGE("Not AArch64 (e_machine=0x%x)", img.ehdr.e_machine); return false;
    }
    LOGI("ELF: type=%u machine=0x%x entry=0x%lx phnum=%u shnum=%u",
         img.ehdr.e_type, img.ehdr.e_machine,
         (unsigned long)img.ehdr.e_entry,
         img.ehdr.e_phnum, img.ehdr.e_shnum);

    img.phdrs.resize(img.ehdr.e_phnum);
    memcpy(img.phdrs.data(), f.data() + img.ehdr.e_phoff,
           img.ehdr.e_phnum * sizeof(Elf64_Phdr));
    img.shdrs.resize(img.ehdr.e_shnum);
    memcpy(img.shdrs.data(), f.data() + img.ehdr.e_shoff,
           img.ehdr.e_shnum * sizeof(Elf64_Shdr));

    for (auto& ph : img.phdrs) {
        if (ph.p_type != PT_LOAD) continue;
        Segment s;
        s.vaddr = ph.p_vaddr; s.memsz = ph.p_memsz;
        s.filesz = ph.p_filesz; s.offset = ph.p_offset;
        s.flags = ph.p_flags; s.host_addr = nullptr;
        img.segments.push_back(s);
    }
    LOGI("PT_LOAD segments collected: %zu", img.segments.size());

    for (auto& ph : img.phdrs) {
        if (ph.p_type != PT_DYNAMIC) continue;
        size_t count = ph.p_filesz / sizeof(std::pair<int64_t,int64_t>);
        img.dynamic.resize(count);
        memcpy(img.dynamic.data(), f.data() + ph.p_offset, ph.p_filesz);
        LOGI("PT_DYNAMIC: %zu entries", count);
        break;
    }

    for (auto& kv : img.dynamic) {
        int64_t tag = kv.first, val = kv.second;
        switch (tag) {
            case DT_STRTAB:       img.dyn_strtab    = val; break;
            case DT_SYMTAB:       img.dyn_symtab    = val; break;
            case DT_RELA:         img.dyn_rela      = val; break;
            case DT_RELASZ:       img.dyn_relasz    = val; break;
            case DT_JMPREL:       img.dyn_jmprel    = val; break;
            case DT_PLTRELSZ:     img.dyn_pltrelsz  = val; break;
            case DT_INIT_ARRAY:   img.dyn_init_array = val; break;
            case DT_INIT_ARRAYSZ: img.dyn_init_arraysz = val; break;
        }
    }

    LOGI("Dynamic: strtab=0x%lx symtab=0x%lx rela=0x%lx relasz=%lu jmprel=0x%lx pltrelsz=%lu",
         (unsigned long)img.dyn_strtab, (unsigned long)img.dyn_symtab,
         (unsigned long)img.dyn_rela,   (unsigned long)img.dyn_relasz,
         (unsigned long)img.dyn_jmprel, (unsigned long)img.dyn_pltrelsz);
    return true;
}

const char* LoadedImage::dyn_str(uint32_t off) const {
    return reinterpret_cast<const char*>(dyn_strtab + off);
}
const Elf64_Sym* LoadedImage::dyn_sym(uint32_t idx) const {
    return reinterpret_cast<const Elf64_Sym*>(dyn_symtab) + idx;
}

bool elf_map_segments(LoadedImage& img) {
    if (img.segments.empty()) { LOGE("No PT_LOAD segments"); return false; }
    uint64_t min_vaddr = UINT64_MAX, max_vaddr_end = 0;
    for (auto& s : img.segments) {
        if (s.vaddr < min_vaddr) min_vaddr = s.vaddr;
        uint64_t end = s.vaddr + s.memsz;
        if (end > max_vaddr_end) max_vaddr_end = end;
    }
    uint64_t span = max_vaddr_end - min_vaddr;
    LOGI("Segment range: min=0x%lx max_end=0x%lx span=0x%lx (%lu MB)",
         (unsigned long)min_vaddr, (unsigned long)max_vaddr_end,
         (unsigned long)span, (unsigned long)(span / 1024 / 1024));

    uint64_t reserve_size = (span + 0xFFF) & ~0xFFFULL;
    uint64_t want_base    = 0x80000000ULL;
    uint64_t want_start   = want_base + (min_vaddr & ~0xFFFULL);

    void* region = mmap(reinterpret_cast<void*>(want_start), reserve_size,
                        PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (region == MAP_FAILED) {
        LOGW("MAP_FIXED_NOREPLACE failed (%s), letting kernel choose...", strerror(errno));
        region = mmap(nullptr, reserve_size, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (region == MAP_FAILED) {
            LOGE("Could not reserve: %s", strerror(errno));
            return false;
        }
    }
    LOGI("Reserved region: [%p .. %p] size=0x%lx",
         region, (uint8_t*)region + reserve_size, (unsigned long)reserve_size);

    uint64_t base = (uint64_t)region - (min_vaddr & ~0xFFFULL);
    img.load_base = base;
    g_main_base = base;
    g_main_end  = base + ((max_vaddr_end + 0xFFFULL) & ~0xFFFULL);
    LOGI("Computed load_base = 0x%lx", (unsigned long)base);

    for (size_t i = 0; i < img.segments.size(); ++i) {
        auto& s = img.segments[i];
        uint8_t* dst = reinterpret_cast<uint8_t*>(base + s.vaddr);
        s.host_addr = dst;
        if (s.filesz > 0) memcpy(dst, img.file_data.data() + s.offset, s.filesz);
        if (s.memsz > s.filesz) memset(dst + s.filesz, 0, s.memsz - s.filesz);
        LOGI("SEG[%zu] copied: host=%p vaddr=0x%lx filesz=0x%lx memsz=0x%lx",
             i, dst, (unsigned long)s.vaddr,
             (unsigned long)s.filesz, (unsigned long)s.memsz);
    }

    for (size_t i = 0; i < img.segments.size(); ++i) {
        auto& s = img.segments[i];
        uint64_t page_start = (base + s.vaddr) & ~0xFFFULL;
        uint64_t page_off   = (base + s.vaddr) - page_start;
        uint64_t map_size   = (s.memsz + page_off + 0xFFF) & ~0xFFFULL;
        int prot = 0;
        if (s.flags & 0x1) prot |= PROT_EXEC;
        if (s.flags & 0x4) prot |= PROT_READ;
        if (s.flags & 0x2) prot |= PROT_WRITE;
        if (prot == 0) prot = PROT_READ;
        if (mprotect(reinterpret_cast<void*>(page_start), map_size, prot) != 0)
            LOGW("SEG[%zu] mprotect failed: %s", i, strerror(errno));
        else
            LOGI("SEG[%zu] mprotect OK: prot=%d", i, prot);
    }

    img.loaded = true;
    img.dyn_strtab     += base;
    img.dyn_symtab     += base;
    img.dyn_rela       += base;
    img.dyn_jmprel     += base;
    img.dyn_init_array += base;
    LOGI("Mapping complete. load_base=0x%lx", (unsigned long)base);
    return true;
}

// ---- NEW: trace every reloc for the first N ----
static uint64_t which_segment(const LoadedImage& img, uint64_t vaddr) {
    for (size_t i = 0; i < img.segments.size(); ++i) {
        uint64_t lo = img.segments[i].vaddr;
        uint64_t hi = lo + img.segments[i].memsz;
        if (vaddr >= lo && vaddr < hi) return i;
    }
    return (uint64_t)-1;
}

bool elf_apply_relocations(LoadedImage& img,
                           void* (*resolve_symbol)(const char* name, uint32_t sym_idx))
{
    if (!img.loaded) { LOGE("Not loaded"); return false; }
    uint64_t base = img.load_base;
    uint64_t n_rela = img.dyn_relasz / sizeof(Elf64_Rela);
    LOGI("Applying %lu RELA relocations...", (unsigned long)n_rela);

    uint64_t counts[8] = {0};
    uint64_t n_fail = 0;

    auto rela_ptr = reinterpret_cast<Elf64_Rela*>(img.dyn_rela);

    // trace first 200 relocations verbosely
    const uint64_t TRACE_N = 200;

    for (uint64_t i = 0; i < n_rela; ++i) {
        Elf64_Rela& r = rela_ptr[i];
        uint32_t type = ELF64_R_TYPE(r.r_info);
        uint32_t sym  = ELF64_R_SYM(r.r_info);

        if (i < TRACE_N) {
            uint64_t seg_idx = which_segment(img, r.r_offset);
            LOGI("  [trace %lu] off=0x%lx type=%u sym=%u addend=0x%lx -> seg=%ld",
                 (unsigned long)i, (unsigned long)r.r_offset,
                 type, sym, (unsigned long)r.r_addend,
                 (long)seg_idx);
        }

        if ((i % 10000) == 0 && i > 0) {
            LOGI("  reloc progress: %lu / %lu (%.1f%%)",
                 (unsigned long)i, (unsigned long)n_rela,
                 100.0 * i / n_rela);
        }

        void*  where   = reinterpret_cast<void*>(base + r.r_offset);
        uint64_t addend = r.r_addend;

        switch (type) {
            case R_AARCH64_RELATIVE:
                *reinterpret_cast<uint64_t*>(where) = base + addend;
                counts[0]++; break;
            case R_AARCH64_ABS64: {
                uint64_t sv = 0;
                if (sym) {
                    const Elf64_Sym* s = img.dyn_sym(sym);
                    const char* name = img.dyn_str(s->st_name);
                    void* h = resolve_symbol ? resolve_symbol(name, sym) : nullptr;
                    sv = (uint64_t)h;
                    if (!h && name && *name) counts[6]++;
                }
                *reinterpret_cast<uint64_t*>(where) = sv + addend;
                counts[1]++; break;
            }
            case R_AARCH64_GLOB_DAT: {
                const Elf64_Sym* s = img.dyn_sym(sym);
                const char* name = img.dyn_str(s->st_name);
                void* h = resolve_symbol ? resolve_symbol(name, sym) : nullptr;
                *reinterpret_cast<uint64_t*>(where) = (uint64_t)h + addend;
                counts[2]++; break;
            }
            case R_AARCH64_JUMP_SLOT: {
                const Elf64_Sym* s = img.dyn_sym(sym);
                const char* name = img.dyn_str(s->st_name);
                void* h = resolve_symbol ? resolve_symbol(name, sym) : nullptr;
                *reinterpret_cast<uint64_t*>(where) = (uint64_t)h + addend;
                if (!h && name && *name) counts[6]++;
                counts[3]++; break;
            }
            case R_AARCH64_TLS_TPREL64:
                *reinterpret_cast<uint64_t*>(where) = addend;
                counts[4]++; break;
            case R_AARCH64_NONE: break;
            default:
                counts[5]++;
                if (counts[5] < 20)
                    LOGW("Unknown reloc type %u at offset 0x%lx (sym=%u)",
                         type, (unsigned long)r.r_offset, sym);
                break;
        }
    }

    LOGI("Main RELA loop done. Starting PLT relocs...");

    uint64_t n_plt = img.dyn_pltrelsz / sizeof(Elf64_Rela);
    auto plt_ptr = reinterpret_cast<Elf64_Rela*>(img.dyn_jmprel);
    LOGI("Applying %lu PLT relocations...", (unsigned long)n_plt);

    for (uint64_t i = 0; i < n_plt; ++i) {
        Elf64_Rela& r = plt_ptr[i];
        uint32_t type = ELF64_R_TYPE(r.r_info);
        uint32_t sym  = ELF64_R_SYM(r.r_info);
        void* where = reinterpret_cast<void*>(base + r.r_offset);
        if (type != R_AARCH64_JUMP_SLOT && type != R_AARCH64_GLOB_DAT) {
            LOGW("Unexpected PLT reloc type %u", type); continue;
        }
        const Elf64_Sym* s = img.dyn_sym(sym);
        const char* name = img.dyn_str(s->st_name);
        void* h = resolve_symbol ? resolve_symbol(name, sym) : nullptr;
        if (!h) {
            h = hle_resolve_fallback(name);
            if (name && *name && counts[6] < 30) {
                LOGW("Unresolved (stubbed): %s", name);
            }
            counts[6]++;
        }
        *reinterpret_cast<uint64_t*>(where) = (uint64_t)h + r.r_addend;
    }

    LOGI("PLT done.");
    LOGI("Reloc stats: RELATIVE=%lu ABS64=%lu GLOB_DAT=%lu JUMP_SLOT=%lu TLS=%lu other=%lu unresolved=%lu",
         (unsigned long)counts[0], (unsigned long)counts[1],
         (unsigned long)counts[2], (unsigned long)counts[3],
         (unsigned long)counts[4], (unsigned long)counts[5],
         (unsigned long)counts[6]);
    return true;
}

void elf_dump_summary(const LoadedImage& img) {
    LOGI("=== ELF Summary ===");
    LOGI("  path:      %s", img.path.c_str());
    LOGI("  load_base: 0x%lx", (unsigned long)img.load_base);
    LOGI("  segments:  %zu", img.segments.size());
    for (size_t i = 0; i < img.segments.size(); ++i) {
        auto& s = img.segments[i];
        LOGI("    SEG[%zu] host=%p vaddr=0x%08lx filesz=0x%08lx memsz=0x%08lx flags=%u",
             i, s.host_addr, (unsigned long)s.vaddr,
             (unsigned long)s.filesz, (unsigned long)s.memsz, s.flags);
    }
    LOGI("  dyn_rela:  %zu entries (%lu bytes)",
         (size_t)(img.dyn_relasz / sizeof(Elf64_Rela)), (unsigned long)img.dyn_relasz);
    LOGI("  dyn_jmprel: %zu entries",
         (size_t)(img.dyn_pltrelsz / sizeof(Elf64_Rela)));
    LOGI("  init_array: %zu entries", (size_t)(img.dyn_init_arraysz / 8));
}

void elf_unload(LoadedImage& img) {
    if (!img.loaded) return;
    uint64_t min_vaddr = UINT64_MAX, max_vaddr_end = 0;
    for (auto& s : img.segments) {
        if (s.vaddr < min_vaddr) min_vaddr = s.vaddr;
        uint64_t end = s.vaddr + s.memsz;
        if (end > max_vaddr_end) max_vaddr_end = end;
    }
    uint64_t page_start = (img.load_base + min_vaddr) & ~0xFFFULL;
    uint64_t span = (max_vaddr_end - min_vaddr + 0xFFF) & ~0xFFFULL;
    munmap(reinterpret_cast<void*>(page_start), span);
    img.segments.clear();
    img.loaded = false;
}

// ============================================================
//  Multi-ELF: load a shared library (nnSdk.nss style)
//
//  Steps:
//    1. Read file into memory
//    2. Parse ELF header, phdrs, dynamic
//    3. Reserve address space at base_hint covering all PT_LOAD
//    4. Copy segments, mprotect each with proper flags
//    5. Apply all relocations (using resolve_symbol for UND symbols)
//    6. Set img.load_base and rebased dynamic pointers
// ============================================================
bool elf_load_library(const char* path,
                      uint64_t base_hint,
                      LoadedImage& out,
                      void* (*resolve_symbol)(const char* name, uint32_t sym_idx))
{
    LOGI("=== Loading library: %s (base hint 0x%lx) ===",
         path, (unsigned long)base_hint);

    // 1. Read
    if (!elf_read_file(path, out)) return false;

    // 2-3. Parse ELF (this fills ehdr, phdrs, shdrs, dynamic, segments)
    if (!elf_parse(out)) return false;

    // ---- Reserve address space ----
    uint64_t min_vaddr = UINT64_MAX, max_vaddr_end = 0;
    for (auto& s : out.segments) {
        if (s.vaddr < min_vaddr) min_vaddr = s.vaddr;
        uint64_t end = s.vaddr + s.memsz;
        if (end > max_vaddr_end) max_vaddr_end = end;
    }
    uint64_t span = max_vaddr_end - min_vaddr;
    uint64_t page_off  = min_vaddr & ~0xFFFULL;
    uint64_t reserve_size = (span + (min_vaddr - page_off) + 0xFFF) & ~0xFFFULL;
    uint64_t want_start   = base_hint + page_off;

    LOGI("  segments span=0x%lx, reserve=0x%lx, at 0x%lx",
         (unsigned long)span, (unsigned long)reserve_size,
         (unsigned long)want_start);

    void* region = mmap(reinterpret_cast<void*>(want_start), reserve_size,
                        PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE,
                        -1, 0);
    if (region == MAP_FAILED) {
        LOGW("  MAP_FIXED_NOREPLACE failed (%s), letting kernel choose",
             strerror(errno));
        region = mmap(nullptr, reserve_size, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (region == MAP_FAILED) {
            LOGE("  reserve failed: %s", strerror(errno));
            return false;
        }
    }
    LOGI("  reserved at [%p .. %p]",
         region, (uint8_t*)region + reserve_size);

    uint64_t base = (uint64_t)region - page_off;
    out.load_base = base;
    if (std::string(path).find("sdk") != std::string::npos) { g_sdk_base = base; g_sdk_end = base + ((max_vaddr_end + 0xFFFULL) & ~0xFFFULL); }
    LOGI("  computed load_base = 0x%lx", (unsigned long)base);

    // ---- Copy segments + zero bss ----
    for (size_t i = 0; i < out.segments.size(); ++i) {
        auto& s = out.segments[i];
        uint8_t* dst = reinterpret_cast<uint8_t*>(base + s.vaddr);
        s.host_addr = dst;

        if (s.filesz > 0)
            memcpy(dst, out.file_data.data() + s.offset, s.filesz);
        if (s.memsz > s.filesz)
            memset(dst + s.filesz, 0, s.memsz - s.filesz);

        LOGI("  SEG[%zu] copied: host=%p vaddr=0x%lx filesz=0x%lx memsz=0x%lx",
             i, dst, (unsigned long)s.vaddr,
             (unsigned long)s.filesz, (unsigned long)s.memsz);
    }

    // ---- mprotect per segment (proper flags) ----
    for (size_t i = 0; i < out.segments.size(); ++i) {
        auto& s = out.segments[i];
        uint64_t page_start = (base + s.vaddr) & ~0xFFFULL;
        uint64_t poff       = (base + s.vaddr) - page_start;
        uint64_t msize      = (s.memsz + poff + 0xFFF) & ~0xFFFULL;

        int prot = 0;
        if (s.flags & 0x1) prot |= PROT_EXEC;   // PF_X
        if (s.flags & 0x4) prot |= PROT_READ;   // PF_R
        if (s.flags & 0x2) prot |= PROT_WRITE;  // PF_W
        if (prot == 0) prot = PROT_READ;
        // DIAGNOSTIC: temporarily allow write on ALL library segments
        if (!(prot & PROT_WRITE) && !(prot & PROT_EXEC)) {
            prot |= PROT_WRITE;
            LOGW("  DIAG: forced W on seg %zu (was R-only)", i);
        }

        if (mprotect(reinterpret_cast<void*>(page_start), msize, prot) != 0)
            LOGW("  SEG[%zu] mprotect failed: %s", i, strerror(errno));
        else
            LOGI("  SEG[%zu] mprotect OK: prot=%d", i, prot);
    }

    out.loaded = true;

    // ---- Rebase dynamic pointers ----
    out.dyn_strtab     += base;
    out.dyn_symtab     += base;
    out.dyn_rela       += base;
    out.dyn_jmprel     += base;
    out.dyn_init_array += base;

    // ---- Apply relocations ----
    LOGI("  applying %lu relocations...",
         (unsigned long)(out.dyn_relasz / sizeof(Elf64_Rela)));
    if (!elf_apply_relocations(out, resolve_symbol)) {
        LOGE("  relocations failed");
        return false;
    }

    LOGI("=== Library %s loaded successfully at base 0x%lx ===",
         path, (unsigned long)base);
    return true;
}

// ============================================================
//  Run init_array: call every ctor in order
//  Each entry is a function pointer: void (*)()
// ============================================================
void elf_run_init_array(const LoadedImage& img) {
    if (!img.dyn_init_array || img.dyn_init_arraysz == 0) {
        LOGI("init_array: empty for base=0x%lx", (unsigned long)img.load_base);
        return;
    }
    uint64_t n = img.dyn_init_arraysz / 8;
    uint64_t* arr = reinterpret_cast<uint64_t*>(img.dyn_init_array);
    if (img.path.find("sdk") != std::string::npos) {
        FILE* fc = fopen("/sdcard/Download/ac2_apk_logs/all_sdk_ctors.txt", "w");
        if (fc) {
            for (uint64_t j = 0; j < n; ++j) {
                fprintf(fc, "ctor[%lu] = 0x%lx (offset: 0x%lx)\n",
                        (unsigned long)j, (unsigned long)arr[j],
                        (unsigned long)(arr[j] - img.load_base));
            }
            fclose(fc);
            LOGI("Dumped all %lu ctors to /sdcard/Download/ac2_apk_logs/all_sdk_ctors.txt", (unsigned long)n);
        }
    }
    LOGI("init_array: running %lu ctors for base=0x%lx",
         (unsigned long)n, (unsigned long)img.load_base);
    // Hardcoded skip list (relative to load_base).
    // 0x35de0 = nn::apm::InitializeForSystem in sdk.elf
    // This ctor walks an uninitialized global table and spins forever
    // calling SdkMutexType::Initialize + memset on .rodata bytes.
    const uint64_t SKIP_APM_INIT = 0x35de0;

    for (uint64_t i = 0; i < n; ++i) {
        uint64_t addr = arr[i];
        if (addr == 0) continue;

        if (addr == img.load_base + SKIP_APM_INIT) {
            LOGW("  ctor[%lu/%lu] @ 0x%lx  SKIPPED (nn::apm::InitializeForSystem)",
                 (unsigned long)i, (unsigned long)n, (unsigned long)addr);
            continue;
        }

        typedef void (*ctor_t)();
        ctor_t fn = reinterpret_cast<ctor_t>(addr);
        if (i < 5 || i % 100 == 0) {
            LOGI("  ctor[%lu/%lu] @ 0x%lx",
                 (unsigned long)i, (unsigned long)n, (unsigned long)addr);
        }
        if (addr == (img.load_base + 0x5b3c0ULL) || addr == (img.load_base + 0x6b210ULL) || addr == (img.load_base + 0x1b0850ULL) || addr == (img.load_base + 0x305b40ULL) || addr == (img.load_base + 0x3a3200ULL) || addr == (img.load_base + 0x3aae10ULL) || addr == (img.load_base + 0x44fde0ULL) || addr == (img.load_base + 0x44fe30ULL) || addr == (img.load_base + 0x44fef0ULL)) {
            LOGW("SKIPPING ctor[%lu] @ 0x%lx (caused AbortImpl/crash)", (unsigned long)i, (unsigned long)addr);
            continue;
        }
        LOGI("  running ctor[%lu/%lu] @ 0x%lx", (unsigned long)i, (unsigned long)n, (unsigned long)addr);
        fn();
    }
    LOGI("init_array: done (%lu ctors)", (unsigned long)n);
}
