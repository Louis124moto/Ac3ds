#include <sched.h>
void* g_active_nvn_device = nullptr;




extern "C" void* s_game_render_buffer = nullptr;

#include <new>
#include <dirent.h>

extern void* s_active_nvn_pool_addr;

#include "log.h"
#include <cstdio>
#include <cstdint>
#include <sys/stat.h>


extern "C" uint64_t nvn_SyncQueryAlwaysReady(void* sync) {
    return 4; // Bit 2 (0x4) set: Frame Ready!
}

#include <cstdlib>

extern "C" void* s_nvn_textures[4] = {nullptr, nullptr, nullptr, nullptr};
int s_nvn_texture_count = 0;

static void save_frame_bmp(const char* filename, void* pixel_data, int width, int height) {
    if (!pixel_data) return;
    FILE* f = fopen(filename, "wb");
    if (!f) return;
    uint32_t row_size = ((width * 3 + 3) & ~3);
    uint32_t image_size = row_size * height;
    uint32_t file_size = 54 + image_size;

    uint8_t header[54] = {
        0x42, 0x4D,
        (uint8_t)(file_size), (uint8_t)(file_size >> 8), (uint8_t)(file_size >> 16), (uint8_t)(file_size >> 24),
        0, 0, 0, 0,
        54, 0, 0, 0,
        40, 0, 0, 0,
        (uint8_t)(width), (uint8_t)(width >> 8), (uint8_t)(width >> 16), (uint8_t)(width >> 24),
        (uint8_t)(height), (uint8_t)(height >> 8), (uint8_t)(height >> 16), (uint8_t)(height >> 24),
        1, 0, 24, 0,
        0, 0, 0, 0,
        (uint8_t)(image_size), (uint8_t)(image_size >> 8), (uint8_t)(image_size >> 16), (uint8_t)(image_size >> 24),
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    fwrite(header, 1, 54, f);

    uint8_t* row = (uint8_t*)malloc(row_size);
    uint32_t* src_px = (uint32_t*)pixel_data;
    for (int y = height - 1; y >= 0; y--) {
        for (int x = 0; x < width; x++) {
            uint32_t c = src_px[y * width + x];
            row[x * 3 + 0] = (uint8_t)(c);       // B
            row[x * 3 + 1] = (uint8_t)(c >> 8);  // G
            row[x * 3 + 2] = (uint8_t)(c >> 16); // R
        }
        fwrite(row, 1, row_size, f);
    }
    free(row);
    fclose(f);
    LOGI("[FRAME-CAPTURE] >>> *** REAL GAME FRAME SAVED TO %s! (%dx%d) *** <<<", filename, width, height);
}



#include <map>
#include <pthread.h>
#include <time.h>
#include <netdb.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/stat.h>
#include "hle.h"
#include "elf_loader.h"
#include "ac2_paths.h"

extern "C" void ac2_request_android_relaunch();
#include "hle_nn_os.h"
#include "nvn_vk.h"
#include "log.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cstdint>
#include <cxxabi.h>
#include <string>
#include <unordered_map>
#include <vector>
#include <mutex>
#include <atomic>
#include <dlfcn.h>
#include <poll.h>
#include <chrono>
#include <algorithm>
#include <pthread.h>
#include <sys/mman.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <linux/memfd.h>
#include <errno.h>


extern "C" void* g_real_bink_frame_buffer = nullptr;
extern "C" size_t g_real_bink_frame_size = 0;
extern "C" uint32_t g_guard_hits_743[16];

namespace hle {

// ============================================================
//  Global state
// ============================================================
std::mutex                                        g_mutex;
std::unordered_map<std::string, uint64_t>         g_counts;
std::unordered_map<std::string, std::string>      g_demangled;
std::unordered_map<std::string, std::string>      g_modules;
std::atomic<uint64_t>                             g_total_calls{0};
std::chrono::steady_clock::time_point             g_start_time;
std::string                                       g_log_dir;
std::string                                       g_tag;
bool                                              g_initialized = false;
FILE*                                             g_call_log = nullptr;

static uint8_t*             g_tramp_arena = nullptr;
static size_t               g_tramp_used  = 0;
static const size_t         g_tramp_page  = 4096;
std::vector<std::string>    g_tramp_names;
std::mutex                  g_tramp_mutex;
static constexpr size_t     MAX_FAST_SYMS = 65536;
static const char*          g_fast_sym_ptrs[MAX_FAST_SYMS] = {nullptr};
static std::atomic<uint64_t> g_fast_sym_counts[MAX_FAST_SYMS];

// ============================================================
//  Trampoline assembly entry (defined in hle_stub.S)
// ============================================================
extern "C" void hle_common_stub(void);

// ============================================================
//  Demangle
// ============================================================
static std::string demangle(const char* name) {
    return (name && *name) ? name : "";
}

static std::string extract_module(const char* name) {
    if (!name || !*name) return "(empty)";
    if (name[0] == '_' && name[1] == 'Z') {
        const char* p = name + 2;
        if (*p == 'N') p++;
        int ns_len = 0;
        while (*p >= '0' && *p <= '9') { ns_len = ns_len * 10 + (*p - '0'); p++; }
        if (ns_len > 0 && ns_len < 64) {
            std::string ns(p, ns_len);
            if (ns == "nn") {
                int l2 = 0;
                while (*p >= '0' && *p <= '9') { l2 = l2 * 10 + (*p - '0'); p++; }
                if (l2 > 0 && l2 < 64) {
                    std::string sub(p, l2);
                    return "nn::" + sub;
                }
                return "nn";
            }
            if (ns == "nv") return "nv";
            return ns;
        }
    }
    if (strncmp(name, "nvn",   3) == 0) return "nvn";
    if (strncmp(name, "Nv",    2) == 0) return "nv";
    if (strncmp(name, "nv",    2) == 0) return "nv";
    if (strncmp(name, "nnos",  4) == 0) return "nnsdk/os";
    if (strncmp(name, "nnsocket",7) == 0) return "nnsdk/socket";
    if (strncmp(name, "nnssl", 5) == 0) return "nnsdk/ssl";
    if (strncmp(name, "nnResult",7) == 0) return "nnsdk/result";
    if (strncmp(name, "nnmem", 5) == 0) return "nnsdk/mem";
    if (strncmp(name, "nnutil",6) == 0) return "nnsdk/util";
    if (strncmp(name, "nncrypto",8) == 0) return "nnsdk/crypto";
    if (strncmp(name, "nncodec",7) == 0) return "nnsdk/codec";
    if (strncmp(name, "nnfont",6) == 0) return "nnsdk/font";
    if (strncmp(name, "nndetail",8) == 0) return "nnsdk/detail";
    if (strncmp(name, "nninit",6) == 0) return "nnsdk/init";
    if (strncmp(name, "nnMain",6) == 0) return "nnMain";
    if (strncmp(name, "nn",   2) == 0) return "nnsdk";
    if (strncmp(name, "__nnmusl",9) == 0) return "nnmusl";
    if (strncmp(name, "__cxa_",6) == 0) return "libcxxabi";
    if (strncmp(name, "__gxx_",6) == 0) return "libcxx";
    if (strncmp(name, "__",    2) == 0) return "libc";
    if (strncmp(name, "pthread_",8) == 0) return "libc";
    if (strncmp(name, "FDK",   3) == 0) return "codec/aac";
    if (strncmp(name, "opus_", 5) == 0) return "codec/opus";
    return "other";
}

// ============================================================
//  Trampoline page allocation
// ============================================================
static uint8_t* tramp_alloc_page() {
    int fd = (int)syscall(SYS_memfd_create, "hle_tramps", MFD_CLOEXEC);
    if (fd < 0) {
        LOGE("hle: memfd_create failed: %s", strerror(errno));
        return nullptr;
    }
    if (ftruncate(fd, g_tramp_page) != 0) {
        LOGE("hle: ftruncate failed: %s", strerror(errno));
        close(fd);
        return nullptr;
    }
    void* p = mmap(nullptr, g_tramp_page, PROT_READ | PROT_WRITE,
                   MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED) {
        LOGE("hle: mmap memfd failed: %s", strerror(errno));
        return nullptr;
    }
    return (uint8_t*)p;
}

static void emit_u32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v      );
    p[1] = (uint8_t)(v >>  8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

// MOVZ Xd, #imm16, LSL #shift  (shift in {0,16,32,48})
static uint32_t enc_movz_reg(int reg, uint16_t imm, int shift) {
    uint32_t hw = 0;
    if      (shift == 16) hw = 1;
    else if (shift == 32) hw = 2;
    else if (shift == 48) hw = 3;
    return 0xD2800000u | (hw << 21) | ((uint32_t)imm << 5) | (uint32_t)reg;
}

// MOVK Xd, #imm16, LSL #shift
static uint32_t enc_movk_reg(int reg, uint16_t imm, int shift) {
    uint32_t hw = 0;
    if      (shift == 16) hw = 1;
    else if (shift == 32) hw = 2;
    else if (shift == 48) hw = 3;
    return 0xF2800000u | (hw << 21) | ((uint32_t)imm << 5) | (uint32_t)reg;
}

// BR Xn
static uint32_t enc_br_reg(int reg) {
    return 0xD61F0000u | ((uint32_t)reg << 5);
}

// NOP
static const uint32_t NOP_INSN = 0xD503201F;

// ============================================================
//  Public: make_trampoline
//
//  Layout (32 bytes, no distance limit):
//      movz  x16, #slot_lo
//      movk  x16, #slot_hi, lsl #16
//      movz  x17, #stub_lo
//      movk  x17, #stub_m1, lsl #16
//      movk  x17, #stub_m2, lsl #32
//      movk  x17, #stub_hi, lsl #48
//      br    x17
//      nop
// ============================================================
static void* make_trampoline(const char* mangled_name) {
    std::lock_guard<std::mutex> lk(g_tramp_mutex);

    if (!g_tramp_arena || g_tramp_used + 32 > g_tramp_page) {
        uint8_t* new_page = tramp_alloc_page();
        if (!new_page) {
            LOGE("make_trampoline: alloc failed for %s", mangled_name);
            return nullptr;
        }
        g_tramp_arena = new_page;
        g_tramp_used  = 0;
        LOGI("hle: new trampoline page at %p", new_page);
    }

    uint64_t slot = g_tramp_names.size();
    const char* safe_nm = mangled_name ? mangled_name : "<anon>";
    g_tramp_names.push_back(safe_nm);
    if (slot < MAX_FAST_SYMS) g_fast_sym_ptrs[slot] = strdup(safe_nm);

    uint8_t* tp = nullptr;
    {
        uint8_t* pg = tramp_alloc_page();
        if (!pg) return nullptr;
        tp = pg;
    }
    uint64_t stub_addr = (uint64_t)(uintptr_t)&hle_common_stub;

    emit_u32(tp +  0, enc_movz_reg(16, (uint16_t)(slot & 0xFFFF), 0));
    emit_u32(tp +  4, enc_movk_reg(16, (uint16_t)((slot >> 16) & 0xFFFF), 16));
    emit_u32(tp +  8, enc_movz_reg(17, (uint16_t)((stub_addr      ) & 0xFFFF), 0));
    emit_u32(tp + 12, enc_movk_reg(17, (uint16_t)((stub_addr >> 16) & 0xFFFF), 16));
    emit_u32(tp + 16, enc_movk_reg(17, (uint16_t)((stub_addr >> 32) & 0xFFFF), 32));
    emit_u32(tp + 20, enc_movk_reg(17, (uint16_t)((stub_addr >> 48) & 0xFFFF), 48));
    emit_u32(tp + 24, enc_br_reg(17));
    emit_u32(tp + 28, NOP_INSN);

    __builtin___clear_cache((char*)tp, (char*)tp + 32);
    {
        uintptr_t pg = ((uintptr_t)tp) & ~0xFFFULL;
        mprotect((void*)pg, g_tramp_page, PROT_READ | PROT_EXEC);
    }

    g_tramp_used += 32;
    return (void*)tp;
}

// ============================================================
//  Public API
// ============================================================
void init(const char* log_dir, const char* tag) {
    g_log_dir = log_dir ? log_dir : ".";
    g_tag     = tag ? tag : "run";
    g_start_time = std::chrono::steady_clock::now();

    char path[512];
    snprintf(path, sizeof(path), "%s/hle_calls_%s.tsv",
             g_log_dir.c_str(), g_tag.c_str());
    g_call_log = fopen(path, "w");
    if (g_call_log) {
        fprintf(g_call_log, "# t_ms\tmodule\tmangled\tdemangled\ta0\ta1\ta2\ta3\n");
        fflush(g_call_log);
    } else {
        LOGW("hle: cannot open %s", path);
    }

    g_tramp_arena = tramp_alloc_page();
    g_tramp_used  = 0;

    LOGI("hle: init done, call_log=%s", g_call_log ? path : "(none)");
    g_initialized = true;
}

void shutdown() {
    if (!g_initialized) return;
    dump_stats();
    if (g_call_log) { fclose(g_call_log); g_call_log = nullptr; }
    g_initialized = false;
}

extern "C" uint64_t hle_stub_default();

void* universal_stub() {
    return (void*)&hle_stub_default;
}

static uint64_t hle_fast_trylock_mutex(void* m) { return nn_os::TryLockMutex(m) ? 1ULL : 0ULL; }
static uint64_t hle_fast_lock_mutex(void* m)    { nn_os::LockMutex(m); return 0ULL; }
static uint64_t hle_fast_unlock_mutex(void* m)  { nn_os::UnlockMutex(m); return 0ULL; }
static uint64_t hle_fast_get_tick() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    uint64_t ns = (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
    return (ns * 12ULL) / 625ULL;
}
static uint64_t hle_fast_conv_ts(uint64_t t)    { return (t * 625ULL) / 12ULL; }
static uint64_t hle_fast_yield_thread()         { sched_yield(); return 0ULL; }
static uint64_t hle_fast_ret0()                 { return 0ULL; }
static uint64_t hle_fast_get_tls(uint32_t s)    { return nn_os::GetTlsValue(s); }
static uint64_t hle_fast_set_tls(uint32_t s, uint64_t v) { nn_os::SetTlsValue(s, v); return 0ULL; }

static pthread_mutex_t s_cxa_guard_mtx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  s_cxa_guard_cv  = PTHREAD_COND_INITIALIZER;

static int hle_cxa_guard_acquire(uint64_t* g) {
    if (!g) return 0;
    if (__atomic_load_n((const uint8_t*)g, __ATOMIC_ACQUIRE) & 1u) return 0;
    pthread_mutex_lock(&s_cxa_guard_mtx);
    while (__atomic_load_n(g, __ATOMIC_ACQUIRE) & 0x100ULL) {
        pthread_cond_wait(&s_cxa_guard_cv, &s_cxa_guard_mtx);
    }
    if (__atomic_load_n((const uint8_t*)g, __ATOMIC_ACQUIRE) & 1u) {
        pthread_mutex_unlock(&s_cxa_guard_mtx);
        return 0;
    }
    __atomic_store_n(g, 0x100ULL, __ATOMIC_RELAXED);
    pthread_mutex_unlock(&s_cxa_guard_mtx);
    return 1;
}
static void hle_cxa_guard_release(uint64_t* g) {
    if (!g) return;
    pthread_mutex_lock(&s_cxa_guard_mtx);
    __atomic_store_n(g, 1ULL, __ATOMIC_RELEASE);
    pthread_cond_broadcast(&s_cxa_guard_cv);
    pthread_mutex_unlock(&s_cxa_guard_mtx);
}

struct HleDummyLocaleImp {
    uint64_t vptr = 0;
    long refs = 1000000;
};
static HleDummyLocaleImp s_dummy_locale_imp{};
static void* s_dummy_locale_obj = &s_dummy_locale_imp;

static void* hle_libcxx_locale_classic();
static int   hle_libcxx_has_facet(const void*, const void*);
static void* hle_libcxx_use_facet(const void*, const void* id);

static void patch_sdk_jump16(uintptr_t addr, void* target) {
    uintptr_t pg = addr & ~0xFFFULL;
    mprotect((void*)pg, 0x2000, PROT_READ | PROT_WRITE | PROT_EXEC);
    uint32_t* code = (uint32_t*)addr;
    code[0] = 0x58000050u; // ldr x16, #8
    code[1] = 0xD61F0200u; // br  x16
    *(uint64_t*)(addr + 8) = (uint64_t)(uintptr_t)target;
    __builtin___clear_cache((char*)addr, (char*)(addr + 16));
}

void install_sdk_locale_trampolines() {
    static std::atomic<bool> s_installed{false};
    if (s_installed.exchange(true)) return;
    // Check sdk.elf is mapped at 0x50000000 before patching
    uint32_t w = *(const uint32_t*)(uintptr_t)(0x50000000ULL + 0x4db73cULL);
    if (w != 0) {
        patch_sdk_jump16(0x50000000ULL + 0x4db73cULL, (void*)&hle_libcxx_use_facet);     // use_facet
        patch_sdk_jump16(0x50000000ULL + 0x4db630ULL, (void*)&hle_libcxx_has_facet);     // has_facet
        patch_sdk_jump16(0x50000000ULL + 0x4d7288ULL, (void*)&hle_libcxx_locale_classic); // locale::classic
        LOGI("[CXX-LOCALE] Patched sdk.elf use_facet/has_facet/classic trampolines!");
    }
}

static void* hle_libcxx_locale_ctor(void** self) {
    install_sdk_locale_trampolines();
    if (self) *self = &s_dummy_locale_imp;
    return self;
}
static void* hle_libcxx_locale_copy(void** self, void* const* other) {
    if (self) *self = (other && *other) ? *other : &s_dummy_locale_imp;
    return self;
}
static void* hle_libcxx_locale_dtor(void* self) {
    return self;
}
static void* hle_libcxx_locale_classic() {
    return &s_dummy_locale_obj;
}
static int hle_libcxx_has_facet(const void*, const void*) {
    return 1;
}
static void* hle_facet_noop(void* self) { return self; }
static int hle_ctype_toupper_ch(void*, int c) {
    unsigned char uc = (unsigned char)c;
    return (uc >= 'a' && uc <= 'z') ? (uc - 32) : uc;
}
static const char* hle_ctype_toupper_rng(void*, char* lo, const char* hi) {
    for (; lo < hi; ++lo) {
        unsigned char uc = (unsigned char)*lo;
        if (uc >= 'a' && uc <= 'z') *lo = (char)(uc - 32);
    }
    return hi;
}
static int hle_ctype_tolower_ch(void*, int c) {
    unsigned char uc = (unsigned char)c;
    return (uc >= 'A' && uc <= 'Z') ? (uc + 32) : uc;
}
static const char* hle_ctype_tolower_rng(void*, char* lo, const char* hi) {
    for (; lo < hi; ++lo) {
        unsigned char uc = (unsigned char)*lo;
        if (uc >= 'A' && uc <= 'Z') *lo = (char)(uc + 32);
    }
    return hi;
}
static int hle_ctype_widen_ch(void*, int c) { return (int)(unsigned char)c; }
static const char* hle_ctype_widen_rng(void*, const char* lo, const char* hi, char* dst) {
    if (lo && hi && dst && hi > lo) memcpy(dst, lo, (size_t)(hi - lo));
    return hi;
}
static int hle_ctype_narrow_ch(void*, int c, int) { return (int)(unsigned char)c; }
static const char* hle_ctype_narrow_rng(void*, const char* lo, const char* hi, char, char* dst) {
    if (lo && hi && dst && hi > lo) memcpy(dst, lo, (size_t)(hi - lo));
    return hi;
}
static int hle_np_dec(void*) { return '.'; }
static int hle_np_sep(void*) { return ','; }
static int hle_codecvt_ok(void*) { return 0; }
static uint64_t hle_iter_ret(void*, uint64_t out_iter) { return out_iter; }

static void* hle_libcxx_use_facet(const void*, const void* id) {
    static pthread_mutex_t s_f_mtx = PTHREAD_MUTEX_INITIALIZER;
    static bool s_f_init = false;

    static void* s_ctype_c_vt[16] = {};
    static void* s_ctype_w_vt[16] = {};
    static void* s_np_vt[16] = {};
    static void* s_generic_vt[16] = {};

    struct HleCtypeCharObj {
        void** vptr;
        long refs;
        const void* tab;
        uint8_t del;
    };
    alignas(16) static HleCtypeCharObj s_ctype_c{};
    alignas(16) static uint8_t s_ctype_w[128] = {};
    alignas(16) static uint8_t s_num_get[128] = {};
    alignas(16) static uint8_t s_num_put[128] = {};
    alignas(16) static uint8_t s_numpunct[128] = {};
    alignas(16) static uint8_t s_codecvt[128] = {};

    if (!s_f_init) {
        pthread_mutex_lock(&s_f_mtx);
        if (!s_f_init) {
            typedef const void* (*classic_tab_t)();
            const void* tab = ((classic_tab_t)(uintptr_t)(0x50000000ULL + 0x4dc784ULL))();

            s_ctype_c_vt[0]  = (void*)&hle_facet_noop;         // +0x00 ~ctype D1
            s_ctype_c_vt[1]  = (void*)&hle_facet_noop;         // +0x08 ~ctype D0
            s_ctype_c_vt[2]  = (void*)&hle_facet_noop;         // +0x10 __on_zero_shared
            s_ctype_c_vt[3]  = (void*)&hle_ctype_toupper_ch;   // +0x18 do_toupper(char)
            s_ctype_c_vt[4]  = (void*)&hle_ctype_toupper_rng;  // +0x20 do_toupper(lo,hi)
            s_ctype_c_vt[5]  = (void*)&hle_ctype_tolower_ch;   // +0x28 do_tolower(char)
            s_ctype_c_vt[6]  = (void*)&hle_ctype_tolower_rng;  // +0x30 do_tolower(lo,hi)
            s_ctype_c_vt[7]  = (void*)&hle_ctype_widen_ch;     // +0x38 do_widen(char)
            s_ctype_c_vt[8]  = (void*)&hle_ctype_widen_rng;    // +0x40 do_widen(lo,hi,dst)
            s_ctype_c_vt[9]  = (void*)&hle_ctype_narrow_ch;    // +0x48 do_narrow(char,dfault)
            s_ctype_c_vt[10] = (void*)&hle_ctype_narrow_rng;   // +0x50 do_narrow(lo,hi,dfault,dst)
            for (int i = 11; i < 16; i++) s_ctype_c_vt[i] = (void*)&hle_facet_noop;

            s_ctype_c.vptr = s_ctype_c_vt;
            s_ctype_c.refs = 1000000L;
            s_ctype_c.tab  = tab;
            s_ctype_c.del  = 0;

            for (int i = 0; i < 16; i++) {
                s_ctype_w_vt[i] = s_ctype_c_vt[i];
                s_np_vt[i] = (void*)&hle_facet_noop;
                s_generic_vt[i] = (void*)&hle_iter_ret;
            }
            s_np_vt[3] = (void*)&hle_np_dec;
            s_np_vt[4] = (void*)&hle_np_sep;
            s_generic_vt[0] = s_generic_vt[1] = s_generic_vt[2] = (void*)&hle_facet_noop;

            auto init_obj = [](uint8_t* o, void** vt) {
                *(void***)(o + 0) = vt;
                *(long*)(o + 8) = 1000000L;
            };
            init_obj(s_ctype_w,  s_ctype_w_vt);
            init_obj(s_num_get,  s_generic_vt);
            init_obj(s_num_put,  s_generic_vt);
            init_obj(s_numpunct, s_np_vt);
            init_obj(s_codecvt,  s_generic_vt);
            (void)hle_codecvt_ok;

            s_f_init = true;
            LOGI("[CXX-LOCALE] Initialized HLE C++ facets (ctype<char> vtbl=%p tab=%p)!", (void*)s_ctype_c_vt, tab);
        }
        pthread_mutex_unlock(&s_f_mtx);
    }

    uintptr_t idp = (uintptr_t)id;
    if (idp == 0x50000000ULL + 0xd2db40ULL) return &s_ctype_c;
    if (idp == 0x50000000ULL + 0xd2db30ULL) return s_ctype_w;
    if (idp == 0x50000000ULL + 0xd2da08ULL) return s_num_get;
    if (idp == 0x50000000ULL + 0xd2da28ULL) return s_num_put;
    if (idp == 0x50000000ULL + 0xd2db90ULL) return s_numpunct;
    if (idp == 0x50000000ULL + 0xd2db60ULL || idp == 0x50000000ULL + 0xd2db50ULL) return s_codecvt;

    if (idp == 0) return s_num_put;
    static int s_unk_id_log = 0;
    if (s_unk_id_log++ < 8) {
        LOGW("[CXX-LOCALE] Unknown facet id=%p (returning safe s_num_put)", id);
    }
    return s_num_put;
}
static void hle_libcxx_add_shared(void* self) {
    if ((uintptr_t)self >= 0x40000000ULL) {
        __atomic_add_fetch((long*)((uint8_t*)self + 8), 1L, __ATOMIC_RELAXED);
    }
}
static void hle_libcxx_release_shared(void* self) {
    if ((uintptr_t)self >= 0x40000000ULL) {
        long* p = (long*)((uint8_t*)self + 8);
        if (__atomic_load_n(p, __ATOMIC_ACQUIRE) > 0) {
            __atomic_sub_fetch(p, 1L, __ATOMIC_ACQ_REL);
        }
    }
}
static void hle_cxa_guard_abort(uint64_t* g) {
    if (!g) return;
    pthread_mutex_lock(&s_cxa_guard_mtx);
    __atomic_store_n(g, 0ULL, __ATOMIC_RELEASE);
    pthread_cond_broadcast(&s_cxa_guard_cv);
    pthread_mutex_unlock(&s_cxa_guard_mtx);
}
static void hle_libcxx_call_once(volatile uint64_t* flag, void* arg, void (*fn)(void*)) {
    if (!flag || !fn) return;
    if (__atomic_load_n(flag, __ATOMIC_ACQUIRE) == ~0ULL) return;
    pthread_mutex_lock(&s_cxa_guard_mtx);
    while (__atomic_load_n(flag, __ATOMIC_ACQUIRE) == 1ULL) {
        pthread_cond_wait(&s_cxa_guard_cv, &s_cxa_guard_mtx);
    }
    if (__atomic_load_n(flag, __ATOMIC_ACQUIRE) != ~0ULL) {
        __atomic_store_n(flag, 1ULL, __ATOMIC_RELAXED);
        pthread_mutex_unlock(&s_cxa_guard_mtx);
        bool safe_to_call = true;
        if ((uintptr_t)fn == (uintptr_t)(0x50000000ULL + 0x4ec7f8ULL) && arg) {
            uintptr_t p0 = *(const uintptr_t*)arg;
            if (p0 < 0x40000000ULL) safe_to_call = false;
            else {
                uintptr_t p1 = *(const uintptr_t*)p0;
                if (p1 < 0x40000000ULL || *(const uintptr_t*)(p1 + 8) == 0) safe_to_call = false;
            }
        }
        if (safe_to_call) fn(arg);
        else LOGW("[CXX-ABI] Skipped NULL call_once proxy target (flag=%p)", (void*)flag);
        pthread_mutex_lock(&s_cxa_guard_mtx);
        __atomic_store_n(flag, ~0ULL, __ATOMIC_RELEASE);
        pthread_cond_broadcast(&s_cxa_guard_cv);
    }
    pthread_mutex_unlock(&s_cxa_guard_mtx);
}

void* resolve(const char* mangled_name) {
    if (!mangled_name || !*mangled_name) return nullptr;
    if (strcmp(mangled_name, "_ZN2nn2os12TryLockMutexEPNS0_9MutexTypeE") == 0) return (void*)&hle_fast_trylock_mutex;
    if (strcmp(mangled_name, "_ZN2nn2os11UnlockMutexEPNS0_9MutexTypeE") == 0)  return (void*)&hle_fast_unlock_mutex;
    if (strcmp(mangled_name, "_ZN2nn2os9LockMutexEPNS0_9MutexTypeE") == 0)     return (void*)&hle_fast_lock_mutex;
    if (strcmp(mangled_name, "_ZN2nn2os13GetSystemTickEv") == 0)               return (void*)&hle_fast_get_tick;
    if (strcmp(mangled_name, "_ZN2nn2os17ConvertToTimeSpanENS0_4TickE") == 0)  return (void*)&hle_fast_conv_ts;
    if (strcmp(mangled_name, "_ZN2nn2os11YieldThreadEv") == 0)                  return (void*)&hle_fast_yield_thread;
    if (strcmp(mangled_name, "_ZN2nn2os20ChangeThreadPriorityEPNS0_10ThreadTypeEi") == 0) return (void*)&hle_fast_ret0;
    if (strcmp(mangled_name, "_ZN2nn2os11GetTlsValueENS0_7TlsSlotE") == 0)    return (void*)&hle_fast_get_tls;
    if (strcmp(mangled_name, "_ZN2nn2os11SetTlsValueENS0_7TlsSlotEm") == 0)   return (void*)&hle_fast_set_tls;
    if (strcmp(mangled_name, "__cxa_guard_acquire") == 0) return (void*)&hle_cxa_guard_acquire;
    if (strcmp(mangled_name, "__cxa_guard_release") == 0) return (void*)&hle_cxa_guard_release;
    if (strcmp(mangled_name, "__cxa_guard_abort") == 0)   return (void*)&hle_cxa_guard_abort;
    if (strcmp(mangled_name, "_ZNSt3__111__call_onceERVmPvPFvS2_E") == 0) return (void*)&hle_libcxx_call_once;
    if (strcmp(mangled_name, "_ZNSt3__16localeC1Ev") == 0 ||
        strcmp(mangled_name, "_ZNSt3__16localeC2Ev") == 0)       return (void*)&hle_libcxx_locale_ctor;
    if (strcmp(mangled_name, "_ZNSt3__16localeC1ERKS0_") == 0 ||
        strcmp(mangled_name, "_ZNSt3__16localeC2ERKS0_") == 0 ||
        strcmp(mangled_name, "_ZNSt3__16localeaSERKS0_") == 0)  return (void*)&hle_libcxx_locale_copy;
    if (strcmp(mangled_name, "_ZNSt3__16localeD1Ev") == 0 ||
        strcmp(mangled_name, "_ZNSt3__16localeD2Ev") == 0)       return (void*)&hle_libcxx_locale_dtor;
    if (strcmp(mangled_name, "_ZNSt3__16locale7classicEv") == 0 ||
        strcmp(mangled_name, "_ZNSt3__16locale8__globalEv") == 0) return (void*)&hle_libcxx_locale_classic;
    if (strcmp(mangled_name, "_ZNKSt3__16locale9use_facetERNS0_2idE") == 0) return (void*)&hle_libcxx_use_facet;
    if (strcmp(mangled_name, "_ZNKSt3__16locale9has_facetERNS0_2idE") == 0) return (void*)&hle_libcxx_has_facet;
    if (strcmp(mangled_name, "_ZNSt3__114__shared_count12__add_sharedEv") == 0) return (void*)&hle_libcxx_add_shared;
    if (strcmp(mangled_name, "_ZNSt3__114__shared_count16__release_sharedEv") == 0) return (void*)&hle_libcxx_release_shared;
    return make_trampoline(mangled_name);
}

// ============================================================
//  Statistics dump
// ============================================================
static bool cmp_pair_desc(const std::pair<std::string,uint64_t>& a,
                          const std::pair<std::string,uint64_t>& b) {
    return a.second > b.second;
}

void record_call(const char* mangled_name) {
    if (!mangled_name || !*mangled_name) return;
    std::lock_guard<std::mutex> lk(g_mutex);
    g_counts[mangled_name]++;
    g_total_calls++;
    if (g_modules.find(mangled_name) == g_modules.end()) {
        g_modules[mangled_name] = extract_module(mangled_name);
        g_demangled[mangled_name] = demangle(mangled_name);
    }
}

void dump_stats() {
    std::lock_guard<std::mutex> lk(g_mutex);
    char path[512];

    snprintf(path, sizeof(path), "%s/hle_calls_summary_%s.tsv",
             g_log_dir.c_str(), g_tag.c_str());
    FILE* f = fopen(path, "w");
    if (f) {
        std::vector<std::pair<std::string,uint64_t>> v(g_counts.begin(), g_counts.end());
        std::sort(v.begin(), v.end(), cmp_pair_desc);
        fprintf(f, "# count\tmodule\tmangled\tdemangled\n");
        for (auto& kv : v) {
            fprintf(f, "%lu\t%s\t%s\t%s\n",
                    (unsigned long)kv.second,
                    g_modules[kv.first].c_str(),
                    kv.first.c_str(),
                    g_demangled[kv.first].c_str());
        }
        fclose(f);
        LOGI("hle: wrote %s (%zu symbols)", path, v.size());
    }

    snprintf(path, sizeof(path), "%s/hle_modules_%s.tsv",
             g_log_dir.c_str(), g_tag.c_str());
    f = fopen(path, "w");
    if (f) {
        std::unordered_map<std::string, uint64_t> mod_counts;
        std::unordered_map<std::string, uint64_t> mod_syms;
        for (auto& kv : g_counts) {
            const std::string& m = g_modules[kv.first];
            mod_counts[m] += kv.second;
            mod_syms[m]   += 1;
        }
        std::vector<std::pair<std::string,uint64_t>> v(mod_counts.begin(), mod_counts.end());
        std::sort(v.begin(), v.end(), cmp_pair_desc);
        fprintf(f, "# calls\tsymbols\tmodule\n");
        for (auto& kv : v) {
            fprintf(f, "%lu\t%lu\t%s\n",
                    (unsigned long)kv.second,
                    (unsigned long)mod_syms[kv.first],
                    kv.first.c_str());
        }
        fclose(f);
        LOGI("hle: wrote %s", path);
    }

    LOGI("hle: TOTAL calls = %lu across %zu unique symbols",
         (unsigned long)g_total_calls.load(), g_counts.size());
}

} // namespace hle

// ============================================================
//  Real implementation dispatcher
//  (appended — dispatches known symbols to real code)
// ============================================================
#include "hle_nn_os.h"


// ============================================================
//  HLE NVIDIA NVN & nn::vi Display Subsystem Bridge
// ============================================================
#include "log.h"
#include <cstring>
#include <unordered_map>
#include <dlfcn.h>
#include <cstdio>
#include <cstdint>

static uint32_t s_fake_display_obj = 0x1001;
static uint32_t s_fake_layer_obj   = 0x2002;
static uint64_t s_fake_native_window[32] = {0};
static void* s_active_nvn_window = nullptr;
static void* s_active_nvn_queue  = nullptr;

extern "C" void* hle_heap_allocate(size_t sz, size_t align);

#include <unordered_map>
#include <mutex>

namespace {
struct NvnPoolBuilderState {
    void* device = nullptr;
    void* memory = nullptr;
    size_t size = 0;
    int flags = 0;
};
struct NvnPoolInfo {
    void* memory = nullptr;
    size_t size = 0;
    int flags = 0;
    bool owned = false;
};
struct NvnBufBuilderState {
    void* device = nullptr;
    void* pool = nullptr;
    ptrdiff_t offset = 0;
    size_t size = 0;
};
struct NvnBufInfo {
    void* pool = nullptr;
    ptrdiff_t offset = 0;
    size_t size = 0;
    uint8_t* ptr = nullptr;
};
struct NvnTexBuilderState {
    void* device = nullptr;
    int target = 2; // 2D
    int format = 0x25; // RGBA8
    int width = 1;
    int height = 1;
    int depth = 1;
    int levels = 1;
    int samples = 0;
    int flags = 0;
    ptrdiff_t stride = 0;
    void* pool = nullptr;
    ptrdiff_t offset = 0;
};
struct NvnTexInfo {
    int target = 2;
    int format = 0x25;
    int width = 1;
    int height = 1;
    int depth = 1;
    int levels = 1;
    int flags = 0;
    ptrdiff_t stride = 0;
    void* pool = nullptr;
    ptrdiff_t offset = 0;
    size_t storage_size = 0;
    uint8_t* ptr = nullptr;
};

static std::mutex s_nvn_res_mtx;
static std::unordered_map<const void*, NvnPoolBuilderState> s_pool_builders;
static std::unordered_map<const void*, NvnPoolInfo> s_pools;
static std::unordered_map<const void*, NvnBufBuilderState> s_buf_builders;
static std::unordered_map<const void*, NvnBufInfo> s_buffers;
static std::unordered_map<const void*, NvnTexBuilderState> s_tex_builders;
static std::unordered_map<const void*, NvnTexInfo> s_tex_infos;
static std::unordered_map<int, const void*> s_tex_pool_reg;
static std::unordered_map<const void*, std::vector<uint8_t>> s_decoded_tex_cache;
static std::unordered_map<const void*, int> s_known_rt_tex;
struct FlatTexEntry {
    const void* tex = nullptr;
    int w = 0, h = 0, fmt = 0;
    bool is_rt = false;
    const uint8_t* rgba = nullptr;
    uint32_t gen = 0;
};
static FlatTexEntry s_flat_tex[16384]{};
static uint32_t s_tex_meta_gen = 1;

static size_t nvn_calc_tex_bpp_x2(int fmt) {
    // Verified Switch NVNformat -> bytes*2 per pixel
    switch (fmt) {
        case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: // R8
        case 0x31: // STENCIL8
            return 2;
        case 0x07: case 0x08: case 0x09: case 0x0a: case 0x0b: case 0x0c: // R16 / RG8
        case 0x0d: case 0x0e: case 0x0f: case 0x10: case 0x11: case 0x12:
        case 0x32: // DEPTH16
        case 0x39: case 0x3a: case 0x3b: case 0x3c: // RGBA4/RGB5/RGB565
            return 4;
        case 0x29: case 0x2a: case 0x2b: case 0x2c: case 0x2d: // RGBA16 / RGBA16F
        case 0x36: // DEPTH32F_STENCIL8
            return 16;
        case 0x2e: case 0x2f: case 0x30: // RGBA32
            return 32;
        case 0x41: case 0x42: case 0x45: case 0x46: // RGB_DXT1 / RGBA_DXT1 (linear & sRGB, 0.5 B/px)
        case 0x49: case 0x4a: // BC4 (0.5 B/px)
            return 1;
        case 0x43: case 0x44: case 0x47: case 0x48: // RGBA_DXT3 / RGBA_DXT5 (linear & sRGB, 1 B/px)
        case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f: case 0x50: // BC5 / BC6H / BC7 (1 B/px)
            return 2;
        default: // 0x25 RGBA8, 0x37/0x38 RGBX8/RGBA8_SRGB, 0x33..0x35 DEPTH24/32F
            return 8;
    }
}

static size_t nvn_compute_tex_storage_size(const NvnTexBuilderState& tb) {
    size_t w = (tb.width > 0) ? (size_t)tb.width : 1;
    size_t h = (tb.height > 0) ? (size_t)tb.height : 1;
    size_t d = (tb.depth > 0) ? (size_t)tb.depth : 1;
    size_t bpp_x2 = nvn_calc_tex_bpp_x2(tb.format);

    size_t total_sz = 0;
    int lvls = (tb.levels > 0) ? tb.levels : 1;
    size_t cur_w = w, cur_h = h, cur_d = d;
    for (int l = 0; l < lvls; l++) {
        size_t lvl_bytes = (cur_w * cur_h * cur_d * bpp_x2 + 1) / 2;
        // Align each mip level to Tegra GOB block-linear boundary (512B)
        lvl_bytes = (lvl_bytes + 511ULL) & ~511ULL;
        total_sz += lvl_bytes;
        if (cur_w > 1) cur_w >>= 1;
        if (cur_h > 1) cur_h >>= 1;
        if (cur_d > 1) cur_d >>= 1;
    }
    if (tb.stride > 0 && (size_t)tb.stride * h > total_sz) total_sz = (size_t)tb.stride * h;
    if (tb.target == 4 || tb.target == 5) total_sz *= 6; // cubemap
    // Extra 64KB safety margin only for mipmapped textures (lvls > 1) to prevent pool bloat on single-level video/RTs
    if (lvls > 1) total_sz += 0x10000ULL;
    if (total_sz < 512) total_sz = 512;
    return (lvls > 1) ? ((total_sz + 4095ULL) & ~(size_t)4095ULL) : ((total_sz + 511ULL) & ~(size_t)511ULL);
}
} // namespace

extern "C" {

static void* s_nvn_pool_mapped_buffer = nullptr;
static bool is_in_nvn_pool_locked(uintptr_t addr, size_t len) {
    if (addr < 0x40000000ULL || len == 0) return false;
    for (const auto& kv : s_pools) {
        uintptr_t base = (uintptr_t)kv.second.memory;
        if (base && addr >= base && addr + len <= base + kv.second.size) return true;
    }
    if (s_nvn_pool_mapped_buffer) {
        uintptr_t fb = (uintptr_t)s_nvn_pool_mapped_buffer;
        if (addr >= fb && addr + len <= fb + 0x10000000ULL) return true;
    }
    return false;
}
static bool is_in_nvn_pool(uintptr_t addr, size_t len) {
    if (addr < 0x40000000ULL || len == 0) return false;
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    return is_in_nvn_pool_locked(addr, len);
}
static void* get_fallback_nvn_pool() {
    if (!s_nvn_pool_mapped_buffer) {
        s_nvn_pool_mapped_buffer = hle_heap_allocate(0x10000000ULL, 4096);
        s_active_nvn_pool_addr = s_nvn_pool_mapped_buffer;
        LOGI("[NVN-POOL] >>> Created Fallback 256MB NVN MemoryPool Buffer at %p <<<", s_nvn_pool_mapped_buffer);
    }
    return s_nvn_pool_mapped_buffer;
}

uint32_t nvn_MemoryPoolBuilderSetDefaults(void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_pool_builders[b] = NvnPoolBuilderState{};
    return 1;
}
uint32_t nvn_MemoryPoolBuilderSetDevice(void* b, void* dev) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_pool_builders[b].device = dev;
    return 1;
}
uint32_t nvn_MemoryPoolBuilderSetFlags(void* b, int flags) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_pool_builders[b].flags = flags;
    return 1;
}
uint32_t nvn_MemoryPoolBuilderSetStorage(void* b, void* mem, size_t size) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto& pb = s_pool_builders[b];
    pb.memory = mem;
    pb.size = size;
    static int s_pb_log = 0;
    if (s_pb_log < 12) {
        LOGI("[NVN-POOL-BLD #%d] b=%p mem=%p size=0x%zx flags=0x%x", s_pb_log, b, mem, size, pb.flags);
        s_pb_log++;
    }
    return 1;
}
void* nvn_MemoryPoolBuilderGetMemory(const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_pool_builders.find(b);
    return it != s_pool_builders.end() ? it->second.memory : nullptr;
}
size_t nvn_MemoryPoolBuilderGetSize(const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_pool_builders.find(b);
    return it != s_pool_builders.end() ? it->second.size : 0;
}
int nvn_MemoryPoolBuilderGetFlags(const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_pool_builders.find(b);
    return it != s_pool_builders.end() ? it->second.flags : 0;
}

uint32_t nvn_MemoryPoolInitialize(void* pool, const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    NvnPoolBuilderState pb{};
    auto it = s_pool_builders.find(b);
    if (it != s_pool_builders.end()) pb = it->second;
    NvnPoolInfo info{};
    info.flags = pb.flags;
    info.size = pb.size ? pb.size : 0x1000000ULL;
    if ((uintptr_t)pb.memory >= 0x10000ULL) {
        info.memory = pb.memory;
        info.owned = false;
    } else {
        info.memory = hle_heap_allocate(info.size, 4096);
        info.owned = true;
    }
    s_pools[pool] = info;
    if (!s_active_nvn_pool_addr && info.memory) s_active_nvn_pool_addr = info.memory;
    static int s_pinit_log = 0;
    if (s_pinit_log < 16) {
        LOGI("[NVN-POOL-INIT #%d] pool=%p mem=%p size=0x%zx flags=0x%x owned=%d",
             s_pinit_log, pool, info.memory, info.size, info.flags, (int)info.owned);
        s_pinit_log++;
    }
    return 1;
}
extern "C" void hle_heap_free_real_pub(void* ptr);
void nvn_MemoryPoolFinalize(void* pool) {
    void* to_free = nullptr;
    {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        auto it = s_pools.find(pool);
        if (it != s_pools.end()) {
            if (it->second.owned && it->second.memory) {
                to_free = it->second.memory;
                if (s_active_nvn_pool_addr == to_free) s_active_nvn_pool_addr = nullptr;
            }
            s_pools.erase(it);
        }
    }
    if (to_free) hle_heap_free_real_pub(to_free);
}
void* nvn_MemoryPoolMap(void* pool) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_pools.find(pool);
    if (it != s_pools.end() && it->second.memory) return it->second.memory;
    return get_fallback_nvn_pool();
}
uint64_t nvn_MemoryPoolGetBufferAddress(void* pool) {
    return (uint64_t)nvn_MemoryPoolMap(pool);
}
size_t nvn_MemoryPoolGetSize(const void* pool) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_pools.find(pool);
    return it != s_pools.end() ? it->second.size : 0;
}
int nvn_MemoryPoolGetFlags(const void* pool) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_pools.find(pool);
    return it != s_pools.end() ? it->second.flags : 0;
}
void nvn_MemoryPoolFlushMappedRange(const void*, ptrdiff_t, size_t) {}
void nvn_MemoryPoolInvalidateMappedRange(const void*, ptrdiff_t, size_t) {}

// --- Buffers ---
uint32_t nvn_BufferBuilderSetDefaults(void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_buf_builders[b] = NvnBufBuilderState{};
    return 1;
}
uint32_t nvn_BufferBuilderSetDevice(void* b, void* dev) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_buf_builders[b].device = dev;
    return 1;
}
uint32_t nvn_BufferBuilderSetStorage(void* b, void* pool, ptrdiff_t offset, size_t size) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto& bb = s_buf_builders[b];
    bb.pool = pool;
    bb.offset = offset;
    bb.size = size;
    return 1;
}
void* nvn_BufferBuilderGetMemoryPool(const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_buf_builders.find(b);
    return it != s_buf_builders.end() ? it->second.pool : nullptr;
}
ptrdiff_t nvn_BufferBuilderGetMemoryOffset(const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_buf_builders.find(b);
    return it != s_buf_builders.end() ? it->second.offset : 0;
}
size_t nvn_BufferBuilderGetSize(const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_buf_builders.find(b);
    return it != s_buf_builders.end() ? it->second.size : 0;
}
uint32_t nvn_BufferInitialize(void* buf, const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    NvnBufBuilderState bb{};
    auto it = s_buf_builders.find(b);
    if (it != s_buf_builders.end()) bb = it->second;
    uint8_t* base = nullptr;
    auto pit = s_pools.find(bb.pool);
    if (pit != s_pools.end() && pit->second.memory) base = (uint8_t*)pit->second.memory;
    else base = (uint8_t*)get_fallback_nvn_pool();
    NvnBufInfo bi{bb.pool, bb.offset, bb.size, base + bb.offset};
    s_buffers[buf] = bi;
    static int s_binit_log = 0;
    if (s_binit_log < 16) {
        LOGI("[NVN-BUF-INIT #%d] buf=%p pool=%p off=0x%tx size=0x%zx ptr=%p",
             s_binit_log, buf, bi.pool, bi.offset, bi.size, bi.ptr);
        s_binit_log++;
    }
    return 1;
}
void nvn_BufferFinalize(void* buf) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_buffers.erase(buf);
}
void* nvn_BufferMap(const void* buf) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_buffers.find(buf);
    if (it != s_buffers.end() && it->second.ptr) return it->second.ptr;
    return get_fallback_nvn_pool();
}
uint64_t nvn_BufferGetAddress(const void* buf) {
    return (uint64_t)nvn_BufferMap(buf);
}
size_t nvn_BufferGetSize(const void* buf) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_buffers.find(buf);
    return it != s_buffers.end() ? it->second.size : 0;
}
ptrdiff_t nvn_BufferGetMemoryOffset(const void* buf) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_buffers.find(buf);
    return it != s_buffers.end() ? it->second.offset : 0;
}
void* nvn_BufferGetMemoryPool(const void* buf) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_buffers.find(buf);
    return it != s_buffers.end() ? it->second.pool : nullptr;
}
void nvn_BufferFlushMappedRange(const void*, ptrdiff_t, size_t) {}
void nvn_BufferInvalidateMappedRange(const void*, ptrdiff_t, size_t) {}

// --- Textures ---
uint32_t nvn_TextureBuilderSetDefaults(void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_tex_builders[b] = NvnTexBuilderState{};
    return 1;
}
uint32_t nvn_TextureBuilderSetDevice(void* b, void* dev) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_tex_builders[b].device = dev;
    return 1;
}
uint32_t nvn_TextureBuilderSetTarget(void* b, int target) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_tex_builders[b].target = target;
    return 1;
}
uint32_t nvn_TextureBuilderSetFormat(void* b, int format) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_tex_builders[b].format = format;
    return 1;
}
uint32_t nvn_TextureBuilderSetWidth(void* b, int w) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    if (w > 0) s_tex_builders[b].width = w;
    return 1;
}
uint32_t nvn_TextureBuilderSetHeight(void* b, int h) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    if (h > 0) s_tex_builders[b].height = h;
    return 1;
}
static inline void maybe_scale_rt_720p(NvnTexBuilderState& tb) {
    if (tb.levels <= 1 && tb.format != 0x1 && tb.stride == 0) {
        if (tb.width == 1920 && tb.height == 1080) { tb.width = 1280; tb.height = 720; }
        else if (tb.width == 960 && tb.height == 540) { tb.width = 640; tb.height = 360; }
        else if (tb.width == 480 && tb.height == 270) { tb.width = 320; tb.height = 180; }
        else if (tb.width == 240 && tb.height == 135) { tb.width = 160; tb.height = 90; }
        else if (tb.width == 120 && tb.height == 67)  { tb.width = 80;  tb.height = 45; }
        else if (tb.width == 60  && tb.height == 33)  { tb.width = 40;  tb.height = 22; }
    }
}
uint32_t nvn_TextureBuilderSetDepth(void* b, int d) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    if (d > 0) s_tex_builders[b].depth = d;
    return 1;
}
uint32_t nvn_TextureBuilderSetLevels(void* b, int levels) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    if (levels > 0) s_tex_builders[b].levels = levels;
    return 1;
}
uint32_t nvn_TextureBuilderSetSamples(void* b, int samples) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_tex_builders[b].samples = samples;
    return 1;
}
uint32_t nvn_TextureBuilderSetFlags(void* b, int flags) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_tex_builders[b].flags = flags;
    return 1;
}
uint32_t nvn_TextureBuilderSetStride(void* b, ptrdiff_t stride) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_tex_builders[b].stride = stride;
    return 1;
}
uint32_t nvn_TextureBuilderSetSize1D(void* b, int w) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto& tb = s_tex_builders[b];
    if (w > 0) tb.width = w;
    tb.height = 1; tb.depth = 1;
    return 1;
}
uint32_t nvn_TextureBuilderSetSize2D(void* b, int w, int h) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto& tb = s_tex_builders[b];
    if (tb.levels <= 1 && (tb.format == 0 || tb.format == 0x25 || tb.format == 0x35 || tb.format == 0xa || tb.format == 0xd || tb.format == 0x5 || tb.format == 0x99)) {
        if (w == 1920 && h == 1080) { w = 1280; h = 720; }
        else if (w == 960 && h == 540) { w = 640; h = 360; }
        else if (w == 480 && h == 270) { w = 320; h = 180; }
        else if (w == 240 && h == 135) { w = 160; h = 90; }
        else if (w == 120 && h == 67)  { w = 80;  h = 45; }
        else if (w == 60  && h == 33)  { w = 40;  h = 22; }
    }
    if (w > 0) tb.width = w;
    if (h > 0) tb.height = h;
    return 1;
}
uint32_t nvn_TextureBuilderSetSize3D(void* b, int w, int h, int d) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto& tb = s_tex_builders[b];
    if (w > 0) tb.width = w;
    if (h > 0) tb.height = h;
    if (d > 0) tb.depth = d;
    return 1;
}
extern "C" uint32_t nvn_TextureBuilderSetStorage(void* b, void* pool, size_t offset) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto& tb = s_tex_builders[b];
    tb.pool = pool;
    tb.offset = (ptrdiff_t)offset;
    return 1;
}
int nvn_TextureBuilderGetWidth(const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_builders.find(b);
    return it != s_tex_builders.end() ? it->second.width : 1;
}
int nvn_TextureBuilderGetHeight(const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_builders.find(b);
    return it != s_tex_builders.end() ? it->second.height : 1;
}
int nvn_TextureBuilderGetDepth(const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_builders.find(b);
    return it != s_tex_builders.end() ? it->second.depth : 1;
}
int nvn_TextureBuilderGetLevels(const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_builders.find(b);
    return it != s_tex_builders.end() ? it->second.levels : 1;
}
int nvn_TextureBuilderGetFormat(const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_builders.find(b);
    return it != s_tex_builders.end() ? it->second.format : 0x25;
}
int nvn_TextureBuilderGetTarget(const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_builders.find(b);
    return it != s_tex_builders.end() ? it->second.target : 2;
}
ptrdiff_t nvn_TextureBuilderGetStride(const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_builders.find(b);
    return it != s_tex_builders.end() ? it->second.stride : 0;
}
void* nvn_TextureBuilderGetMemoryPool(const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_builders.find(b);
    return it != s_tex_builders.end() ? it->second.pool : nullptr;
}
ptrdiff_t nvn_TextureBuilderGetMemoryOffset(const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_builders.find(b);
    return it != s_tex_builders.end() ? it->second.offset : 0;
}
size_t nvn_TextureBuilderGetStorageAlignment(const void* b) {
    return 512;
}
size_t nvn_TextureBuilderGetStorageSize(const void* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_builders.find(b);
    if (it == s_tex_builders.end()) return 4096;
    maybe_scale_rt_720p(it->second);
    return nvn_compute_tex_storage_size(it->second);
}

uint32_t nvn_TextureInitialize(void* tex, void* b) {
    {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    NvnTexBuilderState tb{};
    auto it = s_tex_builders.find(b);
    if (it != s_tex_builders.end()) {
        maybe_scale_rt_720p(it->second);
        tb = it->second;
    }

    uint8_t* mapped_base = nullptr;
    auto pit = s_pools.find(tb.pool);
    if (pit != s_pools.end() && pit->second.memory) mapped_base = (uint8_t*)pit->second.memory;
    else mapped_base = (uint8_t*)get_fallback_nvn_pool();

    NvnTexInfo ti{};
    ti.target = tb.target;
    ti.format = tb.format;
    ti.width = tb.width;
    ti.height = tb.height;
    ti.depth = tb.depth;
    ti.levels = tb.levels;
    ti.flags = tb.flags;
    ti.stride = tb.stride;
    ti.pool = tb.pool;
    ti.offset = tb.offset;
    ti.storage_size = nvn_compute_tex_storage_size(tb);
    ti.ptr = mapped_base + tb.offset;
    s_tex_infos[tex] = ti;
    s_decoded_tex_cache.erase(tex);
    s_known_rt_tex.erase(tex);
    for (size_t i = 0; i < 16384; i++) {
        if (s_flat_tex[i].tex == tex) {
            s_flat_tex[i].tex = nullptr;
            s_flat_tex[i].gen = 0;
        }
    }
    s_tex_meta_gen++;

    static int s_tinit_log = 0;
    if (s_tinit_log < 80) {
        LOGI("[NVN-TEXTURE #%d] tex=%p %dx%dx%d fmt=0x%x target=%d lvl=%d pool=%p off=0x%tx sz=0x%zx ptr=%p",
             s_tinit_log, tex, ti.width, ti.height, ti.depth, ti.format, ti.target, ti.levels,
             ti.pool, ti.offset, ti.storage_size, ti.ptr);
        s_tinit_log++;
    }
    }
    if (tex) nvn_vk::retire_texture((uint64_t)(uintptr_t)tex);
    return 1;
}
void nvn_TextureFinalize(void* tex) {
    {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        s_tex_infos.erase(tex);
        s_decoded_tex_cache.erase(tex);
        s_known_rt_tex.erase(tex);
        for (size_t i = 0; i < 16384; i++) {
            if (s_flat_tex[i].tex == tex) {
                s_flat_tex[i].tex = nullptr;
                s_flat_tex[i].gen = 0;
            }
        }
        s_tex_meta_gen++;
    }
    if (tex) nvn_vk::retire_texture((uint64_t)(uintptr_t)tex);
}
int nvn_TextureGetWidth(const void* tex) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_infos.find(tex);
    return it != s_tex_infos.end() ? it->second.width : 1280;
}
int nvn_TextureGetHeight(const void* tex) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_infos.find(tex);
    return it != s_tex_infos.end() ? it->second.height : 720;
}
int nvn_TextureGetDepth(const void* tex) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_infos.find(tex);
    return it != s_tex_infos.end() ? it->second.depth : 1;
}
int nvn_TextureGetLevels(const void* tex) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_infos.find(tex);
    return it != s_tex_infos.end() ? it->second.levels : 1;
}
int nvn_TextureGetFormat(const void* tex) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_infos.find(tex);
    return it != s_tex_infos.end() ? it->second.format : 0x25;
}
int nvn_TextureGetTarget(const void* tex) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_infos.find(tex);
    return it != s_tex_infos.end() ? it->second.target : 2;
}
ptrdiff_t nvn_TextureGetStride(const void* tex) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_infos.find(tex);
    return it != s_tex_infos.end() ? it->second.stride : 0;
}
size_t nvn_TextureGetStorageSize(const void* tex) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_infos.find(tex);
    return it != s_tex_infos.end() ? it->second.storage_size : 4096;
}
void* nvn_TextureGetMemoryPool(const void* tex) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_infos.find(tex);
    return it != s_tex_infos.end() ? it->second.pool : nullptr;
}
ptrdiff_t nvn_TextureGetMemoryOffset(const void* tex) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_infos.find(tex);
    return it != s_tex_infos.end() ? it->second.offset : 0;
}

struct NvnCopyRegion {
    int xoffset, yoffset, zoffset;
    int width, height, depth;
};

void nvn_TextureWriteTexels(const void* tex, const void* view, const NvnCopyRegion* region, const void* data) {
    static int s_wt_log = 0;
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_infos.find(tex);
    if (s_wt_log < 24) {
        LOGI("[NVN-XRAY-TEXWRITE #%d] tex=%p reg=(%d,%d,%dx%d) data=%p dst=%p",
             s_wt_log, tex,
             region ? region->xoffset : -1, region ? region->yoffset : -1,
             region ? region->width : -1, region ? region->height : -1,
             data, (it != s_tex_infos.end() ? it->second.ptr : nullptr));
        s_wt_log++;
    }
    if (it != s_tex_infos.end() && it->second.ptr && data && region && region->width > 0 && region->height > 0) {
        size_t bpp_x2 = nvn_calc_tex_bpp_x2(it->second.format);
        size_t row_bytes = ((size_t)region->width * bpp_x2 + 1) / 2;
        size_t dst_stride = ((size_t)it->second.width * bpp_x2 + 1) / 2;
        if (region->xoffset == 0 && region->yoffset == 0 && region->width == it->second.width) {
            size_t total = row_bytes * (size_t)region->height;
            if (total <= it->second.storage_size) memcpy(it->second.ptr, data, total);
        } else if (region->xoffset >= 0 && region->yoffset >= 0 && dst_stride > 0) {
            size_t x_off_bytes = ((size_t)region->xoffset * bpp_x2) / 2;
            for (int y = 0; y < region->height && (region->yoffset + y) < it->second.height; y++) {
                size_t doff = (size_t)(region->yoffset + y) * dst_stride + x_off_bytes;
                if (doff + row_bytes <= it->second.storage_size) {
                    memcpy(it->second.ptr + doff, (const uint8_t*)data + (size_t)y * row_bytes, row_bytes);
                }
            }
        }
        s_decoded_tex_cache.erase(tex);
        for (size_t i = 0; i < 16384; i++) {
            if (s_flat_tex[i].tex == tex) { s_flat_tex[i].gen = 0; }
        }
        s_tex_meta_gen++;
        nvn_vk::invalidate_tex_cache((uint64_t)(uintptr_t)tex);
    }
}

static ptrdiff_t s_copy_row_stride = 0;
static ptrdiff_t s_copy_img_stride = 0;
void nvn_CmdSetCopyRowStride(void*, ptrdiff_t s) { s_copy_row_stride = s; }
void nvn_CmdSetCopyImageStride(void*, ptrdiff_t s) { s_copy_img_stride = s; }
ptrdiff_t nvn_CmdGetCopyRowStride(const void*) { return s_copy_row_stride; }
ptrdiff_t nvn_CmdGetCopyImageStride(const void*) { return s_copy_img_stride; }

void nvn_TextureWriteTexelsStrided(const void* tex, const void* view, const NvnCopyRegion* region,
                                   const void* data, ptrdiff_t rowStride, ptrdiff_t imageStride) {
    static int s_wts_log = 0;
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_infos.find(tex);
    if (s_wts_log < 24) {
        LOGI("[NVN-XRAY-TEXWRITESTR #%d] tex=%p (%dx%d fmt=0x%x) reg=(%d,%d,%dx%d) rowStr=%td imgStr=%td data=%p dst=%p",
             s_wts_log, tex,
             it != s_tex_infos.end() ? it->second.width : 0,
             it != s_tex_infos.end() ? it->second.height : 0,
             it != s_tex_infos.end() ? it->second.format : 0,
             region ? region->xoffset : -1, region ? region->yoffset : -1,
             region ? region->width : -1, region ? region->height : -1,
             rowStride, imageStride, data, it != s_tex_infos.end() ? it->second.ptr : nullptr);
        s_wts_log++;
    }
    if (it != s_tex_infos.end() && it->second.ptr && data && region && region->width > 0 && region->height > 0) {
        size_t bpp_x2 = nvn_calc_tex_bpp_x2(it->second.format);
        size_t row_bytes = ((size_t)region->width * bpp_x2 + 1) / 2;
        size_t dst_stride = ((size_t)it->second.width * bpp_x2 + 1) / 2;
        size_t src_stride = (rowStride > 0) ? (size_t)rowStride : row_bytes;
        size_t x_off_bytes = (region->xoffset > 0) ? (((size_t)region->xoffset * bpp_x2) / 2) : 0;
        for (int y = 0; y < region->height && (region->yoffset + y) < it->second.height; y++) {
            size_t doff = (size_t)(region->yoffset + y) * dst_stride + x_off_bytes;
            if (doff + row_bytes <= it->second.storage_size) {
                memcpy(it->second.ptr + doff, (const uint8_t*)data + (size_t)y * src_stride, row_bytes);
            }
        }
        s_decoded_tex_cache.erase(tex);
        for (size_t i = 0; i < 16384; i++) {
            if (s_flat_tex[i].tex == tex) { s_flat_tex[i].gen = 0; }
        }
        s_tex_meta_gen++;
        nvn_vk::invalidate_tex_cache((uint64_t)(uintptr_t)tex);
    }
}

void nvn_TexturePoolRegisterTexture(const void* texPool, int id, const void* tex, const void* view) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_tex_pool_reg[id] = tex;
    if ((uint32_t)id < 16384u) s_flat_tex[id].gen = 0;
    static int s_reg_log = 0;
    if (s_reg_log < 20) {
        auto it = s_tex_infos.find(tex);
        LOGI("[NVN-TEXPOOL-REG #%d] pool=%p id=%d tex=%p (%dx%d fmt=0x%x)",
             s_reg_log, texPool, id, tex,
             it != s_tex_infos.end() ? it->second.width : 0,
             it != s_tex_infos.end() ? it->second.height : 0,
             it != s_tex_infos.end() ? it->second.format : 0);
        s_reg_log++;
    }
}

uint64_t nvn_DeviceGetTextureHandle(const void* dev, int texID, int smpID) {
    return (1ULL << 63) | ((uint64_t)(smpID & 0xFFFFF) << 20) | (uint64_t)(texID & 0xFFFFF);
}
uint64_t nvn_DeviceGetSeparateTextureHandle(const void* dev, int texID) {
    return (1ULL << 62) | (uint64_t)(texID & 0xFFFFFFFFU);
}
uint64_t nvn_DeviceGetSeparateSamplerHandle(const void* dev, int smpID) {
    return (1ULL << 61) | (uint64_t)(smpID & 0xFFFFFFFFU);
}

uint64_t nvn_generic_stub(uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
    return 1;
}

uint32_t nvn_QueueGetError(void* queue, void* info) {
    return 0; // NVN_QUEUE_GET_ERROR_RESULT_GPU_NO_ERROR
}

uint32_t nvn_DeviceInitialize(void* device, void* builder) {
    if (device) g_active_nvn_device = device;
    LOGI("[NVN-HLE] >>> nvnDeviceInitialize(device=%p, builder=%p) -> SUCCESS (1) <<<", device, builder);
    nvn_vk::init();
    return 1;
}

uint32_t nvn_QueueInitialize(void* queue, void* builder) {
    s_active_nvn_queue = queue;
    LOGI("[NVN-HLE] >>> nvnQueueInitialize(queue=%p) -> REGISTERED ACTIVE! <<<", queue);
    return 1;
}

void nvn_DeviceGetInteger(void* device, int param, int* out_val) {
    int res = 0;
    switch (param) {
        case 0: res = 1; break;      // NVN_DEVICE_INFO_API_MAJOR_VERSION
        case 1: res = 15; break;     // NVN_DEVICE_INFO_API_MINOR_VERSION
        case 2: res = 14; break;     // NVN_DEVICE_INFO_UNIFORM_BUFFER_BINDINGS_PER_STAGE
        case 3: res = 65536; break;  // NVN_DEVICE_INFO_MAX_UNIFORM_BUFFER_SIZE
        case 4: res = 256; break;    // NVN_DEVICE_INFO_UNIFORM_BUFFER_ALIGNMENT
        case 5: res = 8; break;      // NVN_DEVICE_INFO_COLOR_BUFFER_BINDINGS
        case 6: res = 16; break;     // NVN_DEVICE_INFO_VERTEX_BUFFER_BINDINGS
        case 7: res = 4; break;      // NVN_DEVICE_INFO_TRANSFORM_FEEDBACK_BUFFER_BINDINGS
        case 8: res = 16; break;     // NVN_DEVICE_INFO_SHADER_STORAGE_BUFFER_BINDINGS_PER_STAGE
        case 9: res = 32; break;     // NVN_DEVICE_INFO_TEXTURE_BINDINGS_PER_STAGE
        case 10: res = 16; break;    // NVN_DEVICE_INFO_COUNTER_ALIGNMENT
        default: res = 256; break;
    }
    if (out_val) *out_val = res;
}

int nvn_WindowAcquireTexture(void* window, void* sync, int* out_idx) {
    static uint64_t s_nvn_acquired_frames = 0;
    int cnt = (s_nvn_texture_count > 0 && s_nvn_texture_count <= 4) ? s_nvn_texture_count : 2;
    int idx = (int)(s_nvn_acquired_frames % (uint64_t)cnt);
    s_nvn_acquired_frames++;
    if (out_idx) *out_idx = idx;
    if (s_nvn_acquired_frames <= 10 || s_nvn_acquired_frames % 120 == 0) {
        LOGI("[NVN-ACQUIRE-TEX] >>> WindowAcquireTexture #%lu -> Buffer index %d (cnt=%d) <<<",
             (unsigned long)s_nvn_acquired_frames, idx, cnt);
    }
    return 0;
}

static uint64_t s_cmd_clear_cnt = 0;
static uint64_t s_cmd_draw_cnt = 0;
static std::atomic<uint64_t> s_cnt_da{0}, s_cnt_de{0}, s_cnt_debv{0}, s_cnt_dei{0}, s_cnt_dai{0}, s_cnt_deind{0}, s_cnt_daind{0}, s_cnt_dtex{0}, s_cnt_dgen{0};
static uint64_t s_cmd_rt_cnt = 0;
static uint64_t s_cmd_copy_cnt = 0;
static uint64_t s_cmd_begin_cnt = 0;
static uint64_t s_cmd_end_cnt = 0;
static uint64_t s_cmd_prog_cnt = 0;
static bool g_menu_xray = false;
static uint64_t g_video_end_frame = 0;
static bool s_video_active = false;
static uint32_t s_last_clear_rgba[4] = {0, 0, 0, 0};
static std::atomic<bool> g_ac2_launched_from_param{false};
static const char* kLaunchParamPath = "/sdcard/ac2/save/launch_param.bin";

struct NvnShaderData {
    uint64_t data;
    const void* control;
};

struct HleProgInfo {
    uint64_t vs_data = 0;
    const void* vs_ctrl = nullptr;
    uint64_t fs_data = 0;
    const void* fs_ctrl = nullptr;
    uint64_t cs_data = 0;
    const void* cs_ctrl = nullptr;
};
struct HleCmdState {
    const void* rt_c0 = nullptr;
    int rt_num_colors = 0;
    const void* rt_colors[4] = {};
    const void* rt_depth = nullptr;
    int rt_w = 0, rt_h = 0, rt_fmt = 0;
    const void* prog = nullptr;
    uint64_t vb_addr[8] = {};
    size_t vb_size[8] = {};
    uint32_t vattr[16] = {};
    uint32_t vstrm[8] = {};
    uint64_t ub_addr[2][16] = {};
    size_t ub_size[2][16] = {};
    int tex_id[2][16] = {{-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1},{-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1}};
    float vp[4] = {0, 0, 0, 0};
    float vp_depth[2] = {0.0f, 1.0f};
    bool has_scissor = false;
    int32_t scissor[4] = {0, 0, 0, 0};
    uint32_t color_state = 0;
    uint32_t chan_mask = 0xFFFFFFFFu;
    uint64_t blend_state = 0x0000010101020102ULL;
    float blend_color[4] = {0, 0, 0, 0};
    uint64_t ds_state = 0x73ULL;
    uint32_t poly_state = 0x210u;
    bool color_bound = false, blend_bound = false, ds_bound = false, poly_bound = false;
};
struct FastCbStateMap {
    struct Slot { const void* k = nullptr; HleCmdState* v = nullptr; };
    const void* last_k = nullptr;
    HleCmdState* last_v = nullptr;
    Slot fast[128]{};
    std::unordered_map<const void*, HleCmdState*> backing;
    ~FastCbStateMap() { for (auto& kv : backing) delete kv.second; }
    HleCmdState& operator[](const void* k) {
        if (k == last_k && last_v) return *last_v;
        uint32_t h = (uint32_t)(((uintptr_t)k * 11400714819323198485ULL) >> 57) & 127u;
        if (fast[h].k == k && fast[h].v) { last_k = k; last_v = fast[h].v; return *fast[h].v; }
        HleCmdState*& p = backing[k];
        if (!p) p = new HleCmdState();
        fast[h] = {k, p};
        last_k = k; last_v = p;
        return *p;
    }
};
static std::unordered_map<const void*, HleProgInfo> s_progs;
static FastCbStateMap s_cb_states;

void nvn_VertexAttribStateSetDefaults(uint32_t* a) { if (a) *a = 0; }
void nvn_VertexAttribStateSetFormat(uint32_t* a, int fmt, ptrdiff_t relOff) {
    if (a) *a = (*a & 0xFF000000u) | ((uint32_t)(relOff & 0xFF) << 16) | (uint32_t)(fmt & 0xFFFF);
}
void nvn_VertexAttribStateSetStreamIndex(uint32_t* a, int idx) {
    if (a) *a = (*a & 0x00FFFFFFu) | ((uint32_t)(idx & 0xFF) << 24);
}
void nvn_VertexAttribStateGetFormat(const uint32_t* a, int* fmt, ptrdiff_t* relOff) {
    uint32_t v = a ? *a : 0;
    if (fmt) *fmt = (int)(v & 0xFFFFu);
    if (relOff) *relOff = (ptrdiff_t)((v >> 16) & 0xFFu);
}
int nvn_VertexAttribStateGetStreamIndex(const uint32_t* a) {
    return a ? (int)((*a >> 24) & 0xFFu) : 0;
}

// NVN ColorState (4B), BlendState (8B), DepthStencilState (8B), PolygonState (4B)
void nvn_ColorStateSetDefaults(uint32_t* c) { if (c) *c = (8u << 8); }
void nvn_ColorStateSetBlendEnable(uint32_t* c, int idx, int en) {
    if (!c || idx < 0 || idx >= 8) return;
    if (en) *c |= (1u << idx); else *c &= ~(1u << idx);
}
void nvn_ColorStateSetAlphaTest(uint32_t* c, int f) { if (c) *c = (*c & ~0xFF00u) | (((uint32_t)f & 0xFFu) << 8); }
void nvn_ColorStateSetLogicOp(uint32_t* c, int op) { if (c) *c = (*c & ~0xFF0000u) | (((uint32_t)op & 0xFFu) << 16); }
int nvn_ColorStateGetBlendEnable(const uint32_t* c, int idx) { return (c && idx >= 0 && idx < 8) ? (int)((*c >> idx) & 1u) : 0; }
int nvn_ColorStateGetAlphaTest(const uint32_t* c) { return c ? (int)((*c >> 8) & 0xFFu) : 8; }
int nvn_ColorStateGetLogicOp(const uint32_t* c) { return c ? (int)((*c >> 16) & 0xFFu) : 0; }

void nvn_BlendStateSetDefaults(uint64_t* b) {
    if (b) *b = 2ULL | (1ULL << 8) | (2ULL << 16) | (1ULL << 24) | (1ULL << 32) | (1ULL << 40);
}
void nvn_BlendStateSetBlendTarget(uint64_t* b, int t) { if (b) *b = (*b & ~(0xFFULL << 48)) | (((uint64_t)t & 0xFFULL) << 48); }
void nvn_BlendStateSetBlendFunc(uint64_t* b, int sr, int dr, int sa, int da) {
    if (!b) return;
    *b = (*b & ~0xFFFFFFFFULL) | (uint64_t)(sr & 0xFF) | ((uint64_t)(dr & 0xFF) << 8) |
         ((uint64_t)(sa & 0xFF) << 16) | ((uint64_t)(da & 0xFF) << 24);
}
void nvn_BlendStateSetBlendEquation(uint64_t* b, int er, int ea) {
    if (!b) return;
    *b = (*b & ~(0xFFFFULL << 32)) | (((uint64_t)(er & 0xFF)) << 32) | (((uint64_t)(ea & 0xFF)) << 40);
}
int nvn_BlendStateGetBlendTarget(const uint64_t* b) { return b ? (int)((*b >> 48) & 0xFFULL) : 0; }
void nvn_BlendStateGetBlendFunc(const uint64_t* b, int* sr, int* dr, int* sa, int* da) {
    uint64_t v = b ? *b : 0x01020102ULL;
    if (sr) *sr = (int)(v & 0xFF); if (dr) *dr = (int)((v >> 8) & 0xFF);
    if (sa) *sa = (int)((v >> 16) & 0xFF); if (da) *da = (int)((v >> 24) & 0xFF);
}
void nvn_BlendStateGetBlendEquation(const uint64_t* b, int* er, int* ea) {
    uint64_t v = b ? *b : 0x0000010100000000ULL;
    if (er) *er = (int)((v >> 32) & 0xFF); if (ea) *ea = (int)((v >> 40) & 0xFF);
}

void nvn_DepthStencilStateSetDefaults(uint64_t* d) { if (d) *d = (1ULL << 1) | (2ULL << 4); }
void nvn_DepthStencilStateSetDepthTestEnable(uint64_t* d, int en) { if (d) { if (en) *d |= 1ULL; else *d &= ~1ULL; } }
void nvn_DepthStencilStateSetDepthWriteEnable(uint64_t* d, int en) { if (d) { if (en) *d |= 2ULL; else *d &= ~2ULL; } }
void nvn_DepthStencilStateSetDepthFunc(uint64_t* d, int f) { if (d) *d = (*d & ~0xF0ULL) | (((uint64_t)f & 0xFULL) << 4); }
void nvn_DepthStencilStateSetStencilTestEnable(uint64_t* d, int en) { if (d) { if (en) *d |= 4ULL; else *d &= ~4ULL; } }
void nvn_DepthStencilStateSetStencilFunc(uint64_t*, int, int) {}
void nvn_DepthStencilStateSetStencilOp(uint64_t*, int, int, int, int) {}
int nvn_DepthStencilStateGetDepthTestEnable(const uint64_t* d) { return d ? (int)(*d & 1ULL) : 0; }
int nvn_DepthStencilStateGetDepthWriteEnable(const uint64_t* d) { return d ? (int)((*d >> 1) & 1ULL) : 1; }
int nvn_DepthStencilStateGetDepthFunc(const uint64_t* d) { return d ? (int)((*d >> 4) & 0xFULL) : 2; }
int nvn_DepthStencilStateGetStencilTestEnable(const uint64_t* d) { return d ? (int)((*d >> 2) & 1ULL) : 0; }

void nvn_PolygonStateSetDefaults(uint32_t* p) { if (p) *p = (1u << 4) | (2u << 8); }
void nvn_PolygonStateSetCullFace(uint32_t* p, int f) { if (p) *p = (*p & ~0xFu) | ((uint32_t)f & 0xFu); }
void nvn_PolygonStateSetFrontFace(uint32_t* p, int f) { if (p) *p = (*p & ~0xF0u) | (((uint32_t)f & 0xFu) << 4); }
void nvn_PolygonStateSetPolygonMode(uint32_t* p, int m) { if (p) *p = (*p & ~0xF00u) | (((uint32_t)m & 0xFu) << 8); }
void nvn_PolygonStateSetPolygonOffsetEnables(uint32_t*, int) {}
int nvn_PolygonStateGetCullFace(const uint32_t* p) { return p ? (int)(*p & 0xFu) : 0; }
int nvn_PolygonStateGetFrontFace(const uint32_t* p) { return p ? (int)((*p >> 4) & 0xFu) : 1; }
int nvn_PolygonStateGetPolygonMode(const uint32_t* p) { return p ? (int)((*p >> 8) & 0xFu) : 2; }
void nvn_VertexStreamStateSetDefaults(uint32_t* s) { if (s) *s = 0; }
void nvn_VertexStreamStateSetStride(uint32_t* s, ptrdiff_t stride) {
    if (s) *s = (*s & 0xFFFF0000u) | (uint32_t)(stride & 0xFFFFu);
}
void nvn_VertexStreamStateSetDivisor(uint32_t* s, int div) {
    if (s) *s = (*s & 0x0000FFFFu) | ((uint32_t)(div & 0xFFFFu) << 16);
}
ptrdiff_t nvn_VertexStreamStateGetStride(const uint32_t* s) {
    return s ? (ptrdiff_t)(*s & 0xFFFFu) : 0;
}
int nvn_VertexStreamStateGetDivisor(const uint32_t* s) {
    return s ? (int)((*s >> 16) & 0xFFFFu) : 0;
}

uint32_t nvn_ProgramInitialize(void* prog, void* dev) {
    return 1;
}

static void dump_nvn_shader_to_disk(void* prog, int stage_idx, int count, uint64_t d, const void* ctrl_ptr) {
    if (d < 0x40000000ULL || d >= 0x8000000000ULL) return;
    const uint32_t* uc = (const uint32_t*)d;
    bool has_hdr = (uc[0] == 0x12345678u);
    uint32_t sph0 = has_hdr ? uc[12] : uc[0];
    const char* st_name = "unk";
    if (has_hdr) {
        uint32_t st_bits = (sph0 >> 10) & 0xFu;
        if (st_bits == 1) st_name = "vs";
        else if (st_bits == 2) st_name = "tcs";
        else if (st_bits == 3) st_name = "tes";
        else if (st_bits == 4) st_name = "gs";
        else if (st_bits == 5) st_name = "fs";
        else st_name = "gfx";
    } else {
        if ((sph0 & 0xFFFFu) == 0x0461u) st_name = "vs";
        else if ((sph0 & 0xFFFFu) == 0x5462u || (sph0 & 0xFFFFu) == 0xd462u) st_name = "fs";
        else st_name = "cs";
    }

    const uint8_t* cb = (const uint8_t*)ctrl_ptr;
    bool has_ctrl = ((uintptr_t)cb >= 0x40000000ULL && (uintptr_t)cb < 0x8000000000ULL &&
                     *(const uint32_t*)cb == 0x98761234u);
    uint32_t ctrl_sz = 0, code_sz = 0, const_sz = 0, alloc_sz = 0, hdr_off = 0;
    if (has_ctrl) {
        uint32_t csz = *(const uint32_t*)(cb + 0x20);
        ctrl_sz = (csz >= 0x80u && csz <= 0x10000u) ? csz : 0x880u;
        code_sz = *(const uint32_t*)(cb + 0x6f8);
        const_sz = *(const uint32_t*)(cb + 0x6fc);
        alloc_sz = *(const uint32_t*)(cb + 0x704);
        hdr_off = *(const uint32_t*)(cb + 0x708);
    }
    uint32_t prefix = has_hdr ? 0x30u : 0u;
    uint32_t min_sz = prefix + code_sz + const_sz;
    uint32_t data_sz = (min_sz >= 0x40u && min_sz <= 262144u) ? min_sz : 4096u;

    const uint8_t* bytes = (const uint8_t*)d;
    uint64_t h = 14695981039346656037ULL;
    for (uint32_t k = 0; k < data_sz; k++) {
        h ^= bytes[k];
        h *= 1099511628211ULL;
    }

    static std::unordered_map<uint64_t, int> s_seen_hashes;
    if (s_seen_hashes.find(h) != s_seen_hashes.end()) return;
    s_seen_hashes[h] = 1;

    mkdir("/sdcard/Download/ac2_shaders", 0777);
    char bin_path[256], ctrl_path[256];
    snprintf(bin_path, sizeof(bin_path), "/sdcard/Download/ac2_shaders/sh_%s_%016llx.bin",
             st_name, (unsigned long long)h);
    snprintf(ctrl_path, sizeof(ctrl_path), "/sdcard/Download/ac2_shaders/sh_%s_%016llx.ctrl",
             st_name, (unsigned long long)h);

    struct stat st_buf{};
    if (stat(bin_path, &st_buf) == 0) return;

    FILE* fb = fopen(bin_path, "wb");
    if (fb) {
        fwrite(bytes, 1, data_sz, fb);
        fclose(fb);
    }
    if (has_ctrl && ctrl_sz > 0) {
        FILE* fc = fopen(ctrl_path, "wb");
        if (fc) {
            fwrite(cb, 1, ctrl_sz, fc);
            fclose(fc);
        }
    }
    FILE* fm = fopen("/sdcard/Download/ac2_shaders/manifest.tsv", "a");
    if (fm) {
        fprintf(fm, "%s\t%016llx\t%08x\t0x%lx\t0x%x\t0x%x\t0x%x\t0x%x\t0x%x\t%d\t%p\t%d/%d\n",
                st_name, (unsigned long long)h, sph0, (unsigned long)d, data_sz,
                code_sz, const_sz, alloc_sz, hdr_off, has_hdr ? 1 : 0, prog, stage_idx, count);
        fclose(fm);
    }
    LOGI("[NVN-SHCAPTURE] stage=%s hash=%016llx sph0=%08x data_sz=0x%x(code=0x%x,const=0x%x,alloc=0x%x,off=0x%x) ctrl_sz=0x%x hdr=%d",
         st_name, (unsigned long long)h, sph0, data_sz, code_sz, const_sz, alloc_sz, hdr_off, ctrl_sz, has_hdr ? 1 : 0);
}

uint32_t nvn_ProgramSetShaders(void* prog, int count, const NvnShaderData* stages) {
    static int s_sh_log = 0;
    if (stages && count > 0) {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        for (int i = 0; i < count && i < 6; i++) {
            dump_nvn_shader_to_disk(prog, i, count, stages[i].data, stages[i].control);
        }
    }
    {
        static std::unordered_map<uint64_t, int> s_dumped_sh;
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        if (stages && count > 0 && s_dumped_sh.size() < 64) {
            for (int i = 0; i < count && i < 6; i++) {
                uint64_t d = stages[i].data;
                if (d >= 0x40000000ULL && s_dumped_sh.find(d) == s_dumped_sh.end()) {
                    int id = (int)s_dumped_sh.size();
                    s_dumped_sh[d] = id;
                    const uint32_t* uc = (const uint32_t*)d;
                    int off = (uc[0] == 0x12345678) ? 32 : 0; // +0x80 skips 0x30 container + 0x50 SPH!
                    LOGI("[NVN-SHDUMP #%d] prog=%p st=%d data=0x%lx sph0=%08x sass=%08x %08x %08x %08x %08x %08x %08x %08x | %08x %08x %08x %08x %08x %08x %08x %08x",
                         id, prog, i, (unsigned long)d, uc[0] == 0x12345678 ? uc[12] : uc[0],
                         uc[off+0], uc[off+1], uc[off+2], uc[off+3], uc[off+4], uc[off+5], uc[off+6], uc[off+7],
                         uc[off+8], uc[off+9], uc[off+10], uc[off+11], uc[off+12], uc[off+13], uc[off+14], uc[off+15]);
                }
            }
        }
    }
    if (stages && count > 0) {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        HleProgInfo& pi = s_progs[prog];
        for (int i = 0; i < count && i < 6; i++) {
            uint64_t d = stages[i].data;
            if (d >= 0x40000000ULL) {
                const uint32_t* uc = (const uint32_t*)d;
                uint32_t sph0 = (uc[0] == 0x12345678) ? uc[12] : uc[0];
                if ((sph0 & 0xFFFFu) == 0x0461u) { pi.vs_data = d; pi.vs_ctrl = stages[i].control; }
                else if ((sph0 & 0xFFFFu) == 0x5462u || (sph0 & 0xFFFFu) == 0xd462u) { pi.fs_data = d; pi.fs_ctrl = stages[i].control; }
                else if (i == 0) { pi.cs_data = d; pi.cs_ctrl = stages[i].control; }
            }
        }
    }
    if (s_sh_log < 16 && stages && count > 0) {
        for (int i = 0; i < count && i < 6; i++) {
            uint64_t d = stages[i].data;
            const uint32_t* ctrl = (const uint32_t*)stages[i].control;
            uint32_t c[8] = {0};
            if ((uintptr_t)ctrl >= 0x40000000ULL && (uintptr_t)ctrl < 0x8000000000ULL) {
                for (int k = 0; k < 8; k++) c[k] = ctrl[k];
            }
            uint32_t u[8] = {0};
            if (d >= 0x40000000ULL && d < 0x8000000000ULL) {
                const uint32_t* uc = (const uint32_t*)d;
                for (int k = 0; k < 8; k++) u[k] = (uc[0] == 0x12345678) ? uc[12 + k] : uc[k];
            }
            LOGI("[NVN-SHADER #%d] prog=%p st[%d/%d] data=0x%lx ctrl=%p c=[%x %x %x %x %x %x %x %x] u=[%08x %08x %08x %08x %08x %08x]",
                 s_sh_log, prog, i, count, (unsigned long)d, ctrl,
                 c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7],
                 u[0], u[1], u[2], u[3], u[4], u[5]);
        }
        s_sh_log++;
    }
    return 1;
}

uint32_t nvn_ProgramSetShadersExt(void* prog, int count, const NvnShaderData* const* stages) {
    static int s_shext_log = 0;
    if (stages && count > 0) {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        HleProgInfo& pi = s_progs[prog];
        for (int i = 0; i < count && i < 6; i++) {
            const NvnShaderData* sd = stages[i];
            if (sd && sd->data >= 0x40000000ULL) {
                dump_nvn_shader_to_disk(prog, i, count, sd->data, sd->control);
                const uint32_t* uc = (const uint32_t*)sd->data;
                uint32_t sph0 = (uc[0] == 0x12345678u) ? uc[12] : uc[0];
                if ((sph0 & 0xFFFFu) == 0x0461u) { pi.vs_data = sd->data; pi.vs_ctrl = sd->control; }
                else if ((sph0 & 0xFFFFu) == 0x5462u || (sph0 & 0xFFFFu) == 0xd462u) { pi.fs_data = sd->data; pi.fs_ctrl = sd->control; }
                else if (i == 0) { pi.cs_data = sd->data; pi.cs_ctrl = sd->control; }
            }
        }
    }
    if (s_shext_log < 16 && stages && count > 0) {
        for (int i = 0; i < count && i < 6; i++) {
            const NvnShaderData* sd = stages[i];
            LOGI("[NVN-SHADER-EXT #%d] prog=%p stage[%d/%d] sd=%p data=0x%lx ctrl=%p",
                 s_shext_log, prog, i, count, sd, sd ? (unsigned long)sd->data : 0UL, sd ? sd->control : nullptr);
        }
        s_shext_log++;
    }
    return 1;
}

struct HleRecOp {
    enum Type : uint8_t { SET_RT = 0, CLEAR_C = 1, CLEAR_D = 2, DRAW = 3, UPDATE_UB = 4, CALL_CB = 5, CLEAR_TEX = 6, COPY_TEX = 7, QUERY_RESET = 8, QUERY_REPORT = 9 } type = DRAW;
    nvn_vk::GpuCmd cmd{};
    uint64_t ub_dst = 0;
    std::vector<uint8_t> ub_bytes;
    std::vector<const void*> sub_cbs;
    HleCmdState draw_state{};
};
struct FastCbOpsMap {
    struct Slot { const void* k = nullptr; std::vector<HleRecOp>* v = nullptr; };
    const void* last_k = nullptr;
    std::vector<HleRecOp>* last_v = nullptr;
    Slot fast[128]{};
    std::unordered_map<const void*, std::vector<HleRecOp>*> backing;
    ~FastCbOpsMap() { for (auto& kv : backing) delete kv.second; }
    std::vector<HleRecOp>* find_ptr(const void* k) {
        if (k == last_k && last_v) return last_v;
        uint32_t h = (uint32_t)(((uintptr_t)k * 11400714819323198485ULL) >> 57) & 127u;
        if (fast[h].k == k && fast[h].v) { last_k = k; last_v = fast[h].v; return fast[h].v; }
        auto it = backing.find(k);
        if (it == backing.end()) return nullptr;
        fast[h] = {k, it->second};
        last_k = k; last_v = it->second;
        return it->second;
    }
    std::vector<HleRecOp>& operator[](const void* k) {
        if (k == last_k && last_v) return *last_v;
        uint32_t h = (uint32_t)(((uintptr_t)k * 11400714819323198485ULL) >> 57) & 127u;
        if (fast[h].k == k && fast[h].v) { last_k = k; last_v = fast[h].v; return *fast[h].v; }
        std::vector<HleRecOp>*& p = backing[k];
        if (!p) p = new std::vector<HleRecOp>();
        fast[h] = {k, p};
        last_k = k; last_v = p;
        return *p;
    }
    struct Iter {
        std::vector<HleRecOp>& second;
        bool valid;
        Iter* operator->() { return this; }
        bool operator==(const Iter& o) const { return valid == o.valid; }
        bool operator!=(const Iter& o) const { return valid != o.valid; }
    };
    Iter find(const void* k) {
        std::vector<HleRecOp>* p = find_ptr(k);
        static std::vector<HleRecOp> s_dummy;
        return Iter{p ? *p : s_dummy, p != nullptr};
    }
    Iter end() const {
        static std::vector<HleRecOp> s_dummy;
        return Iter{s_dummy, false};
    }
};
static FastCbOpsMap s_cb_ops;
static std::vector<nvn_vk::GpuCmd> s_gpu_frame_cmds;
static uint8_t* s_ubo_arenas[2] = {nullptr, nullptr};
static int s_ubo_cur = 0;
static size_t s_ubo_used = 4096;
static constexpr size_t kUboArenaCap = 16ULL * 1024ULL * 1024ULL;
struct FlatUboSlot { uint64_t dk; uint32_t off; uint32_t gen; };
static FlatUboSlot s_ubo_flat[4096]{};
static uint32_t s_ubo_gen = 1;
static inline void ubo_dedup_reset() {
    s_ubo_gen++;
    if (s_ubo_gen == 0) { memset(s_ubo_flat, 0, sizeof(s_ubo_flat)); s_ubo_gen = 1; }
}
static inline void ensure_ubo_arena(int slot) {
    if (!s_ubo_arenas[slot]) {
        s_ubo_arenas[slot] = new uint8_t[kUboArenaCap];
        memset(s_ubo_arenas[slot], 0, 4096);
    }
}

static int s_win_crop_x = 0, s_win_crop_y = 0, s_win_crop_w = 0, s_win_crop_h = 0;
void nvn_WindowSetCrop(void* win, int x, int y, int w, int h) {
    s_win_crop_x = x; s_win_crop_y = y; s_win_crop_w = w; s_win_crop_h = h;
    static int s_wc = 0; if (s_wc++ < 8) LOGI("[NVN-WIN-CROP] (%d,%d,%dx%d)", x, y, w, h);
}
uint64_t nvn_CmdBeginRec(void* cb) {
    s_cmd_begin_cnt++;
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_cb_ops[cb].clear();
    s_cb_states[cb] = HleCmdState{};
    s_cb_states[cb].vp[2] = 0.0f; s_cb_states[cb].vp[3] = 0.0f;
    return 1;
}
uint64_t nvn_CmdEndRec(void* cb) { s_cmd_end_cnt++; return (uint64_t)cb; }

uint64_t nvn_CmdSetRT(void* cb, int numColors, const void* const* colors, const void* const* colorViews, const void* depth, const void* depthView) {
    s_cmd_rt_cnt++;
    const void* c0 = (colors && numColors > 0) ? colors[0] : nullptr;
    int w = 0, h = 0, fmt = 0;
    {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        if (colors && numColors > 0) {
            for (int ci = 0; ci < numColors && ci < 8; ci++) {
                if (colors[ci] && s_known_rt_tex.find(colors[ci]) == s_known_rt_tex.end()) {
                    s_known_rt_tex[colors[ci]] = 1;
                    s_tex_meta_gen++;
                }
            }
        }
        if (depth && s_known_rt_tex.find(depth) == s_known_rt_tex.end()) {
            s_known_rt_tex[depth] = 1;
            s_tex_meta_gen++;
        }
        auto it = s_tex_infos.find(c0);
        if (it != s_tex_infos.end()) { w = it->second.width; h = it->second.height; fmt = it->second.format; }
        auto& st = s_cb_states[cb];
        st.rt_c0 = c0; st.rt_num_colors = (colors && numColors > 0) ? (numColors < 4 ? numColors : 4) : 0;
        for (int ci = 0; ci < 4; ci++) st.rt_colors[ci] = (ci < st.rt_num_colors) ? colors[ci] : nullptr;
        st.rt_depth = depth; st.rt_w = w; st.rt_h = h; st.rt_fmt = fmt;
        if (!s_video_active && g_video_end_frame > 0) {
            HleRecOp op{}; op.type = HleRecOp::SET_RT;
            op.cmd.type = nvn_vk::GpuCmd::SET_RT;
            op.cmd.num_colors = st.rt_num_colors;
            for (int ci = 0; ci < st.rt_num_colors; ci++) {
                op.cmd.rt_color_keys[ci] = (uint64_t)(uintptr_t)colors[ci];
                auto itc = s_tex_infos.find(colors[ci]);
                if (itc != s_tex_infos.end()) {
                    op.cmd.rt_color_w[ci] = itc->second.width;
                    op.cmd.rt_color_h[ci] = itc->second.height;
                    op.cmd.rt_color_fmt[ci] = itc->second.format;
                }
            }
            if (depth) {
                op.cmd.rt_depth_key = (uint64_t)(uintptr_t)depth;
                auto itd = s_tex_infos.find(depth);
                if (itd != s_tex_infos.end()) {
                    op.cmd.rt_depth_w = itd->second.width;
                    op.cmd.rt_depth_h = itd->second.height;
                    op.cmd.rt_depth_fmt = itd->second.format;
                    static const void* s_dlog_keys[16]{}; static int s_dlog_n = 0;
                    bool dseen = false;
                    for (int di = 0; di < s_dlog_n; di++) if (s_dlog_keys[di] == depth) { dseen = true; break; }
                    if (!dseen && s_dlog_n < 16) {
                        s_dlog_keys[s_dlog_n++] = depth;
                        LOGI("[DEPTH-TEX-INFO] key=%p pool=%p off=0x%lx %dx%d fmt=0x%x flags=0x%x sz=0x%zx",
                             depth, itd->second.pool, (unsigned long)itd->second.offset,
                             itd->second.width, itd->second.height, itd->second.format,
                             itd->second.flags, itd->second.storage_size);
                    }
                }
            }
            s_cb_ops[cb].push_back(std::move(op));
        }
    }
    static int s_rt_log = 0;
    if (s_rt_log < 24 || g_menu_xray) {
        LOGI("[NVN-XRAY-RT #%d] cb=%p n=%d c0=%p (%dx%d fmt=0x%x) depth=%p",
             s_rt_log, cb, numColors, c0, w, h, fmt, depth);
        s_rt_log++;
    }
    if (g_ac2_launched_from_param.load(std::memory_order_relaxed)) {
        static int s_ac2_rt_log = 0;
        if (s_ac2_rt_log < 32 || (depth != nullptr && s_ac2_rt_log < 64)) {
            const void* c0 = (colors && numColors > 0) ? colors[0] : nullptr;
            int w = 0, h = 0, fmt = 0;
            {
                std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
                auto it = s_tex_infos.find(c0);
                if (it != s_tex_infos.end()) { w = it->second.width; h = it->second.height; fmt = it->second.format; }
            }
            LOGI("[AC2-XRAY-RT #%d] cb=%p n=%d c0=%p (%dx%d fmt=0x%x) depth=%p",
                 s_ac2_rt_log++, cb, numColors, c0, w, h, fmt, depth);
        }
    }
    return 1;
}

void nvn_CmdSetViewports(void* cb, int first, int count, const float* vps) {
    if (vps && count > 0 && first == 0) {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        auto& st = s_cb_states[cb];
        st.vp[0] = vps[0]; st.vp[1] = vps[1]; st.vp[2] = vps[2]; st.vp[3] = vps[3];
    }
    if (g_menu_xray && vps && count > 0) {
        LOGI("[MENU-XRAY-VPS] cb=%p first=%d cnt=%d vp0=(%.0f,%.0f,%.0fx%.0f)", cb, first, count, vps[0], vps[1], vps[2], vps[3]);
    }
}
void nvn_CmdSetScissor(void* cb, int x, int y, int w, int h) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto& st = s_cb_states[cb];
    st.has_scissor = true; st.scissor[0] = x; st.scissor[1] = y; st.scissor[2] = w; st.scissor[3] = h;
}
void nvn_CmdSetScissors(void* cb, int first, int count, const int* rects) {
    if (rects && count > 0 && first == 0) nvn_CmdSetScissor(cb, rects[0], rects[1], rects[2], rects[3]);
}
void nvn_CmdSetBlendColor(void* cb, const float* rgba) {
    if (!rgba) return;
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto& st = s_cb_states[cb];
    for (int i = 0; i < 4; i++) st.blend_color[i] = rgba[i];
}
void nvn_CmdCallCommands(void* cb, int count, const void* const* handles) {
    if (!handles || count <= 0 || s_video_active || g_video_end_frame == 0) return;
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    HleRecOp op{}; op.type = HleRecOp::CALL_CB;
    for (int i = 0; i < count; i++) op.sub_cbs.push_back(handles[i]);
    s_cb_ops[cb].push_back(std::move(op));
}
void nvn_DeviceSetDepthMode(void* dev, int mode) {
    static int s_dm = 0; if (s_dm++ < 4) LOGI("[NVN-DEV-CFG] SetDepthMode=%d", mode);
}
void nvn_DeviceSetWindowOriginMode(void* dev, int mode) {
    static int s_wo = 0; if (s_wo++ < 4) LOGI("[NVN-DEV-CFG] SetWindowOriginMode=%d", mode);
}
void nvn_CmdBindVertexAttribState(void* cb, int n, const uint32_t* attr) {
    if (attr && n > 0) {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        auto& st = s_cb_states[cb];
        for (int i = 0; i < n && i < 16; i++) st.vattr[i] = attr[i];
    }
    if (g_menu_xray && attr && n > 0) {
        LOGI("[MENU-XRAY-VATTR] cb=%p n=%d a0=%08x a1=%08x a2=%08x a3=%08x a4=%08x a5=%08x",
             cb, n, attr[0], n>1?attr[1]:0, n>2?attr[2]:0, n>3?attr[3]:0, n>4?attr[4]:0, n>5?attr[5]:0);
    }
}
void nvn_CmdBindVertexStreamState(void* cb, int n, const uint32_t* strm) {
    if (strm && n > 0) {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        auto& st = s_cb_states[cb];
        for (int i = 0; i < n && i < 8; i++) st.vstrm[i] = strm[i];
    }
    if (g_menu_xray && strm && n > 0) {
        LOGI("[MENU-XRAY-VSTRM] cb=%p n=%d s0=0x%08x(stride=%u,div=%u) s1=0x%08x",
             cb, n, strm[0], strm[0]&0xFFFF, (strm[0]>>16)&0xFFFF, n>1?strm[1]:0);
    }
}
void nvn_CmdBindColorState(void* cb, const uint32_t* c) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto& st = s_cb_states[cb]; st.color_state = c ? *c : 0u; st.color_bound = true;
}
void nvn_CmdBindBlendState(void* cb, const uint64_t* b) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto& st = s_cb_states[cb]; st.blend_state = b ? *b : 0x0000010101020102ULL; st.blend_bound = true;
}
void nvn_CmdBindDepthStencilState(void* cb, const uint64_t* d) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto& st = s_cb_states[cb]; st.ds_state = d ? *d : 0x22ULL; st.ds_bound = true;
}
void nvn_CmdBindPolygonState(void* cb, const uint32_t* p) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto& st = s_cb_states[cb]; st.poly_state = p ? *p : 0x210u; st.poly_bound = true;
}
void nvn_ChannelMaskStateSetDefaults(uint32_t* m) { if (m) *m = 0xFFFFFFFFu; }
void nvn_ChannelMaskStateSetChannelMask(uint32_t* m, int idx, int r, int g, int b, int a) {
    if (!m || idx < 0 || idx >= 8) return;
    uint32_t bits = (r ? 1u : 0u) | (g ? 2u : 0u) | (b ? 4u : 0u) | (a ? 8u : 0u);
    *m = (*m & ~(0xFu << (idx * 4))) | (bits << (idx * 4));
}
void nvn_ChannelMaskStateGetChannelMask(const uint32_t* m, int idx, int* r, int* g, int* b, int* a) {
    uint32_t bits = (m && idx >= 0 && idx < 8) ? ((*m >> (idx * 4)) & 0xFu) : 0xFu;
    if (r) *r = (bits & 1) ? 1 : 0; if (g) *g = (bits & 2) ? 1 : 0;
    if (b) *b = (bits & 4) ? 1 : 0; if (a) *a = (bits & 8) ? 1 : 0;
}
void nvn_CmdBindChannelMaskState(void* cb, const uint32_t* m) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_cb_states[cb].chan_mask = m ? *m : 0xFFFFFFFFu;
    static int s_cm_log = 0;
    if (s_cm_log < 16) { LOGI("[NVN-CHANMASK #%d] cb=%p mask=0x%08x", s_cm_log++, cb, s_cb_states[cb].chan_mask); }
}
void nvn_CmdSetDepthRange(void* cb, float n, float f) {
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    s_cb_states[cb].vp_depth[0] = n; s_cb_states[cb].vp_depth[1] = f;
}
void nvn_CmdSetDepthRanges(void* cb, int first, int count, const float* ranges) {
    if (ranges && count > 0 && first == 0) nvn_CmdSetDepthRange(cb, ranges[0], ranges[1]);
}
void nvn_CmdClearTexture(void* cb, const void* tex, const void* view, const NvnCopyRegion* reg, const float* color, int mask) {
    s_cmd_clear_cnt++;
    static int s_ct_log = 0, s_ct_nz = 0;
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_infos.find(tex);
    int w = (it != s_tex_infos.end()) ? it->second.width : 0;
    int h = (it != s_tex_infos.end()) ? it->second.height : 0;
    int fmt = (it != s_tex_infos.end()) ? it->second.format : 0;
    bool nz = color && (color[0] != 0.f || color[1] != 0.f || color[2] != 0.f || color[3] != 0.f);
    if (s_ct_log < 16 || (nz && !s_video_active && g_video_end_frame > 0 && s_ct_nz++ < 32)) {
        LOGI("[NVN-CLEARTEX #%d] cb=%p tex=%p(%dx%d fmt=0x%x) reg=%p rgba=(%.3f,%.3f,%.3f,%.3f) mask=0x%x",
             s_ct_log++, cb, tex, w, h, fmt, reg,
             color ? color[0] : 0.f, color ? color[1] : 0.f, color ? color[2] : 0.f, color ? color[3] : 0.f, mask);
    }
    if (tex && color && !s_video_active && g_video_end_frame > 0) {
        if (s_known_rt_tex.find(tex) == s_known_rt_tex.end()) {
            s_known_rt_tex[tex] = 1;
            s_tex_meta_gen++;
        }
        HleRecOp op{}; op.type = HleRecOp::CLEAR_TEX;
        op.cmd.type = nvn_vk::GpuCmd::CLEAR_TEX;
        op.cmd.rt_color_keys[0] = (uint64_t)(uintptr_t)tex;
        op.cmd.rt_color_w[0] = w; op.cmd.rt_color_h[0] = h; op.cmd.rt_color_fmt[0] = fmt;
        for (int i = 0; i < 4; i++) op.cmd.clear_rgba[i] = color[i];
        op.cmd.clear_depth = color[0];
        s_cb_ops[cb].push_back(std::move(op));
    }
}
void nvn_CmdClearTexturei(void* cb, const void* tex, const void* view, const NvnCopyRegion* reg, const int* color, int mask) {
    float fc[4] = {color ? (float)color[0]/255.f : 0.f, color ? (float)color[1]/255.f : 0.f, color ? (float)color[2]/255.f : 0.f, color ? (float)color[3]/255.f : 0.f};
    static int s_cti = 0; if (s_cti++ < 12) LOGI("[NVN-CLEARTEX-I] tex=%p i=(%d,%d,%d,%d)", tex, color?color[0]:0, color?color[1]:0, color?color[2]:0, color?color[3]:0);
    nvn_CmdClearTexture(cb, tex, view, reg, fc, mask);
}
void nvn_CmdClearTextureui(void* cb, const void* tex, const void* view, const NvnCopyRegion* reg, const uint32_t* color, int mask) {
    float fc[4] = {color ? (float)color[0]/255.f : 0.f, color ? (float)color[1]/255.f : 0.f, color ? (float)color[2]/255.f : 0.f, color ? (float)color[3]/255.f : 0.f};
    static int s_ctu = 0; if (s_ctu++ < 12) LOGI("[NVN-CLEARTEX-UI] tex=%p u=(%u,%u,%u,%u)", tex, color?color[0]:0, color?color[1]:0, color?color[2]:0, color?color[3]:0);
    nvn_CmdClearTexture(cb, tex, view, reg, fc, mask);
}
void nvn_ProbeDownsample(void*, const void* src, const void* dst) { static int c=0; if(c++<8) LOGI("[NVN-PROBE-DOWNSAMPLE] src=%p dst=%p", src, dst); }
void nvn_ProbeBindImages(void*, int st, int f, int cnt, const uint64_t*) { static int c=0; if(c++<8) LOGI("[NVN-PROBE-BINDIMG] st=%d f=%d cnt=%d", st, f, cnt); }
void nvn_ProbeBindSSBOs(void*, int st, int f, int cnt, const void*) { static int c=0; if(c++<8) LOGI("[NVN-PROBE-BINDSSBO] st=%d f=%d cnt=%d", st, f, cnt); }
void nvn_ProbeDiscardColor(void*, int idx) { static int c=0; if(c++<8) LOGI("[NVN-PROBE-DISCARDC] idx=%d", idx); }
void nvn_CmdClearDepthStencil(void* cb, float d, int mask, int s, int smask) {
    s_cmd_clear_cnt++;
    if (!s_video_active && g_video_end_frame > 0 && (mask & 1)) {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        HleRecOp op{}; op.type = HleRecOp::CLEAR_D;
        op.cmd.type = nvn_vk::GpuCmd::CLEAR_DEPTH; op.cmd.clear_depth = d;
        s_cb_ops[cb].push_back(std::move(op));
    }
    if (g_menu_xray) LOGI("[MENU-XRAY-CLEARDS] cb=%p depth=%.2f mask=0x%x s=%d", cb, d, mask, s);
}
void nvn_CmdSetViewport(void* cb, int x, int y, int w, int h) {
    {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        auto& st = s_cb_states[cb];
        st.vp[0] = (float)x; st.vp[1] = (float)y; st.vp[2] = (float)w; st.vp[3] = (float)h;
    }
    static int s_vp_log = 0;
    if (s_vp_log < 16) {
        LOGI("[NVN-XRAY-VP #%d] cb=%p rect=(%d,%d,%dx%d)", s_vp_log, cb, x, y, w, h);
        s_vp_log++;
    }
}

uint64_t nvn_CmdClearColor(void* cb, int idx, const float* color, int mask) {
    s_cmd_clear_cnt++;
    if (color && !s_video_active && g_video_end_frame > 0) {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        HleRecOp op{}; op.type = HleRecOp::CLEAR_C;
        op.cmd.type = nvn_vk::GpuCmd::CLEAR_COLOR; op.cmd.clear_idx = idx;
        for (int i = 0; i < 4; i++) op.cmd.clear_rgba[i] = color[i];
        s_cb_ops[cb].push_back(std::move(op));
    }
    if (color && idx == 0) {
        s_last_clear_rgba[0] = (uint32_t)(color[0] * 255.0f);
        s_last_clear_rgba[1] = (uint32_t)(color[1] * 255.0f);
        s_last_clear_rgba[2] = (uint32_t)(color[2] * 255.0f);
        s_last_clear_rgba[3] = (uint32_t)(color[3] * 255.0f);
    }
    if (color && (s_cmd_clear_cnt <= 8 || g_menu_xray)) {
        s_last_clear_rgba[0] = (uint32_t)(color[0] * 255.0f);
        s_last_clear_rgba[1] = (uint32_t)(color[1] * 255.0f);
        s_last_clear_rgba[2] = (uint32_t)(color[2] * 255.0f);
        s_last_clear_rgba[3] = (uint32_t)(color[3] * 255.0f);
        LOGI("[NVN-CMD-CLEAR #%lu] idx=%d rgba=(%.3f,%.3f,%.3f,%.3f) mask=0x%x",
             (unsigned long)s_cmd_clear_cnt, idx, color[0], color[1], color[2], color[3], mask);
    }
    return 1;
}

uint64_t nvn_CmdBindProg(void* cb, const void* prog, int stages) {
    s_cmd_prog_cnt++;
    { std::lock_guard<std::mutex> lk(s_nvn_res_mtx); s_cb_states[cb].prog = prog; }
    static int s_bp_log = 0;
    if (s_bp_log < 20 || g_menu_xray) {
        LOGI("[NVN-XRAY-BINDPROG #%d] cb=%p prog=%p stages=0x%x", s_bp_log, cb, prog, stages);
        s_bp_log++;
    }
    return 1;
}

void nvn_CmdBindTexture(void* cb, int stage, int index, uint64_t handle) {
    if ((stage == 0 || stage == 1) && index >= 0 && index < 16) {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        s_cb_states[cb].tex_id[stage][index] = (int)(handle & 0xFFFFFFFFU);
    }
}

void nvn_CmdBindSeparateTexture(void* cb, int stage, int index, uint64_t handle) {
    if ((stage == 0 || stage == 1) && index >= 0 && index < 16) {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        s_cb_states[cb].tex_id[stage][index] = (int)(handle & 0xFFFFFFFFU);
    }
}

void nvn_CmdBindVertexBuffer(void* cb, int index, uint64_t buffer, size_t size) {
    if (index >= 0 && index < 8) {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        s_cb_states[cb].vb_addr[index] = buffer;
        s_cb_states[cb].vb_size[index] = size;
    }
    static int s_vb_log = 0;
    if (s_vb_log < 20 || g_menu_xray) {
        LOGI("[NVN-XRAY-BINDVB #%d] cb=%p idx=%d buf=0x%lx sz=0x%zx", s_vb_log, cb, index, (unsigned long)buffer, size);
        s_vb_log++;
    }
}

void nvn_CmdBindUniformBuffer(void* cb, int stage, int index, uint64_t buffer, size_t size) {
    if ((stage == 0 || stage == 1) && index >= 0 && index < 16) {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        s_cb_states[cb].ub_addr[stage][index] = buffer;
        s_cb_states[cb].ub_size[stage][index] = size;
    }
    static int s_ub_log = 0;
    if (s_ub_log < 20 || g_menu_xray) {
        LOGI("[NVN-XRAY-BINDUB #%d] cb=%p stage=%d idx=%d buf=0x%lx sz=0x%zx", s_ub_log, cb, stage, index, (unsigned long)buffer, size);
        s_ub_log++;
    }
}

struct NvnBufRange { uint64_t addr; uint64_t size; };

void nvn_CmdBindTextures(void* cb, int stage, int first, int count, const uint64_t* handles) {
    if (handles && count > 0 && (stage == 0 || stage == 1)) {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        for (int k = 0; k < count && (first + k) < 16; k++) {
            uint64_t h = handles[k];
            int tid = !h ? -1 : ((h & (1ULL << 63)) ? (int)(h & 0xFFFFFULL) : (int)(h & 0xFFFFFFFFULL));
            s_cb_states[cb].tex_id[stage][first + k] = tid;
        }
    }
    static int s_bts_log = 0;
    if (s_bts_log < 30 && handles && count > 0) {
        LOGI("[NVN-XRAY-BINDTEXS #%d] cb=%p st=%d first=%d cnt=%d h0=0x%lx",
             s_bts_log, cb, stage, first, count, (unsigned long)handles[0]);
        s_bts_log++;
    }
}

static inline void ac2_pin_big_cores(const char* tag) {
    unsigned long mask = (1UL << 6) | (1UL << 7);
    long rc = syscall(122L /*__NR_sched_setaffinity*/, 0, sizeof(mask), &mask);
    LOGI("[CPU-PIN] %s -> A76 cores 6,7 rc=%ld", tag, rc);
}
static uint32_t s_last_frame_cmds = 0;
static uint64_t s_live_yuv_gen = 0;
static const void* s_live_y_tex = nullptr;
static const void* s_live_u_tex = nullptr;
static const void* s_live_v_tex = nullptr;

void nvn_CmdBindSeparateTextures(void* cb, int stage, int first, int count, const uint64_t* handles) {
    static int s_bsts_log = 0;
    static int s_video_tex_log = 0;
    if (!handles || count <= 0) return;
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    for (int k = 0; k < count && k < 16; k++) {
        if (handles[k] == 0) {
            if ((stage == 0 || stage == 1) && (first + k) >= 0 && (first + k) < 16) s_cb_states[cb].tex_id[stage][first + k] = -1;
            continue;
        }
        int tid = (int)(handles[k] & 0xFFFFFFFFU);
        if ((stage == 0 || stage == 1) && (first + k) >= 0 && (first + k) < 16) {
            s_cb_states[cb].tex_id[stage][first + k] = tid;
        }
        if (!s_video_active && g_video_end_frame > 0 && s_last_frame_cmds > 20u) continue;
        auto it = s_tex_pool_reg.find(tid);
        const void* tex = (it != s_tex_pool_reg.end()) ? it->second : nullptr;
        if (!tex) continue;
        auto ti = s_tex_infos.find(tex);
        if (ti == s_tex_infos.end()) continue;
        int w = ti->second.width, h = ti->second.height, fmt = ti->second.format;
        uint8_t* p = ti->second.ptr;
        int nz = 0;
        bool is_vid_y = (w >= 640 && h >= 360 && fmt == 0x1 && (first + k) == 0);
        if (p && ti->second.storage_size >= 64 && is_vid_y) {
            size_t samples = (ti->second.storage_size >= 1024) ? 512 : 32;
            size_t step = ti->second.storage_size / (samples + 1);
            if (step == 0) step = 1;
            for (size_t s = 0; s < samples; s++) {
                if (p[s * step] != 0) nz++;
            }
        }
        if (is_vid_y && nz > 0) { s_live_y_tex = tex; s_live_yuv_gen++; }
        else if (w >= 320 && h >= 180 && fmt == 0x1 && (first + k) == 1) s_live_v_tex = tex;
        else if (w >= 320 && h >= 180 && fmt == 0x1 && (first + k) == 2) s_live_u_tex = tex;
        if (s_bsts_log < 10) {
            s_bsts_log++;
            LOGI("[NVN-XRAY-BINDSEPTS] cb=%p st=%d slot=%d tid=%d tex=%p (%dx%d fmt=0x%x nz=%d/32)",
                 cb, stage, first + k, tid, tex, w, h, fmt, nz);
        }
    }
}

void nvn_CmdBindUniformBuffers(void* cb, int stage, int first, int count, const NvnBufRange* bufs) {
    if (bufs && count > 0 && (stage == 0 || stage == 1)) {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        auto& st = s_cb_states[cb];
        for (int i = 0; i < count && (first + i) < 16; i++) {
            st.ub_addr[stage][first + i] = bufs[i].addr;
            st.ub_size[stage][first + i] = bufs[i].size;
        }
    }
    static int s_ubs_log = 0;
    if ((s_ubs_log < 20 || g_menu_xray) && bufs && count > 0) {
        LOGI("[NVN-XRAY-BINDUBS #%d] cb=%p st=%d first=%d cnt=%d b0=0x%lx sz=0x%lx",
             s_ubs_log, cb, stage, first, count, (unsigned long)bufs[0].addr, (unsigned long)bufs[0].size);
        s_ubs_log++;
    }
}

void nvn_CmdBindVertexBuffers(void* cb, int first, int count, const NvnBufRange* bufs) {
    if (bufs && count > 0) {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        auto& st = s_cb_states[cb];
        for (int i = 0; i < count && (first + i) < 8; i++) {
            st.vb_addr[first + i] = bufs[i].addr;
            st.vb_size[first + i] = bufs[i].size;
        }
    }
    static int s_vbs_log = 0;
    if ((s_vbs_log < 20 || g_menu_xray) && bufs && count > 0) {
        uint64_t a0 = bufs[0].addr, sz0 = bufs[0].size;
        if (sz0 == 0x50 && a0 >= 0x40000000ULL) {
            const float* vf = (const float*)a0;
            LOGI("[NVN-XRAY-BINDVBS #%d] cb=%p first=%d cnt=%d b0=0x%lx sz=0x%lx | f[0..7]=%.2f %.2f %.2f %.2f | %.2f %.2f %.2f %.2f",
                 s_vbs_log, cb, first, count, (unsigned long)a0, (unsigned long)sz0,
                 vf[0], vf[1], vf[2], vf[3], vf[4], vf[5], vf[6], vf[7]);
        } else {
            LOGI("[NVN-XRAY-BINDVBS #%d] cb=%p first=%d cnt=%d b0=0x%lx sz=0x%lx",
                 s_vbs_log, cb, first, count, (unsigned long)a0, (unsigned long)sz0);
        }
        s_vbs_log++;
    }
}

void nvn_CmdDispatchCompute(void* cb, int gx, int gy, int gz) {
    static int s_dc_log = 0;
    if (s_dc_log < 20) {
        LOGI("[NVN-XRAY-COMPUTE #%d] cb=%p groups=(%d,%d,%d)", s_dc_log, cb, gx, gy, gz);
        s_dc_log++;
    }
}

void nvn_CmdUpdateUniformBuffer(void* cb, uint64_t buffer, size_t bufferSize, ptrdiff_t offset, size_t size, const void* data) {
    if (!s_video_active && g_video_end_frame > 0) {
        if (!data || size == 0 || size > 65536 || offset < 0) {
            static int s_ub_bad = 0;
            if (s_ub_bad++ < 24) LOGI("[NVN-UB-SKIP] cb=%p buf=0x%lx off=%td sz=%zu data=%p", cb, (unsigned long)buffer, offset, size, data);
        }
    }
    if (data && size > 0 && size <= 65536 && offset >= 0) {
        uintptr_t dst = (uintptr_t)buffer + (uintptr_t)offset;
        if (!s_video_active && g_video_end_frame > 0 && is_in_nvn_pool(dst, size)) {
            std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
            HleRecOp op{}; op.type = HleRecOp::UPDATE_UB; op.ub_dst = (uint64_t)dst;
            op.ub_bytes.assign((const uint8_t*)data, (const uint8_t*)data + size);
            s_cb_ops[cb].push_back(std::move(op));
        } else if (is_in_nvn_pool(dst, size)) {
            memcpy((void*)dst, data, size);
        } else {
            static int s_oob_u = 0;
            if (s_oob_u < 10) {
                LOGW("[NVN-OOB] Blocked UpdateUniformBuffer dst=0x%lx sz=0x%zx (buf=0x%lx off=0x%tx)",
                     (unsigned long)dst, size, (unsigned long)buffer, offset);
                s_oob_u++;
            }
        }
    }
}

static std::vector<nvn_vk::UiVertex> s_ui_verts;
static std::vector<nvn_vk::UiDrawBatch> s_ui_batches;
static std::vector<nvn_vk::Scene3DVertex> s_3d_verts;
static std::vector<uint16_t> s_3d_indices;
static std::vector<nvn_vk::Scene3DBatch> s_3d_batches;

static void rgb565_to_rgba(uint16_t c, uint8_t out[4]) {
    uint8_t r = (uint8_t)((c >> 11) & 0x1F);
    uint8_t g = (uint8_t)((c >> 5) & 0x3F);
    uint8_t b = (uint8_t)(c & 0x1F);
    out[0] = (uint8_t)((r << 3) | (r >> 2));
    out[1] = (uint8_t)((g << 2) | (g >> 4));
    out[2] = (uint8_t)((b << 3) | (b >> 2));
    out[3] = 255;
}

static const uint8_t* get_decoded_rgba8_tex(const void* tex, int* out_w, int* out_h) {
    if (!tex) return nullptr;
    auto it = s_tex_infos.find(tex);
    if (it == s_tex_infos.end() || !it->second.ptr || it->second.width <= 0 || it->second.height <= 0) return nullptr;
    const auto& ti = it->second;
    if (ti.width > 4096 || ti.height > 4096 || (size_t)ti.width * (size_t)ti.height > 4096ULL * 2048ULL) {
        static int s_rej_dim = 0;
        if (s_rej_dim < 32) {
            LOGW("[TEX-REJECT-DIM] tex=%p %dx%d fmt=0x%x target=%d", tex, ti.width, ti.height, ti.format, ti.target);
            s_rej_dim++;
        }
        return nullptr;
    }

    auto cit = s_decoded_tex_cache.find(tex);
    if (cit != s_decoded_tex_cache.end() && cit->second.size() == (size_t)ti.width * (size_t)ti.height * 4ULL) {
        *out_w = ti.width; *out_h = ti.height;
        return cit->second.data();
    }

    int w = ti.width, h = ti.height, fmt = ti.format;
    const uint8_t* raw_src = ti.ptr;
    // Probe 128 evenly spaced locations across entire storage_size
    bool any_nz = false;
    size_t step = (ti.storage_size > 2048) ? (ti.storage_size / 128) : 16;
    if (step < 4) step = 4;
    for (size_t i = 0; i < ti.storage_size; i += step) {
        if (raw_src[i] != 0) { any_nz = true; break; }
    }
    if (!any_nz) {
        for (size_t i = 0; i < ti.storage_size && i < 65536; i += 16) {
            if (raw_src[i] != 0) { any_nz = true; break; }
        }
    }
    if (!any_nz) {
        static const uint8_t k_zero_opaque[4] = {0, 0, 0, 255};
        static const uint8_t k_zero_alpha[4]  = {0, 0, 0, 0};
        *out_w = 1;
        *out_h = 1;
        bool opaque_z = (fmt == 0x37 || fmt == 0x41 || fmt == 0x42 || fmt == 0x45 || fmt == 0x46);
        return opaque_z ? k_zero_opaque : k_zero_alpha;
    }

    // Tegra Block-Linear (GOB) un-swizzle when stride==0 and not explicit linear
    bool is_bcn = (fmt >= 0x41 && fmt <= 0x50);
    int gw = is_bcn ? ((w + 3) / 4) : w;
    int gh = is_bcn ? ((h + 3) / 4) : h;
    uint32_t elem_bytes = 4;
    if (fmt == 0x41 || fmt == 0x42 || fmt == 0x45 || fmt == 0x46 || fmt == 0x49 || fmt == 0x4a) elem_bytes = 8;
    else if (is_bcn) elem_bytes = 16;
    else if (fmt >= 0x01 && fmt <= 0x06) elem_bytes = 1;

    std::vector<uint8_t> linear_buf;
    const uint8_t* src = raw_src;
    size_t src_bytes = ti.storage_size;
    int used_bh = 0;
    if (ti.stride == 0 && (ti.flags & 0x20) == 0 && h > 1 && (fmt == 0x25 || fmt == 0x26 || fmt == 0x37 || fmt == 0x38 || (fmt >= 0x01 && fmt <= 0x06) || is_bcn)) {
        uint32_t row_bytes = (uint32_t)gw * elem_bytes;
        uint32_t gobs_x = (row_bytes + 63u) / 64u;
        uint32_t gobs_y = ((uint32_t)gh + 7u) / 8u;
        int bh_gobs = 16;
        while (bh_gobs > 1 && (bh_gobs >> 1) >= (int)gobs_y) bh_gobs >>= 1;
        uint32_t aligned_gobs_y = ((gobs_y + (uint32_t)bh_gobs - 1u) / (uint32_t)bh_gobs) * (uint32_t)bh_gobs;
        size_t need_gob_sz = (size_t)gobs_x * (size_t)aligned_gobs_y * 512ULL;
        if (ti.storage_size >= need_gob_sz) {
            linear_buf.resize((size_t)gw * (size_t)gh * (size_t)elem_bytes, 0);
            for (int y = 0; y < gh; y++) {
                uint32_t gob_y = (uint32_t)y >> 3;
                uint32_t blk_y = gob_y / (uint32_t)bh_gobs;
                uint32_t gob_in_blk = gob_y % (uint32_t)bh_gobs;
                uint32_t ly = (uint32_t)y & 7u;
                for (int x = 0; x < gw; x++) {
                    uint32_t xb = (uint32_t)x * elem_bytes;
                    uint32_t gob_x = xb >> 6;
                    uint32_t lx = xb & 63u;
                    uint32_t gob_idx = (blk_y * gobs_x + gob_x) * (uint32_t)bh_gobs + gob_in_blk;
                    uint32_t intra = ((lx & 0x20u) << 3) | ((ly & 0x6u) << 5) | ((lx & 0x10u) << 1) | ((ly & 0x1u) << 4) | (lx & 0xFu);
                    size_t soff = (size_t)gob_idx * 512ULL + (size_t)intra;
                    if (soff + elem_bytes <= ti.storage_size) {
                        memcpy(&linear_buf[((size_t)y * (size_t)gw + (size_t)x) * (size_t)elem_bytes],
                               raw_src + soff, elem_bytes);
                    }
                }
            }
            src = linear_buf.data();
            src_bytes = linear_buf.size();
            used_bh = bh_gobs;
        }
    }
    {
        static uint64_t s_tp[512];
        static int s_tp_n = 0;
        uint64_t pk = ((uint64_t)(uint32_t)fmt << 40) ^ ((uint64_t)(uint32_t)w << 20) ^ (uint64_t)(uint32_t)h ^ ((uint64_t)(used_bh ? 1 : 0) << 60);
        bool seen = false;
        for (int i = 0; i < s_tp_n; i++) if (s_tp[i] == pk) { seen = true; break; }
        if (!seen && s_tp_n < 512) {
            s_tp[s_tp_n++] = pk;
            bool supported = (fmt >= 0x01 && fmt <= 0x06) || fmt == 0x25 || fmt == 0x26 || fmt == 0x37 || fmt == 0x38 || (fmt >= 0x41 && fmt <= 0x4c);
            LOGI("[TEX-DEC-PROBE] fmt=0x%x %dx%d stride=%ld flags=0x%x sz=%zu bh=%d supported=%d",
                 fmt, w, h, (long)ti.stride, ti.flags, ti.storage_size, used_bh, supported ? 1 : 0);
        }
    }

    std::vector<uint8_t>& dst = s_decoded_tex_cache[tex];
    dst.assign((size_t)w * (size_t)h * 4ULL, 255);

    if (fmt >= 0x01 && fmt <= 0x06) {
        size_t rstride = (used_bh == 0 && ti.stride > w) ? (size_t)ti.stride : (size_t)w;
        for (int y = 0; y < h; y++) {
            size_t roff = (size_t)y * rstride;
            if (roff + (size_t)w > src_bytes) break;
            for (int x = 0; x < w; x++) {
                uint8_t v = src[roff + (size_t)x];
                size_t di = ((size_t)y * (size_t)w + (size_t)x) * 4ULL;
                dst[di+0] = v; dst[di+1] = v; dst[di+2] = v; dst[di+3] = v;
            }
        }
    } else if (fmt == 0x25 || fmt == 0x26 || fmt == 0x37 || fmt == 0x38) {
        size_t row_b = (size_t)w * 4ULL;
        size_t rstride = (used_bh == 0 && ti.stride > (ptrdiff_t)row_b) ? (size_t)ti.stride : row_b;
        if (rstride == row_b) {
            if (row_b * (size_t)h <= src_bytes) memcpy(dst.data(), src, row_b * (size_t)h);
        } else {
            for (int y = 0; y < h; y++) {
                size_t roff = (size_t)y * rstride;
                if (roff + row_b <= src_bytes) memcpy(dst.data() + (size_t)y * row_b, src + roff, row_b);
            }
        }
    } else if (fmt == 0x41 || fmt == 0x42 || fmt == 0x45 || fmt == 0x46) {
        // DXT1 / BC1 (8 bytes per 4x4 block)
        int bw = (w + 3) / 4, bh = (h + 3) / 4;
        for (int by = 0; by < bh; by++) {
            for (int bx = 0; bx < bw; bx++) {
                const uint8_t* blk = src + ((size_t)by * (size_t)bw + (size_t)bx) * 8ULL;
                uint16_t c0 = (uint16_t)blk[0] | ((uint16_t)blk[1] << 8);
                uint16_t c1 = (uint16_t)blk[2] | ((uint16_t)blk[3] << 8);
                uint32_t idx = (uint32_t)blk[4] | ((uint32_t)blk[5] << 8) | ((uint32_t)blk[6] << 16) | ((uint32_t)blk[7] << 24);
                uint8_t col[4][4];
                rgb565_to_rgba(c0, col[0]);
                rgb565_to_rgba(c1, col[1]);
                if (c0 > c1) {
                    for (int k = 0; k < 3; k++) {
                        col[2][k] = (uint8_t)((2 * col[0][k] + col[1][k]) / 3);
                        col[3][k] = (uint8_t)((col[0][k] + 2 * col[1][k]) / 3);
                    }
                    col[2][3] = col[3][3] = 255;
                } else {
                    for (int k = 0; k < 3; k++) {
                        col[2][k] = (uint8_t)((col[0][k] + col[1][k]) / 2);
                        col[3][k] = 0;
                    }
                    col[2][3] = 255; col[3][3] = 0;
                }
                for (int py = 0; py < 4; py++) {
                    int y = by * 4 + py; if (y >= h) continue;
                    for (int px = 0; px < 4; px++) {
                        int x = bx * 4 + px; if (x >= w) continue;
                        uint32_t ci = (idx >> ((py * 4 + px) * 2)) & 3u;
                        memcpy(&dst[((size_t)y * (size_t)w + (size_t)x) * 4ULL], col[ci], 4);
                    }
                }
            }
        }
    }
    else if (fmt == 0x43 || fmt == 0x47) {
        // DXT3 / BC2 (16 bytes per 4x4 block: 8B explicit 4-bit alpha + 8B RGB565)
        int bw = (w + 3) / 4, bh = (h + 3) / 4;
        for (int by = 0; by < bh; by++) {
            for (int bx = 0; bx < bw; bx++) {
                size_t boff = ((size_t)by * (size_t)bw + (size_t)bx) * 16ULL;
                if (boff + 16 > src_bytes) continue;
                const uint8_t* blk = src + boff;
                const uint8_t* cblk = blk + 8;
                uint16_t c0 = (uint16_t)cblk[0] | ((uint16_t)cblk[1] << 8);
                uint16_t c1 = (uint16_t)cblk[2] | ((uint16_t)cblk[3] << 8);
                uint32_t idx = (uint32_t)cblk[4] | ((uint32_t)cblk[5] << 8) | ((uint32_t)cblk[6] << 16) | ((uint32_t)cblk[7] << 24);
                uint8_t col[4][4];
                rgb565_to_rgba(c0, col[0]);
                rgb565_to_rgba(c1, col[1]);
                for (int k = 0; k < 3; k++) {
                    col[2][k] = (uint8_t)((2 * (int)col[0][k] + (int)col[1][k]) / 3);
                    col[3][k] = (uint8_t)(((int)col[0][k] + 2 * (int)col[1][k]) / 3);
                }
                for (int py = 0; py < 4; py++) {
                    int y = by * 4 + py; if (y >= h) continue;
                    for (int px = 0; px < 4; px++) {
                        int x = bx * 4 + px; if (x >= w) continue;
                        int pi = py * 4 + px;
                        uint32_t ci = (idx >> (pi * 2)) & 3u;
                        uint8_t a4 = (blk[pi >> 1] >> ((pi & 1) * 4)) & 0xFu;
                        uint8_t out_c[4] = {col[ci][0], col[ci][1], col[ci][2], (uint8_t)(a4 * 17u)};
                        memcpy(&dst[((size_t)y * (size_t)w + (size_t)x) * 4ULL], out_c, 4);
                    }
                }
            }
        }
    } else if (fmt == 0x44 || fmt == 0x48) {
        // DXT5 / BC3 (16 bytes per 4x4 block: 8B interpolated alpha + 8B RGB565)
        int bw = (w + 3) / 4, bh = (h + 3) / 4;
        for (int by = 0; by < bh; by++) {
            for (int bx = 0; bx < bw; bx++) {
                size_t boff = ((size_t)by * (size_t)bw + (size_t)bx) * 16ULL;
                if (boff + 16 > src_bytes) continue;
                const uint8_t* blk = src + boff;
                uint8_t a0 = blk[0], a1 = blk[1];
                uint64_t a_bits = (uint64_t)blk[2] | ((uint64_t)blk[3] << 8) | ((uint64_t)blk[4] << 16) |
                                  ((uint64_t)blk[5] << 24) | ((uint64_t)blk[6] << 32) | ((uint64_t)blk[7] << 40);
                uint8_t alphas[8];
                alphas[0] = a0; alphas[1] = a1;
                if (a0 > a1) {
                    for (int k = 1; k <= 6; k++) alphas[k + 1] = (uint8_t)(((7 - k) * (int)a0 + k * (int)a1) / 7);
                } else {
                    for (int k = 1; k <= 4; k++) alphas[k + 1] = (uint8_t)(((5 - k) * (int)a0 + k * (int)a1) / 5);
                    alphas[6] = 0; alphas[7] = 255;
                }
                const uint8_t* cblk = blk + 8;
                uint16_t c0 = (uint16_t)cblk[0] | ((uint16_t)cblk[1] << 8);
                uint16_t c1 = (uint16_t)cblk[2] | ((uint16_t)cblk[3] << 8);
                uint32_t idx = (uint32_t)cblk[4] | ((uint32_t)cblk[5] << 8) | ((uint32_t)cblk[6] << 16) | ((uint32_t)cblk[7] << 24);
                uint8_t col[4][4];
                rgb565_to_rgba(c0, col[0]);
                rgb565_to_rgba(c1, col[1]);
                for (int k = 0; k < 3; k++) {
                    col[2][k] = (uint8_t)((2 * (int)col[0][k] + (int)col[1][k]) / 3);
                    col[3][k] = (uint8_t)(((int)col[0][k] + 2 * (int)col[1][k]) / 3);
                }
                for (int py = 0; py < 4; py++) {
                    int y = by * 4 + py; if (y >= h) continue;
                    for (int px = 0; px < 4; px++) {
                        int x = bx * 4 + px; if (x >= w) continue;
                        int pi = py * 4 + px;
                        uint32_t ci = (idx >> (pi * 2)) & 3u;
                        uint32_t ai = (uint32_t)((a_bits >> (pi * 3)) & 7u);
                        uint8_t out_c[4] = {col[ci][0], col[ci][1], col[ci][2], alphas[ai]};
                        memcpy(&dst[((size_t)y * (size_t)w + (size_t)x) * 4ULL], out_c, 4);
                    }
                }
            }
        }
    } else if (fmt == 0x49 || fmt == 0x4a) {
        // BC4 (8 bytes per 4x4 block)
        int bw = (w + 3) / 4, bh = (h + 3) / 4;
        for (int by = 0; by < bh; by++) {
            for (int bx = 0; bx < bw; bx++) {
                size_t boff = ((size_t)by * (size_t)bw + (size_t)bx) * 8ULL;
                if (boff + 8 > src_bytes) continue;
                const uint8_t* blk = src + boff;
                uint8_t a0 = blk[0], a1 = blk[1];
                uint64_t a_bits = (uint64_t)blk[2] | ((uint64_t)blk[3] << 8) | ((uint64_t)blk[4] << 16) |
                                  ((uint64_t)blk[5] << 24) | ((uint64_t)blk[6] << 32) | ((uint64_t)blk[7] << 40);
                uint8_t vals[8]; vals[0] = a0; vals[1] = a1;
                if (a0 > a1) { for (int k=1;k<=6;k++) vals[k+1]=(uint8_t)(((7-k)*(int)a0+k*(int)a1)/7); }
                else { for (int k=1;k<=4;k++) vals[k+1]=(uint8_t)(((5-k)*(int)a0+k*(int)a1)/5); vals[6]=0; vals[7]=255; }
                for (int py = 0; py < 4; py++) {
                    int y = by * 4 + py; if (y >= h) continue;
                    for (int px = 0; px < 4; px++) {
                        int x = bx * 4 + px; if (x >= w) continue;
                        uint8_t v = vals[(a_bits >> ((py * 4 + px) * 3)) & 7u];
                        uint8_t out_c[4] = {v, v, v, 255};
                        memcpy(&dst[((size_t)y * (size_t)w + (size_t)x) * 4ULL], out_c, 4);
                    }
                }
            }
        }
    } else if (fmt == 0x4b || fmt == 0x4c) {
        // BC5 (16 bytes per 4x4 block: two BC4 blocks R & G)
        int bw = (w + 3) / 4, bh = (h + 3) / 4;
        for (int by = 0; by < bh; by++) {
            for (int bx = 0; bx < bw; bx++) {
                size_t boff = ((size_t)by * (size_t)bw + (size_t)bx) * 16ULL;
                if (boff + 16 > src_bytes) continue;
                const uint8_t* blk = src + boff;
                auto dec_bc4 = [](const uint8_t* b, uint8_t out16[16]) {
                    uint8_t a0 = b[0], a1 = b[1];
                    uint64_t ab = (uint64_t)b[2] | ((uint64_t)b[3] << 8) | ((uint64_t)b[4] << 16) |
                                  ((uint64_t)b[5] << 24) | ((uint64_t)b[6] << 32) | ((uint64_t)b[7] << 40);
                    uint8_t vals[8]; vals[0] = a0; vals[1] = a1;
                    if (a0 > a1) { for (int k=1;k<=6;k++) vals[k+1]=(uint8_t)(((7-k)*(int)a0+k*(int)a1)/7); }
                    else { for (int k=1;k<=4;k++) vals[k+1]=(uint8_t)(((5-k)*(int)a0+k*(int)a1)/5); vals[6]=0; vals[7]=255; }
                    for (int i=0; i<16; i++) out16[i] = vals[(ab >> (i*3)) & 7u];
                };
                uint8_t r16[16], g16[16];
                dec_bc4(blk, r16);
                dec_bc4(blk + 8, g16);
                for (int py = 0; py < 4; py++) {
                    int y = by * 4 + py; if (y >= h) continue;
                    for (int px = 0; px < 4; px++) {
                        int x = bx * 4 + px; if (x >= w) continue;
                        int pi = py * 4 + px;
                        uint8_t out_c[4] = {r16[pi], g16[pi], 255, 255};
                        memcpy(&dst[((size_t)y * (size_t)w + (size_t)x) * 4ULL], out_c, 4);
                    }
                }
            }
        }
    } else if (fmt == 0x43 || fmt == 0x47) {
        // DXT3 / BC2 (16 bytes per 4x4 block: 8B alpha + 8B color)
        int bw = (w + 3) / 4, bh = (h + 3) / 4;
        for (int by = 0; by < bh; by++) {
            for (int bx = 0; bx < bw; bx++) {
                const uint8_t* blk = src + ((size_t)by * (size_t)bw + (size_t)bx) * 16ULL;
                const uint8_t* cblk = blk + 8;
                uint16_t c0 = (uint16_t)cblk[0] | ((uint16_t)cblk[1] << 8);
                uint16_t c1 = (uint16_t)cblk[2] | ((uint16_t)cblk[3] << 8);
                uint32_t idx = (uint32_t)cblk[4] | ((uint32_t)cblk[5] << 8) | ((uint32_t)cblk[6] << 16) | ((uint32_t)cblk[7] << 24);
                uint8_t col[4][4];
                rgb565_to_rgba(c0, col[0]);
                rgb565_to_rgba(c1, col[1]);
                for (int k = 0; k < 3; k++) {
                    col[2][k] = (uint8_t)((2 * col[0][k] + col[1][k]) / 3);
                    col[3][k] = (uint8_t)((col[0][k] + 2 * col[1][k]) / 3);
                }
                for (int py = 0; py < 4; py++) {
                    int y = by * 4 + py; if (y >= h) continue;
                    uint16_t arow = (uint16_t)blk[py * 2] | ((uint16_t)blk[py * 2 + 1] << 8);
                    for (int px = 0; px < 4; px++) {
                        int x = bx * 4 + px; if (x >= w) continue;
                        uint32_t ci = (idx >> ((py * 4 + px) * 2)) & 3u;
                        uint8_t a4 = (uint8_t)((arow >> (px * 4)) & 0xF);
                        uint8_t* p = &dst[((size_t)y * (size_t)w + (size_t)x) * 4ULL];
                        p[0] = col[ci][0]; p[1] = col[ci][1]; p[2] = col[ci][2];
                        p[3] = (uint8_t)((a4 << 4) | a4);
                    }
                }
            }
        }
    } else if (fmt == 0x44 || fmt == 0x48) {
        // DXT5 / BC3 (16 bytes per 4x4 block: 8B interpolated alpha + 8B color)
        int bw = (w + 3) / 4, bh = (h + 3) / 4;
        for (int by = 0; by < bh; by++) {
            for (int bx = 0; bx < bw; bx++) {
                const uint8_t* blk = src + ((size_t)by * (size_t)bw + (size_t)bx) * 16ULL;
                uint8_t a[8];
                a[0] = blk[0]; a[1] = blk[1];
                if (a[0] > a[1]) {
                    for (int k = 1; k <= 6; k++) a[1 + k] = (uint8_t)(((7 - k) * a[0] + k * a[1]) / 7);
                } else {
                    for (int k = 1; k <= 4; k++) a[1 + k] = (uint8_t)(((5 - k) * a[0] + k * a[1]) / 5);
                    a[6] = 0; a[7] = 255;
                }
                uint64_t aidx = 0;
                for (int k = 0; k < 6; k++) aidx |= ((uint64_t)blk[2 + k]) << (k * 8);
                const uint8_t* cblk = blk + 8;
                uint16_t c0 = (uint16_t)cblk[0] | ((uint16_t)cblk[1] << 8);
                uint16_t c1 = (uint16_t)cblk[2] | ((uint16_t)cblk[3] << 8);
                uint32_t idx = (uint32_t)cblk[4] | ((uint32_t)cblk[5] << 8) | ((uint32_t)cblk[6] << 16) | ((uint32_t)cblk[7] << 24);
                uint8_t col[4][4];
                rgb565_to_rgba(c0, col[0]);
                rgb565_to_rgba(c1, col[1]);
                for (int k = 0; k < 3; k++) {
                    col[2][k] = (uint8_t)((2 * col[0][k] + col[1][k]) / 3);
                    col[3][k] = (uint8_t)((col[0][k] + 2 * col[1][k]) / 3);
                }
                for (int py = 0; py < 4; py++) {
                    int y = by * 4 + py; if (y >= h) continue;
                    for (int px = 0; px < 4; px++) {
                        int x = bx * 4 + px; if (x >= w) continue;
                        int pid = py * 4 + px;
                        uint32_t ci = (idx >> (pid * 2)) & 3u;
                        uint32_t ai = (uint32_t)((aidx >> (pid * 3)) & 7ULL);
                        uint8_t* p = &dst[((size_t)y * (size_t)w + (size_t)x) * 4ULL];
                        p[0] = col[ci][0]; p[1] = col[ci][1]; p[2] = col[ci][2]; p[3] = a[ai];
                    }
                }
            }
        }
    }
    LOGI("[MENU-TEX-DECODE] tex=%p %dx%d fmt=0x%x flags=0x%x stride=%td lvl=%d gob_bh=%d sz=0x%zx w0=%08x w1=%08x",
         tex, w, h, fmt, ti.flags, ti.stride, ti.levels, used_bh, ti.storage_size,
         ((const uint32_t*)raw_src)[0], ((const uint32_t*)raw_src)[1]);
    if (false && ((w == 1024 && h == 256) || (w == 512 && h == 512))) {
        char bmp_name[128];
        snprintf(bmp_name, sizeof(bmp_name), "/sdcard/Download/tex_%dx%d.bmp", w, h);
        std::vector<uint32_t> tmp((size_t)w * (size_t)h);
        for (size_t i = 0; i < tmp.size(); i++) {
            uint8_t r = dst[i*4+0], g = dst[i*4+1], b = dst[i*4+2], a = dst[i*4+3];
            tmp[i] = ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
        save_frame_bmp(bmp_name, tmp.data(), w, h);
    }
    *out_w = w; *out_h = h;
    return dst.data();
}

static bool is_swapchain_tex(const void* tex) {
    if (!tex) return false;
    for (int i = 0; i < 4; i++) if (s_nvn_textures[i] == tex) return true;
    return false;
}

static void xray_3d_draw(const char* tag, void* cb, int mode, int type, int count, uint64_t idx_buf, int base_vtx, int inst_cnt);

static std::atomic<uint64_t> s_prof_rec_draw_ns{0};
static std::atomic<uint64_t> s_prof_submit_ns{0};
static std::atomic<uint64_t> s_prof_sub_idx_ns{0};
static std::atomic<uint64_t> s_prof_sub_ubo_ns{0};
static std::atomic<uint64_t> s_prof_sub_tex_ns{0};
static std::atomic<uint32_t> s_prof_submit_cnt{0};
static inline uint64_t prof_now_ns() {
    struct timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}
struct ProfScopeNs {
    std::atomic<uint64_t>& dst;
    uint64_t t0;
    explicit ProfScopeNs(std::atomic<uint64_t>& d) : dst(d), t0(prof_now_ns()) {}
    ~ProfScopeNs() { dst.fetch_add(prof_now_ns() - t0, std::memory_order_relaxed); }
};

static void record_gpu_draw(void* cb, int mode, bool indexed, int idx_type, int count, uint64_t idx_buf, int first_vtx, int base_vtx, int inst_cnt) {
    if (s_video_active || g_video_end_frame == 0 || count <= 0) return;
    if (indexed && (idx_buf < 0x40000000ULL || idx_buf >= 0x8000000000ULL)) return;
    ProfScopeNs _ps(s_prof_rec_draw_ns);
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    if (s_cb_ops[cb].size() >= 4096) return;
    HleRecOp op{}; op.type = HleRecOp::DRAW;
    op.cmd.type = nvn_vk::GpuCmd::DRAW;
    op.cmd.prim_mode = mode;
    op.cmd.indexed = indexed;
    op.cmd.idx_type = idx_type;
    op.cmd.count = (uint32_t)count;
    op.cmd.first_vtx = (uint32_t)(first_vtx > 0 ? first_vtx : 0);
    op.cmd.base_vtx = base_vtx;
    op.cmd.inst_cnt = (uint32_t)(inst_cnt > 0 ? inst_cnt : 1);
    op.cmd.idx_ptr = indexed ? (const void*)(uintptr_t)idx_buf : nullptr;
    op.draw_state = s_cb_states[cb];
    s_cb_ops[cb].push_back(std::move(op));
}

uint64_t nvn_CmdDrawArrays(void* cb, int mode, int first, int count) {
    s_cmd_draw_cnt++; s_cnt_da.fetch_add(1, std::memory_order_relaxed);
    xray_3d_draw("DA", cb, mode, -1, count, 0, first, 1);
    if (g_ac2_launched_from_param.load(std::memory_order_relaxed)) {
        static int s_ac2_da_log = 0;
        if (s_ac2_da_log < 24) {
            std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
            const auto& st = s_cb_states[cb];
            auto pit = s_progs.find(st.prog);
            uint64_t vs_d = (pit != s_progs.end()) ? pit->second.vs_data : 0;
            uint64_t fs_d = (pit != s_progs.end()) ? pit->second.fs_data : 0;
            LOGI("[AC2-XRAY-DA #%d] mode=%d first=%d cnt=%d rt=%p(%dx%d fmt=0x%x) prog=%p(vs=0x%lx fs=0x%lx) stride=%u vb0=0x%lx tid0=%d",
                 s_ac2_da_log++, mode, first, count, st.rt_c0, st.rt_w, st.rt_h, st.rt_fmt,
                 st.prog, (unsigned long)vs_d, (unsigned long)fs_d, st.vstrm[0] & 0xFFFFu,
                 (unsigned long)st.vb_addr[0], st.tex_id[1][0]);
        }
    }
    static int s_da_log = 0;
    if (s_da_log < 16 || g_menu_xray) {
        LOGI("[NVN-XRAY-DRAWARR #%d] cb=%p mode=%d first=%d count=%d", s_da_log, cb, mode, first, count);
        if (g_menu_xray) {
            std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
            const auto& st = s_cb_states[cb];
            auto pit = s_progs.find(st.prog);
            uint64_t vs_d = (pit != s_progs.end()) ? pit->second.vs_data : 0;
            uint64_t fs_d = (pit != s_progs.end()) ? pit->second.fs_data : 0;
            LOGI("  [MENU-DRAW-STATE] prog=%p(vs=0x%lx fs=0x%lx) rt=%p(%dx%d) vb0=0x%lx(sz=0x%zx) ub_vs0=0x%lx(sz=0x%zx) ub_fs0=0x%lx(sz=0x%zx) tid0=%d",
                 st.prog, (unsigned long)vs_d, (unsigned long)fs_d, st.rt_c0, st.rt_w, st.rt_h,
                 (unsigned long)st.vb_addr[0], st.vb_size[0],
                 (unsigned long)st.ub_addr[0][0], st.ub_size[0][0],
                 (unsigned long)st.ub_addr[1][0], st.ub_size[1][0], st.tex_id[1][0]);
            if (st.vb_addr[0] >= 0x40000000ULL && st.vb_addr[0] < 0x8000000000ULL) {
                const float* vf = (const float*)st.vb_addr[0];
                LOGI("  [MENU-DRAW-VB0] f[0..11]=%.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f",
                     vf[0], vf[1], vf[2], vf[3], vf[4], vf[5], vf[6], vf[7], vf[8], vf[9], vf[10], vf[11]);
            }
            if (st.ub_addr[0][0] >= 0x40000000ULL && st.ub_addr[0][0] < 0x8000000000ULL) {
                const float* uf = (const float*)st.ub_addr[0][0];
                LOGI("  [MENU-DRAW-UB0] f[0..11]=%.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f",
                     uf[0], uf[1], uf[2], uf[3], uf[4], uf[5], uf[6], uf[7], uf[8], uf[9], uf[10], uf[11]);
            }
        }
        s_da_log++;
    }
    record_gpu_draw(cb, mode, false, 1, count, 0, first, first, 1);
    if (false) {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        const auto& st = s_cb_states[cb];
        if (is_swapchain_tex(st.rt_c0) && st.vb_addr[0] >= 0x40000000ULL && st.vb_addr[0] < 0x8000000000ULL) {
            uint32_t stride = st.vstrm[0] & 0xFFFFu;
            if (stride != 20 && stride != 24) {
                static int s_unk_st_log = 0;
                if (s_unk_st_log < 12) {
                    LOGI("[POST-A-STRIDE #%d] stride=%u mode=%d cnt=%d prog=%p tid0=%d",
                         s_unk_st_log++, stride, mode, count, st.prog, st.tex_id[1][0]);
                }
            }
            if ((stride == 20 || stride == 24) && s_ui_batches.size() < 4096) {
                uint32_t a0 = st.vattr[0], a1 = st.vattr[1], a2 = st.vattr[2];
                int fmt0 = (int)(a0 & 0xFFFFu);
                int fmt1 = (int)(a1 & 0xFFFFu);
                if (fmt0 != 0 && fmt0 != 0x22 && fmt0 != 0x2E) {
                    static int s_skip_fmt0 = 0;
                    if (s_skip_fmt0 < 8) {
                        LOGI("[SWAP-VATTR-SKIP #%d] fmt0=0x%x stride=%u mode=%d cnt=%d", s_skip_fmt0++, fmt0, stride, mode, count);
                    }
                } else {
                    const uint8_t* tex_rgba = nullptr;
                    int tw = 0, th = 0;
                    uint64_t tkey = 0;
                    int tid = st.tex_id[1][0];
                    if (tid > 0) {
                        auto tit = s_tex_pool_reg.find(tid);
                        if (tit != s_tex_pool_reg.end() && tit->second) {
                            tex_rgba = get_decoded_rgba8_tex(tit->second, &tw, &th);
                            if (tex_rgba) tkey = (uint64_t)(uintptr_t)tit->second;
                        }
                    }
                    if (!(mode == 5 && !tex_rgba)) {
                        const float* M = (st.ub_addr[0][0] >= 0x40000000ULL && st.ub_size[0][0] >= 0x40)
                                         ? (const float*)st.ub_addr[0][0] : nullptr;
                        bool is_v4 = (fmt0 == 0x2E);
                        bool has_col8 = (!is_v4 && stride == 24 && (fmt1 == 0x25 || fmt1 == 0));
                        int uv_off = (stride == 24) ? 16 : 12;
                        if (fmt1 == 0x16) uv_off = (int)((a1 >> 16) & 0xFFu);
                        else if ((a2 & 0xFFFFu) == 0x16) uv_off = (int)((a2 >> 16) & 0xFFu);

                        uint32_t first_v = (uint32_t)s_ui_verts.size();
                        const uint8_t* vb_base = (const uint8_t*)st.vb_addr[0];
                        for (int vi = 0; vi < count; vi++) {
                            size_t off = (size_t)(first + vi) * (size_t)stride;
                            if (off + stride > st.vb_size[0] && st.vb_size[0] > 0) break;
                            const float* vf = (const float*)(vb_base + off);
                            float x = vf[0], y = vf[1], z = vf[2];
                            float w = is_v4 ? vf[3] : 1.0f;
                            float nx = x, ny = y;
                            if (M) {
                                nx = M[0] * x + M[1] * y + M[2] * z + M[3] * w;
                                ny = M[4] * x + M[5] * y + M[6] * z + M[7] * w;
                                float nw = M[12] * x + M[13] * y + M[14] * z + M[15] * w;
                                if (nw != 0.0f && (M[12] != 0.0f || M[13] != 0.0f || M[14] != 0.0f || M[15] != 0.0f)) {
                                    nx /= nw; ny /= nw;
                                }
                            }
                            nvn_vk::UiVertex outv{};
                            outv.x = nx;
                            outv.y = -ny;
                            if (has_col8) {
                                uint32_t col32 = *(const uint32_t*)(vb_base + off + 12);
                                outv.r = (float)(col32 & 0xFFu) / 255.0f;
                                outv.g = (float)((col32 >> 8) & 0xFFu) / 255.0f;
                                outv.b = (float)((col32 >> 16) & 0xFFu) / 255.0f;
                                outv.a = (float)((col32 >> 24) & 0xFFu) / 255.0f;
                            } else {
                                outv.r = outv.g = outv.b = outv.a = 1.0f;
                            }
                            if (uv_off + 8 <= (int)stride) {
                                const float* uvf = (const float*)(vb_base + off + uv_off);
                                outv.u = uvf[0];
                                outv.v = uvf[1];
                            }
                            s_ui_verts.push_back(outv);
                        }
                        uint32_t added = (uint32_t)s_ui_verts.size() - first_v;
                        if (added > 0) {
                            size_t bidx = s_ui_batches.size();
                            s_ui_batches.push_back({mode, first_v, added, tkey, tw, th, tex_rgba});
                            if (g_ac2_launched_from_param.load(std::memory_order_relaxed)) {
                                static int s_rib_xray = 0;
                                if (bidx == 256 && s_rib_xray == 0) s_rib_xray = 1;
                                if (s_rib_xray == 1 && bidx < 276) {
                                    const auto& fv = s_ui_verts[first_v];
                                    LOGI("[AC2-RIBBON-XRAY b=%zu] mode=%d cnt=%u stride=%u fmt0=0x%x tid=%d(%dx%d) rgba=(%.2f,%.2f,%.2f,%.2f) xy=(%.2f,%.2f)",
                                         bidx, mode, added, stride, fmt0, tid, tw, th, fv.r, fv.g, fv.b, fv.a, fv.x, fv.y);
                                    if (bidx == 275) s_rib_xray = 2;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return 1;
}

uint64_t nvn_CmdDrawElements(void* cb, int mode, int type, int count, uint64_t indexBuffer) {
    s_cmd_draw_cnt++; s_cnt_de.fetch_add(1, std::memory_order_relaxed);
    record_gpu_draw(cb, mode, true, type, count, indexBuffer, 0, 0, 1);
    static int s_de_log = 0;
    {
        static int s_sc_de_log = 0;
        if (!s_video_active && g_video_end_frame > 0 && s_sc_de_log < 16) {
            std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
            const auto& st = s_cb_states[cb];
            if (is_swapchain_tex(st.rt_c0)) {
                LOGI("[POST-A-DE #%d] mode=%d type=%d cnt=%d idxBuf=0x%lx stride=%u prog=%p tid0=%d",
                     s_sc_de_log++, mode, type, count, (unsigned long)indexBuffer, st.vstrm[0] & 0xFFFFu, st.prog, st.tex_id[1][0]);
            }
        }
    }
    if (s_de_log < 16 || g_menu_xray) {
        LOGI("[NVN-XRAY-DRAWELEM #%d] cb=%p mode=%d type=%d count=%d idxBuf=0x%lx",
             s_de_log, cb, mode, type, count, (unsigned long)indexBuffer);
        s_de_log++;
    }
    if (g_ac2_launched_from_param.load(std::memory_order_relaxed)) {
        static int s_ac2_de_log = 0;
        if (s_ac2_de_log < 32) {
            std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
            const auto& st = s_cb_states[cb];
            auto pit = s_progs.find(st.prog);
            uint64_t vs_d = (pit != s_progs.end()) ? pit->second.vs_data : 0;
            uint64_t fs_d = (pit != s_progs.end()) ? pit->second.fs_data : 0;
            LOGI("[AC2-XRAY-DE #%d] mode=%d type=%d cnt=%d idxBuf=0x%lx rt=%p(%dx%d fmt=0x%x) prog=%p(vs=0x%lx fs=0x%lx) stride=%u vb0=0x%lx tid0=%d",
                 s_ac2_de_log++, mode, type, count, (unsigned long)indexBuffer,
                 st.rt_c0, st.rt_w, st.rt_h, st.rt_fmt,
                 st.prog, (unsigned long)vs_d, (unsigned long)fs_d, st.vstrm[0] & 0xFFFFu,
                 (unsigned long)st.vb_addr[0], st.tex_id[1][0]);
        }
    }
    return 1;
}


static void xray_3d_draw(const char* tag, void* cb, int mode, int type, int count, uint64_t idx_buf, int base_vtx, int inst_cnt) {
    if (s_cmd_draw_cnt < 280000ULL) return;
    static std::mutex s_xray_mtx;
    static std::unordered_map<uint64_t, int> s_seen_passes;
    static int s_z_pass_cnt = 0;
    static int s_color_pass_cnt = 0;
    static int s_color_dump_cnt = 0;
    static int s_z_dump_cnt = 0;

    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    const auto& st = s_cb_states[cb];
    uint32_t stride = st.vstrm[0] & 0xFFFFu;
    uint32_t va0 = st.vattr[0] & 0xFFFFu;
    uint64_t sig = ((uint64_t)(uintptr_t)st.rt_c0) ^ ((uint64_t)(uintptr_t)st.prog << 13) ^ ((uint64_t)stride << 3) ^ ((uint64_t)va0 << 48) ^ (uint64_t)tag[0];

    std::lock_guard<std::mutex> xlk(s_xray_mtx);
    int& seen = s_seen_passes[sig];
    seen++;
    bool want_log = false;
    if (seen == 1) {
        if (st.rt_c0 == nullptr && s_z_pass_cnt < 8) { s_z_pass_cnt++; want_log = true; }
        else if (st.rt_c0 != nullptr && s_color_pass_cnt < 48) { s_color_pass_cnt++; want_log = true; }
    }
    if (want_log) {
        auto pit = s_progs.find(st.prog);
        uint64_t vs_d = (pit != s_progs.end()) ? pit->second.vs_data : 0;
        uint64_t fs_d = (pit != s_progs.end()) ? pit->second.fs_data : 0;
        int tw = 0, th = 0, tfmt = 0;
        if (st.tex_id[1][0] >= 0 && s_tex_pool_reg.count(st.tex_id[1][0])) {
            auto ti = s_tex_infos.find(s_tex_pool_reg[st.tex_id[1][0]]);
            if (ti != s_tex_infos.end()) { tw = ti->second.width; th = ti->second.height; tfmt = ti->second.format; }
        }
        LOGI("[3D-PASS #%zu %s] mode=%d type=%d cnt=%d bv=%d inst=%d rt=%p(%dx%d fmt=0x%x sc=%d depth=%p) st=%u va=(%x@%u,%x@%u,%x@%u,%x@%u,%x@%u,%x@%u) tid0=%d(%dx%d fmt=0x%x) prog=%p(vs=0x%lx fs=0x%lx)",
             s_seen_passes.size(), tag, mode, type, count, base_vtx, inst_cnt,
             st.rt_c0, st.rt_w, st.rt_h, st.rt_fmt, is_swapchain_tex(st.rt_c0) ? 1 : 0, st.rt_depth,
             stride,
             st.vattr[0]&0xFFFFu, (st.vattr[0]>>16)&0xFFu,
             st.vattr[1]&0xFFFFu, (st.vattr[1]>>16)&0xFFu,
             st.vattr[2]&0xFFFFu, (st.vattr[2]>>16)&0xFFu,
             st.vattr[3]&0xFFFFu, (st.vattr[3]>>16)&0xFFu,
             st.vattr[4]&0xFFFFu, (st.vattr[4]>>16)&0xFFu,
             st.vattr[5]&0xFFFFu, (st.vattr[5]>>16)&0xFFu,
             st.tex_id[1][0], tw, th, tfmt, st.prog, (unsigned long)vs_d, (unsigned long)fs_d);

        bool do_dump = (st.rt_c0 != nullptr && !is_swapchain_tex(st.rt_c0) && s_color_dump_cnt < 3) ||
                       (is_swapchain_tex(st.rt_c0) && s_color_dump_cnt < 6) ||
                       (st.rt_c0 == nullptr && s_z_dump_cnt < 2);
        if (do_dump) {
            if (st.rt_c0 == nullptr) s_z_dump_cnt++; else s_color_dump_cnt++;
            if (st.vb_addr[0] >= 0x40000000ULL && st.vb_addr[0] < 0x8000000000ULL) {
                const uint32_t* vu = (const uint32_t*)st.vb_addr[0];
                const float* vf = (const float*)st.vb_addr[0];
                LOGI("  [3D-VB0-HEX] u32: %08x %08x %08x %08x %08x %08x | %08x %08x %08x %08x %08x %08x",
                     vu[0], vu[1], vu[2], vu[3], vu[4], vu[5], vu[6], vu[7], vu[8], vu[9], vu[10], vu[11]);
                LOGI("  [3D-VB0-FLT] flt: %.3f %.3f %.3f %.3f %.3f %.3f",
                     vf[0], vf[1], vf[2], vf[3], vf[4], vf[5]);
            }
            if (idx_buf >= 0x40000000ULL && idx_buf < 0x8000000000ULL) {
                const uint16_t* ix = (const uint16_t*)idx_buf;
                LOGI("  [3D-IDX] i0..5: %u %u %u %u %u %u", ix[0], ix[1], ix[2], ix[3], ix[4], ix[5]);
            }
            for (int u = 0; u < 6; u++) {
                if (st.ub_addr[0][u] >= 0x40000000ULL && st.ub_addr[0][u] < 0x8000000000ULL && st.ub_size[0][u] >= 0x40) {
                    const float* uf = (const float*)st.ub_addr[0][u];
                    size_t nflt = st.ub_size[0][u] / 4;
                    if (nflt > 64) nflt = 64;
                    for (size_t fi = 0; fi + 16 <= nflt && fi < 48; fi += 16) {
                        LOGI("  [3D-UB0[%d]+0x%zx sz=0x%zx] %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f",
                             u, fi * 4, st.ub_size[0][u],
                             uf[fi+0], uf[fi+1], uf[fi+2], uf[fi+3], uf[fi+4], uf[fi+5], uf[fi+6], uf[fi+7],
                             uf[fi+8], uf[fi+9], uf[fi+10], uf[fi+11], uf[fi+12], uf[fi+13], uf[fi+14], uf[fi+15]);
                    }
                }
            }
        }
    }
}

static std::atomic<uint64_t> s_sk_rt{0}, s_sk_dim{0}, s_sk_fmt{0}, s_sk_dep{0}, s_sk_str{0}, s_sk_va{0}, s_sk_ub{0}, s_sk_mz{0}, s_sk_span{0}, s_sk_cap{0}, s_sk_ok{0};
static void capture_3d_draw(void* cb, int mode, int type, int count, uint64_t idx_buf, int base_vtx) {
    if (s_video_active || g_video_end_frame == 0 || !g_ac2_launched_from_param.load(std::memory_order_relaxed)) return;
    if (mode != 4 || type != 1 || count < 3 || count > 150000) return;
    if (idx_buf < 0x40000000ULL || idx_buf >= 0x8000000000ULL) return;

    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    if (s_3d_batches.size() >= 2048) { s_sk_cap.fetch_add(1, std::memory_order_relaxed); return; }
    const auto& st = s_cb_states[cb];
    if (!st.rt_c0) { s_sk_rt.fetch_add(1, std::memory_order_relaxed); return; }
    if (st.rt_w < 960 || st.rt_h < 540) { s_sk_dim.fetch_add(1, std::memory_order_relaxed); return; }
    if (st.rt_fmt != 0x25) { s_sk_fmt.fetch_add(1, std::memory_order_relaxed); return; }
    if (!st.rt_depth) { s_sk_dep.fetch_add(1, std::memory_order_relaxed); return; }

    uint32_t stride = st.vstrm[0] & 0xFFFFu;
    if (stride != 20 && stride != 24 && stride != 32 && stride != 36) { s_sk_str.fetch_add(1, std::memory_order_relaxed); return; }
    if (st.vb_addr[0] < 0x40000000ULL || st.vb_addr[0] >= 0x8000000000ULL) return;
    if (st.ub_addr[0][0] < 0x40000000ULL || st.ub_addr[0][0] >= 0x8000000000ULL || st.ub_size[0][0] < 0x50) { s_sk_ub.fetch_add(1, std::memory_order_relaxed); return; }

    uint32_t va0 = st.vattr[0] & 0xFFFFu;
    if (va0 != 0x2d && va0 != 0x2b && va0 != 0x22) { s_sk_va.fetch_add(1, std::memory_order_relaxed); return; }

    const float* M = (const float*)st.ub_addr[0][0] + 4; // +0x10 row-major 4x4 MVP
    if (M[0] == 0.0f && M[1] == 0.0f && M[4] == 0.0f && M[5] == 0.0f && M[12] == 0.0f && M[13] == 0.0f) { s_sk_mz.fetch_add(1, std::memory_order_relaxed); return; }

    const uint16_t* ix = (const uint16_t*)idx_buf;
    uint16_t min_i = 0xFFFFu, max_i = 0;
    for (int i = 0; i < count; i++) {
        uint16_t v = ix[i];
        if (v < min_i) min_i = v;
        if (v > max_i) max_i = v;
    }
    int32_t span = (int32_t)max_i - (int32_t)min_i + 1;
    if (span <= 0 || span > 65535) { s_sk_span.fetch_add(1, std::memory_order_relaxed); return; }
    if (base_vtx + (int32_t)min_i < 0) return;
    if (s_3d_verts.size() + (size_t)span > 380000 || s_3d_indices.size() + (size_t)count > 1800000) { s_sk_cap.fetch_add(1, std::memory_order_relaxed); return; }
    s_sk_ok.fetch_add(1, std::memory_order_relaxed);

    static int s_snap_state = 0;
    static size_t s_snap_last_sz = 0;
    static std::unordered_map<uint64_t, int> s_snap_seen;
    if (s_snap_state == 0 && s_cmd_draw_cnt >= 320000ULL && s_3d_batches.empty()) {
        s_snap_state = 1;
    } else if (s_snap_state == 1 && s_3d_batches.size() < s_snap_last_sz) {
        s_snap_state = 2;
    }
    s_snap_last_sz = s_3d_batches.size();
    if (s_snap_state == 1) {
        uint64_t rkey = ((uint64_t)(uintptr_t)st.rt_c0) ^ ((uint64_t)va0 << 48) ^ ((uint64_t)stride << 40);
        int& rcnt = s_snap_seen[rkey];
        rcnt++;
        if (rcnt == 1) {
            auto pit2 = s_progs.find(st.prog);
            uint64_t vs2 = (pit2 != s_progs.end()) ? pit2->second.vs_data : 0;
            uint64_t fs2 = (pit2 != s_progs.end()) ? pit2->second.fs_data : 0;
            auto tex_desc = [&](int idx) -> std::string {
                int tidx = st.tex_id[1][idx];
                if (tidx < 0) return "-1";
                auto ti = s_tex_pool_reg.find(tidx);
                if (ti == s_tex_pool_reg.end() || !ti->second) return std::to_string(tidx) + "(null)";
                auto inf = s_tex_infos.find(ti->second);
                int tw2 = (inf != s_tex_infos.end()) ? inf->second.width : 0;
                int th2 = (inf != s_tex_infos.end()) ? inf->second.height : 0;
                int tf2 = (inf != s_tex_infos.end()) ? inf->second.format : 0;
                int isrt = s_known_rt_tex.count(ti->second) ? 1 : 0;
                char buf[64];
                snprintf(buf, sizeof(buf), "%d(%dx%d:0x%x%s)", tidx, tw2, th2, tf2, isrt ? ":RT" : "");
                return std::string(buf);
            };
            int be = (st.color_state & 1u) ? 1 : 0;
            int sr = (int)(st.blend_state & 0xFFu), dr = (int)((st.blend_state >> 8) & 0xFFu);
            int dt = (int)(st.ds_state & 1u), dw = (int)((st.ds_state >> 1) & 1u), dfn = (int)((st.ds_state >> 4) & 0xFu);
            int cu = (int)(st.poly_state & 0xFu), ff = (int)((st.poly_state >> 4) & 0xFu);
            LOGI("[3D-SNAP] rt=%p(sc=%d) va0=0x%x st=%u vs=0x%lx fs=0x%lx cnt=%d | be=%d(%d,%d) dt=%d dw=%d dfn=%d cull=%d ff=%d | tex0..3=[%s, %s, %s, %s]",
                 st.rt_c0, is_swapchain_tex(st.rt_c0) ? 1 : 0, va0, stride, (unsigned long)vs2, (unsigned long)fs2, count,
                 be, sr, dr, dt, dw, dfn, cu, ff,
                 tex_desc(0).c_str(), tex_desc(1).c_str(), tex_desc(2).c_str(), tex_desc(3).c_str());
            static std::unordered_map<uint64_t, int> s_dumped_3d_fs;
            if (fs2 >= 0x40000000ULL && s_dumped_3d_fs.find(fs2) == s_dumped_3d_fs.end()) {
                s_dumped_3d_fs[fs2] = 1;
                const uint32_t* fc = (const uint32_t*)fs2;
                int foff = (fc[0] == 0x12345678) ? 32 : 0;
                for (int w = 0; w < 32; w += 16) {
                    LOGI("  [3D-FS-SASS fs=0x%lx +%d] %08x %08x %08x %08x %08x %08x %08x %08x | %08x %08x %08x %08x %08x %08x %08x %08x",
                         (unsigned long)fs2, w,
                         fc[foff+w+0], fc[foff+w+1], fc[foff+w+2], fc[foff+w+3], fc[foff+w+4], fc[foff+w+5], fc[foff+w+6], fc[foff+w+7],
                         fc[foff+w+8], fc[foff+w+9], fc[foff+w+10], fc[foff+w+11], fc[foff+w+12], fc[foff+w+13], fc[foff+w+14], fc[foff+w+15]);
                }
            }
        }
    }

    static int s_dbg_title = 0, s_dbg_world = 0;
    static std::unordered_map<uint64_t, int> s_dumped_3d_vs;
    bool log_dbg = (s_cmd_draw_cnt < 100000ULL && s_dbg_title < 2) || (s_cmd_draw_cnt >= 280000ULL && s_dbg_world < 4);
    if (log_dbg) {
        const char* phase = (s_cmd_draw_cnt < 100000ULL) ? "TITLE" : "WORLD";
        if (s_cmd_draw_cnt < 100000ULL) s_dbg_title++; else s_dbg_world++;
        const uint8_t* vp0 = (const uint8_t*)st.vb_addr[0] + (size_t)(base_vtx + (int32_t)ix[0]) * (size_t)stride;
        const int16_t* sp0 = (const int16_t*)vp0;
        const uint32_t* up0 = (const uint32_t*)vp0;
        auto pit = s_progs.find(st.prog);
        uint64_t vs_d = (pit != s_progs.end()) ? pit->second.vs_data : 0;
        LOGI("[3D-DEEP] %s rt=%p(sc=%d %dx%d fmt=0x%x) depth=%p prog=%p vs=0x%lx cnt=%d bv=%d min=%u max=%u span=%d st=%u",
             phase, st.rt_c0, is_swapchain_tex(st.rt_c0) ? 1 : 0, st.rt_w, st.rt_h, st.rt_fmt,
             st.rt_depth, st.prog, (unsigned long)vs_d, count, base_vtx, min_i, max_i, span, stride);
        LOGI("  [3D-DEEP-VA] vstrm=(%u,%u) va=(%x@%u:%u, %x@%u:%u, %x@%u:%u, %x@%u:%u, %x@%u:%u, %x@%u:%u)",
             st.vstrm[0]&0xFFFFu, st.vstrm[1]&0xFFFFu,
             st.vattr[0]&0xFFFFu, (st.vattr[0]>>16)&0xFFu, (st.vattr[0]>>24)&0xFFu,
             st.vattr[1]&0xFFFFu, (st.vattr[1]>>16)&0xFFu, (st.vattr[1]>>24)&0xFFu,
             st.vattr[2]&0xFFFFu, (st.vattr[2]>>16)&0xFFu, (st.vattr[2]>>24)&0xFFu,
             st.vattr[3]&0xFFFFu, (st.vattr[3]>>16)&0xFFu, (st.vattr[3]>>24)&0xFFu,
             st.vattr[4]&0xFFFFu, (st.vattr[4]>>16)&0xFFu, (st.vattr[4]>>24)&0xFFu,
             st.vattr[5]&0xFFFFu, (st.vattr[5]>>16)&0xFFu, (st.vattr[5]>>24)&0xFFu);
        LOGI("  [3D-DEEP-V0] i0=%u sp=(%d,%d,%d,%d | %d,%d,%d,%d | %d,%d) u32=(%08x %08x %08x %08x %08x)",
             ix[0], sp0[0], sp0[1], sp0[2], sp0[3], sp0[4], sp0[5], sp0[6], sp0[7], sp0[8], sp0[9],
             up0[0], up0[1], up0[2], up0[3], up0[4]);
        for (int u = 0; u < 6; u++) {
            if (st.ub_addr[0][u] >= 0x40000000ULL && st.ub_addr[0][u] < 0x8000000000ULL && st.ub_size[0][u] >= 16) {
                const float* uf = (const float*)st.ub_addr[0][u];
                size_t nf = st.ub_size[0][u] / 4;
                size_t lim = (u == 0) ? 64 : 32;
                if (nf > lim) nf = lim;
                for (size_t fi = 0; fi + 8 <= nf; fi += 8) {
                    LOGI("  [3D-DEEP-UB] u%d[%zu..%zu]: %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f",
                         u, fi, fi + 7,
                         uf[fi+0], uf[fi+1], uf[fi+2], uf[fi+3], uf[fi+4], uf[fi+5], uf[fi+6], uf[fi+7]);
                }
            }
        }
        if (vs_d >= 0x40000000ULL && s_dumped_3d_vs.find(vs_d) == s_dumped_3d_vs.end()) {
            s_dumped_3d_vs[vs_d] = 1;
            const uint32_t* uc = (const uint32_t*)vs_d;
            int off = (uc[0] == 0x12345678) ? 32 : 0;
            for (int w = 0; w < 80; w += 16) {
                LOGI("  [3D-DEEP-SASS vs=0x%lx +%d] %08x %08x %08x %08x %08x %08x %08x %08x | %08x %08x %08x %08x %08x %08x %08x %08x",
                     (unsigned long)vs_d, w,
                     uc[off+w+0], uc[off+w+1], uc[off+w+2], uc[off+w+3], uc[off+w+4], uc[off+w+5], uc[off+w+6], uc[off+w+7],
                     uc[off+w+8], uc[off+w+9], uc[off+w+10], uc[off+w+11], uc[off+w+12], uc[off+w+13], uc[off+w+14], uc[off+w+15]);
            }
        }
    }

    int uv_off = -1, uv_fmt = 0, col_off = -1, norm_off = -1;
    for (int k = 1; k < 8; k++) {
        uint32_t f = st.vattr[k] & 0xFFFFu;
        int o = (int)((st.vattr[k] >> 16) & 0xFFu);
        if ((f == 0x13 || f == 0x16) && uv_off < 0 && o + 4 <= (int)stride) { uv_off = o; uv_fmt = (int)f; }
        else if (f == 0x25 && col_off < 0 && o + 4 <= (int)stride) { col_off = o; }
        else if (f == 0x27 && norm_off < 0 && o + 4 <= (int)stride) { norm_off = o; }
    }

    const uint8_t* tex_rgba = nullptr;
    int tw = 0, th = 0;
    uint64_t tkey = 0;
    int tid = st.tex_id[1][0];
    if (tid >= 0) {
        auto tit = s_tex_pool_reg.find(tid);
        if (tit != s_tex_pool_reg.end() && tit->second && s_known_rt_tex.find(tit->second) == s_known_rt_tex.end()) {
            tex_rgba = get_decoded_rgba8_tex(tit->second, &tw, &th);
            if (tex_rgba) tkey = (uint64_t)(uintptr_t)tit->second;
        }
    }

    uint32_t first_v = (uint32_t)s_3d_verts.size();
    uint32_t first_i = (uint32_t)s_3d_indices.size();
    const uint8_t* vb_base = (const uint8_t*)st.vb_addr[0];
    const float pos_scale_2d = 1.0f / 262136.0f; // 1 / (32767 * 8) per Maxwell SASS FMUL32I 0x36800100
    const float pos_scale_def = 1.0f / 1024.0f;
    const float uv_scale = 1.0f / 1024.0f;

    for (int32_t vi = min_i; vi <= (int32_t)max_i; vi++) {
        const uint8_t* vptr = vb_base + (size_t)(base_vtx + vi) * (size_t)stride;
        float x, y, z;
        if (va0 == 0x22) {
            const float* fp = (const float*)vptr;
            x = fp[0]; y = fp[1]; z = fp[2];
        } else if (va0 == 0x2d) {
            const int16_t* sp = (const int16_t*)vptr;
            float s3 = (float)sp[3];
            if (s3 < 0.0f) s3 = -s3;
            float sc = (s3 > 0.0f) ? (s3 * pos_scale_2d) : (1.0f / 32767.0f);
            x = (float)sp[0] * sc;
            y = (float)sp[1] * sc;
            z = (float)sp[2] * sc;
        } else {
            const int16_t* sp = (const int16_t*)vptr;
            x = (float)sp[0] * pos_scale_def;
            y = (float)sp[1] * pos_scale_def;
            z = (float)sp[2] * pos_scale_def;
        }
        nvn_vk::Scene3DVertex ov{};
        ov.x = M[0]*x + M[1]*y + M[2]*z + M[3];
        ov.y = -(M[4]*x + M[5]*y + M[6]*z + M[7]);
        ov.z = M[8]*x + M[9]*y + M[10]*z + M[11];
        ov.w = M[12]*x + M[13]*y + M[14]*z + M[15];

        if (uv_off >= 0) {
            if (uv_fmt == 0x16 && uv_off + 8 <= (int)stride) {
                const float* uf = (const float*)(vptr + uv_off);
                ov.u = uf[0]; ov.v = uf[1];
            } else {
                const int16_t* us = (const int16_t*)(vptr + uv_off);
                ov.u = (float)us[0] * uv_scale;
                ov.v = (float)us[1] * uv_scale;
            }
        }
        float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
        if (col_off >= 0) {
            uint32_t c32 = *(const uint32_t*)(vptr + col_off);
            r = (float)(c32 & 0xFFu) / 255.0f;
            g = (float)((c32 >> 8) & 0xFFu) / 255.0f;
            b = (float)((c32 >> 16) & 0xFFu) / 255.0f;
            a = (float)((c32 >> 24) & 0xFFu) / 255.0f;
        }
        if (norm_off >= 0) {
            const int8_t* np = (const int8_t*)(vptr + norm_off);
            float nx = (float)np[0] / 127.0f, ny = (float)np[1] / 127.0f, nz = (float)np[2] / 127.0f;
            float sh = 0.55f + 0.45f * (0.3f + 0.5f * nz + 0.3f * nx + 0.2f * ny);
            if (sh < 0.35f) sh = 0.35f; else if (sh > 1.15f) sh = 1.15f;
            r *= sh; g *= sh; b *= sh;
        }
        ov.r = r; ov.g = g; ov.b = b; ov.a = a;
        s_3d_verts.push_back(ov);
    }
    if (log_dbg) {
        size_t idx0 = (size_t)first_v + (size_t)(ix[0] - min_i);
        if (idx0 < s_3d_verts.size()) {
            const auto& o0 = s_3d_verts[idx0];
            float iw = (o0.w > 1e-6f || o0.w < -1e-6f) ? (1.0f / o0.w) : 0.0f;
            LOGI("  [3D-DEEP-OUT] ov=(%.4f,%.4f,%.4f,%.4f) ndc=(%.4f,%.4f,%.4f)",
                 o0.x, o0.y, o0.z, o0.w, o0.x * iw, o0.y * iw, o0.z * iw);
        }
    }
    for (int i = 0; i + 2 < count; i += 3) {
        uint16_t a0 = (uint16_t)(ix[i] - min_i);
        uint16_t a1 = (uint16_t)(ix[i + 1] - min_i);
        uint16_t a2 = (uint16_t)(ix[i + 2] - min_i);
        const auto& v0 = s_3d_verts[first_v + a0];
        const auto& v1 = s_3d_verts[first_v + a1];
        const auto& v2 = s_3d_verts[first_v + a2];
        if (v0.w <= 0.01f && v1.w <= 0.01f && v2.w <= 0.01f) continue;
        s_3d_indices.push_back(a0);
        s_3d_indices.push_back(a1);
        s_3d_indices.push_back(a2);
    }
    uint32_t kept_idx = (uint32_t)s_3d_indices.size() - first_i;
    if (kept_idx >= 3) {
        uint8_t bm = 0;
        if (st.color_bound && (st.color_state & 1u)) {
            int srgb = (int)(st.blend_state & 0xFFu);
            int drgb = (int)((st.blend_state >> 8) & 0xFFu);
            if (drgb == 2) bm = 2; // additive
            else if (srgb == 2 && drgb == 6) bm = 3; // premul
            else if (srgb == 2 && drgb == 1) bm = 0; // ONE, ZERO
            else bm = 1; // alpha
        }
        uint8_t dw = st.ds_bound ? (uint8_t)((st.ds_state >> 1) & 1u) : 1;
        uint8_t dt = st.ds_bound ? (uint8_t)(st.ds_state & 1u) : 1;
        uint8_t cu = st.poly_bound ? (uint8_t)(st.poly_state & 0xFu) : 0;
        s_3d_batches.push_back({first_i, kept_idx, (int32_t)first_v, tkey, tw, th, tex_rgba, bm, dw, dt, cu});
    }
}

uint64_t nvn_CmdDrawElementsBaseVertex(void* cb, int mode, int type, int count, uint64_t idxBuf, int baseVtx) {
    s_cmd_draw_cnt++; s_cnt_debv.fetch_add(1, std::memory_order_relaxed);
    record_gpu_draw(cb, mode, true, type, count, idxBuf, 0, baseVtx, 1);
    return 1;
}
uint64_t nvn_CmdDrawElementsInstanced(void* cb, int mode, int type, int count, uint64_t idxBuf, int baseVtx, int baseInst, int instCnt) {
    s_cmd_draw_cnt++; s_cnt_dei.fetch_add(1, std::memory_order_relaxed);
    record_gpu_draw(cb, mode, true, type, count, idxBuf, 0, baseVtx, instCnt);
    return 1;
}
uint64_t nvn_CmdDrawArraysInstanced(void* cb, int mode, int first, int count, int baseInst, int instCnt) {
    s_cmd_draw_cnt++; s_cnt_dai.fetch_add(1, std::memory_order_relaxed);
    record_gpu_draw(cb, mode, false, 1, count, 0, first, first, instCnt);
    return 1;
}
uint64_t nvn_CmdDrawElementsIndirect(void* cb, int mode, int type, uint64_t idxBuf, uint64_t indBuf) {
    s_cmd_draw_cnt++; s_cnt_deind.fetch_add(1, std::memory_order_relaxed);
    xray_3d_draw("DEInd", cb, mode, type, -1, idxBuf, 0, 1);
    return 1;
}
uint64_t nvn_CmdDrawArraysIndirect(void* cb, int mode, uint64_t indBuf) {
    s_cmd_draw_cnt++; s_cnt_daind.fetch_add(1, std::memory_order_relaxed);
    xray_3d_draw("DAInd", cb, mode, -1, -1, 0, 0, 1);
    return 1;
}
uint64_t nvn_CmdDrawTexture(void* cb, uint64_t tex, const void* dst, const void* src) {
    s_cmd_draw_cnt++; s_cnt_dtex.fetch_add(1, std::memory_order_relaxed);
    xray_3d_draw("DrawTex", cb, -1, -1, 4, tex, 0, 1);
    return 1;
}
uint64_t nvn_CmdDrawGeneric(uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
    s_cmd_draw_cnt++; s_cnt_dgen.fetch_add(1, std::memory_order_relaxed);
    return 1;
}

uint64_t nvn_CmdCopyBufferToTexture(void* cb, uint64_t src, const void* dstTex, const void* dstView, const NvnCopyRegion* dstReg, int flags) {
    s_cmd_copy_cnt++;
    static int s_cbt_log = 0;
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto it = s_tex_infos.find(dstTex);
    if (s_cbt_log < 20) {
        LOGI("[NVN-XRAY-COPYB2T #%d] cb=%p src=0x%lx dstTex=%p (%dx%d fmt=0x%x) reg=(%d,%d,%dx%d)",
             s_cbt_log, cb, (unsigned long)src, dstTex,
             it != s_tex_infos.end() ? it->second.width : 0,
             it != s_tex_infos.end() ? it->second.height : 0,
             it != s_tex_infos.end() ? it->second.format : 0,
             dstReg ? dstReg->xoffset : -1, dstReg ? dstReg->yoffset : -1,
             dstReg ? dstReg->width : -1, dstReg ? dstReg->height : -1);
        s_cbt_log++;
    }
    if (it != s_tex_infos.end() && it->second.ptr && src >= 0x40000000ULL && dstReg && dstReg->width > 0 && dstReg->height > 0) {
        size_t bpp_x2 = nvn_calc_tex_bpp_x2(it->second.format);
        size_t row_bytes = ((size_t)dstReg->width * bpp_x2 + 1) / 2;
        size_t total = row_bytes * (size_t)dstReg->height;
        if (dstReg->xoffset == 0 && dstReg->yoffset == 0 && dstReg->width == it->second.width && total <= it->second.storage_size) {
            memcpy(it->second.ptr, (const void*)src, total);
        } else if (it->second.stride > 0 && dstReg->xoffset >= 0 && dstReg->yoffset >= 0 &&
                   dstReg->xoffset + dstReg->width <= it->second.width &&
                   dstReg->yoffset + dstReg->height <= it->second.height) {
            size_t dst_stride = (size_t)it->second.stride;
            size_t x_off_bytes = ((size_t)dstReg->xoffset * bpp_x2) / 2;
            const uint8_t* sp = (const uint8_t*)(uintptr_t)src;
            for (int row = 0; row < dstReg->height; row++) {
                size_t doff = (size_t)(dstReg->yoffset + row) * dst_stride + x_off_bytes;
                if (doff + row_bytes <= it->second.storage_size) {
                    memcpy(it->second.ptr + doff, sp + (size_t)row * row_bytes, row_bytes);
                }
            }
        }
        s_decoded_tex_cache.erase(dstTex);
        s_tex_meta_gen++;
        nvn_vk::invalidate_tex_cache((uint64_t)(uintptr_t)dstTex);
    }
    return 1;
}

uint64_t nvn_CmdCopyTextureToTexture(void* cb, const void* srcTex, const void* srcView, const NvnCopyRegion* srcReg, const void* dstTex, const void* dstView, const NvnCopyRegion* dstReg, int flags) {
    s_cmd_copy_cnt++;
    static int s_ctt_log = 0;
    std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
    auto sit = s_tex_infos.find(srcTex), dit = s_tex_infos.find(dstTex);
    if (s_ctt_log < 16) {
        LOGI("[NVN-COPYT2T #%d] src=%p(%dx%d fmt=0x%x) -> dst=%p(%dx%d fmt=0x%x)",
             s_ctt_log++, srcTex, sit!=s_tex_infos.end()?sit->second.width:0, sit!=s_tex_infos.end()?sit->second.height:0, sit!=s_tex_infos.end()?sit->second.format:0,
             dstTex, dit!=s_tex_infos.end()?dit->second.width:0, dit!=s_tex_infos.end()?dit->second.height:0, dit!=s_tex_infos.end()?dit->second.format:0);
    }
    if (srcTex && dstTex && !s_video_active && g_video_end_frame > 0) {
        HleRecOp op{}; op.type = HleRecOp::COPY_TEX;
        op.cmd.type = nvn_vk::GpuCmd::COPY_TEX;
        op.cmd.rt_color_keys[0] = (uint64_t)(uintptr_t)srcTex;
        if (sit != s_tex_infos.end()) { op.cmd.rt_color_w[0] = sit->second.width; op.cmd.rt_color_h[0] = sit->second.height; op.cmd.rt_color_fmt[0] = sit->second.format; }
        op.cmd.rt_color_keys[1] = (uint64_t)(uintptr_t)dstTex;
        if (dit != s_tex_infos.end()) { op.cmd.rt_color_w[1] = dit->second.width; op.cmd.rt_color_h[1] = dit->second.height; op.cmd.rt_color_fmt[1] = dit->second.format; }
        if (srcReg) { op.cmd.scissor[0] = srcReg->xoffset; op.cmd.scissor[1] = srcReg->yoffset; op.cmd.scissor[2] = srcReg->width; op.cmd.scissor[3] = srcReg->height; }
        if (dstReg) { op.cmd.vp[0] = (float)dstReg->xoffset; op.cmd.vp[1] = (float)dstReg->yoffset; }
        s_cb_ops[cb].push_back(std::move(op));
    }
    return 1;
}

uint64_t nvn_CmdCopyBufferToBuffer(void* cb, uint64_t src, uint64_t dst, size_t size, int flags) {
    s_cmd_copy_cnt++;
    static int s_cbtb_log = 0;
    if (!s_video_active && g_video_end_frame > 0 && s_cbtb_log < 20) {
        s_cbtb_log++;
        LOGI("[NVN-COPYB2B #%d] cb=%p src=0x%lx dst=0x%lx sz=0x%zx flags=0x%x",
             s_cbtb_log, cb, (unsigned long)src, (unsigned long)dst, size, flags);
    }
    if (src >= 0x40000000ULL && size > 0 && size <= 0x4000000ULL && is_in_nvn_pool((uintptr_t)dst, size)) {
        memcpy((void*)dst, (const void*)src, size);
    }
    return 1;
}

uint64_t nvn_CmdCopyGeneric(uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
    s_cmd_copy_cnt++;
    return 1;
}

static void emit_replayed_cb(const void* cb_handle, int depth) {
    if (!cb_handle || depth > 4) return;
    auto it = s_cb_ops.find(cb_handle);
    if (it == s_cb_ops.end()) return;
    for (const auto& op : it->second) {
        if (op.type == HleRecOp::CALL_CB) {
            for (const void* sub : op.sub_cbs) emit_replayed_cb(sub, depth + 1);
            continue;
        }
        if (op.type == HleRecOp::UPDATE_UB) {
            ubo_dedup_reset();
            if (op.ub_dst >= 0x40000000ULL && !op.ub_bytes.empty()) {
                memcpy((void*)(uintptr_t)op.ub_dst, op.ub_bytes.data(), op.ub_bytes.size());
            }
            continue;
        }
        if (op.type != HleRecOp::DRAW) {
            if (s_gpu_frame_cmds.size() < 16384) s_gpu_frame_cmds.push_back(op.cmd);
            continue;
        }
        if (s_gpu_frame_cmds.size() >= 16384) continue;
        nvn_vk::GpuCmd dc = op.cmd;
        const auto& st = op.draw_state;
        auto pit = s_progs.find(st.prog);
        if (pit == s_progs.end() || !pit->second.vs_data) {
            static int s_dp1 = 0; if (s_dp1++ < 16) LOGI("[REPLAY-DROP] no_vs prog=%p", st.prog);
            continue;
        }
        if (!pit->second.fs_data && (st.rt_num_colors > 0 || !st.rt_depth)) {
            static int s_dp2 = 0; if (s_dp2++ < 16) LOGI("[REPLAY-DROP] no_fs prog=%p nc=%d", st.prog, st.rt_num_colors);
            continue;
        }
        dc.vs_data = (const void*)(uintptr_t)pit->second.vs_data;
        dc.vs_ctrl = pit->second.vs_ctrl;
        dc.fs_data = (const void*)(uintptr_t)pit->second.fs_data;
        dc.fs_ctrl = pit->second.fs_ctrl;

        {
            uint64_t t_i0 = prof_now_ns();
            if (dc.indexed && dc.idx_ptr) {
                uint32_t mn = 0xFFFFFFFFu, mx = 0;
                if (dc.idx_type == 1) {
                    const uint16_t* ix = (const uint16_t*)dc.idx_ptr;
                    for (uint32_t k = 0; k < dc.count; k++) { uint32_t v = ix[k]; if (v < mn) mn = v; if (v > mx) mx = v; }
                } else if (dc.idx_type == 2) {
                    const uint32_t* ix = (const uint32_t*)dc.idx_ptr;
                    for (uint32_t k = 0; k < dc.count; k++) { uint32_t v = ix[k]; if (v < mn) mn = v; if (v > mx) mx = v; }
                } else {
                    const uint8_t* ix = (const uint8_t*)dc.idx_ptr;
                    for (uint32_t k = 0; k < dc.count; k++) { uint32_t v = ix[k]; if (v < mn) mn = v; if (v > mx) mx = v; }
                }
                if (mn > mx || (mx - mn) > 250000u) {
                    static int s_dp3 = 0; if (s_dp3++ < 16) LOGI("[REPLAY-DROP] bad_idx mn=%u mx=%u cnt=%u", mn, mx, dc.count);
                    s_prof_sub_idx_ns.fetch_add(prof_now_ns() - t_i0, std::memory_order_relaxed);
                    continue;
                }
                dc.min_vtx = mn; dc.max_vtx = mx;
            } else {
                dc.min_vtx = 0; dc.max_vtx = (dc.count > 0) ? (dc.count - 1u) : 0u;
            }
            s_prof_sub_idx_ns.fetch_add(prof_now_ns() - t_i0, std::memory_order_relaxed);
        }
        for (int i = 0; i < 16; i++) dc.vattr[i] = st.vattr[i];
        for (int i = 0; i < 8; i++) {
            dc.vstrm[i] = st.vstrm[i];
            dc.vb_ptr[i] = (st.vb_addr[i] >= 0x40000000ULL && st.vb_addr[i] < 0x8000000000ULL) ? (const void*)(uintptr_t)st.vb_addr[i] : nullptr;
            dc.vb_size[i] = (uint32_t)(st.vb_size[i] < 0xFFFFFFFFu ? st.vb_size[i] : 0xFFFFFFFFu);
        }
        for (int i = 0; i < 4; i++) { dc.vp[i] = st.vp[i]; dc.scissor[i] = st.scissor[i]; dc.blend_color[i] = st.blend_color[i]; }
        dc.vp_depth[0] = st.vp_depth[0]; dc.vp_depth[1] = st.vp_depth[1];
        dc.has_scissor = st.has_scissor;
        dc.color_state = st.color_state; dc.blend_state = st.blend_state; dc.ds_state = st.ds_state; dc.poly_state = st.poly_state;
        dc.chan_mask = st.chan_mask;

        {
            uint64_t t_u0 = prof_now_ns();
            uint8_t* arena_base = s_ubo_arenas[s_ubo_cur];
            for (int stage = 0; stage < 2; stage++) {
            for (int sl = 0; sl < 12; sl++) {
                dc.ubo_arena_off[stage][sl] = UINT32_MAX;
                dc.ubo_arena_sz[stage][sl] = 0;
                uint64_t ua = st.ub_addr[stage][sl];
                size_t usz = st.ub_size[stage][sl];
                if (ua >= 0x40000000ULL && ua < 0x8000000000ULL) {
                    size_t csz = (usz == 0) ? 4096 : ((usz > 16384) ? 16384 : usz);
                    uint64_t dk = ua ^ ((uint64_t)csz << 48);
                    uint32_t uh = (uint32_t)((dk * 11400714819323198485ULL) >> 52) & 4095u;
                    bool hit = false;
                    uint32_t fslot = uh;
                    for (uint32_t stp = 0; stp < 8; stp++) {
                        uint32_t idx = (uh + stp) & 4095u;
                        if (s_ubo_flat[idx].gen != s_ubo_gen) { fslot = idx; break; }
                        if (s_ubo_flat[idx].dk == dk) {
                            dc.ubo_arena_off[stage][sl] = s_ubo_flat[idx].off;
                            dc.ubo_arena_sz[stage][sl] = (uint32_t)csz;
                            hit = true;
                            break;
                        }
                    }
                    if (!hit) {
                        size_t off = (s_ubo_used + 255ULL) & ~255ULL;
                        if (off + csz <= kUboArenaCap) {
                            memcpy(arena_base + off, (const void*)(uintptr_t)ua, csz);
                            s_ubo_used = off + csz;
                            dc.ubo_arena_off[stage][sl] = (uint32_t)off;
                            dc.ubo_arena_sz[stage][sl] = (uint32_t)csz;
                            s_ubo_flat[fslot] = {dk, (uint32_t)off, s_ubo_gen};
                        }
                    }
                }
            }
            }
            s_prof_sub_ubo_ns.fetch_add(prof_now_ns() - t_u0, std::memory_order_relaxed);
        }
        {
            uint64_t t_t0 = prof_now_ns();
            for (int sl = 0; sl < 16; sl++) {
                int tid = st.tex_id[1][sl];
                if (tid >= 0) {
                    if ((uint32_t)tid < 16384u && s_flat_tex[tid].gen == s_tex_meta_gen) {
                        const auto& ft = s_flat_tex[tid];
                        if (ft.tex) {
                            dc.tex[sl].key = (uint64_t)(uintptr_t)ft.tex;
                            dc.tex[sl].is_rt = ft.is_rt;
                            dc.tex[sl].w = ft.w; dc.tex[sl].h = ft.h; dc.tex[sl].fmt = ft.fmt;
                            dc.tex[sl].rgba = ft.rgba;
                        }
                    } else {
                        auto tit = s_tex_pool_reg.find(tid);
                        const void* tex = (tit != s_tex_pool_reg.end()) ? tit->second : nullptr;
                        if (tex) {
                            bool is_rt = (s_known_rt_tex.count(tex) != 0);
                            int tw = 0, th = 0, tfmt = 0, orig_w = 0, orig_h = 0;
                            auto inf = s_tex_infos.find(tex);
                            if (inf != s_tex_infos.end()) {
                                orig_w = tw = inf->second.width; orig_h = th = inf->second.height; tfmt = inf->second.format;
                            }
                            const uint8_t* trgba = is_rt ? nullptr : get_decoded_rgba8_tex(tex, &tw, &th);
                            dc.tex[sl].key = (uint64_t)(uintptr_t)tex;
                            dc.tex[sl].is_rt = is_rt;
                            dc.tex[sl].w = tw; dc.tex[sl].h = th; dc.tex[sl].fmt = tfmt;
                            dc.tex[sl].rgba = trgba;
                            bool is_zero_ph = (trgba && tw == 1 && th == 1 && (orig_w > 1 || orig_h > 1));
                            if ((uint32_t)tid < 16384u && (is_rt || (trgba != nullptr && !is_zero_ph))) s_flat_tex[tid] = {tex, tw, th, tfmt, is_rt, trgba, s_tex_meta_gen};
                        } else if ((uint32_t)tid < 16384u) {
                            s_flat_tex[tid] = {nullptr, 0, 0, 0, false, nullptr, s_tex_meta_gen};
                        }
                    }
                }
            }
            s_prof_sub_tex_ns.fetch_add(prof_now_ns() - t_t0, std::memory_order_relaxed);
        }
        s_gpu_frame_cmds.push_back(std::move(dc));
    }
}

static std::unordered_map<uint64_t, uint64_t> s_nvn_counter_writes;
static uint64_t nvn_now_ns() {
    struct timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}
static void nvn_write_counter_slot(uint64_t addr, uint64_t val) {
    if (addr >= 0x40000000ULL && addr < 0x8000000000ULL && is_in_nvn_pool_locked((uintptr_t)addr, 16)) {
        uint64_t pair[2] = {val, nvn_now_ns()};
        memcpy((void*)(uintptr_t)addr, pair, 16);
    } else {
        static int s_miss = 0;
        if (s_miss++ < 16) LOGI("[CTR-MISS] addr=0x%lx val=%llu", (unsigned long)addr, (unsigned long long)val);
    }
}
void nvn_QueueSubmitCommands(void* queue, int count, void* cmd_buffers) {
    static thread_local bool t_sub_pinned = false;
    if (!t_sub_pinned) { t_sub_pinned = true; ac2_pin_big_cores("QueueSubmit"); }
    if (!s_video_active && g_video_end_frame > 0 && cmd_buffers && count > 0) {
        uint64_t t_s0 = prof_now_ns();
        {
            std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
            ensure_ubo_arena(s_ubo_cur);
            ubo_dedup_reset();
            const uint64_t* cbs = (const uint64_t*)cmd_buffers;
            for (int i = 0; i < count; i++) emit_replayed_cb((const void*)(uintptr_t)cbs[i], 0);
            for (const auto& kv : s_nvn_counter_writes) nvn_write_counter_slot(kv.first, kv.second);
        }
        s_prof_submit_ns.fetch_add(prof_now_ns() - t_s0, std::memory_order_relaxed);
        s_prof_submit_cnt.fetch_add(1, std::memory_order_relaxed);
    }
    static int s_sub_log = 0;
    if (s_sub_log < 12 || s_sub_log % 60 == 0) {
        uint64_t h0 = 0, h1 = 0;
        if (cmd_buffers && count > 0) h0 = ((uint64_t*)cmd_buffers)[0];
        if (cmd_buffers && count > 1) h1 = ((uint64_t*)cmd_buffers)[1];
        LOGI("[NVN-GPU-EXEC #%d] queue=%p count=%d h[0]=0x%lx h[1]=0x%lx | begin=%lu end=%lu rt=%lu clr=%lu draw=%lu copy=%lu prog=%lu",
             s_sub_log, queue, count, (unsigned long)h0, (unsigned long)h1,
             (unsigned long)s_cmd_begin_cnt, (unsigned long)s_cmd_end_cnt, (unsigned long)s_cmd_rt_cnt,
             (unsigned long)s_cmd_clear_cnt, (unsigned long)s_cmd_draw_cnt, (unsigned long)s_cmd_copy_cnt, (unsigned long)s_cmd_prog_cnt);
    }
    s_sub_log++;
}

static uint64_t s_nvn_rendered_frames = 0;

void* get_active_nvn_window() { 
    return s_active_nvn_window ? s_active_nvn_window : (void*)s_fake_native_window; 
}
void* get_active_nvn_queue() { 
    static uint8_t s_mock_nvn_queue[512] __attribute__((aligned(64))) = {0};
    return s_active_nvn_queue ? s_active_nvn_queue : (void*)s_mock_nvn_queue; 
}

static uint32_t* s_frame_rgba_buf = nullptr;
static bool s_display_ready = false;

static std::atomic<uint64_t> g_hid_touch_buttons{0};
static std::atomic<uint64_t> g_hid_pad_buttons{0};
static std::atomic<int32_t> g_hid_touch_lx{0};
static std::atomic<int32_t> g_hid_touch_ly{0};
static std::atomic<int32_t> g_hid_touch_rx{0};
static std::atomic<int32_t> g_hid_touch_ry{0};
static std::atomic<int32_t> g_hid_pad_lx{0};
static std::atomic<int32_t> g_hid_pad_ly{0};
static std::atomic<int32_t> g_hid_pad_rx{0};
static std::atomic<int32_t> g_hid_pad_ry{0};

static inline int32_t norm_to_s16(float v) {
    if (v > 1.0f) v = 1.0f;
    if (v < -1.0f) v = -1.0f;
    return (int32_t)(v * 32767.0f);
}

} // end extern "C" temporarily

namespace hle {
void set_touch_buttons(uint64_t mask) {
    g_hid_touch_buttons.store(mask, std::memory_order_relaxed);
}
void set_gamepad_buttons(uint64_t mask) {
    g_hid_pad_buttons.store(mask, std::memory_order_relaxed);
}
void set_touch_axes(float lx, float ly, float rx, float ry) {
    g_hid_touch_lx.store(norm_to_s16(lx), std::memory_order_relaxed);
    g_hid_touch_ly.store(norm_to_s16(ly), std::memory_order_relaxed);
    g_hid_touch_rx.store(norm_to_s16(rx), std::memory_order_relaxed);
    g_hid_touch_ry.store(norm_to_s16(ry), std::memory_order_relaxed);
}
void set_gamepad_axes(float lx, float ly, float rx, float ry) {
    g_hid_pad_lx.store(norm_to_s16(lx), std::memory_order_relaxed);
    g_hid_pad_ly.store(norm_to_s16(ly), std::memory_order_relaxed);
    g_hid_pad_rx.store(norm_to_s16(rx), std::memory_order_relaxed);
    g_hid_pad_ry.store(norm_to_s16(ry), std::memory_order_relaxed);
}
} // namespace hle

extern "C" {
void update_x11_frame(const uint8_t* luma) {
    if (!s_frame_rgba_buf || !luma) return;
    for (int p = 0; p < 1280 * 720; p++) {
        uint32_t val = luma[p];
        s_frame_rgba_buf[p] = 0xFF000000U | (val << 16) | (val << 8) | val;
    }
    nvn_vk::upload_and_present(s_frame_rgba_buf, 1280, 720, nullptr);
}

void init_visual_display() {
    if (s_display_ready) return;
    if (!s_frame_rgba_buf) {
        s_frame_rgba_buf = (uint32_t*)calloc(1280ULL * 720ULL, sizeof(uint32_t));
    }
    s_display_ready = true;
    LOGI("[DISPLAY-VK] >>> Android Vulkan 1280x720 Display Buffer Ready <<<");
}

void render_x11_frame(uint64_t frame_num) {
    (void)frame_num;
}

static void present_pixels_to_vk(const void* px_src, int tex_w, int tex_h, bool already_presented) {
    if (already_presented) return;
    if (px_src && (uintptr_t)px_src >= 0x40000000ULL && tex_w > 0 && tex_h > 0) {
        nvn_vk::upload_and_present(px_src, tex_w, tex_h, nullptr);
    }
}

static uint32_t s_yuv_lut_init = 0;
static int s_y_tab[256], s_vr_tab[256], s_vg_tab[256], s_ug_tab[256], s_ub_tab[256];
static uint8_t s_clip_tab[1024];
static void init_yuv_luts() {
    if (s_yuv_lut_init) return;
    for (int i = 0; i < 256; i++) {
        int c = (i > 16) ? (i - 16) : 0;
        int d = i - 128;
        s_y_tab[i]  = (298 * c + 128) >> 8;
        s_vr_tab[i] = (409 * d) >> 8;
        s_vg_tab[i] = (-208 * d) >> 8;
        s_ug_tab[i] = (-100 * d) >> 8;
        s_ub_tab[i] = (516 * d) >> 8;
    }
    for (int i = 0; i < 1024; i++) {
        int v = i - 384;
        s_clip_tab[i] = (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
    }
    s_yuv_lut_init = 1;
}

uint32_t nvn_WindowInitialize(void* window, void* builder) {
    s_active_nvn_window = window;
    LOGI("[NVN-HLE] >>> *** REAL NVN WINDOW INITIALIZED! window=%p, builder=%p *** <<<", window, builder);
    init_visual_display();
    nvn_vk::init_graphics_pipeline();
    hle::install_sdk_locale_trampolines();
    return 1;
}

void nvn_QueuePresentTexture(void* queue, void* window, int texture_idx) {
    s_nvn_rendered_frames++;
    if (queue) s_active_nvn_queue = queue;
    if (window) s_active_nvn_window = window;

    void* tex_obj = (texture_idx >= 0 && texture_idx < 4) ? s_nvn_textures[texture_idx] : nullptr;
    void* px_src = nullptr;
    int tex_w = 1280, tex_h = 720, tex_fmt = 0x25;
    const uint8_t* yp = nullptr; const uint8_t* up = nullptr; const uint8_t* vp = nullptr;
    int yw = 0, yh = 0, uw = 0, uh = 0;
    static uint64_t s_prev_yuv_gen = 0;
    bool yuv_updated = false;
    {
        std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
        auto it = s_tex_infos.find(tex_obj);
        if (it != s_tex_infos.end()) {
            px_src = it->second.ptr; tex_w = it->second.width; tex_h = it->second.height; tex_fmt = it->second.format;
        }
        if (s_live_yuv_gen != s_prev_yuv_gen && s_live_y_tex) {
            s_prev_yuv_gen = s_live_yuv_gen;
            yuv_updated = true;
            s_video_active = true;
            auto iy = s_tex_infos.find(s_live_y_tex);
            if (iy != s_tex_infos.end()) { yp = iy->second.ptr; yw = iy->second.width; yh = iy->second.height; }
            if (s_live_u_tex && s_tex_infos.count(s_live_u_tex)) {
                auto& ui = s_tex_infos[s_live_u_tex]; up = ui.ptr; uw = ui.width; uh = ui.height;
            }
            if (s_live_v_tex && s_tex_infos.count(s_live_v_tex)) { vp = s_tex_infos[s_live_v_tex].ptr; }
        } else if (s_video_active && s_live_yuv_gen == s_prev_yuv_gen) {
            s_video_active = false;
            s_live_y_tex = nullptr; s_live_u_tex = nullptr; s_live_v_tex = nullptr;
            LOGI("[NVN-VIDEO-END] Video playback paused/ended at Frame #%lu!", (unsigned long)s_nvn_rendered_frames);
            g_video_end_frame = s_nvn_rendered_frames;
        }
    }
    if (!px_src) px_src = s_nvn_pool_mapped_buffer;
    if (s_nvn_rendered_frames <= 5 || (s_nvn_rendered_frames % 120) == 0) {
        LOGI("[GENUINE-NVN-PRESENT] >>> Frame #%lu queue=%p win=%p idx=%d tex=%p (%dx%d fmt=0x%x) px=%p <<<",
             (unsigned long)s_nvn_rendered_frames, queue, window, texture_idx, tex_obj, tex_w, tex_h, tex_fmt, px_src);
    }
    if ((s_nvn_rendered_frames % 120) == 0) {
        LOGI("[3D-SKIP-STATS F#%lu] ok=%lu rt0=%lu dim=%lu fmt=%lu dep=%lu str=%lu va=%lu ub=%lu mz=%lu span=%lu cap=%lu",
             (unsigned long)s_nvn_rendered_frames,
             (unsigned long)s_sk_ok.load(), (unsigned long)s_sk_rt.load(), (unsigned long)s_sk_dim.load(),
             (unsigned long)s_sk_fmt.load(), (unsigned long)s_sk_dep.load(), (unsigned long)s_sk_str.load(),
             (unsigned long)s_sk_va.load(), (unsigned long)s_sk_ub.load(), (unsigned long)s_sk_mz.load(),
             (unsigned long)s_sk_span.load(), (unsigned long)s_sk_cap.load());
        LOGI("[3D-DRAW-STATS F#%lu] DA=%lu DE=%lu DEBaseVtx=%lu DEInst=%lu DAInst=%lu DEInd=%lu DAInd=%lu DTex=%lu Gen=%lu",
             (unsigned long)s_nvn_rendered_frames,
             (unsigned long)s_cnt_da.load(), (unsigned long)s_cnt_de.load(),
             (unsigned long)s_cnt_debv.load(), (unsigned long)s_cnt_dei.load(),
             (unsigned long)s_cnt_dai.load(), (unsigned long)s_cnt_deind.load(),
             (unsigned long)s_cnt_daind.load(), (unsigned long)s_cnt_dtex.load(),
             (unsigned long)s_cnt_dgen.load());
    }

    bool direct_vk = false;
    if (yuv_updated && yp && yw > 0 && yh > 0 && s_frame_rgba_buf) {
        init_yuv_luts();
        const uint8_t* clip = s_clip_tab + 384;
        if (yw == 1280 && yh == 720 && uw == 640 && uh >= 360) {
            for (int y = 0; y < 720; y++) {
                const uint8_t* yr = yp + (size_t)y * 1280;
                const uint8_t* ur = up + (size_t)(y >> 1) * 640;
                const uint8_t* vr = vp + (size_t)(y >> 1) * 640;
                uint32_t* dr = s_frame_rgba_buf + (size_t)y * 1280;
                for (int x = 0; x < 1280; x += 2) {
                    int u = ur[x >> 1], v = vr[x >> 1];
                    int vr_d = s_vr_tab[v], uvg = s_ug_tab[u] + s_vg_tab[v], ub_d = s_ub_tab[u];
                    int y0 = s_y_tab[yr[x]], y1 = s_y_tab[yr[x + 1]];
                    dr[x]     = 0xFF000000U | ((uint32_t)clip[y0 + ub_d] << 16) | ((uint32_t)clip[y0 + uvg] << 8) | clip[y0 + vr_d];
                    dr[x + 1] = 0xFF000000U | ((uint32_t)clip[y1 + ub_d] << 16) | ((uint32_t)clip[y1 + uvg] << 8) | clip[y1 + vr_d];
                }
            }
        } else {
            static int s_last_yw = 0, s_last_yh = 0, s_sx_map[1280], s_sy_map[720];
            if (s_last_yw != yw || s_last_yh != yh) {
                s_last_yw = yw; s_last_yh = yh;
                for (int i = 0; i < 1280; i++) s_sx_map[i] = (i * yw) / 1280;
                for (int i = 0; i < 720; i++) s_sy_map[i] = (i * yh) / 720;
            }
            for (int dy = 0; dy < 720; dy++) {
                int sy = s_sy_map[dy];
                const uint8_t* yr = yp + (size_t)sy * (size_t)yw;
                int cy = sy >> 1; if (cy >= uh) cy = uh - 1;
                const uint8_t* ur = (up && uw > 0 && uh > 0) ? (up + (size_t)cy * (size_t)uw) : nullptr;
                const uint8_t* vr = (vp && uw > 0 && uh > 0) ? (vp + (size_t)cy * (size_t)uw) : nullptr;
                uint32_t* dr = s_frame_rgba_buf + (size_t)dy * 1280;
                for (int dx = 0; dx < 1280; dx++) {
                    int sx = s_sx_map[dx];
                    int y0 = s_y_tab[yr[sx]];
                    if (ur && vr) {
                        int cx = sx >> 1; if (cx >= uw) cx = uw - 1;
                        int u = ur[cx], v = vr[cx];
                        dr[dx] = 0xFF000000U | ((uint32_t)clip[y0 + s_ub_tab[u]] << 16) | ((uint32_t)clip[y0 + s_ug_tab[u] + s_vg_tab[v]] << 8) | clip[y0 + s_vr_tab[v]];
                    } else {
                        uint32_t Y = yr[sx];
                        dr[dx] = 0xFF000000U | (Y << 16) | (Y << 8) | Y;
                    }
                }
            }
        }
        nvn_vk::upload_and_present(s_frame_rgba_buf, 1280, 720, nullptr);
        direct_vk = true;
    }
    uint64_t prof_vk_ns = 0;
    if (!direct_vk && !s_video_active && g_video_end_frame > 0 && nvn_vk::is_pipeline_ready() && s_frame_rgba_buf) {
        std::vector<nvn_vk::GpuCmd> cmds_copy;
        const uint8_t* ubo_ptr = nullptr;
        size_t ubo_bytes = 0;
        {
            std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
            cmds_copy.swap(s_gpu_frame_cmds);
            ubo_ptr = s_ubo_arenas[s_ubo_cur];
            ubo_bytes = s_ubo_used;
            s_ubo_cur ^= 1;
            s_ubo_used = 4096;
            ensure_ubo_arena(s_ubo_cur);
            ubo_dedup_reset();
            s_gpu_frame_cmds.reserve(2048);
        }
        static thread_local bool t_pres_pinned = false;
        if (!t_pres_pinned) { t_pres_pinned = true; ac2_pin_big_cores("QueuePresent"); }
        s_last_frame_cmds = (uint32_t)cmds_copy.size();
        uint64_t t_vk0 = prof_now_ns();
        if (cmds_copy.empty()) {
            direct_vk = true;
        } else if (nvn_vk::execute_gpu_frame(cmds_copy.data(), cmds_copy.size(),
                                             ubo_ptr, ubo_bytes,
                                             (uint64_t)(uintptr_t)tex_obj,
                                             s_win_crop_w > 0 ? s_win_crop_w : tex_w,
                                             s_win_crop_h > 0 ? s_win_crop_h : tex_h,
                                             s_frame_rgba_buf)) {
            prof_vk_ns = prof_now_ns() - t_vk0;
            direct_vk = true;
            static bool s_saved_menu_bmp = false, s_saved_3d_bmp = false;
            if (false && !s_saved_menu_bmp && s_nvn_rendered_frames >= g_video_end_frame + 120) {
                s_saved_menu_bmp = true;
                save_frame_bmp("/sdcard/Download/frame_menu.bmp", s_frame_rgba_buf, 1280, 720);
                LOGI("[FRAME-EXPORT-633] Saved /sdcard/Download/frame_menu.bmp (cmds=%zu)", cmds_copy.size());
            }
            static bool s_saved_world_bmp = false;
            if (false && !s_saved_3d_bmp && cmds_copy.size() >= 60) {
                s_saved_3d_bmp = true;
                save_frame_bmp("/sdcard/Download/frame_3d.bmp", s_frame_rgba_buf, 1280, 720);
                LOGI("[FRAME-EXPORT-633] Saved /sdcard/Download/frame_3d.bmp (cmds=%zu)", cmds_copy.size());
            }
            if (false && !s_saved_world_bmp && cmds_copy.size() >= 250 && s_nvn_rendered_frames >= g_video_end_frame + 300) {
                s_saved_world_bmp = true;
                save_frame_bmp("/sdcard/Download/frame_3d_world.bmp", s_frame_rgba_buf, 1280, 720);
                LOGI("[FRAME-EXPORT-633] Saved /sdcard/Download/frame_3d_world.bmp (cmds=%zu)", cmds_copy.size());
            }
        }
    }
    uint64_t t_x0 = prof_now_ns();
    present_pixels_to_vk(px_src, tex_w, tex_h, direct_vk);
    uint64_t prof_x11_ns = prof_now_ns() - t_x0;
    {
        static uint64_t s_prev_pres_ns = 0;
        uint64_t now_ns = prof_now_ns();
        uint64_t wall_ns = (s_prev_pres_ns > 0) ? (now_ns - s_prev_pres_ns) : 0;
        s_prev_pres_ns = now_ns;
        uint64_t sub_ns = s_prof_submit_ns.exchange(0, std::memory_order_relaxed);
        uint64_t sidx_ns = s_prof_sub_idx_ns.exchange(0, std::memory_order_relaxed);
        uint64_t subo_ns = s_prof_sub_ubo_ns.exchange(0, std::memory_order_relaxed);
        uint64_t stex_ns = s_prof_sub_tex_ns.exchange(0, std::memory_order_relaxed);
        uint32_t sub_n  = s_prof_submit_cnt.exchange(0, std::memory_order_relaxed);
        uint64_t rec_ns = s_prof_rec_draw_ns.exchange(0, std::memory_order_relaxed);
        if (!s_video_active && g_video_end_frame > 0 && (s_nvn_rendered_frames % 15ULL) == 0) {
            int64_t other_ns = (int64_t)wall_ns - (int64_t)sub_ns - (int64_t)prof_vk_ns - (int64_t)prof_x11_ns - (int64_t)rec_ns;
            LOGI("[PERF-FRAME #%lu] wall=%.2fms | submit=%.2fms(idx=%.2f ubo=%.2f tex=%.2f n=%u) vk=%.2fms pres=%.2fms rec_draw=%.2fms game_other=%.2fms",
                 (unsigned long)s_nvn_rendered_frames,
                 wall_ns / 1e6, sub_ns / 1e6, sidx_ns / 1e6, subo_ns / 1e6, stex_ns / 1e6, sub_n,
                 prof_vk_ns / 1e6, prof_x11_ns / 1e6, rec_ns / 1e6, other_ns / 1e6);
        }
    }
    if (g_menu_xray) {
        g_menu_xray = false;
        LOGI("[MENU-XRAY-END] Captured full post-video frame #%lu!", (unsigned long)s_nvn_rendered_frames);
    }
    if (false) {
        g_menu_xray = true;
        LOGI("[MENU-XRAY-BEGIN] Capturing full post-video frame #%lu...", (unsigned long)(s_nvn_rendered_frames + 1));
    }

    if (false && s_nvn_rendered_frames == 1 && px_src) {
        save_frame_bmp("/sdcard/Download/frame_001.bmp", px_src, tex_w > 0 ? tex_w : 1280, tex_h > 0 ? tex_h : 720);
    }
}
}

extern "C" void* nvn_BootstrapLoader(const char* name);

void* nvn_DeviceGetProcAddress(void* device, const char* name) {
    if (!name) return (void*)&nvn_DeviceInitialize;
    return nvn_BootstrapLoader(name);
}

extern "C" {
    uint32_t nvn_WindowBuilderSetDefaults(void* b);
    uint32_t nvn_WindowBuilderSetDevice(void* b, void* dev);
    uint32_t nvn_WindowBuilderSetNativeWindow(void* b, void* win);
    uint32_t nvn_WindowBuilderSetTextures(void* b, int count, void* texs);
    uint32_t nvn_WindowBuilderSetPresentInterval(void* b, int interval);
}

extern "C" void* nvn_BootstrapLoader(const char* name) {
    static int s_nvn_proc_count = 0;
    if (s_nvn_proc_count++ < 40 || s_nvn_proc_count % 200 == 0) {
        LOGI("[NVN-PROC #%d] Requested: %s", s_nvn_proc_count, name);
    }
    if (!name) return (void*)&nvn_generic_stub;

    // Device & Proc
    if (strcmp(name, "nvnDeviceGetProcAddress") == 0) return (void*)&nvn_DeviceGetProcAddress;
    if (strcmp(name, "nvnDeviceInitialize") == 0) return (void*)&nvn_DeviceInitialize;
    if (strcmp(name, "nvnDeviceGetInteger") == 0) return (void*)&nvn_DeviceGetInteger;
    if (strcmp(name, "nvnDeviceGetTextureHandle") == 0) return (void*)&nvn_DeviceGetTextureHandle;
    if (strcmp(name, "nvnDeviceGetTexelFetchHandle") == 0) return (void*)&nvn_DeviceGetTextureHandle;
    if (strcmp(name, "nvnDeviceGetSeparateTextureHandle") == 0) return (void*)&nvn_DeviceGetSeparateTextureHandle;
    if (strcmp(name, "nvnDeviceGetSeparateSamplerHandle") == 0) return (void*)&nvn_DeviceGetSeparateSamplerHandle;

    // Queue & Window
    if (strcmp(name, "nvnQueueInitialize") == 0) return (void*)&nvn_QueueInitialize;
    if (strcmp(name, "nvnQueueGetError") == 0) return (void*)&nvn_QueueGetError;
    if (strcmp(name, "nvnQueueSubmitCommands") == 0) return (void*)&nvn_QueueSubmitCommands;
    if (strcmp(name, "nvnQueuePresentTexture") == 0) return (void*)&nvn_QueuePresentTexture;
    if (strcmp(name, "nvnWindowInitialize") == 0) return (void*)&nvn_WindowInitialize;
    if (strcmp(name, "nvnWindowAcquireTexture") == 0) return (void*)&nvn_WindowAcquireTexture;
    if (strcmp(name, "nvnWindowBuilderSetDefaults") == 0) return (void*)&nvn_WindowBuilderSetDefaults;
    if (strcmp(name, "nvnWindowBuilderSetDevice") == 0) return (void*)&nvn_WindowBuilderSetDevice;
    if (strcmp(name, "nvnWindowBuilderSetNativeWindow") == 0) return (void*)&nvn_WindowBuilderSetNativeWindow;
    if (strcmp(name, "nvnWindowBuilderSetTextures") == 0) return (void*)&nvn_WindowBuilderSetTextures;
    if (strcmp(name, "nvnWindowBuilderSetPresentInterval") == 0) return (void*)&nvn_WindowBuilderSetPresentInterval;

    // MemoryPool
    if (strcmp(name, "nvnMemoryPoolBuilderSetDefaults") == 0) return (void*)&nvn_MemoryPoolBuilderSetDefaults;
    if (strcmp(name, "nvnMemoryPoolBuilderSetDevice") == 0) return (void*)&nvn_MemoryPoolBuilderSetDevice;
    if (strcmp(name, "nvnMemoryPoolBuilderSetFlags") == 0) return (void*)&nvn_MemoryPoolBuilderSetFlags;
    if (strcmp(name, "nvnMemoryPoolBuilderSetStorage") == 0) return (void*)&nvn_MemoryPoolBuilderSetStorage;
    if (strcmp(name, "nvnMemoryPoolBuilderGetMemory") == 0) return (void*)&nvn_MemoryPoolBuilderGetMemory;
    if (strcmp(name, "nvnMemoryPoolBuilderGetSize") == 0) return (void*)&nvn_MemoryPoolBuilderGetSize;
    if (strcmp(name, "nvnMemoryPoolBuilderGetFlags") == 0) return (void*)&nvn_MemoryPoolBuilderGetFlags;
    if (strcmp(name, "nvnMemoryPoolInitialize") == 0) return (void*)&nvn_MemoryPoolInitialize;
    if (strcmp(name, "nvnMemoryPoolFinalize") == 0) return (void*)&nvn_MemoryPoolFinalize;
    if (strcmp(name, "nvnMemoryPoolMap") == 0) return (void*)&nvn_MemoryPoolMap;
    if (strcmp(name, "nvnMemoryPoolGetBufferAddress") == 0) return (void*)&nvn_MemoryPoolGetBufferAddress;
    if (strcmp(name, "nvnMemoryPoolGetSize") == 0) return (void*)&nvn_MemoryPoolGetSize;
    if (strcmp(name, "nvnMemoryPoolGetFlags") == 0) return (void*)&nvn_MemoryPoolGetFlags;
    if (strcmp(name, "nvnMemoryPoolFlushMappedRange") == 0) return (void*)&nvn_MemoryPoolFlushMappedRange;
    if (strcmp(name, "nvnMemoryPoolInvalidateMappedRange") == 0) return (void*)&nvn_MemoryPoolInvalidateMappedRange;

    // Buffer
    if (strcmp(name, "nvnBufferBuilderSetDefaults") == 0) return (void*)&nvn_BufferBuilderSetDefaults;
    if (strcmp(name, "nvnBufferBuilderSetDevice") == 0) return (void*)&nvn_BufferBuilderSetDevice;
    if (strcmp(name, "nvnBufferBuilderSetStorage") == 0) return (void*)&nvn_BufferBuilderSetStorage;
    if (strcmp(name, "nvnBufferBuilderGetMemoryPool") == 0) return (void*)&nvn_BufferBuilderGetMemoryPool;
    if (strcmp(name, "nvnBufferBuilderGetMemoryOffset") == 0) return (void*)&nvn_BufferBuilderGetMemoryOffset;
    if (strcmp(name, "nvnBufferBuilderGetSize") == 0) return (void*)&nvn_BufferBuilderGetSize;
    if (strcmp(name, "nvnBufferInitialize") == 0) return (void*)&nvn_BufferInitialize;
    if (strcmp(name, "nvnBufferFinalize") == 0) return (void*)&nvn_BufferFinalize;
    if (strcmp(name, "nvnBufferMap") == 0) return (void*)&nvn_BufferMap;
    if (strcmp(name, "nvnBufferGetAddress") == 0) return (void*)&nvn_BufferGetAddress;
    if (strcmp(name, "nvnBufferGetSize") == 0) return (void*)&nvn_BufferGetSize;
    if (strcmp(name, "nvnBufferGetMemoryOffset") == 0) return (void*)&nvn_BufferGetMemoryOffset;
    if (strcmp(name, "nvnBufferGetMemoryPool") == 0) return (void*)&nvn_BufferGetMemoryPool;
    if (strcmp(name, "nvnBufferFlushMappedRange") == 0) return (void*)&nvn_BufferFlushMappedRange;
    if (strcmp(name, "nvnBufferInvalidateMappedRange") == 0) return (void*)&nvn_BufferInvalidateMappedRange;

    // Texture & TextureBuilder
    if (strcmp(name, "nvnTextureBuilderSetDefaults") == 0) return (void*)&nvn_TextureBuilderSetDefaults;
    if (strcmp(name, "nvnTextureBuilderSetDevice") == 0) return (void*)&nvn_TextureBuilderSetDevice;
    if (strcmp(name, "nvnTextureBuilderSetTarget") == 0) return (void*)&nvn_TextureBuilderSetTarget;
    if (strcmp(name, "nvnTextureBuilderSetFormat") == 0) return (void*)&nvn_TextureBuilderSetFormat;
    if (strcmp(name, "nvnTextureBuilderSetWidth") == 0) return (void*)&nvn_TextureBuilderSetWidth;
    if (strcmp(name, "nvnTextureBuilderSetHeight") == 0) return (void*)&nvn_TextureBuilderSetHeight;
    if (strcmp(name, "nvnTextureBuilderSetDepth") == 0) return (void*)&nvn_TextureBuilderSetDepth;
    if (strcmp(name, "nvnTextureBuilderSetLevels") == 0) return (void*)&nvn_TextureBuilderSetLevels;
    if (strcmp(name, "nvnTextureBuilderSetSamples") == 0) return (void*)&nvn_TextureBuilderSetSamples;
    if (strcmp(name, "nvnTextureBuilderSetFlags") == 0) return (void*)&nvn_TextureBuilderSetFlags;
    if (strcmp(name, "nvnTextureBuilderSetStride") == 0) return (void*)&nvn_TextureBuilderSetStride;
    if (strcmp(name, "nvnTextureBuilderSetSize1D") == 0) return (void*)&nvn_TextureBuilderSetSize1D;
    if (strcmp(name, "nvnTextureBuilderSetSize2D") == 0) return (void*)&nvn_TextureBuilderSetSize2D;
    if (strcmp(name, "nvnTextureBuilderSetSize3D") == 0) return (void*)&nvn_TextureBuilderSetSize3D;
    if (strcmp(name, "nvnTextureBuilderSetStorage") == 0) return (void*)&nvn_TextureBuilderSetStorage;
    if (strcmp(name, "nvnTextureBuilderGetWidth") == 0) return (void*)&nvn_TextureBuilderGetWidth;
    if (strcmp(name, "nvnTextureBuilderGetHeight") == 0) return (void*)&nvn_TextureBuilderGetHeight;
    if (strcmp(name, "nvnTextureBuilderGetDepth") == 0) return (void*)&nvn_TextureBuilderGetDepth;
    if (strcmp(name, "nvnTextureBuilderGetLevels") == 0) return (void*)&nvn_TextureBuilderGetLevels;
    if (strcmp(name, "nvnTextureBuilderGetFormat") == 0) return (void*)&nvn_TextureBuilderGetFormat;
    if (strcmp(name, "nvnTextureBuilderGetTarget") == 0) return (void*)&nvn_TextureBuilderGetTarget;
    if (strcmp(name, "nvnTextureBuilderGetStride") == 0) return (void*)&nvn_TextureBuilderGetStride;
    if (strcmp(name, "nvnTextureBuilderGetMemoryPool") == 0) return (void*)&nvn_TextureBuilderGetMemoryPool;
    if (strcmp(name, "nvnTextureBuilderGetMemoryOffset") == 0) return (void*)&nvn_TextureBuilderGetMemoryOffset;
    if (strcmp(name, "nvnTextureBuilderGetStorageAlignment") == 0) return (void*)&nvn_TextureBuilderGetStorageAlignment;
    if (strcmp(name, "nvnTextureBuilderGetStorageSize") == 0) return (void*)&nvn_TextureBuilderGetStorageSize;
    if (strcmp(name, "nvnTextureInitialize") == 0) return (void*)&nvn_TextureInitialize;
    if (strcmp(name, "nvnTextureFinalize") == 0) return (void*)&nvn_TextureFinalize;
    if (strcmp(name, "nvnTextureGetWidth") == 0) return (void*)&nvn_TextureGetWidth;
    if (strcmp(name, "nvnTextureGetHeight") == 0) return (void*)&nvn_TextureGetHeight;
    if (strcmp(name, "nvnTextureGetDepth") == 0) return (void*)&nvn_TextureGetDepth;
    if (strcmp(name, "nvnTextureGetLevels") == 0) return (void*)&nvn_TextureGetLevels;
    if (strcmp(name, "nvnTextureGetFormat") == 0) return (void*)&nvn_TextureGetFormat;
    if (strcmp(name, "nvnTextureGetTarget") == 0) return (void*)&nvn_TextureGetTarget;
    if (strcmp(name, "nvnTextureGetStride") == 0) return (void*)&nvn_TextureGetStride;
    if (strcmp(name, "nvnTextureGetStorageSize") == 0) return (void*)&nvn_TextureGetStorageSize;
    if (strcmp(name, "nvnTextureGetMemoryPool") == 0) return (void*)&nvn_TextureGetMemoryPool;
    if (strcmp(name, "nvnTextureGetMemoryOffset") == 0) return (void*)&nvn_TextureGetMemoryOffset;
    if (strcmp(name, "nvnTextureWriteTexels") == 0) return (void*)&nvn_TextureWriteTexels;
    if (strcmp(name, "nvnTextureWriteTexelsStrided") == 0) return (void*)&nvn_TextureWriteTexelsStrided;
    if (strcmp(name, "nvnCommandBufferSetCopyRowStride") == 0) return (void*)&nvn_CmdSetCopyRowStride;
    if (strcmp(name, "nvnCommandBufferSetCopyImageStride") == 0) return (void*)&nvn_CmdSetCopyImageStride;
    if (strcmp(name, "nvnCommandBufferGetCopyRowStride") == 0) return (void*)&nvn_CmdGetCopyRowStride;
    if (strcmp(name, "nvnCommandBufferGetCopyImageStride") == 0) return (void*)&nvn_CmdGetCopyImageStride;
    if (strcmp(name, "nvnTexturePoolRegisterTexture") == 0) return (void*)&nvn_TexturePoolRegisterTexture;

    // Program & CommandBuffer
    if (strcmp(name, "nvnProgramInitialize") == 0) return (void*)&nvn_ProgramInitialize;
    if (strcmp(name, "nvnProgramSetShaders") == 0) return (void*)&nvn_ProgramSetShaders;
    if (strcmp(name, "nvnProgramSetShadersExt") == 0) return (void*)&nvn_ProgramSetShadersExt;
    if (strcmp(name, "nvnCommandBufferBeginRecording") == 0) return (void*)&nvn_CmdBeginRec;
    if (strcmp(name, "nvnCommandBufferEndRecording") == 0) return (void*)&nvn_CmdEndRec;
    if (strcmp(name, "nvnCommandBufferSetRenderTargets") == 0) return (void*)&nvn_CmdSetRT;
    if (strcmp(name, "nvnCommandBufferSetViewport") == 0) return (void*)&nvn_CmdSetViewport;
    if (strcmp(name, "nvnCommandBufferSetViewports") == 0) return (void*)&nvn_CmdSetViewports;
    if (strcmp(name, "nvnCommandBufferBindVertexAttribState") == 0) return (void*)&nvn_CmdBindVertexAttribState;
    if (strcmp(name, "nvnCommandBufferBindVertexStreamState") == 0) return (void*)&nvn_CmdBindVertexStreamState;
    if (strcmp(name, "nvnCommandBufferClearDepthStencil") == 0) return (void*)&nvn_CmdClearDepthStencil;
    if (strstr(name, "CommandBufferClearColor")) return (void*)&nvn_CmdClearColor;
    if (strcmp(name, "nvnCommandBufferBindProgram") == 0) return (void*)&nvn_CmdBindProg;
    if (strcmp(name, "nvnCommandBufferBindTexture") == 0) return (void*)&nvn_CmdBindTexture;
    if (strcmp(name, "nvnCommandBufferBindTextures") == 0) return (void*)&nvn_CmdBindTextures;
    if (strcmp(name, "nvnCommandBufferBindSeparateTextures") == 0) return (void*)&nvn_CmdBindSeparateTextures;
    if (strcmp(name, "nvnCommandBufferBindUniformBuffers") == 0) return (void*)&nvn_CmdBindUniformBuffers;
    if (strcmp(name, "nvnCommandBufferBindVertexBuffers") == 0) return (void*)&nvn_CmdBindVertexBuffers;
    if (strcmp(name, "nvnCommandBufferDispatchCompute") == 0) return (void*)&nvn_CmdDispatchCompute;
    if (strcmp(name, "nvnCommandBufferBindSeparateTexture") == 0) return (void*)&nvn_CmdBindSeparateTexture;
    if (strcmp(name, "nvnCommandBufferBindVertexBuffer") == 0) return (void*)&nvn_CmdBindVertexBuffer;
    if (strcmp(name, "nvnCommandBufferBindUniformBuffer") == 0) return (void*)&nvn_CmdBindUniformBuffer;
    if (strcmp(name, "nvnCommandBufferUpdateUniformBuffer") == 0) return (void*)&nvn_CmdUpdateUniformBuffer;
    if (strcmp(name, "nvnCommandBufferDrawArrays") == 0) return (void*)&nvn_CmdDrawArrays;
    if (strcmp(name, "nvnCommandBufferDrawElements") == 0) return (void*)&nvn_CmdDrawElements;
    if (strcmp(name, "nvnCommandBufferDrawElementsBaseVertex") == 0) return (void*)&nvn_CmdDrawElementsBaseVertex;
    if (strcmp(name, "nvnCommandBufferDrawElementsInstanced") == 0) return (void*)&nvn_CmdDrawElementsInstanced;
    if (strcmp(name, "nvnCommandBufferDrawArraysInstanced") == 0) return (void*)&nvn_CmdDrawArraysInstanced;
    if (strcmp(name, "nvnCommandBufferDrawElementsIndirect") == 0) return (void*)&nvn_CmdDrawElementsIndirect;
    if (strcmp(name, "nvnCommandBufferDrawArraysIndirect") == 0) return (void*)&nvn_CmdDrawArraysIndirect;
    if (strcmp(name, "nvnCommandBufferDrawTexture") == 0) return (void*)&nvn_CmdDrawTexture;
    if (strstr(name, "CommandBufferDraw")) return (void*)&nvn_CmdDrawGeneric;
    if (strcmp(name, "nvnVertexAttribStateSetDefaults") == 0) return (void*)&nvn_VertexAttribStateSetDefaults;
    if (strcmp(name, "nvnVertexAttribStateSetFormat") == 0) return (void*)&nvn_VertexAttribStateSetFormat;
    if (strcmp(name, "nvnVertexAttribStateSetStreamIndex") == 0) return (void*)&nvn_VertexAttribStateSetStreamIndex;
    if (strcmp(name, "nvnVertexAttribStateGetFormat") == 0) return (void*)&nvn_VertexAttribStateGetFormat;
    if (strcmp(name, "nvnVertexAttribStateGetStreamIndex") == 0) return (void*)&nvn_VertexAttribStateGetStreamIndex;
    if (strcmp(name, "nvnVertexStreamStateSetDefaults") == 0) return (void*)&nvn_VertexStreamStateSetDefaults;
    if (strcmp(name, "nvnVertexStreamStateSetStride") == 0) return (void*)&nvn_VertexStreamStateSetStride;
    if (strcmp(name, "nvnVertexStreamStateSetDivisor") == 0) return (void*)&nvn_VertexStreamStateSetDivisor;
    if (strcmp(name, "nvnVertexStreamStateGetStride") == 0) return (void*)&nvn_VertexStreamStateGetStride;
    if (strcmp(name, "nvnVertexStreamStateGetDivisor") == 0) return (void*)&nvn_VertexStreamStateGetDivisor;
    if (strcmp(name, "nvnCommandBufferCopyBufferToTexture") == 0) return (void*)&nvn_CmdCopyBufferToTexture;
    if (strcmp(name, "nvnCommandBufferCopyTextureToTexture") == 0) return (void*)&nvn_CmdCopyTextureToTexture;
    if (strcmp(name, "nvnCommandBufferCopyBufferToBuffer") == 0) return (void*)&nvn_CmdCopyBufferToBuffer;
    if (strstr(name, "CommandBufferCopy")) return (void*)&nvn_CmdCopyGeneric;

    // Real NVN State Objects & Bindings
    if (strcmp(name, "nvnColorStateSetDefaults") == 0) return (void*)&nvn_ColorStateSetDefaults;
    if (strcmp(name, "nvnColorStateSetBlendEnable") == 0) return (void*)&nvn_ColorStateSetBlendEnable;
    if (strcmp(name, "nvnColorStateSetAlphaTest") == 0) return (void*)&nvn_ColorStateSetAlphaTest;
    if (strcmp(name, "nvnColorStateSetLogicOp") == 0) return (void*)&nvn_ColorStateSetLogicOp;
    if (strcmp(name, "nvnColorStateGetBlendEnable") == 0) return (void*)&nvn_ColorStateGetBlendEnable;
    if (strcmp(name, "nvnColorStateGetAlphaTest") == 0) return (void*)&nvn_ColorStateGetAlphaTest;
    if (strcmp(name, "nvnColorStateGetLogicOp") == 0) return (void*)&nvn_ColorStateGetLogicOp;
    if (strcmp(name, "nvnBlendStateSetDefaults") == 0) return (void*)&nvn_BlendStateSetDefaults;
    if (strcmp(name, "nvnBlendStateSetBlendTarget") == 0) return (void*)&nvn_BlendStateSetBlendTarget;
    if (strcmp(name, "nvnBlendStateSetBlendFunc") == 0) return (void*)&nvn_BlendStateSetBlendFunc;
    if (strcmp(name, "nvnBlendStateSetBlendEquation") == 0) return (void*)&nvn_BlendStateSetBlendEquation;
    if (strcmp(name, "nvnBlendStateGetBlendTarget") == 0) return (void*)&nvn_BlendStateGetBlendTarget;
    if (strcmp(name, "nvnBlendStateGetBlendFunc") == 0) return (void*)&nvn_BlendStateGetBlendFunc;
    if (strcmp(name, "nvnBlendStateGetBlendEquation") == 0) return (void*)&nvn_BlendStateGetBlendEquation;
    if (strcmp(name, "nvnDepthStencilStateSetDefaults") == 0) return (void*)&nvn_DepthStencilStateSetDefaults;
    if (strcmp(name, "nvnDepthStencilStateSetDepthTestEnable") == 0) return (void*)&nvn_DepthStencilStateSetDepthTestEnable;
    if (strcmp(name, "nvnDepthStencilStateSetDepthWriteEnable") == 0) return (void*)&nvn_DepthStencilStateSetDepthWriteEnable;
    if (strcmp(name, "nvnDepthStencilStateSetDepthFunc") == 0) return (void*)&nvn_DepthStencilStateSetDepthFunc;
    if (strcmp(name, "nvnDepthStencilStateSetStencilTestEnable") == 0) return (void*)&nvn_DepthStencilStateSetStencilTestEnable;
    if (strcmp(name, "nvnDepthStencilStateSetStencilFunc") == 0) return (void*)&nvn_DepthStencilStateSetStencilFunc;
    if (strcmp(name, "nvnDepthStencilStateSetStencilOp") == 0) return (void*)&nvn_DepthStencilStateSetStencilOp;
    if (strcmp(name, "nvnDepthStencilStateGetDepthTestEnable") == 0) return (void*)&nvn_DepthStencilStateGetDepthTestEnable;
    if (strcmp(name, "nvnDepthStencilStateGetDepthWriteEnable") == 0) return (void*)&nvn_DepthStencilStateGetDepthWriteEnable;
    if (strcmp(name, "nvnDepthStencilStateGetDepthFunc") == 0) return (void*)&nvn_DepthStencilStateGetDepthFunc;
    if (strcmp(name, "nvnDepthStencilStateGetStencilTestEnable") == 0) return (void*)&nvn_DepthStencilStateGetStencilTestEnable;
    if (strcmp(name, "nvnPolygonStateSetDefaults") == 0) return (void*)&nvn_PolygonStateSetDefaults;
    if (strcmp(name, "nvnPolygonStateSetCullFace") == 0) return (void*)&nvn_PolygonStateSetCullFace;
    if (strcmp(name, "nvnPolygonStateSetFrontFace") == 0) return (void*)&nvn_PolygonStateSetFrontFace;
    if (strcmp(name, "nvnPolygonStateSetPolygonMode") == 0) return (void*)&nvn_PolygonStateSetPolygonMode;
    if (strcmp(name, "nvnPolygonStateSetPolygonOffsetEnables") == 0) return (void*)&nvn_PolygonStateSetPolygonOffsetEnables;
    if (strcmp(name, "nvnPolygonStateGetCullFace") == 0) return (void*)&nvn_PolygonStateGetCullFace;
    if (strcmp(name, "nvnPolygonStateGetFrontFace") == 0) return (void*)&nvn_PolygonStateGetFrontFace;
    if (strcmp(name, "nvnPolygonStateGetPolygonMode") == 0) return (void*)&nvn_PolygonStateGetPolygonMode;
    if (strcmp(name, "nvnCommandBufferBindColorState") == 0) return (void*)&nvn_CmdBindColorState;
    if (strcmp(name, "nvnCommandBufferBindBlendState") == 0) return (void*)&nvn_CmdBindBlendState;
    if (strcmp(name, "nvnCommandBufferBindDepthStencilState") == 0) return (void*)&nvn_CmdBindDepthStencilState;
    if (strcmp(name, "nvnCommandBufferBindPolygonState") == 0) return (void*)&nvn_CmdBindPolygonState;
    if (strcmp(name, "nvnCommandBufferSetScissor") == 0) return (void*)&nvn_CmdSetScissor;
    if (strcmp(name, "nvnCommandBufferSetScissors") == 0) return (void*)&nvn_CmdSetScissors;
    if (strcmp(name, "nvnCommandBufferSetBlendColor") == 0) return (void*)&nvn_CmdSetBlendColor;
    if (strcmp(name, "nvnCommandBufferCallCommands") == 0) return (void*)&nvn_CmdCallCommands;
    if (strcmp(name, "nvnCommandBufferBindSeparateSampler") == 0) return (void*)&nvn_generic_stub;
    if (strcmp(name, "nvnDeviceSetDepthMode") == 0) return (void*)&nvn_DeviceSetDepthMode;
    if (strcmp(name, "nvnDeviceSetWindowOriginMode") == 0) return (void*)&nvn_DeviceSetWindowOriginMode;
    if (strcmp(name, "nvnWindowSetCrop") == 0) return (void*)&nvn_WindowSetCrop;
    if (strcmp(name, "nvnChannelMaskStateSetDefaults") == 0) return (void*)&nvn_ChannelMaskStateSetDefaults;
    if (strcmp(name, "nvnChannelMaskStateSetChannelMask") == 0) return (void*)&nvn_ChannelMaskStateSetChannelMask;
    if (strcmp(name, "nvnChannelMaskStateGetChannelMask") == 0) return (void*)&nvn_ChannelMaskStateGetChannelMask;
    if (strcmp(name, "nvnCommandBufferBindChannelMaskState") == 0) return (void*)&nvn_CmdBindChannelMaskState;
    if (strcmp(name, "nvnCommandBufferSetDepthRange") == 0) return (void*)&nvn_CmdSetDepthRange;
    if (strcmp(name, "nvnCommandBufferSetDepthRanges") == 0) return (void*)&nvn_CmdSetDepthRanges;
    if (strcmp(name, "nvnCommandBufferClearTexture") == 0) return (void*)&nvn_CmdClearTexture;
    if (strcmp(name, "nvnCommandBufferClearTexturei") == 0) return (void*)&nvn_CmdClearTexturei;
    if (strcmp(name, "nvnCommandBufferClearTextureui") == 0) return (void*)&nvn_CmdClearTextureui;
    if (strstr(name, "Downsample")) return (void*)&nvn_ProbeDownsample;
    if (strcmp(name, "nvnCommandBufferBindImage") == 0 || strcmp(name, "nvnCommandBufferBindImages") == 0) return (void*)&nvn_ProbeBindImages;
    if (strcmp(name, "nvnCommandBufferBindStorageBuffer") == 0 || strcmp(name, "nvnCommandBufferBindStorageBuffers") == 0) return (void*)&nvn_ProbeBindSSBOs;
    if (strcmp(name, "nvnCommandBufferDiscardColor") == 0) return (void*)&nvn_ProbeDiscardColor;
    if (strcmp(name, "nvnCommandBufferSaveZCullData") == 0) return (void*)(+[](void* cb, uint64_t dst, size_t sz) {
        static int c = 0; if (c++ < 16) LOGI("[PROBE-ZCULL] SaveZCull dst=0x%lx sz=0x%zx", (unsigned long)dst, sz);
    });
    if (strcmp(name, "nvnCommandBufferRestoreZCullData") == 0) return (void*)(+[](void* cb, uint64_t src, size_t sz) {
        static int c = 0; if (c++ < 16) LOGI("[PROBE-ZCULL] RestoreZCull src=0x%lx sz=0x%zx", (unsigned long)src, sz);
    });
    if (strcmp(name, "nvnCommandBufferResolveDepthBuffer") == 0) return (void*)(+[](void* cb) {
        static int c = 0; if (c++ < 16) LOGI("[PROBE-ZCULL] ResolveDepth cb=%p", cb);
    });
    if (strcmp(name, "nvnCommandBufferReportCounter") == 0) return (void*)(+[](void* cb, int counter, uint64_t addr) {
        uint64_t val = 0;
        bool queued_gpu_occ = false;
        {
            std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
            if (counter == 0) {
                val = nvn_now_ns();
                s_nvn_counter_writes[addr] = val;
                nvn_write_counter_slot(addr, val);
            } else if (!s_video_active && g_video_end_frame > 0) {
                if (s_cb_ops[cb].size() < 8192) {
                    HleRecOp op{}; op.type = HleRecOp::QUERY_REPORT;
                    op.cmd.type = nvn_vk::GpuCmd::QUERY_REPORT;
                    op.cmd.query_addr = addr;
                    s_cb_ops[cb].push_back(std::move(op));
                    queued_gpu_occ = true;
                }
                s_nvn_counter_writes.erase(addr);
            } else {
                static uint64_t s_samples_seq = 10000ULL;
                s_samples_seq += 10000ULL;
                val = s_samples_seq;
                s_nvn_counter_writes[addr] = val;
                nvn_write_counter_slot(addr, val);
            }
        }
        static int c = 0, c1 = 0;
        if (c++ < 8 || (counter != 0 && queued_gpu_occ && c1++ < 16)) {
            LOGI("[NVN-REPORT-CTR #%d] cb=%p ctr=%d addr=0x%lx gpu_occ=%d", c, cb, counter, (unsigned long)addr, queued_gpu_occ ? 1 : 0);
        }
    });
    if (strcmp(name, "nvnCommandBufferReportValue") == 0) return (void*)(+[](void* cb, uint32_t value, uint64_t addr) {
        uint64_t val = (uint64_t)value;
        {
            std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
            s_nvn_counter_writes[addr] = val;
            nvn_write_counter_slot(addr, val);
        }
        static int c = 0;
        if (c++ < 24) LOGI("[NVN-REPORT-VAL #%d] cb=%p val=%u addr=0x%lx", c, cb, value, (unsigned long)addr);
    });
    if (strcmp(name, "nvnCommandBufferResetCounter") == 0) return (void*)(+[](void* cb, int counter) {
        if (counter != 0 && !s_video_active && g_video_end_frame > 0) {
            std::lock_guard<std::mutex> lk(s_nvn_res_mtx);
            if (s_cb_ops[cb].size() < 8192) {
                HleRecOp op{}; op.type = HleRecOp::QUERY_RESET;
                op.cmd.type = nvn_vk::GpuCmd::QUERY_RESET;
                s_cb_ops[cb].push_back(std::move(op));
            }
        }
        static int c = 0;
        if (c++ < 16) LOGI("[NVN-RESET-CTR #%d] cb=%p ctr=%d", c, cb, counter);
    });
    if (strcmp(name, "nvnCommandBufferSetRenderEnable") == 0) return (void*)(+[](void* cb, int en) {
        static int c = 0; if (!en && c++ < 32) LOGI("[PROBE-CALL] SetRenderEnable(en=%d) cb=%p", en, cb);
    });
    if (strcmp(name, "nvnCommandBufferSetRenderEnableConditional") == 0) return (void*)(+[](void* cb, int mode, uint64_t addr) {
        static int c = 0; if (c++ < 32) LOGI("[PROBE-CALL] SetRenderEnableCond(mode=%d addr=0x%lx) cb=%p", mode, (unsigned long)addr, cb);
    });
    if (strcmp(name, "nvnCommandBufferMultiDrawElementsIndirectCount") == 0) return (void*)(+[](void* cb, int mode, int type, uint64_t ib, uint64_t ind, uint64_t cntb, int maxd, ptrdiff_t str) {
        static int c = 0; if (c++ < 32) LOGI("[PROBE-CALL] MultiDrawElementsIndCount(max=%d) cb=%p", maxd, cb);
    });
    if (strcmp(name, "nvnCommandBufferMultiDrawArraysIndirectCount") == 0) return (void*)(+[](void* cb, int mode, uint64_t ind, uint64_t cntb, int maxd, ptrdiff_t str) {
        static int c = 0; if (c++ < 32) LOGI("[PROBE-CALL] MultiDrawArraysIndCount(max=%d) cb=%p", maxd, cb);
    });
    if (strcmp(name, "nvnCommandBufferCopyCommands") == 0) return (void*)(+[](void* cb, int cnt, const void* const* handles) {
        static int c = 0; if (c++ < 32) LOGI("[PROBE-CALL] CopyCommands(cnt=%d) cb=%p", cnt, cb);
    });
    if (strcmp(name, "nvnCommandBufferClearBuffer") == 0) return (void*)(+[](void* cb, uint64_t dst, size_t sz, uint32_t val) {
        static int c = 0; if (c++ < 32) LOGI("[PROBE-CALL] ClearBuffer(dst=0x%lx sz=0x%zx val=0x%x)", (unsigned long)dst, sz, val);
    });
    if (strcmp(name, "nvnCommandBufferSetProgramSubroutines") == 0) return (void*)(+[](void* cb, int st, int first, int cnt, const int* idx) {
        static int c = 0; if (c++ < 32) LOGI("[PROBE-CALL] SetProgramSubroutines(st=%d cnt=%d)", st, cnt);
    });
    if (strcmp(name, "nvnCommandBufferBeginTransformFeedback") == 0) return (void*)(+[](void* cb, uint64_t buf) {
        static int c = 0; if (c++ < 32) LOGI("[PROBE-CALL] BeginXFB(buf=0x%lx)", (unsigned long)buf);
    });
    if (strcmp(name, "nvnCommandBufferSetRasterizerDiscard") == 0) return (void*)(+[](void* cb, int disc) {
        static int c = 0; if (disc && c++ < 32) LOGI("[PROBE-CALL] SetRasterizerDiscard(%d)", disc);
    });

    {
        bool relevant = (strncmp(name, "nvnCommandBuffer", 16) == 0 ||
                         strncmp(name, "nvnQueue", 8) == 0 ||
                         strncmp(name, "nvnSync", 7) == 0 ||
                         strncmp(name, "nvnEvent", 8) == 0);
        if (relevant && !strstr(name, "Builder") && !strstr(name, "Get") && !strstr(name, "SetDebugLabel")) {
            static std::mutex s_unk_mtx;
            static std::unordered_map<std::string, int> s_unk_procs;
            std::lock_guard<std::mutex> lk(s_unk_mtx);
            if (s_unk_procs.size() < 256 && s_unk_procs.find(name) == s_unk_procs.end()) {
                s_unk_procs[name] = 1;
                LOGI("[NVN-UNHOOKED-CMD #%zu] %s", s_unk_procs.size(), name);
            }
        }
    }
    return (void*)&nvn_generic_stub;
}

 // extern "C"
extern "C" void* g_ac2_stream_mutex;
extern "C" uint64_t g_ac2_trylock_hits;
struct ActiveWaitSlot {
    bool in_use;
    uint64_t enter_ms;
    uintptr_t a0;
    uintptr_t caller;
    char fn[64];
};
static ActiveWaitSlot g_active_waits[32] = {};
static std::mutex g_active_waits_mtx;

extern "C" void hle_dump_blocked_threads() {
    std::lock_guard<std::mutex> lk(g_active_waits_mtx);
    int active_n = 0;
    for (int s = 0; s < 32; s++) {
        if (g_active_waits[s].in_use) {
            active_n++;
            LOGI("[BLOCKED-THREAD #%d] since=%lums fn=%s a0=0x%lx caller=main.elf+0x%lx",
                 active_n, (unsigned long)g_active_waits[s].enter_ms,
                 g_active_waits[s].fn, (unsigned long)g_active_waits[s].a0,
                 (unsigned long)g_active_waits[s].caller);
        }
    }
    LOGI("[BLOCKED-SUMMARY] total blocked inside HLE waits: %d", active_n);
}

namespace hle {
//  Scimitar Allocator Fallback Hook & 2.5GB Safe Heap Management
// ============================================================
static uintptr_t s_heap_base = 0;
static uintptr_t s_heap_curr = 0;
static size_t s_heap_size = 0x40000000ULL; // 1GB small-block arena

struct HleLargeBlock {
    void* raw_base;
    size_t map_size;
    size_t req_size;
};

struct HleHeapState {
    std::mutex mtx;
    uintptr_t base = 0;
    uintptr_t curr = 0;
    size_t arena_size = 0x40000000ULL;
    void* free_lists[15] = {nullptr}; // 32B .. 524288B
    std::unordered_map<uintptr_t, HleLargeBlock> large_blocks;
};

static constexpr uint64_t HLE_HEAP_MAGIC = 0x484C45424C4B3031ULL;
static constexpr uint64_t HLE_HEAP_FREED = 0x484C454652454530ULL;

std::atomic<size_t> g_hle_large_live_cnt{0};
std::atomic<size_t> g_hle_large_live_bytes{0};
std::atomic<size_t> g_hle_large_freed_cnt{0};
std::atomic<size_t> g_hle_large_freed_bytes{0};

extern "C" void hle_get_heap_stats(size_t* out_live_cnt, size_t* out_live_bytes, size_t* out_freed_cnt, size_t* out_freed_bytes) {
    if (out_live_cnt) *out_live_cnt = g_hle_large_live_cnt.load(std::memory_order_relaxed);
    if (out_live_bytes) *out_live_bytes = g_hle_large_live_bytes.load(std::memory_order_relaxed);
    if (out_freed_cnt) *out_freed_cnt = g_hle_large_freed_cnt.load(std::memory_order_relaxed);
    if (out_freed_bytes) *out_freed_bytes = g_hle_large_freed_bytes.load(std::memory_order_relaxed);
}

static HleHeapState& get_hle_heap() {
    static HleHeapState* s = new HleHeapState();
    return *s;
}

// Shared file-scope recycled pool (max 128MB cached) for low-memory (<4GB) blocks
static std::mutex s_recycled_pool_mtx;
static std::unordered_multimap<size_t, void*> s_recycled_blocks;
static size_t s_recycled_bytes = 0;
static constexpr size_t kMaxRecycledBytes = 128ULL * 1024ULL * 1024ULL;
static constexpr size_t kMaxRecycledBlock = 16ULL * 1024ULL * 1024ULL;
static std::atomic<uintptr_t> s_low_mem_hint{0x88000000ULL};
static std::atomic<uint64_t> s_recycle_hits{0};

extern "C" void* hle_heap_allocate(size_t sz, size_t align) {
    if (!sz) sz = 16;
    uint64_t max_heap = (g_main_base > 0x50000000ULL) ? (g_main_base + 0x10000000ULL) : 0x50000000ULL;
    if (sz > max_heap) {
        LOGW("[MEM] hle_heap_allocate: rejected request > capacity (sz=0x%zx)", sz);
        return nullptr;
    }
    if (align < 16) align = 16;

    HleHeapState& hs = get_hle_heap();
    void* ptr = nullptr;

    if (sz <= 524288 && align <= 16) {
        size_t bsz = 32;
        int b = 0;
        while (bsz < sz && b < 14) {
            bsz <<= 1;
            b++;
        }
        std::lock_guard<std::mutex> lk(hs.mtx);
        if (hs.free_lists[b]) {
            ptr = hs.free_lists[b];
            hs.free_lists[b] = *(void**)ptr;
            uint64_t* hdr = (uint64_t*)ptr - 2;
            hdr[0] = HLE_HEAP_MAGIC;
            hdr[1] = (uint64_t)b;
        } else {
            if (!hs.base) {
                // Hint low 32-bit address space (0x90000000 .. 0xD0000000) for Switch compatibility
                void* chunk = mmap((void*)0x90000000ULL, hs.arena_size, PROT_READ | PROT_WRITE,
                                   MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
                if (chunk == MAP_FAILED) {
                    LOGW("[MEM] hle_heap_allocate: small arena mmap failed!");
                    return nullptr;
                }
                hs.base = (uintptr_t)chunk;
                hs.curr = hs.base;
                s_heap_base = hs.base;
                s_heap_size = hs.arena_size;
                LOGI("[MEM] Initialized Thread-Safe Recycled Heap at %p (small=1GB + munmap large)", chunk);
            }
            uintptr_t aligned_hdr = (hs.curr + 15ULL) & ~15ULL;
            if (aligned_hdr + 16ULL + bsz <= hs.base + hs.arena_size) {
                uint64_t* hdr = (uint64_t*)aligned_hdr;
                hdr[0] = HLE_HEAP_MAGIC;
                hdr[1] = (uint64_t)b;
                ptr = (void*)(hdr + 2);
                hs.curr = aligned_hdr + 16ULL + bsz;
                s_heap_curr = hs.curr;
            }
        }
        if (ptr) {
            if (sz <= 0x10000) memset(ptr, 0, sz); else memset(ptr, 0, 128);
            return ptr;
        }
    }

    if (sz >= 4096 && align < 4096) align = 4096;
    void* raw = nullptr;
    size_t map_sz = 0;
    auto alloc_or_reuse_low = [&](size_t msz) -> void* {
        void* p = nullptr;
        {
            std::lock_guard<std::mutex> rlk(s_recycled_pool_mtx);
            auto it = s_recycled_blocks.find(msz);
            if (it != s_recycled_blocks.end()) {
                p = it->second;
                s_recycled_blocks.erase(it);
                if (s_recycled_bytes >= msz) s_recycled_bytes -= msz;
                else s_recycled_bytes = 0;
                uint64_t rh = s_recycle_hits.fetch_add(1, std::memory_order_relaxed) + 1;
                if ((rh % 50000ULL) == 0ULL) {
                    LOGI("[MEM-POOL] recycle_hits=%llu cached=%zuMB", (unsigned long long)rh, s_recycled_bytes >> 20);
                }
            }
        }
        if (p) {
            size_t z = (msz > 4096ULL) ? (msz - 4096ULL) : msz;
            if (z <= 0x100000ULL) memset(p, 0, z);
            else memset(p, 0, 4096);
            return p;
        }
        uintptr_t h = s_low_mem_hint.load(std::memory_order_relaxed);
        for (;;) {
            uintptr_t cand = h;
            if (cand + msz >= 0x90000000ULL && cand < 0xD0000000ULL) {
                cand = 0xD0000000ULL;
            }
            if (s_low_mem_hint.compare_exchange_weak(h, cand + msz, std::memory_order_relaxed)) {
                h = cand;
                break;
            }
        }
        p = mmap((void*)h, msz, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
        if (p == MAP_FAILED) {
            LOGW("[MEM] hle_heap_allocate: mmap(sz=0x%zx) failed!", msz);
            return nullptr;
        }
        return p;
    };

    if (align <= 4096) {
        map_sz = ((sz + 4095ULL) & ~4095ULL) + 4096ULL;
        raw = alloc_or_reuse_low(map_sz);
        if (!raw) return nullptr;
        ptr = raw;
    } else {
        map_sz = ((sz + align + 4095ULL) & ~4095ULL) + 4096ULL;
        raw = alloc_or_reuse_low(map_sz);
        if (!raw) return nullptr;
        ptr = (void*)(((uintptr_t)raw + align - 1) & ~(align - 1));
    }

    {
        std::lock_guard<std::mutex> lk(hs.mtx);
        hs.large_blocks[(uintptr_t)ptr] = { raw, map_sz, sz };
    }
    g_hle_large_live_cnt.fetch_add(1, std::memory_order_relaxed);
    g_hle_large_live_bytes.fetch_add(map_sz, std::memory_order_relaxed);

    if (sz >= 0x1800000 && sz <= 0x2000000) {
        extern void* s_game_render_buffer;
        s_game_render_buffer = ptr;
        LOGI("[RENDER-ARENA] Registered 32MB Render Buffer at %p", ptr);
    }
    return ptr;
}

extern "C" bool hle_heap_try_free(void* ptr) {
    if (!ptr) return true;
    void* unmap_base = nullptr;
    size_t unmap_sz = 0;
    {
        HleHeapState& hs = get_hle_heap();
        std::lock_guard<std::mutex> lk(hs.mtx);
        if (hs.base && (uintptr_t)ptr >= hs.base + 16 && (uintptr_t)ptr < hs.curr) {
            uint64_t* hdr = (uint64_t*)ptr - 2;
            if (hdr[0] == HLE_HEAP_MAGIC && hdr[1] <= 14) {
                uint64_t b = hdr[1];
                hdr[0] = HLE_HEAP_FREED;
                *(void**)ptr = hs.free_lists[b];
                hs.free_lists[b] = ptr;
                return true;
            }
            return false;
        }
        auto lit = hs.large_blocks.find((uintptr_t)ptr);
        if (lit != hs.large_blocks.end()) {
            unmap_base = lit->second.raw_base;
            unmap_sz = lit->second.map_size;
            hs.large_blocks.erase(lit);
        }
    }
    if (unmap_base && unmap_sz) {
        g_hle_large_live_cnt.fetch_sub(1, std::memory_order_relaxed);
        g_hle_large_live_bytes.fetch_sub(unmap_sz, std::memory_order_relaxed);
        g_hle_large_freed_cnt.fetch_add(1, std::memory_order_relaxed);
        g_hle_large_freed_bytes.fetch_add(unmap_sz, std::memory_order_relaxed);

        bool do_unmap = false;
        if (unmap_sz <= kMaxRecycledBlock) {
            std::lock_guard<std::mutex> rlk(s_recycled_pool_mtx);
            if (s_recycled_bytes + unmap_sz <= kMaxRecycledBytes) {
                s_recycled_blocks.insert({unmap_sz, unmap_base});
                s_recycled_bytes += unmap_sz;
            } else {
                do_unmap = true;
            }
        } else {
            do_unmap = true;
        }
        if (do_unmap) munmap(unmap_base, unmap_sz);
        return true;
    }
    return false;
}

static void hle_heap_free_real(void* ptr) {
    (void)hle_heap_try_free(ptr);
}

extern "C" void hle_heap_free_real_pub(void* ptr) {
    hle_heap_free_real(ptr);
}

static void* hle_heap_realloc_real(void* old_p, size_t new_sz) {
    if (!old_p) return hle_heap_allocate(new_sz, 16);
    if (!new_sz) {
        hle_heap_free_real(old_p);
        return nullptr;
    }
    HleHeapState& hs = get_hle_heap();
    size_t old_sz = new_sz;
    {
        std::lock_guard<std::mutex> lk(hs.mtx);
        auto it = hs.large_blocks.find((uintptr_t)old_p);
        if (it != hs.large_blocks.end()) {
            old_sz = it->second.req_size;
        } else if (hs.base && (uintptr_t)old_p >= hs.base + 16 && (uintptr_t)old_p < hs.curr) {
            uint64_t* hdr = (uint64_t*)old_p - 2;
            if (hdr[0] == HLE_HEAP_MAGIC && hdr[1] <= 14) {
                old_sz = 32ULL << hdr[1];
            }
        }
    }
    void* new_p = hle_heap_allocate(new_sz, 16);
    if (new_p) {
        size_t cpy = (old_sz < new_sz) ? old_sz : new_sz;
        memcpy(new_p, old_p, cpy);
        hle_heap_free_real(old_p);
    }
    return new_p;
}

// ---- [FIX-569] libc++ std::__1::basic_string<char/wchar_t> ABI (uses ::operator new/delete matching dlsym _Znwm/_ZdlPv) ----
struct LibCppStr8 {
    union {
        struct { uint8_t size_x2; char data[23]; } s;
        struct { uint64_t cap_or_1; uint64_t size; char* data; } l;
    };
};
static_assert(sizeof(LibCppStr8) == 24, "LibCppStr8 must be 24 bytes");

static void lcpp_str8_get(const LibCppStr8* st, const char** p, size_t* len, size_t* cap, bool* is_long) {
    if (st->s.size_x2 & 1) {
        *is_long = true;
        *cap = (size_t)(st->l.cap_or_1 & ~1ULL);
        *len = (size_t)st->l.size;
        *p   = st->l.data ? st->l.data : "";
    } else {
        *is_long = false;
        *cap = 23;
        *len = (size_t)(st->s.size_x2 >> 1);
        if (*len > 22) *len = 22;
        *p   = st->s.data;
    }
}

static void lcpp_str8_assign(LibCppStr8* st, const char* data, size_t new_len) {
    const char* cur_p = nullptr; size_t cur_len = 0, cur_cap = 0; bool is_long = false;
    lcpp_str8_get(st, &cur_p, &cur_len, &cur_cap, &is_long);
    if (!data) new_len = 0;
    if (!is_long && new_len <= 22) {
        if (new_len && data != st->s.data) memmove(st->s.data, data, new_len);
        st->s.data[new_len] = '\0';
        st->s.size_x2 = (uint8_t)(new_len << 1);
        return;
    }
    if (is_long && new_len + 1 <= cur_cap && st->l.data) {
        if (new_len && data != st->l.data) memmove(st->l.data, data, new_len);
        st->l.data[new_len] = '\0';
        st->l.size = new_len;
        return;
    }
    size_t new_cap = (new_len + 16ULL) & ~15ULL;
    if (new_cap < 32) new_cap = 32;
    char* nb = (char*)::operator new(new_cap);
    if (new_len && data) memcpy(nb, data, new_len);
    nb[new_len] = '\0';
    if (is_long && st->l.data) ::operator delete(st->l.data);
    st->l.cap_or_1 = new_cap | 1ULL;
    st->l.size     = new_len;
    st->l.data     = nb;
}

static void lcpp_str8_append(LibCppStr8* st, const char* add, size_t add_len) {
    if (!add || add_len == 0) return;
    const char* cur_p = nullptr; size_t cur_len = 0, cur_cap = 0; bool is_long = false;
    lcpp_str8_get(st, &cur_p, &cur_len, &cur_cap, &is_long);
    size_t new_len = cur_len + add_len;
    if (!is_long && new_len <= 22) {
        if (add >= st->s.data && add < st->s.data + 23) {
            char tmp[24];
            memcpy(tmp, add, add_len);
            memcpy(st->s.data + cur_len, tmp, add_len);
        } else {
            memcpy(st->s.data + cur_len, add, add_len);
        }
        st->s.data[new_len] = '\0';
        st->s.size_x2 = (uint8_t)(new_len << 1);
        return;
    }
    if (is_long && new_len + 1 <= cur_cap && st->l.data) {
        if (add >= st->l.data && add < st->l.data + cur_cap) {
            char* tmp = (char*)::operator new(add_len);
            memcpy(tmp, add, add_len);
            memcpy(st->l.data + cur_len, tmp, add_len);
            ::operator delete(tmp);
        } else {
            memcpy(st->l.data + cur_len, add, add_len);
        }
        st->l.data[new_len] = '\0';
        st->l.size = new_len;
        return;
    }
    size_t new_cap = std::max<size_t>(cur_cap * 2, (size_t)((new_len + 16ULL) & ~15ULL));
    if (new_cap < 32) new_cap = 32;
    char* nb = (char*)::operator new(new_cap);
    if (cur_len && cur_p) memcpy(nb, cur_p, cur_len);
    memcpy(nb + cur_len, add, add_len);
    nb[new_len] = '\0';
    if (is_long && st->l.data) ::operator delete(st->l.data);
    st->l.cap_or_1 = new_cap | 1ULL;
    st->l.size     = new_len;
    st->l.data     = nb;
}

static int lcpp_memcmp_str(const char* a, size_t alen, const char* b, size_t blen) {
    size_t n = alen < blen ? alen : blen;
    int c = n ? memcmp(a, b, n) : 0;
    if (c != 0) return c;
    if (alen < blen) return -1;
    if (alen > blen) return 1;
    return 0;
}

struct LibCppStrW {
    union {
        struct { uint8_t size_x2; uint8_t pad[3]; uint32_t data[5]; } s;
        struct { uint64_t cap_or_1; uint64_t size; uint32_t* data; } l;
    };
};
static_assert(sizeof(LibCppStrW) == 24, "LibCppStrW must be 24 bytes");

static void lcpp_strw_get(const LibCppStrW* st, const uint32_t** p, size_t* len, size_t* cap, bool* is_long) {
    if (st->s.size_x2 & 1) {
        *is_long = true;
        *cap = (size_t)(st->l.cap_or_1 & ~1ULL);
        *len = (size_t)st->l.size;
        *p   = st->l.data;
    } else {
        *is_long = false;
        *cap = 5;
        *len = (size_t)(st->s.size_x2 >> 1);
        if (*len > 4) *len = 4;
        *p   = st->s.data;
    }
}

static void lcpp_strw_assign(LibCppStrW* st, const uint32_t* data, size_t new_len) {
    const uint32_t* cur_p = nullptr; size_t cur_len = 0, cur_cap = 0; bool is_long = false;
    lcpp_strw_get(st, &cur_p, &cur_len, &cur_cap, &is_long);
    if (!data) new_len = 0;
    if (!is_long && new_len <= 4) {
        if (new_len && data != st->s.data) memmove(st->s.data, data, new_len * 4);
        st->s.data[new_len] = 0;
        st->s.size_x2 = (uint8_t)(new_len << 1);
        return;
    }
    if (is_long && new_len + 1 <= cur_cap && st->l.data) {
        if (new_len && data != st->l.data) memmove(st->l.data, data, new_len * 4);
        st->l.data[new_len] = 0;
        st->l.size = new_len;
        return;
    }
    size_t new_cap = (new_len + 8ULL) & ~3ULL;
    if (new_cap < 8) new_cap = 8;
    uint32_t* nb = (uint32_t*)::operator new(new_cap * 4);
    if (new_len && data) memcpy(nb, data, new_len * 4);
    nb[new_len] = 0;
    if (is_long && st->l.data) ::operator delete(st->l.data);
    st->l.cap_or_1 = new_cap | 1ULL;
    st->l.size     = new_len;
    st->l.data     = nb;
}

static void lcpp_strw_append(LibCppStrW* st, const uint32_t* add, size_t add_len) {
    if (!add || add_len == 0) return;
    const uint32_t* cur_p = nullptr; size_t cur_len = 0, cur_cap = 0; bool is_long = false;
    lcpp_strw_get(st, &cur_p, &cur_len, &cur_cap, &is_long);
    size_t new_len = cur_len + add_len;
    if (!is_long && new_len <= 4) {
        if (add >= st->s.data && add < st->s.data + 5) {
            uint32_t tmp[5];
            memcpy(tmp, add, add_len * 4);
            memcpy(st->s.data + cur_len, tmp, add_len * 4);
        } else {
            memcpy(st->s.data + cur_len, add, add_len * 4);
        }
        st->s.data[new_len] = 0;
        st->s.size_x2 = (uint8_t)(new_len << 1);
        return;
    }
    if (is_long && new_len + 1 <= cur_cap && st->l.data) {
        if (add >= st->l.data && add < st->l.data + cur_cap) {
            uint32_t* tmp = (uint32_t*)::operator new(add_len * 4);
            memcpy(tmp, add, add_len * 4);
            memcpy(st->l.data + cur_len, tmp, add_len * 4);
            ::operator delete(tmp);
        } else {
            memcpy(st->l.data + cur_len, add, add_len * 4);
        }
        st->l.data[new_len] = 0;
        st->l.size = new_len;
        return;
    }
    size_t new_cap = std::max<size_t>(cur_cap * 2, (size_t)((new_len + 8ULL) & ~3ULL));
    if (new_cap < 8) new_cap = 8;
    uint32_t* nb = (uint32_t*)::operator new(new_cap * 4);
    if (cur_len && cur_p) memcpy(nb, cur_p, cur_len * 4);
    memcpy(nb + cur_len, add, add_len * 4);
    nb[new_len] = 0;
    if (is_long && st->l.data) ::operator delete(st->l.data);
    st->l.cap_or_1 = new_cap | 1ULL;
    st->l.size     = new_len;
    st->l.data     = nb;
}

// ---- Scimitar Chunk Alloc Guard Hook (0x409d0734) ----
extern "C" void* scimitar_chunk_guard_hook(void* a0, void* a1, uint32_t a2, uint32_t a3, void* a4, void* a5) {
    // Call original function
    typedef void* (*OrigFn)(void*, void*, uint32_t, uint32_t, void*, void*);
    // Trampoline call: original code starts after first 16 bytes
    // But since we hook entry, we can provide fallback directly if needed
    // Allocate guaranteed clean 4KB aligned chunk
    void* chunk = hle_heap_allocate(4096, 4096);
    LOGI("[CHUNK-GUARD] Provided clean 4KB chunk -> %p (tag obj=%p)", chunk, a4);
    return chunk;
}

extern "C" void thunk_9f12b8_hook(void* a0, void* a1, void* a2, void* a3, void* a4) {
    uintptr_t arena = (uintptr_t)a2;
    if (arena < 0x10000ULL) {
        LOGI("[THUNK-GUARD] thunk_9f12b8 safely bypassed for fallback tag %p (ptr=%p)", (void*)arena, a1);
        return;
    }
    void** vtbl = *(void***)arena;
    if (vtbl && vtbl[10]) {
        typedef void (*ArenaNotifyFn)(void*, void*, void*, void*);
        auto fn = (ArenaNotifyFn)vtbl[10];
        fn((void*)arena, a1, a3, a4);
    }
}


extern "C" void* scimitar_alloc2_hook(uint32_t type, uint32_t size, void* arena) {
    if (size == 0) return nullptr;
    // Try original allocator via vtable[2]
    void*** mgr_slot = (void***)(g_main_base + 0x35a1c60ULL);
    if (mgr_slot && *mgr_slot && **mgr_slot) {
        void* obj = **mgr_slot;
        void** vtbl = *(void***)obj;
        if (vtbl && vtbl[2]) {
            typedef void* (*OrigFn2)(void*, uint32_t, size_t, void*, uint64_t, uint64_t, uint64_t, uint32_t, uint64_t);
            auto fn = (OrigFn2)vtbl[2];
            void* res = fn(obj, type, size, arena, 0, 0, 0, 0, 0);
            if ((uintptr_t)res > 0x1000ULL) return res;
        }
    }
    // Fallback if returned error code <= 0x1000
    size_t alloc_sz = size;
    if (alloc_sz < 0x40000) alloc_sz = 0x40000; // ensure safe room for 200KB buffers
    void* fb = hle_heap_allocate(alloc_sz, 16);
    LOGI("[ALLOC2-FALLBACK] Scimitar_Alloc2(type=%u, sz=%u, arena=%p) -> fallback to heap: %p",
         type, size, arena, fb);
    return fb;
}



extern "C" void* thunk_9f123c_hook(void* obj, void* sz_ptr, uint64_t a2, void* arena,
                                   uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7) {
    (void)obj;
    if ((uintptr_t)arena <= 0x1000ULL) {
        size_t sz = 4096;
        if (sz_ptr && (uintptr_t)sz_ptr > 0x1000ULL) {
            uint32_t req = *(uint32_t*)sz_ptr;
            if (req > 0 && req < 0x10000000) sz = (size_t)req;
        }
        void* ptr = hle_heap_allocate(sz, 16);
        return ptr;
    }
    // Faithful forward matching 0x9f123c: x0=x3(arena), preserve x1, x2, x4..x7, br vtbl[4]
    void** vtbl = *(void***)arena;
    if (!vtbl || !vtbl[4]) return nullptr;
    typedef void* (*ForwardFn)(void*, void*, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
    auto fn = (ForwardFn)vtbl[4];
    return fn(arena, sz_ptr, a2, 0, a4, a5, a6, a7);
}

extern "C" void* thunk_9f11f8_hook(void* obj, size_t size, uint64_t a2, void* arena) {
    if ((uintptr_t)arena <= 0x1000ULL) {
        size_t sz = size ? size : 272;
        void* ptr = hle_heap_allocate(sz, 16);
        return ptr;
    }
    // Normal execution matching 0x9f11f8: atomic [arena+8]++, mov x0,x3, mov w1,w2, br vtbl[2]
    uint32_t* counter = (uint32_t*)((char*)arena + 8);
    __atomic_add_fetch(counter, 1, __ATOMIC_RELAXED);
    void** vtbl = *(void***)arena;
    if (!vtbl || !vtbl[2]) return nullptr;
    typedef void* (*ForwardFn)(void*, uint32_t);
    auto fn = (ForwardFn)vtbl[2];
    return fn(arena, (uint32_t)a2);
}

extern "C" void* scimitar_alloc_hook(size_t size, size_t align, void* arena) {
    if (size == 0) return nullptr;
    void*** mgr_slot = (void***)(g_main_base + 0x35a1c60ULL);
    if (mgr_slot && *mgr_slot && **mgr_slot) {
        void* obj = **mgr_slot;
        void** vtbl = *(void***)obj;
        if (vtbl && vtbl[3]) {
            typedef void* (*OrigFn)(void*, uint32_t, size_t, size_t, void*, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
            auto fn = (OrigFn)vtbl[3];
            void* res = fn(obj, 1, size, align, arena, 0, 0, 0, 0, 0);
            if (res) return res;
        }
    }
    void* fb = hle_heap_allocate(size, align);
    LOGI("[ALLOC-FALLBACK] Scimitar_Alloc(sz=%zu, align=%zu, arena=%p) -> fallback to heap: %p",
         size, align, arena, fb);
    return fb;
}


// POSIX Thread Type Tracker (Stateless, Safe for pthread_create)
static std::unordered_map<pthread_t, void*> g_thread_type_map;
static std::mutex g_thread_type_mutex;

static void* get_cur_thread_type() {
    pthread_t pt = pthread_self();
    std::lock_guard<std::mutex> lk(g_thread_type_mutex);
    auto it = g_thread_type_map.find(pt);
    return (it != g_thread_type_map.end()) ? it->second : nullptr;
}

static void set_cur_thread_type(void* val) {
    pthread_t pt = pthread_self();
    std::lock_guard<std::mutex> lk(g_thread_type_mutex);
    g_thread_type_map[pt] = val;
}

extern "C" {
extern int g_saved_argc;
extern char** g_saved_argv;
}

static void cleanup_before_execv() {

    DIR* fd_dir = opendir("/proc/self/fd");
    if (fd_dir) {
        int dir_fd = dirfd(fd_dir);
        struct dirent* ent;
        while ((ent = readdir(fd_dir)) != nullptr) {
            if (ent->d_name[0] < '0' || ent->d_name[0] > '9') continue;
            int fd = atoi(ent->d_name);
            if (fd >= 3 && fd != dir_fd) {
                close(fd);
            }
        }
        closedir(fd_dir);
    } else {
        for (int fd = 3; fd < 1024; fd++) close(fd);
    }
}

bool dispatch_real(const char* mangled_name,
                   uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3,                   uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7,
                   uint64_t* out_return) {
    if (strstr(mangled_name, "GetOperationMode")) {
        LOGI("[OE-HLE] GetOperationMode() -> 1 (1.0x Native Scale on 1280x720 RTs)");
        *out_return = 1; // 1 = 1.0x scale (no 0.667 downscale on our 720p RTs)
        return true;
    }
    if (strstr(mangled_name, "GetPerformanceMode")) {
        LOGI("[OE-HLE] GetPerformanceMode() -> 1 (1.0x Native Scale on 1280x720 RTs)");
        *out_return = 1;
        return true;
    }
    if (strstr(mangled_name, "_ZN2nn5swkbd")) {
        static char s_swkbd_init_utf8[128] = "Ezio";
        if (strstr(mangled_name, "GetRequiredWorkBufferSize")) {
            *out_return = 0x20000ULL;
            return true;
        }
        if (strstr(mangled_name, "GetRequiredStringBufferSize")) {
            *out_return = 0x1000ULL;
            return true;
        }
        if (strstr(mangled_name, "SetInitialTextUtf8")) {
            if (a1 >= 0x10000ULL && *(const char*)a1 != '\0') {
                snprintf(s_swkbd_init_utf8, sizeof(s_swkbd_init_utf8), "%s", (const char*)a1);
            }
            *out_return = 0;
            return true;
        }
        if (strstr(mangled_name, "ShowKeyboard")) {
            const char* text = (s_swkbd_init_utf8[0] != '\0') ? s_swkbd_init_utf8 : "Ezio";
            if (a0 >= 0x10000ULL) {
                uint64_t* out_str = (uint64_t*)a0;
                uint16_t* dst = (uint16_t*)out_str[0];
                size_t cap_bytes = (size_t)out_str[1];
                if (!dst) {
                    dst = (uint16_t*)hle_heap_allocate(0x1000, 16);
                    out_str[0] = (uint64_t)dst;
                    out_str[1] = 0x1000;
                    cap_bytes = 0x1000;
                }
                size_t max_chars = (cap_bytes >= 2) ? (cap_bytes / 2 - 1) : 63;
                size_t i = 0;
                while (text[i] && i < max_chars) {
                    dst[i] = (uint16_t)(uint8_t)text[i];
                    i++;
                }
                dst[i] = 0;
                LOGI("[SWKBD-HLE] ShowKeyboard() -> filled '%s' (%zu chars) at %p", text, i, (void*)dst);
            }
            *out_return = 0; // ResultSuccess
            return true;
        }
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "TryPopLaunchParameter")) {
        FILE* f = fopen(kLaunchParamPath, "rb");
        if (!f) {
            if (a0 >= 0x10000ULL) *(uint64_t*)a0 = 0;
            *out_return = 0; // false: no parameter
            LOGI("[OE-HLE] TryPopLaunchParameter() -> false (no launch_param.bin, entering Launcher)");
            return true;
        }
        fseek(f, 0, SEEK_END);
        long fsz_l = ftell(f);
        fseek(f, 0, SEEK_SET);
        size_t fsz = (fsz_l > 0) ? (size_t)fsz_l : 0;
        if (fsz > 4096) fsz = 4096;
        uint8_t buf[4096];
        size_t rd = fsz ? fread(buf, 1, fsz, f) : 0;
        fclose(f);
        unlink(kLaunchParamPath);

        size_t max_buf = (a2 > 0 && a2 <= 65536) ? (size_t)a2 : rd;
        size_t copy_sz = (rd < max_buf) ? rd : max_buf;
        if (a1 >= 0x10000ULL && copy_sz > 0) {
            memcpy((void*)a1, buf, copy_sz);
        }
        if (a0 >= 0x10000ULL) {
            *(uint64_t*)a0 = (uint64_t)copy_sz;
        }
        char preview[129];
        size_t plen = (copy_sz < 128) ? copy_sz : 128;
        for (size_t i = 0; i < plen; i++) {
            preview[i] = (buf[i] >= 32 && buf[i] < 127) ? (char)buf[i] : '.';
        }
        preview[plen] = '\0';
        g_ac2_launched_from_param.store(true, std::memory_order_release);
        LOGI("[OE-HLE] TryPopLaunchParameter() -> TRUE! size=%zu copy=%zu ascii='%s'", rd, copy_sz, preview);
        if (strstr(preview, "/nobink") != nullptr && g_video_end_frame == 0) {
            g_video_end_frame = 1;
            LOGI("[OE-HLE] /nobink detected -> g_video_end_frame=1 (Vulkan 3D/UI pipeline unlocked!)");
        }
        *out_return = 1; // bool true (bit 0 = 1)
        return true;
    }
    if (strstr(mangled_name, "ExecuteProgram")) {
        mkdir("/sdcard/ac2/save", 0755);
        size_t args_sz = (size_t)a2;
        if (args_sz > 65536) args_sz = 65536;
        char preview[129];
        preview[0] = '\0';
        if (a1 >= 0x10000ULL && args_sz > 0) {
            const uint8_t* p = (const uint8_t*)a1;
            size_t plen = (args_sz < 128) ? args_sz : 128;
            for (size_t i = 0; i < plen; i++) {
                preview[i] = (p[i] >= 32 && p[i] < 127) ? (char)p[i] : '.';
            }
            preview[plen] = '\0';
            FILE* f = fopen(kLaunchParamPath, "wb");
            if (f) {
                fwrite(p, 1, args_sz, f);
                fflush(f);
                fclose(f);
            }
        }
        LOGI("[OE-HLE] ExecuteProgram(progIdx=%d, args=0x%lx, size=%zu, ascii='%s') -> Android relaunch!",
             (int)a0, (unsigned long)a1, args_sz, preview);
        cleanup_before_execv();
        ac2_request_android_relaunch();
        for (;;) { usleep(100000); }
    }

    if (!mangled_name || !mangled_name[0]) return false;

    // ---- [FIX-574] nn::hid (Handheld Npad + ControllerSupport to unblock TitleScreen/Render) ----
    if (strstr(mangled_name, "_ZN2nn3hid") != nullptr) {
        if (strstr(mangled_name, "InitializeNpad")) {
            LOGI("[HID-HLE] InitializeNpad() -> Handheld(0x20) active");
            *out_return = 0;
            return true;
        }
        if (strstr(mangled_name, "GetNpadStyleSet")) {
            uint32_t npad_id = a0 ? *(const uint32_t*)a0 : 0;
            // 0x20 = NpadId::Handheld -> bit 1 (0x2 = NpadStyleHandheld)
            uint64_t style = (npad_id == 0x20) ? 0x2ULL : 0x0ULL;
            static uint64_t s_style_logs = 0;
            if (s_style_logs++ < 6) {
                LOGI("[HID-HLE] GetNpadStyleSet(id=0x%x) -> 0x%lx", npad_id, (unsigned long)style);
            }
            *out_return = style;
            return true;
        }
        if (strstr(mangled_name, "GetNpadState")) {
            bool is_plural = (strstr(mangled_name, "GetNpadStates") != nullptr);
            uint64_t id_ptr = is_plural ? a2 : a1;
            uint32_t npad_id = (id_ptr >= 0x10000ULL) ? *(const uint32_t*)id_ptr : (uint32_t)id_ptr;
            if (npad_id == 0) npad_id = 0x20;
            static uint64_t s_hid_sampling = 1;
            if (a0) {
                uint64_t* st = (uint64_t*)a0;
                memset(st, 0, 0x28);
                st[0] = s_hid_sampling++;
                if (npad_id == 0x20) {
                    uint64_t btns = g_hid_touch_buttons.load(std::memory_order_relaxed)
                                  | g_hid_pad_buttons.load(std::memory_order_relaxed);
                    auto clamp_s16 = [](int32_t v) -> int32_t {
                        return (v > 32767) ? 32767 : ((v < -32767) ? -32767 : v);
                    };
                    st[1] = btns;
                    int32_t lx = clamp_s16(g_hid_touch_lx.load(std::memory_order_relaxed) + g_hid_pad_lx.load(std::memory_order_relaxed));
                    int32_t ly = clamp_s16(g_hid_touch_ly.load(std::memory_order_relaxed) + g_hid_pad_ly.load(std::memory_order_relaxed));
                    int32_t rx = clamp_s16(g_hid_touch_rx.load(std::memory_order_relaxed) + g_hid_pad_rx.load(std::memory_order_relaxed));
                    int32_t ry = clamp_s16(g_hid_touch_ry.load(std::memory_order_relaxed) + g_hid_pad_ry.load(std::memory_order_relaxed));
                    *(int32_t*)((uint8_t*)a0 + 0x10) = lx;
                    *(int32_t*)((uint8_t*)a0 + 0x14) = ly;
                    *(int32_t*)((uint8_t*)a0 + 0x18) = rx;
                    *(int32_t*)((uint8_t*)a0 + 0x1c) = ry;
                    *(uint32_t*)((uint8_t*)a0 + 0x20) = 1U;
                }
            }
            *out_return = is_plural ? 1 : 0;
            return true;
        }
        if (strstr(mangled_name, "ShowControllerSupport")) {
            if (a0) {
                memset((void*)a0, 0, 8);
                *(uint8_t*)a0 = 1; // playerCount = 1
                *(uint32_t*)((uint8_t*)a0 + 4) = 0x20; // selectedId = NpadId::Handheld
            }
            static uint64_t s_cs_logs = 0;
            if (s_cs_logs++ < 5) {
                LOGI("[HID-HLE] ShowControllerSupport(out=%p) -> selectedId=0x20 (Handheld)", (void*)a0);
            }
            *out_return = 0;
            return true;
        }
        if (strstr(mangled_name, "GetGestureStates")) {
            *out_return = 0; // 0 touch points active
            return true;
        }
        if (strstr(mangled_name, "GetVibrationDeviceHandles") ||
            strstr(mangled_name, "GetSixAxisSensorHandles")) {
            *out_return = 0;
            return true;
        }
        // Remaining nn::hid setup calls (SetSupportedNpadIdType, SetNpadJoyHoldType, etc.)
        *out_return = 0;
        return true;
    }

    // ---- [FIX-560] nn::account (local Switch user profile for SaveData & Engine::Init) ----
    if (strstr(mangled_name, "_ZN2nn7account") != nullptr) {
        if (strstr(mangled_name, "TryOpenPreselectedUser")) {
            if (a0) {
                uint64_t* h = (uint64_t*)a0;
                h[0] = 0xAC200001ULL;
                h[1] = 0xAC200002ULL;
                h[2] = 0ULL;
            }
            LOGI("[ACC-HLE] TryOpenPreselectedUser(handle=%p) -> true (1)", (void*)a0);
            *out_return = 1;
            return true;
        }
        if (strstr(mangled_name, "PushOpenUsers") || strstr(mangled_name, "PopOpenUsers")) {
            LOGI("[ACC-HLE] %s() -> Result=0", mangled_name);
            *out_return = 0;
            return true;
        }
        if (strstr(mangled_name, "ListOpenUsers")) {
            if (a0 >= 0x10000ULL) *(int32_t*)a0 = 1;
            if (a1 >= 0x10000ULL && (int32_t)a2 >= 1) {
                uint64_t* h = (uint64_t*)a1;
                h[0] = 0xAC200001ULL;
                h[1] = 0xAC200002ULL;
                h[2] = 0ULL;
            }
            *out_return = 0;
            return true;
        }
        if (strstr(mangled_name, "OpenUser") || strstr(mangled_name, "OpenPreselectedUser")) {
            if (a0 >= 0x10000ULL) {
                uint64_t* h = (uint64_t*)a0;
                h[0] = 0xAC200001ULL;
                h[1] = 0xAC200002ULL;
                h[2] = 0ULL;
            }
            *out_return = 0;
            return true;
        }
        if (strstr(mangled_name, "GetUserId")) {
            if (a0) {
                uint64_t* uid = (uint64_t*)a0;
                uid[0] = 0x1111222233334444ULL;
                uid[1] = 0x5555666677778888ULL;
            }
            LOGI("[ACC-HLE] GetUserId(out=%p) -> valid Uid, Result=0", (void*)a0);
            *out_return = 0;
            return true;
        }
        if (strstr(mangled_name, "GetNickname")) {
            if (a0) {
                memset((void*)a0, 0, 33);
                memcpy((void*)a0, "Ezio", 4);
            }
            LOGI("[ACC-HLE] GetNickname(out=%p) -> 'Ezio', Result=0", (void*)a0);
            *out_return = 0;
            return true;
        }
        if (strstr(mangled_name, "ListAllUsers")) {
            if (a0) *(int32_t*)a0 = 1;
            if (a1 && (int32_t)a2 >= 1) {
                uint64_t* uid = (uint64_t*)a1;
                uid[0] = 0x1111222233334444ULL;
                uid[1] = 0x5555666677778888ULL;
            }
            *out_return = 0;
            return true;
        }
        if (strstr(mangled_name, "GetUserCount")) {
            if (a0) *(int32_t*)a0 = 1;
            *out_return = 0;
            return true;
        }
        *out_return = 0;
        return true;
    }

    // ---- nn::os ----
        // ---- nv::InitializeGraphics intercept ----
        if (strstr(mangled_name, "_ZN2nn2vi10InitializeEv") || (strstr(mangled_name, "vi") && strstr(mangled_name, "Initialize"))) {
        LOGI("[VI-HLE] >>> nn::vi::Initialize() -> SUCCESS (0) <<<");
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "OpenDefaultDisplay")) {
        LOGI("[VI-HLE] OpenDefaultDisplay(out_disp=%p)", (void*)a0);
        if (a0) *(void**)a0 = (void*)&s_fake_display_obj;
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "CreateLayer")) {
        LOGI("[VI-HLE] CreateLayer(out_layer=%p, disp=%p)", (void*)a0, (void*)a1);
        if (a0) *(void**)a0 = (void*)&s_fake_layer_obj;
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "GetNativeWindow")) {
        LOGI("[VI-HLE] GetNativeWindow(out_win=%p, layer=%p)", (void*)a0, (void*)a1);
        s_fake_native_window[0] = 1280; // width
        s_fake_native_window[1] = 720;  // height
        if (a0) *(void**)a0 = (void*)s_fake_native_window;

        // >>> DIRECT NVN GRAPHICS TRIGGER <<<
        static bool s_nvn_launched = false;
        if (!s_nvn_launched) {
            s_nvn_launched = true;
            LOGI("[VI-NVN-BRIDGE] >>> DELIVERED NATIVE WINDOW -> LAUNCHING NVN GRAPHICS PIPELINE (0x40c65964)! <<<");
            void** p_singleton = (void**)(g_main_base + 0x39f30d8ULL);
            void* gfx_obj = (p_singleton && *p_singleton) ? *p_singleton : nullptr;
            if (!gfx_obj) {
                gfx_obj = hle_heap_allocate(16384, 64);
                if (p_singleton) *p_singleton = gfx_obj;
            }
            typedef void* (*FnNVNInit)(void*);
            FnNVNInit fn_launch = (FnNVNInit)(g_main_base + 0xc65964ULL);
            void* nvn_ctx = fn_launch(gfx_obj);
            LOGI("[VI-NVN-BRIDGE] >>> NVN GRAPHICS INITIALIZED SUCCESSFULLY! ctx=%p <<<", nvn_ctx);
        }

        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "nvnBootstrapLoader")) {
        *out_return = (uint64_t)&nvn_BootstrapLoader;
        return true;
    }

    if (strstr(mangled_name, "InitializeGraphics")) {
        LOGI("[GPU] nv::InitializeGraphics(mem=%p, sz=0x%lx) -> SUCCESS", (void*)a0, (unsigned long)a1);
        *out_return = 0; // ResultSuccess
        return true;
    }    // ---- Real romfs file system mapping ----
    if (strstr(mangled_name, "OpenFile")) {
        const char* orig_path = a1 ? (const char*)a1 : "";
        std::string full_path = "/sdcard/ac2/romfs";
        std::string pstr = orig_path;
        if (pstr.find("AC2SAVE:/") == 0) {
            mkdir("/sdcard/ac2/save", 0755);
            full_path = "/sdcard/ac2/save/" + pstr.substr(9);
        } else {
            if (pstr.find("rom:/./") == 0) pstr = pstr.substr(7);
            else if (pstr.find("rom:/") == 0) pstr = pstr.substr(5);
            if (!pstr.empty() && pstr[0] != '/') full_path += "/";
            full_path += pstr;
        }

                struct stat st;
        if (stat(full_path.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
            // Check if this directory contains the primary BigFile DataNX.forge
            std::string default_forge = full_path;
            if (default_forge.back() != '/') default_forge += "/";
            default_forge += "DataNX.forge";
            if (access(default_forge.c_str(), R_OK) == 0) {
                full_path = default_forge;
                LOGI("[FS] Mapped directory '%s' -> Primary BigFile: '%s'", orig_path, full_path.c_str());
            } else {
                LOGW("[FS] OpenFile on directory rejected: '%s' -> ResultPathIsDirectory (0x2f6802)", orig_path);
                if (a0) *(uint64_t*)a0 = 0;
                *out_return = 0x2f6802;
                return true;
            }
        }

        // Language Fallback: map localization.lang_* to localization.lang
        if (access(full_path.c_str(), R_OK) != 0 && full_path.find("localization.lang_") != std::string::npos) {
            full_path = "/sdcard/ac2/romfs/localization.lang";
            LOGI("[FS] Mapped missing lang variant to primary: '%s'", full_path.c_str());
        }
        
        // [RUN 594] Bidirectional .bik <-> .bk2 Video Resolver
        if (full_path.find(".bik") != std::string::npos || full_path.find(".bk2") != std::string::npos ||
            pstr.find("UBI_LOGO") != std::string::npos || pstr.find("Warning") != std::string::npos ||
            pstr.find("Epilepsy") != std::string::npos || pstr.find("videos") != std::string::npos) {
            if (access(full_path.c_str(), R_OK) != 0) {
                std::string resolved;
                auto try_both_ext = [&](const std::string& p) -> bool {
                    if (access(p.c_str(), R_OK) == 0) { resolved = p; return true; }
                    if (p.size() > 4) {
                        std::string ext = p.substr(p.size() - 4);
                        std::string alt = p.substr(0, p.size() - 4) + (ext == ".bk2" ? ".bik" : ".bk2");
                        if (access(alt.c_str(), R_OK) == 0) { resolved = alt; return true; }
                    }
                    return false;
                };
                if (!try_both_ext(full_path)) {
                    std::string vname = pstr;
                    size_t ls = vname.find_last_of("/\\");
                    if (ls != std::string::npos) vname = vname.substr(ls + 1);
                    const char* dirs[] = {
                        "/sdcard/ac2/romfs/AC2/videos/",
                        "/sdcard/ac2/romfs/AC2/videos/en/",
                        "/sdcard/ac2/romfs/videos/",
                        "/sdcard/ac2/romfs/videos/en/"
                    };
                    for (const char* d : dirs) {
                        if (try_both_ext(std::string(d) + vname)) break;
                    }
                }
                if (!resolved.empty()) {
                    full_path = resolved;
                    LOGI("[FS-VIDEO] >>> RESOLVED VIDEO PATH: '%s' -> '%s' <<<", orig_path, full_path.c_str());
                }
            }
        }
        bool is_save = (pstr.find("AC2SAVE:/") == 0);
        int oflags = (is_save && ((a2 & 2ULL) != 0)) ? (O_RDWR | ((a2 == 6ULL) ? O_TRUNC : 0)) : O_RDONLY;
        int fd = open(full_path.c_str(), oflags);
        if (fd >= 0 && fd <= 2) {
            int nfd = fcntl(fd, F_DUPFD, 3);
            if (nfd >= 3) { close(fd); fd = nfd; }
        }
        LOGI("[FS] OpenFile(mode=0x%lx): '%s' -> '%s' (fd=%d)", (unsigned long)a2, orig_path, full_path.c_str(), fd);
        if (fd >= 0) {
            if (a0) *(uint64_t*)a0 = (uint64_t)fd;
            *out_return = 0;
        } else {
            LOGW("[FS] File NOT FOUND: '%s'", full_path.c_str());
            if (a0) *(uint64_t*)a0 = 0;
            *out_return = 0x202; // PathNotFound Result
        }
        return true;
    }

    if (strstr(mangled_name, "OpenDirectory")) {
        const char* orig_path = a1 ? (const char*)a1 : "";
        std::string full_path = "/sdcard/ac2/romfs";
        std::string pstr = orig_path;
        if (pstr.find("rom:/./") == 0) pstr = pstr.substr(7);
        else if (pstr.find("rom:/") == 0) pstr = pstr.substr(5);
        if (!pstr.empty() && pstr[0] != '/') full_path += "/";
        full_path += pstr;

        DIR* d = opendir(full_path.c_str());
        LOGI("[FS] OpenDirectory: '%s' -> '%s' (dir=%p)", orig_path, full_path.c_str(), d);
        if (d) {
            if (a0) *(uint64_t*)a0 = (uint64_t)d;
            *out_return = 0;
        } else {
            *out_return = 0x202;
        }
        return true;
    }
    if (strstr(mangled_name, "CloseDirectory")) {
        DIR* d = (DIR*)a0;
        if (d) closedir(d);
        LOGI("[FS] CloseDirectory(dir=%p)", d);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "GetDirectoryEntryCount")) {
        size_t* out_count = (size_t*)a0;
        DIR* d = (DIR*)a1;
        size_t count = 0;
        if (d) {
            rewinddir(d);
            struct dirent* de;
            while ((de = readdir(d)) != nullptr) {
                if (strcmp(de->d_name, ".") != 0 && strcmp(de->d_name, "..") != 0) count++;
            }
            rewinddir(d);
        }
        if (out_count) *out_count = count;
        LOGI("[FS] GetDirectoryEntryCount -> %zu entries", count);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "GetEntryType")) {
        uint32_t* out_type = (uint32_t*)a0;
        const char* orig_path = a1 ? (const char*)a1 : "";
        std::string full_path = "/sdcard/ac2/romfs";
        std::string pstr = orig_path;
        if (pstr.find("AC2SAVE:/") == 0) {
            mkdir("/sdcard/ac2/save", 0755);
            full_path = "/sdcard/ac2/save/" + pstr.substr(9);
        } else {
            if (pstr.find("rom:/./") == 0) pstr = pstr.substr(7);
            else if (pstr.find("rom:/") == 0) pstr = pstr.substr(5);
            if (!pstr.empty() && pstr[0] != '/') full_path += "/";
            full_path += pstr;
        }
        if (access(full_path.c_str(), F_OK) != 0 && full_path.find("localization.lang_") != std::string::npos) {
            full_path = "/sdcard/ac2/romfs/localization.lang";
        }
        if (access(full_path.c_str(), F_OK) != 0 && full_path.size() > 4) {
            std::string ext = full_path.substr(full_path.size() - 4);
            if (ext == ".bk2" || ext == ".bik") {
                std::string alt = full_path.substr(0, full_path.size() - 4) + (ext == ".bk2" ? ".bik" : ".bk2");
                if (access(alt.c_str(), F_OK) == 0) full_path = alt;
            }
        }
        struct stat st;
        if (stat(full_path.c_str(), &st) == 0) {
            uint32_t et = S_ISDIR(st.st_mode) ? 0u : 1u;
            if (out_type) *out_type = et;
            LOGI("[FS] GetEntryType: '%s' -> '%s' type=%u", orig_path, full_path.c_str(), et);
            *out_return = 0;
        } else {
            LOGW("[FS] GetEntryType NOT FOUND: '%s' -> '%s'", orig_path, full_path.c_str());
            *out_return = 0x202;
        }
        return true;
    }
    if (strstr(mangled_name, "GetFileSize")) {
        int fd = (int)a1;
        struct stat st;
        if (fd >= 3 && fstat(fd, &st) == 0) {
            if (a0) *(uint64_t*)a0 = (uint64_t)st.st_size;
            LOGI("[FS] GetFileSize(fd=%d) -> %lld bytes", fd, (long long)st.st_size);
            *out_return = 0;
        } else {
            *out_return = 0x202;
        }
        return true;
    }
    if (strstr(mangled_name, "ReadFile")) {
        size_t* out_read = (size_t*)a0;
        int fd = (int)a1;
        if (fd < 3) {
            if (out_read) *out_read = 0;
            *out_return = 0;
            return true;
        }
        int64_t off = (int64_t)a2;
        void* buf = (void*)a3;
        size_t sz = (size_t)a4;
        ssize_t rd = pread(fd, buf, sz, off);
        if (rd < 0) {
            LOGW("[FS] ReadFile(fd=%d, off=%lld, sz=%zu) FAILED: %s (errno=%d)", fd, (long long)off, sz, strerror(errno), errno);
            if (out_read) *out_read = 0;
            *out_return = 0x202; // PathNotFound or ReadError
        } else {
            if (out_read) *out_read = (size_t)rd;
            static int s_rf_log = 0;
            if ((s_rf_log++ % 50) == 0) {
                LOGI("[FS] ReadFile(fd=%d, off=%lld, sz=%zu) -> read %zd bytes", fd, (long long)off, sz, rd);
            }
            *out_return = 0;
        }
        return true;
    }
    if (strstr(mangled_name, "CloseFile")) {
        int fd = (int)a0;
        if (fd >= 3) close(fd);
        LOGI("[FS] CloseFile(fd=%d)", fd);
        static uint32_t s_prev_743[16] = {0};
        if (memcmp(s_prev_743, g_guard_hits_743, sizeof(s_prev_743)) != 0) {
            memcpy(s_prev_743, g_guard_hits_743, sizeof(s_prev_743));
            LOGW("[GUARD-HITS-743] 706=%u 707=%u 708=%u 741=%u 742=%u facA=%u facB=%u unp=%u ldr=%u wwise=%u",
                 s_prev_743[0], s_prev_743[1], s_prev_743[2], s_prev_743[3], s_prev_743[4],
                 s_prev_743[5], s_prev_743[6], s_prev_743[7], s_prev_743[8], s_prev_743[9]);
            {
                static uint32_t s_p706 = 0, s_p707 = 0;
                uint32_t c706 = g_guard_hits_743[0], c707 = g_guard_hits_743[1];
                if ((c706 != s_p706 || c707 != s_p707) && g_main_base) {
                    s_p706 = c706; s_p707 = c707;
                    uint64_t mgr = *(uint64_t*)(g_main_base + 0x3a8f4f0ULL);
                    if (mgr >= 0x40000000ULL && mgr < 0x8000000000ULL && (mgr & 7ULL) == 0) {
                        uint32_t w28 = *(uint32_t*)(mgr + 0x28);
                        uint32_t n = (w28 >> 16) & 0x3fffU;
                        uint64_t arr = *(uint64_t*)(mgr + 0x20);
                        char ids[160]; int p = 0; ids[0] = 0;
                        if (arr >= 0x40000000ULL && arr < 0x8000000000ULL && (arr & 7ULL) == 0) {
                            uint32_t lim = (n < 8U) ? n : 8U;
                            for (uint32_t i = 0; i < lim && p < 140; i++) {
                                uint64_t it = *(uint64_t*)(arr + (uint64_t)i * 8ULL);
                                if (it >= 0x40000000ULL && it < 0x8000000000ULL && (it & 7ULL) == 0)
                                    p += snprintf(ids + p, sizeof(ids) - p, "%d(r=%u),", *(int32_t*)(it + 0xc), *(uint32_t*)(it + 0x8));
                                else
                                    p += snprintf(ids + p, sizeof(ids) - p, "BAD,");
                            }
                        }
                        LOGW("[SESSION-706-SNAP] 706=%u 707=%u mgr=0x%llx cnt=%u ids=[%s]",
                             c706, c707, (unsigned long long)mgr, n, ids);
                    } else {
                        LOGW("[SESSION-706-SNAP] 706=%u 707=%u mgr=0x%llx (INVALID)",
                             c706, c707, (unsigned long long)mgr);
                    }
                }
            }
        }
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "_ZN2nn2fs")) {
        auto resolve_save_path = [](const char* p) -> std::string {
            if (!p) return "";
            std::string s = p;
            if (s.find("AC2SAVE:/") == 0) {
                mkdir("/sdcard/ac2/save", 0755);
                return "/sdcard/ac2/save/" + s.substr(9);
            }
            return "";
        };
        if (strstr(mangled_name, "CreateFile")) {
            std::string fp = resolve_save_path((const char*)a0);
            int64_t sz = (int64_t)a1;
            if (!fp.empty()) {
                int fd = open(fp.c_str(), O_CREAT | O_RDWR | O_TRUNC, 0644);
                if (fd >= 0) {
                    if (sz > 0) ftruncate(fd, (off_t)sz);
                    close(fd);
                    LOGI("[FS-SAVE] CreateFile('%s', sz=%lld) -> OK", fp.c_str(), (long long)sz);
                    *out_return = 0;
                } else {
                    LOGW("[FS-SAVE] CreateFile('%s') FAILED errno=%d", fp.c_str(), errno);
                    *out_return = 0x202;
                }
            } else {
                *out_return = 0x202;
            }
            return true;
        }
        if (strstr(mangled_name, "DeleteFile")) {
            std::string fp = resolve_save_path((const char*)a0);
            if (!fp.empty() && unlink(fp.c_str()) == 0) {
                LOGI("[FS-SAVE] DeleteFile('%s') -> OK", fp.c_str());
                *out_return = 0;
            } else {
                *out_return = 0x202;
            }
            return true;
        }
        if (strstr(mangled_name, "WriteFile")) {
            int fd = (int)a0;
            int64_t off = (int64_t)a1;
            const uint8_t* buf = (const uint8_t*)a2;
            size_t sz = (size_t)a3;
            if (fd >= 3 && buf && sz > 0) {
                size_t done = 0;
                while (done < sz) {
                    ssize_t w = pwrite(fd, buf + done, sz - done, (off_t)(off + (int64_t)done));
                    if (w <= 0) break;
                    done += (size_t)w;
                }
                if (done == sz) {
                    if (a4 && ((*(const uint32_t*)a4) & 1u)) fsync(fd);
                    LOGI("[FS-SAVE] WriteFile(fd=%d, off=%lld, sz=%zu) -> OK", fd, (long long)off, sz);
                    *out_return = 0;
                } else {
                    LOGW("[FS-SAVE] WriteFile(fd=%d, off=%lld, sz=%zu) FAILED done=%zu errno=%d", fd, (long long)off, sz, done, errno);
                    *out_return = 0x202;
                }
            } else {
                *out_return = (fd >= 3 && sz == 0) ? 0ULL : 0x202ULL;
            }
            return true;
        }
        if (strstr(mangled_name, "SetFileSize")) {
            int fd = (int)a0;
            int64_t sz = (int64_t)a1;
            *out_return = (fd >= 3 && ftruncate(fd, (off_t)sz) == 0) ? 0ULL : 0x202ULL;
            return true;
        }
        if (strstr(mangled_name, "FlushFile")) {
            int fd = (int)a0;
            if (fd >= 3) fsync(fd);
            *out_return = 0;
            return true;
        }
        if (strstr(mangled_name, "Commit")) {
            sync();
            LOGI("[FS-SAVE] Commit('%s') -> SYNCED!", a0 ? (const char*)a0 : "");
            LOGW("[GUARD-HITS-743] 706=%u 707=%u 708=%u 741=%u 742=%u facA=%u facB=%u unp=%u ldr=%u wwise=%u",
                 g_guard_hits_743[0], g_guard_hits_743[1], g_guard_hits_743[2], g_guard_hits_743[3], g_guard_hits_743[4],
                 g_guard_hits_743[5], g_guard_hits_743[6], g_guard_hits_743[7], g_guard_hits_743[8], g_guard_hits_743[9]);
            *out_return = 0;
            return true;
        }
    }

    
    // ---- nn::os Host Command Line Arguments (Run 472: TitleScreen with Injected Video) ----
    if (strstr(mangled_name, "GetHostArgc")) {
        bool has_lp = g_ac2_launched_from_param.load(std::memory_order_acquire) || (access(kLaunchParamPath, F_OK) == 0);
        *out_return = has_lp ? 1 : 2;
        LOGI("[HOST-ARGV] nn::os::GetHostArgc() -> %lu (launch_param=%d)", (unsigned long)*out_return, has_lp ? 1 : 0);
        return true;
    }
    if (strstr(mangled_name, "GetHostArgv")) {
        bool has_lp = g_ac2_launched_from_param.load(std::memory_order_acquire) || (access(kLaunchParamPath, F_OK) == 0);
        static const char* s_engine_argv[] = {
            "main.elf",
            "/world:TitleScreen",
            nullptr
        };
        static const char* s_ac2_argv[] = {
            "main.elf",
            nullptr
        };
        if (has_lp) {
            *out_return = (uint64_t)s_ac2_argv;
            LOGI("[HOST-ARGV] nn::os::GetHostArgv() -> [main.elf] (LaunchParam active, no TitleScreen override)");
        } else {
            *out_return = (uint64_t)s_engine_argv;
            LOGI("[HOST-ARGV] nn::os::GetHostArgv() -> [/world:TitleScreen] (Direct Video Inject)");
        }
        return true;
    }

    // ---- nn::os thread and timing system ----
    struct GuestThreadDesc {
        void* thread_type;
        void (*entry)(void*);
        void* arg;
        void* stack;
        size_t stack_size;
        pthread_t pt;
    };
    static std::map<void*, GuestThreadDesc> s_guest_threads;
    static std::mutex s_threads_mutex;
    // Local thread tracker replaced by file-scope POSIX functions
    static uint8_t s_main_thread_type[4096] __attribute__((aligned(64))) = {0};

    if (strstr(mangled_name, "GetSystemTickFrequency")) {
        *out_return = 19200000ULL; // 19.2 MHz Switch clock
        return true;
    }
    if (strstr(mangled_name, "GetSystemTick")) {
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        uint64_t ns = (uint64_t)ts.tv_sec * 1000000000ULL + ts.tv_nsec;
        *out_return = (ns * 12ULL) / 625ULL; // Convert ns to 19.2MHz ticks
        return true;
    }
    if (strstr(mangled_name, "ConvertToTimeSpan")) {
        *out_return = (a0 * 625ULL) / 12ULL;
        return true;
    }
    if (strstr(mangled_name, "CreateThread")) {
        LOGI("[THREAD] nn::os::CreateThread(t=%p, entry=%p, arg=%p, stack=%p)",
             (void*)a0, (void*)a1, (void*)a2, (void*)a3);
        GuestThreadDesc desc;
        desc.thread_type = (void*)a0;
        desc.entry = (void(*)(void*))a1;
        desc.arg = (void*)a2;
        desc.stack = (void*)a3;
        desc.stack_size = (size_t)a4;
        desc.pt = 0;
        {
            std::lock_guard<std::mutex> lk(s_threads_mutex);
            s_guest_threads[(void*)a0] = desc;
        }
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "StartThread")) {
        LOGI("[THREAD] nn::os::StartThread(t=%p)", (void*)a0);
        pthread_t pt = 0;
        if (pthread_create(&pt, nullptr, [](void* p) -> void* {
            GuestThreadDesc desc;
            {
                std::lock_guard<std::mutex> lk(s_threads_mutex);
                desc = s_guest_threads[p];
            }
            set_cur_thread_type(desc.thread_type);
            LOGI("[THREAD] Worker thread running @ entry=%p (ThreadType=%p)!", desc.entry, desc.thread_type);
            desc.entry(desc.arg);
            LOGI("[THREAD] Worker thread finished @ entry=%p", desc.entry);
            return nullptr;
        }, (void*)a0) == 0) {
            std::lock_guard<std::mutex> lk(s_threads_mutex);
            s_guest_threads[(void*)a0].pt = pt;
        }
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "GetCurrentThread")) {
        if (!get_cur_thread_type()) set_cur_thread_type((void*)s_main_thread_type);
        *out_return = (uint64_t)get_cur_thread_type();
        return true;
    }
    if (strstr(mangled_name, "GetThreadId")) {
        void* t = a0 ? (void*)a0 : get_cur_thread_type();
        if (!t) t = (void*)s_main_thread_type;
        *out_return = (uint64_t)t;
        return true;
    }
    if (strstr(mangled_name, "GetThreadCoreMask")) {
        if (a0) *(int*)a0 = 0;
        if (a1) *(uint64_t*)a1 = 0x7ULL;
        *out_return = 0;
        return true;
    }
    // ---- nn::socket and nn::nifm networking ----
    if (strstr(mangled_name, "GetAddrInfo")) {
        LOGI("[SOCKET] GetAddrInfo(node='%s', res=%p)",
             a0 ? (const char*)a0 : "(null)", (void*)a3);
        if (a3) {
            struct AddrInfoPacket {
                uint8_t ai_raw[48];
                struct sockaddr_in sin;
            };
            AddrInfoPacket* pkt = (AddrInfoPacket*)calloc(1, sizeof(AddrInfoPacket));
            pkt->sin.sin_family = AF_INET;
            pkt->sin.sin_port = htons(80);
            pkt->sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // 127.0.0.1
            *(int32_t*)(pkt->ai_raw + 0x00) = 0;                // ai_flags
            *(int32_t*)(pkt->ai_raw + 0x04) = AF_INET;          // ai_family (2)
            *(int32_t*)(pkt->ai_raw + 0x08) = SOCK_STREAM;      // ai_socktype (1)
            *(int32_t*)(pkt->ai_raw + 0x0c) = IPPROTO_TCP;      // ai_protocol (6)
            *(uint32_t*)(pkt->ai_raw + 0x10) = 16;              // ai_addrlen (16 bytes)
            *(void**)(pkt->ai_raw + 0x18) = &pkt->sin;          // Switch ai_addr at +0x18!
            *(void**)(pkt->ai_raw + 0x20) = &pkt->sin;          // Safety duplicate at +0x20
            *(void**)(pkt->ai_raw + 0x28) = nullptr;            // ai_next
            *(uint64_t*)a3 = (uint64_t)pkt->ai_raw;
        }
        *out_return = 0; // Success
        return true;
    }
    if (strstr(mangled_name, "FreeAddrInfo")) {
        // freed by game pool
        (void)a0;
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "GetCurrentPrimaryIpAddress")) {
        if (a0) *(uint32_t*)a0 = 0x0100007f; // 127.0.0.1 (network order)
        *out_return = 0; // ResultSuccess
        return true;
    }
    if (strstr(mangled_name, "InetNtoa")) {
        static char s_ip[] = "127.0.0.1";
        LOGI("[SOCKET] InetNtoa() -> %s", s_ip);
        *out_return = (uint64_t)s_ip;
        return true;
    }
    if (strstr(mangled_name, "GetNameInfo")) {
        if (a2 && a3 > 0) snprintf((char*)a2, a3, "localhost");
        if (a4 && a5 > 0) snprintf((char*)a4, a5, "0");
        *out_return = 0;
        return true;
    }
    // ---- nn::os::TryLockMutex implementation ----
    
    // ---- nn::os Condition Variables (Real pthread_cond_t) ----
    if (strstr(mangled_name, "InitializeConditionVariable")) {
        nn_os::InitializeConditionVariable((void*)a0);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "FinalizeConditionVariable")) {
        nn_os::FinalizeConditionVariable((void*)a0);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "TimedWaitConditionVariable")) {
        bool ok = nn_os::TimedWaitConditionVariable((void*)a0, (void*)a1, (int64_t)a2);
        *out_return = ok ? 1 : 0;
        return true;
    }
    if (strstr(mangled_name, "WaitConditionVariable")) {
        nn_os::WaitConditionVariable((void*)a0, (void*)a1);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "SignalConditionVariable")) {
        nn_os::SignalConditionVariable((void*)a0);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "BroadcastConditionVariable")) {
        nn_os::BroadcastConditionVariable((void*)a0);
        *out_return = 0;
        return true;
    }

    if (strstr(mangled_name, "TryLockMutex")) {
        bool ok = nn_os::TryLockMutex((void*)a0);
        *out_return = ok ? 1 : 0;
        return true;
    }
    // ---- nv:: graphics driver layer ----
    if (strstr(mangled_name, "InitializeGraphics")) {
        LOGI("[NV] nv::InitializeGraphics(mem=%p, sz=0x%lx) -> SUCCESS (bypassing Tegra IPC)",
             (void*)a0, (unsigned long)a1);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "SetGraphicsAllocator")) {
        LOGI("[NV] nv::SetGraphicsAllocator(...) -> SUCCESS");
        *out_return = 0;
        return true;
    }
    // ---- [FIX-569] std::__1::basic_string<char/wchar_t> HLE Implementation ----
    if (strstr(mangled_name, "12basic_stringIcNS_11char_traitsIcEENS_9allocatorIcEEE") != nullptr) {
        LibCppStr8* dst = (LibCppStr8*)a0;
        if (strstr(mangled_name, "C1ERKS5_") || strstr(mangled_name, "C2ERKS5_")) {
            memset(dst, 0, sizeof(LibCppStr8));
            const LibCppStr8* s = (const LibCppStr8*)a1;
            const char* p = ""; size_t l = 0, c = 0; bool lg = false;
            if (s) lcpp_str8_get(s, &p, &l, &c, &lg);
            lcpp_str8_assign(dst, p, l);
            *out_return = a0;
            return true;
        }
        if (strstr(mangled_name, "D2Ev") || strstr(mangled_name, "D1Ev")) {
            if (dst && (dst->s.size_x2 & 1) && dst->l.data) ::operator delete(dst->l.data);
            if (dst) memset(dst, 0, sizeof(LibCppStr8));
            *out_return = a0;
            return true;
        }
        if (strstr(mangled_name, "aSERKS5_")) {
            if (dst && (void*)a1 && a0 != a1) {
                const char* p = ""; size_t l = 0, c = 0; bool lg = false;
                lcpp_str8_get((const LibCppStr8*)a1, &p, &l, &c, &lg);
                lcpp_str8_assign(dst, p, l);
            }
            *out_return = a0;
            return true;
        }
        if (strstr(mangled_name, "6assignEPKc")) {
            const char* s = (const char*)a1;
            lcpp_str8_assign(dst, s, s ? strlen(s) : 0);
            *out_return = a0;
            return true;
        }
        if (strstr(mangled_name, "6appendEPKcm")) {
            lcpp_str8_append(dst, (const char*)a1, (size_t)a2);
            *out_return = a0;
            return true;
        }
        if (strstr(mangled_name, "6appendEPKc")) {
            const char* s = (const char*)a1;
            lcpp_str8_append(dst, s, s ? strlen(s) : 0);
            *out_return = a0;
            return true;
        }
        if (strstr(mangled_name, "7compareEmmPKcm")) {
            const char* p = ""; size_t l = 0, c = 0; bool lg = false;
            lcpp_str8_get(dst, &p, &l, &c, &lg);
            size_t pos1 = (size_t)a1, n1 = (size_t)a2;
            const char* s2 = (const char*)a3; size_t n2 = (size_t)a4;
            if (pos1 > l) pos1 = l;
            size_t r1 = l - pos1;
            if (n1 < r1) r1 = n1;
            int cmp = lcpp_memcmp_str(p + pos1, r1, s2 ? s2 : "", n2);
            *out_return = (uint64_t)(int64_t)cmp;
            return true;
        }
        if (strstr(mangled_name, "7compareEPKc")) {
            const char* p = ""; size_t l = 0, c = 0; bool lg = false;
            lcpp_str8_get(dst, &p, &l, &c, &lg);
            const char* s2 = (const char*)a1;
            size_t l2 = s2 ? strlen(s2) : 0;
            int cmp = lcpp_memcmp_str(p, l, s2 ? s2 : "", l2);
            *out_return = (uint64_t)(int64_t)cmp;
            return true;
        }
    }
    if (strstr(mangled_name, "12basic_stringIwNS_11char_traitsIwEENS_9allocatorIwEEE") != nullptr) {
        LibCppStrW* dst = (LibCppStrW*)a0;
        auto wlen_fn = [](const uint32_t* w) -> size_t {
            if (!w) return 0;
            size_t n = 0; while (w[n]) n++; return n;
        };
        if (strstr(mangled_name, "C1ERKS5_") || strstr(mangled_name, "C2ERKS5_")) {
            memset(dst, 0, sizeof(LibCppStrW));
            const LibCppStrW* s = (const LibCppStrW*)a1;
            const uint32_t* p = nullptr; size_t l = 0, c = 0; bool lg = false;
            if (s) lcpp_strw_get(s, &p, &l, &c, &lg);
            lcpp_strw_assign(dst, p, l);
            *out_return = a0;
            return true;
        }
        if (strstr(mangled_name, "aSERKS5_")) {
            if (dst && (void*)a1 && a0 != a1) {
                const uint32_t* p = nullptr; size_t l = 0, c = 0; bool lg = false;
                lcpp_strw_get((const LibCppStrW*)a1, &p, &l, &c, &lg);
                lcpp_strw_assign(dst, p, l);
            }
            *out_return = a0;
            return true;
        }
        if (strstr(mangled_name, "6assignEPKw")) {
            const uint32_t* s = (const uint32_t*)a1;
            lcpp_strw_assign(dst, s, wlen_fn(s));
            *out_return = a0;
            return true;
        }
        if (strstr(mangled_name, "6appendEPKwm")) {
            lcpp_strw_append(dst, (const uint32_t*)a1, (size_t)a2);
            *out_return = a0;
            return true;
        }
        if (strstr(mangled_name, "6appendEPKw")) {
            const uint32_t* s = (const uint32_t*)a1;
            lcpp_strw_append(dst, s, wlen_fn(s));
            *out_return = a0;
            return true;
        }
        if (strstr(mangled_name, "7compareEmmPKwm")) {
            const uint32_t* p = nullptr; size_t l = 0, c = 0; bool lg = false;
            lcpp_strw_get(dst, &p, &l, &c, &lg);
            size_t pos1 = (size_t)a1, n1 = (size_t)a2;
            const uint32_t* s2 = (const uint32_t*)a3; size_t n2 = (size_t)a4;
            if (pos1 > l) pos1 = l;
            size_t r1 = l - pos1;
            if (n1 < r1) r1 = n1;
            size_t mn = r1 < n2 ? r1 : n2;
            int cmp = 0;
            for (size_t k = 0; k < mn; ++k) {
                if (p[pos1 + k] != s2[k]) { cmp = (p[pos1 + k] < s2[k]) ? -1 : 1; break; }
            }
            if (cmp == 0) cmp = (r1 < n2) ? -1 : (r1 > n2 ? 1 : 0);
            *out_return = (uint64_t)(int64_t)cmp;
            return true;
        }
    }

    // ---- Standard C Library Allocator Overrides (Clean 2GB Heap) ----
    if (strcmp(mangled_name, "malloc") == 0) {
        *out_return = (uint64_t)hle_heap_allocate(a0 ? a0 : 16, 16);
        return true;
    }
    if (strcmp(mangled_name, "calloc") == 0) {
        size_t total = (size_t)a0 * (size_t)(a1 ? a1 : 1);
        *out_return = (uint64_t)hle_heap_allocate(total ? total : 16, 16);
        return true;
    }
    if (strcmp(mangled_name, "realloc") == 0) {
        void* ptr = hle_heap_realloc_real((void*)a0, a1 ? a1 : 16);
        *out_return = (uint64_t)ptr;
        return true;
    }
    if (strcmp(mangled_name, "memalign") == 0) {
        *out_return = (uint64_t)hle_heap_allocate(a1 ? a1 : 16, a0 ? a0 : 16);
        return true;
    }
    if (strcmp(mangled_name, "posix_memalign") == 0) {
        void* ptr = hle_heap_allocate(a2 ? a2 : 16, a1 ? a1 : 16);
        if (a0) *(void**)a0 = ptr;
        *out_return = 0;
        return true;
    }
    if (strcmp(mangled_name, "free") == 0) {
        hle_heap_free_real((void*)a0);
        *out_return = 0;
        return true;
    }

    // ---- nn::os::ReaderWriterLock (Bionic pthread_rwlock_t Implementation) ----
    struct HleRwLock {
        pthread_rwlock_t rw;
        std::atomic<pthread_t> writer_owner;
        std::atomic<int32_t> write_depth;
        std::atomic<int32_t> reader_count;
    };
    static std::unordered_map<void*, HleRwLock*> s_rwlocks;
    static std::mutex s_rwlock_map_mtx;

    auto get_or_create_rwlock = [](void* handle) -> HleRwLock* {
        if (!handle) return nullptr;
        std::lock_guard<std::mutex> lk(s_rwlock_map_mtx);
        auto it = s_rwlocks.find(handle);
        if (it != s_rwlocks.end()) return it->second;
        HleRwLock* lk_obj = new HleRwLock();
        pthread_rwlock_init(&lk_obj->rw, nullptr);
        lk_obj->writer_owner.store(0, std::memory_order_relaxed);
        lk_obj->write_depth.store(0, std::memory_order_relaxed);
        lk_obj->reader_count.store(0, std::memory_order_relaxed);
        s_rwlocks[handle] = lk_obj;
        return lk_obj;
    };

    if (strstr(mangled_name, "InitializeReaderWriterLock")) {
        get_or_create_rwlock((void*)a0);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "FinalizeReaderWriterLock")) {
        std::lock_guard<std::mutex> lk(s_rwlock_map_mtx);
        auto it = s_rwlocks.find((void*)a0);
        if (it != s_rwlocks.end()) {
            pthread_rwlock_destroy(&it->second->rw);
            delete it->second;
            s_rwlocks.erase(it);
        }
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "AcquireWriteLock")) {
        HleRwLock* lk_obj = get_or_create_rwlock((void*)a0);
        if (lk_obj) {
            pthread_t self = pthread_self();
            if (lk_obj->writer_owner.load(std::memory_order_acquire) != self) {
                pthread_rwlock_wrlock(&lk_obj->rw);
                lk_obj->writer_owner.store(self, std::memory_order_release);
                lk_obj->write_depth.store(1, std::memory_order_relaxed);
            } else {
                lk_obj->write_depth.fetch_add(1, std::memory_order_relaxed);
            }
        }
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "ReleaseWriteLock")) {
        HleRwLock* lk_obj = get_or_create_rwlock((void*)a0);
        if (lk_obj) {
            if (lk_obj->write_depth.fetch_sub(1, std::memory_order_relaxed) <= 1) {
                lk_obj->write_depth.store(0, std::memory_order_relaxed);
                lk_obj->writer_owner.store(0, std::memory_order_release);
                pthread_rwlock_unlock(&lk_obj->rw);
            }
        }
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "AcquireReadLock")) {
        HleRwLock* lk_obj = get_or_create_rwlock((void*)a0);
        if (lk_obj) {
            pthread_rwlock_rdlock(&lk_obj->rw);
            lk_obj->reader_count.fetch_add(1, std::memory_order_relaxed);
        }
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "ReleaseReadLock")) {
        HleRwLock* lk_obj = get_or_create_rwlock((void*)a0);
        if (lk_obj) {
            lk_obj->reader_count.fetch_sub(1, std::memory_order_relaxed);
            pthread_rwlock_unlock(&lk_obj->rw);
        }
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "IsReaderWriterLockOwnerThread") || strstr(mangled_name, "IsWriteLockHeldByCurrentThread")) {
        HleRwLock* lk_obj = get_or_create_rwlock((void*)a0);
        *out_return = (lk_obj && lk_obj->writer_owner.load(std::memory_order_acquire) == pthread_self()) ? 1 : 0;
        return true;
    }
    if (strstr(mangled_name, "IsReadLockHeld")) {
        HleRwLock* lk_obj = get_or_create_rwlock((void*)a0);
        *out_return = (lk_obj && lk_obj->reader_count.load(std::memory_order_relaxed) > 0) ? 1 : 0;
        return true;
    }

    // ---- nn::mem::StandardAllocator (Clean 2GB Heap Bump Allocator) ----

    if (strstr(mangled_name, "StandardAllocator") && strstr(mangled_name, "Initialize")) {
        if (a1) {
            LOGI("[MEM] StandardAllocator::Initialize(this=%p, buf=%p, size=0x%lx)", (void*)a0, (void*)a1, (unsigned long)a2);
        }
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "StandardAllocator") && strstr(mangled_name, "Allocate")) {
        size_t sz = a1 ? a1 : 64;
        bool is_world_pool = (sz >= 0x40000000ULL && sz <= 0x50000000ULL) ||
                             (sz >= g_main_base && sz <= g_main_base + 0x10000000ULL);
        if (is_world_pool) {
            static void* s_world_pool = nullptr;
            if (!s_world_pool) {
                s_world_pool = mmap(nullptr, sz, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
                LOGI("[MEM] Isolated World Pool (sz=0x%lx) allocated via independent mmap at %p", (unsigned long)sz, s_world_pool);
            }
            *out_return = (uint64_t)s_world_pool;
            return true;
        }
        uint64_t max_req = (g_main_base > 0x50000000ULL) ? (g_main_base + 0x10000000ULL) : 0x50000000ULL;
        if (sz > max_req) {
            LOGW("[MEM] StandardAllocator: Rejected request > capacity (sz=0x%lx)", (unsigned long)sz);
            *out_return = 0;
            return true;
        }
        size_t align = (sz >= 4096) ? 4096 : 16;
        if (strstr(mangled_name, "AllocateEmm") && a2 > align && a2 <= 0x100000ULL) {
            align = a2;
        }
        void* ptr = hle_heap_allocate(sz, align);
        if (!ptr) {
            LOGW("[MEM] StandardAllocator: Heap capacity reached!");
            *out_return = 0;
            return true;
        }
        if (sz == 0x280000ULL || sz == 0x2a3540ULL) {
            g_real_bink_frame_buffer = ptr;
            g_real_bink_frame_size = sz;
            LOGI("[BINK-BUFFER-INTERCEPT] >>> LOCKED ONTO AUTHENTIC BINK BUFFER AT %p (sz=0x%zx)! <<<", ptr, sz);
        } else if (sz >= 0x100000ULL && sz <= 0x500000ULL && g_real_bink_frame_buffer == nullptr) {
            g_real_bink_frame_buffer = ptr;
            g_real_bink_frame_size = sz;
        }
        static int s_alloc_log_count = 0;
        if (s_alloc_log_count < 60 || s_alloc_log_count % 1000 == 0) {
            LOGI("[MEM] StandardAllocator::Allocate(sz=0x%lx, count=%d) -> %p", (unsigned long)a1, s_alloc_log_count, ptr);
        }
        s_alloc_log_count++;
        *out_return = (uint64_t)ptr;
        return true;
    }
    if (strstr(mangled_name, "StandardAllocator") && strstr(mangled_name, "Free")) {
        hle_heap_free_real((void*)a1);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "StandardAllocator") && strstr(mangled_name, "Reallocate")) {
        void* ptr = hle_heap_realloc_real((void*)a1, a2 ? a2 : 16);
        *out_return = (uint64_t)ptr;
        return true;
    }

    if (strstr(mangled_name, "HeapObjectnw") || strstr(mangled_name, "operator new")) {
        *out_return = (uint64_t)hle_heap_allocate(a0 ? a0 : 64, 16);
        return true;
    }
    if (strstr(mangled_name, "HeapObjectdl") || strstr(mangled_name, "operator delete")) {
        // freed by game pool
        (void)a0;
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "SdkAllocateTlsSlot") || strstr(mangled_name, "AllocateTlsSlot")) {
        nn_os::SdkAllocateTlsSlot((void*)a0, (void*)a1);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "SetTlsValue")) {
        nn_os::SetTlsValue((uint32_t)a0, a1);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "GetTlsValue")) {
        uint64_t val = nn_os::GetTlsValue((uint32_t)a0);
        if (val <= 0x1000ULL) {
            // Master ThreadLocalData Context shared across all threads with all engine offsets populated
            static void* s_master_tls_ctx = nullptr;
            if (!s_master_tls_ctx) {
                s_master_tls_ctx = hle_heap_allocate(0x2000, 64);
                void*** mgr_slot = (void***)(g_main_base + 0x35a1c60ULL);
                void* mgr_obj = (mgr_slot && *mgr_slot) ? **mgr_slot : nullptr;
                if (!mgr_obj) mgr_obj = (void*)(g_main_base + 0x35a4f60ULL);

                // Populate all known and adjacent engine offsets with valid vtable objects
                for (size_t off = 0x40; off <= 0x80; off += 8) {
                    *(void**)((char*)s_master_tls_ctx + off) = mgr_obj;
                }
                LOGI("[TLS] Master ThreadLocalData Context created at %p (mgr=%p)", s_master_tls_ctx, mgr_obj);
            }
            val = (uint64_t)s_master_tls_ctx;
            nn_os::SetTlsValue((uint32_t)a0, val);
        }
        *out_return = val;
        return true;
    }
    if (strstr(mangled_name, "FreeTlsSlot")) {
        nn_os::FreeTlsSlot((uint32_t)a0);
        *out_return = 0;
        return true;
    }
    if (strcmp(mangled_name, "_ZN2nn2os15QueryMemoryInfoEPNS0_10MemoryInfoE") == 0) {
        nn_os::QueryMemoryInfo((void*)a0);
        *out_return = 0;
        return true;
    }
    if (strcmp(mangled_name, "_ZN2nn2os17SetMemoryHeapSizeEm") == 0) {
        nn_os::SetMemoryHeapSize(a0);
        *out_return = 0;
        return true;
    }
    if (strcmp(mangled_name, "_ZN2nn2os19AllocateMemoryBlockEPmm") == 0) {
        nn_os::AllocateMemoryBlock((uint64_t*)a0, a1);
        *out_return = 0;
        return true;
    }
    if (strcmp(mangled_name, "_ZN2nn2os15FreeMemoryBlockEmm") == 0) {
        nn_os::FreeMemoryBlock(a0, a1);
        *out_return = 0;
        return true;
    }
    if (strcmp(mangled_name, "_ZN2nn2os32SetMemoryAllocatorForThreadLocalEPFPvmmEPFvS1_mE") == 0) {
        nn_os::SetMemoryAllocatorForThreadLocal((void*)a0, (void*)a1);
        *out_return = 0;
        return true;
    }

    // ---- nn::diag & Engine Message Interceptor ----
    if (strstr(mangled_name, "AbortImpl") || strstr(mangled_name, "LogImpl") || strstr(mangled_name, "PrintDebugString")) {
        auto check_str = [](uint64_t ptr) -> const char* {
            if (ptr < 0x10000ULL || ptr > 0x7fffffffffULL) return "";
            const char* s = (const char*)ptr;
            for (int i = 0; i < 4; ++i) {
                if (s[i] == 0) return s;
                if ((s[i] < 32 || s[i] > 126) && s[i] != 10 && s[i] != 9 && s[i] != 13) return "";
            }
            return s;
        };
        LOGE("[ENGINE-DIAG] %s (line=%ld) | s0=[%s] | s1=[%s] | s2=[%s] | s5=[%s]",
             mangled_name, (long)a3, check_str(a0), check_str(a1), check_str(a2), check_str(a5));
        *out_return = 0;
        return true;
    }

    // ---- more nn::os ----
    
    if (strstr(mangled_name, "TryWaitSystemEvent")) {
        *out_return = nn_os::TryWaitSystemEvent((void*)a0) ? 1 : 0;
        return true;
    }
    if (strstr(mangled_name, "WaitSystemEvent")) {
        nn_os::WaitSystemEvent((void*)a0);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "SignalSystemEvent")) {
        nn_os::SignalSystemEvent((void*)a0);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "ClearSystemEvent")) {
        nn_os::ClearSystemEvent((void*)a0);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "WaitThread")) {
        pthread_t pt = 0;
        {
            std::lock_guard<std::mutex> lk(s_threads_mutex);
            auto it = s_guest_threads.find((void*)a0);
            if (it != s_guest_threads.end() && it->second.pt) {
                pt = it->second.pt;
                it->second.pt = 0;
            }
        }
        if (pt) pthread_join(pt, nullptr);
        nn_os::WaitThread((void*)a0);
        *out_return = 0;
        return true;
    }

    if (strcmp(mangled_name, "_ZN2nn2os17CreateSystemEventEPNS0_15SystemEventTypeENS0_14EventClearModeEb") == 0) {
        nn_os::CreateSystemEvent((void*)a0, (uint32_t)a1, (bool)a2);
        *out_return = 0;
        return true;
    }
    if (strcmp(mangled_name, "_ZN2nn2os15InitializeMutexEPNS0_9MutexTypeEbi") == 0) {
        nn_os::InitializeMutex((void*)a0, (bool)a1, (int)a2);
        *out_return = 0;
        return true;
    }
    if (strcmp(mangled_name, "_ZN2nn2os13FinalizeMutexEPNS0_9MutexTypeE") == 0) {
        nn_os::FinalizeMutex((void*)a0);
        *out_return = 0;
        return true;
    }
    if (strcmp(mangled_name, "_ZN2nn2os9LockMutexEPNS0_9MutexTypeE") == 0) {
        nn_os::LockMutex((void*)a0);
        *out_return = 0;
        return true;
    }
    if (strcmp(mangled_name, "_ZN2nn2os11UnlockMutexEPNS0_9MutexTypeE") == 0) {
        nn_os::UnlockMutex((void*)a0);
        *out_return = 0;
        return true;
    }
// duplicate trylock removed
    if (strcmp(mangled_name, "_ZN2nn2os15InitializeEventEPNS0_9EventTypeEbNS0_14EventClearModeE") == 0) {
        nn_os::InitializeEvent((void*)a0, (bool)a1, (uint32_t)a2);
        *out_return = 0;
        return true;
    }
    if (strcmp(mangled_name, "_ZN2nn2os13FinalizeEventEPNS0_9EventTypeE") == 0) {
        nn_os::FinalizeEvent((void*)a0);
        *out_return = 0;
        return true;
    }
    if (strcmp(mangled_name, "_ZN2nn2os11SignalEventEPNS0_9EventTypeE") == 0) {
        nn_os::SignalEvent((void*)a0);
        *out_return = 0;
        return true;
    }
    if (strcmp(mangled_name, "_ZN2nn2os10ClearEventEPNS0_9EventTypeE") == 0) {
        nn_os::ClearEvent((void*)a0);
        *out_return = 0;
        return true;
    }
            
    // ---- nn::os::TimerEvent Dispatcher ----
    if (strstr(mangled_name, "InitializeTimerEvent")) {
        nn_os::InitializeTimerEvent((void*)a0, (uint32_t)a1);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "FinalizeTimerEvent")) {
        nn_os::FinalizeTimerEvent((void*)a0);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "StartPeriodicTimerEvent")) {
        nn_os::StartPeriodicTimerEvent((void*)a0, (int64_t)a1, (int64_t)a2);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "SignalTimerEvent")) {
        nn_os::SignalTimerEvent((void*)a0);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "WaitTimerEvent")) {
        nn_os::WaitTimerEvent((void*)a0);
        *out_return = 0;
        return true;
    }

    if (strstr(mangled_name, "InitializeSemaphore")) {
        nn_os::InitializeSemaphore((void*)a0, (int)a1, (int)a2);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "AcquireSemaphore") && !strstr(mangled_name, "Try")) {
        nn_os::AcquireSemaphore((void*)a0);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "TryAcquireSemaphore")) {
        bool acq = nn_os::TryAcquireSemaphore((void*)a0);
        *out_return = acq ? 1 : 0;
        return true;
    }
    if (strstr(mangled_name, "ReleaseSemaphore")) {
        nn_os::ReleaseSemaphore((void*)a0);
        *out_return = 0;
        return true;
    }
    if (strstr(mangled_name, "TimedWaitEvent")) {
        bool res = nn_os::TimedWaitEvent((void*)a0, (int64_t)a1);
        *out_return = res ? 1 : 0;
        return true;
    }

    if (strcmp(mangled_name, "_ZN2nn2os9WaitEventEPNS0_9EventTypeE") == 0) {
        nn_os::WaitEvent((void*)a0);
        *out_return = 0;
        return true;
    }

    return false;
}

} // namespace hle

extern "C" void* hle_get_heap_base() {
    return (void*)hle::s_heap_base;
}
extern "C" void* hle_get_heap_curr() {
    return (void*)hle::s_heap_curr;
}


// ============================================================
//  Fallback resolver: NEVER returns null.
//  If name is empty → return universal_stub.
//  Otherwise → create a fresh trampoline (logs the call).
// ============================================================
extern "C" void* hle_resolve_fallback(const char* name) {
    if (!name || !*name) {
        return hle::universal_stub();
    }
    void* t = hle::resolve(name);
    if (t) return t;
    return hle::universal_stub();
}


extern "C" uint64_t hle_log_call(
    uint64_t sym_idx,
    uint64_t a0, uint64_t a1, uint64_t a2,
    uint64_t a3, uint64_t a4, uint64_t a5,
    uint64_t a6, uint64_t a7)
{
    static volatile uint64_t s_log_count = 0;
    uint64_t log_n = __atomic_add_fetch(&s_log_count, 1, __ATOMIC_RELAXED);

    const char* mangled = "<anon>";
    if (sym_idx < hle::MAX_FAST_SYMS && hle::g_fast_sym_ptrs[sym_idx]) {
        mangled = hle::g_fast_sym_ptrs[sym_idx];
        hle::g_fast_sym_counts[sym_idx].fetch_add(1, std::memory_order_relaxed);
        hle::g_total_calls.fetch_add(1, std::memory_order_relaxed);
    } else {
        std::lock_guard<std::mutex> lk(hle::g_tramp_mutex);
        if (sym_idx < hle::g_tramp_names.size()) mangled = hle::g_tramp_names[sym_idx].c_str();
        hle::record_call(mangled);
    }

    uint64_t rel_caller = 0;
    uint64_t ms = 0;
    auto get_ctx = [&]() {
        if (rel_caller == 0) {
            void* caller_pc = __builtin_return_address(1);
            uint64_t c_va = (uint64_t)caller_pc;
            rel_caller = (c_va >= g_main_base && c_va < g_main_end) ? (c_va - g_main_base) : c_va;
            auto now = std::chrono::steady_clock::now();
            ms = (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(now - hle::g_start_time).count();
        }
    };

    static uint8_t s_sym_flags[hle::MAX_FAST_SYMS] = {};
    uint8_t fl = (sym_idx < hle::MAX_FAST_SYMS) ? s_sym_flags[sym_idx] : 0;
    if ((fl & 1u) == 0) {
        bool n = (strstr(mangled, "Mutex") != nullptr ||
                  strstr(mangled, "ReaderWriterLock") != nullptr ||
                  strstr(mangled, "Semaphore") != nullptr ||
                  strstr(mangled, "ConditionVariable") != nullptr ||
                  strstr(mangled, "WaitEvent") != nullptr ||
                  strstr(mangled, "SignalEvent") != nullptr ||
                  strstr(mangled, "ClearEvent") != nullptr ||
                  strstr(mangled, "GetSystemTick") != nullptr ||
                  strstr(mangled, "ConvertToTimeSpan") != nullptr ||
                  strstr(mangled, "GetThreadId") != nullptr ||
                  strstr(mangled, "GetTlsValue") != nullptr ||
                  strstr(mangled, "SleepThread") != nullptr ||
                  strstr(mangled, "_ZTH") != nullptr ||
                  strstr(mangled, "_ZNSt3__1") != nullptr ||
                  strstr(mangled, "_ZN2nn5audio") != nullptr ||
                  strstr(mangled, "CentralHeap") != nullptr ||
                  strstr(mangled, "ReadFile") != nullptr ||
                  strstr(mangled, "StandardAllocator") != nullptr ||
                  strcmp(mangled, "memalign") == 0 ||
                  strcmp(mangled, "malloc") == 0 ||
                  strcmp(mangled, "calloc") == 0 ||
                  strcmp(mangled, "realloc") == 0 ||
                  strcmp(mangled, "free") == 0 ||
                  strstr(mangled, "ChangeThreadPriority") != nullptr ||
                  strstr(mangled, "GetCurrentThread") != nullptr ||
                  strstr(mangled, "GetNpad") != nullptr ||
                  strstr(mangled, "GetGestureStates") != nullptr ||
                  strstr(mangled, "IsNetwork") != nullptr ||
                  strstr(mangled, "TryPopNotificationMessage") != nullptr ||
                  strstr(mangled, "basic_string") != nullptr);
        bool w = (strstr(mangled, "WaitEvent") != nullptr ||
                  strstr(mangled, "WaitSystemEvent") != nullptr ||
                  strstr(mangled, "WaitConditionVariable") != nullptr ||
                  strstr(mangled, "WaitThread") != nullptr ||
                  strcmp(mangled, "_ZN2nn2os9LockMutexEPNS0_9MutexTypeE") == 0);
        fl = (uint8_t)(1u | (n ? 2u : 0u) | (w ? 4u : 0u));
        if (sym_idx < hle::MAX_FAST_SYMS) s_sym_flags[sym_idx] = fl;
    }
    bool noisy_sync = (fl & 2u) != 0;
    if (!noisy_sync || log_n <= 200 || (log_n % 50000 == 0)) {
        get_ctx();
        LOGI("[HLE t=%lums #%lu] %s a0=0x%lx a1=0x%lx caller=main.elf+0x%lx",
             (unsigned long)ms,
             (unsigned long)log_n,
             mangled,
             (unsigned long)a0,
             (unsigned long)a1,
             (unsigned long)rel_caller);
    }

    int wait_slot = -1;
    bool is_wait_call = (fl & 4u) != 0;
    if (is_wait_call) {
        get_ctx();
        std::lock_guard<std::mutex> lk(g_active_waits_mtx);
        for (int s = 0; s < 32; s++) {
            if (!g_active_waits[s].in_use) {
                g_active_waits[s].in_use = true;
                g_active_waits[s].enter_ms = ms;
                g_active_waits[s].a0 = (uintptr_t)a0;
                g_active_waits[s].caller = (uintptr_t)rel_caller;
                snprintf(g_active_waits[s].fn, 64, "%s", mangled);
                wait_slot = s;
                break;
            }
        }
    }

    uint64_t ret_val = 0;
    if (hle::dispatch_real(mangled, a0, a1, a2, a3, a4, a5, a6, a7, &ret_val)) {
        if (wait_slot >= 0) {
            std::lock_guard<std::mutex> lk(g_active_waits_mtx);
            g_active_waits[wait_slot].in_use = false;
        }
        return ret_val;
    }
    return 0;
}
