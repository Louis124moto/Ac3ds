
#include <thread>

extern "C" void* hle_get_heap_base();
extern "C" void* hle_get_heap_curr();
#include <chrono>

// Global Visual Display Bridge declarations
extern "C" void init_visual_display();
#include <stdint.h>

extern "C" uint64_t nvn_SyncQueryAlwaysReady(void* sync);
extern "C" void nvn_QueuePresentTexture(void* queue, void* window, int texture_idx);
extern "C" void render_x11_frame(uint64_t frame_num);
extern "C" void* nvn_BootstrapLoader(const char* name);
#include <stdint.h>
#include <stddef.h>
#include <sys/mman.h>
#include <string.h>
// Safe Fallback Handlers for Scimitar Codec / Decompression Table (0x4359d000)
extern "C" uint64_t scimitar_codec_init_stub(void* a0) { return 0; }
extern "C" uint64_t scimitar_codec_decompress_stub(void* a0, void* a1) { return 0; }
extern "C" uint64_t scimitar_codec_end_stub(void* a0) { return 0; }
extern "C" uint64_t scimitar_codec_get_size_stub(void* a0) { return 0; }

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <dlfcn.h>
#include <sys/mman.h>
#include <vector>
#include <string>
#include <unistd.h>
#include <signal.h>
#include <ucontext.h>

#include "elf_loader.h"
#include "ac2_paths.h"
#include "log.h"
// --- Dedicated Bink Video Player Stub & Interface Bridge ---
extern "C" uint64_t bink_video_launcher_hook(void* ctx, uint64_t mode, const char* name, void* a3) {
    LOGI("[BINK-VIDEO-HLE] >>> *** BINK VIDEO LAUNCH REQUESTED: '%s' (ctx=%p, mode=%lu) *** <<<",
         name ? name : "UNKNOWN", ctx, (unsigned long)mode);
    return 0; // 0 = Success in Scimitar
}

static void* s_bink_player_vtable[4] = {
    (void*)&bink_video_launcher_hook,
    (void*)&bink_video_launcher_hook,
    (void*)&bink_video_launcher_hook,
    (void*)&bink_video_launcher_hook
};
static void* s_bink_player_singleton = (void*)s_bink_player_vtable;

#include "hle.h"
#include "nvn_vk.h"
extern "C" uint64_t ac2_get_wait_sys_hits();
extern "C" uint64_t ac2_get_wait_thread_hits();

extern "C" void* get_active_nvn_window();
extern "C" void* get_active_nvn_queue();

extern "C" void* thunk_9f123c_hook(void*, void*, uint64_t, void*);
extern "C" void* thunk_9f11f8_hook(void*, size_t, uint64_t, void*);
extern "C" void* scimitar_alloc2_hook(uint32_t, uint32_t, void*);
extern "C" void* scimitar_chunk_guard_hook(void*, void*, uint32_t, uint32_t, void*, void*);
extern "C" void thunk_9f12b8_hook(void*, void*, void*, void*, void*);



extern "C" {
    uint32_t nvn_WindowBuilderSetDefaults(void* b) {
        LOGI("[NVN-WINDOW] >>> WindowBuilderSetDefaults(b=%p) <<<", b);
        return 1;
    }
    uint32_t nvn_WindowBuilderSetDevice(void* b, void* dev) {
        LOGI("[NVN-WINDOW] >>> WindowBuilderSetDevice(b=%p, dev=%p) <<<", b, dev);
        return 1;
    }
    uint32_t nvn_WindowBuilderSetNativeWindow(void* b, void* win) {
        LOGI("[NVN-WINDOW] >>> WindowBuilderSetNativeWindow(b=%p, win=%p) <<<", b, win);
        return 1;
    }
    uint32_t nvn_WindowBuilderSetTextures(void* b, int count, void* texs) {
        if (texs && count > 0) {
            void** t_arr = (void**)texs;
            extern void* s_nvn_textures[4];
            extern int s_nvn_texture_count;
            for (int i = 0; i < count && i < 4; i++) {
                s_nvn_textures[i] = t_arr[i];
                LOGI("[NVN-WINDOW] Assigned Texture Slot [%d] = %p", i, t_arr[i]);
                if (t_arr[i]) {
                    uint64_t* raw = (uint64_t*)t_arr[i];
                    for (int k = 0; k < 8; k++) {
                        LOGI("[NVN-TEX-DUMP] Slot [%d] word[%d] = 0x%lx", i, k, (unsigned long)raw[k]);
                    }
                }
            }
            s_nvn_texture_count = count;
        }
        LOGI("[NVN-WINDOW] >>> WindowBuilderSetTextures(b=%p, count=%d, texs=%p) <<<", b, count, texs);
        return 1;
    }
    uint32_t nvn_WindowBuilderSetPresentInterval(void* b, int interval) {
        LOGI("[NVN-WINDOW] >>> WindowBuilderSetPresentInterval(b=%p, interval=%d) <<<", b, interval);
        return 1;
    }
    uint32_t nvn_WindowInitialize(void* window, void* builder);
}

extern "C" uint64_t nvn_builder_stub(void* a0, uint64_t a1, uint64_t a2) {
    LOGI("[NVN-BUILDER] >>> Builder function invoked: a0=%p, a1=0x%lx <<<", a0, (unsigned long)a1);
    return 1;
}

extern "C" uint64_t nvn_safe_callback(void* a0, uint64_t a1, void* a2) {
    LOGI("[NVN-CALLBACK] >>> NVN Device Callback invoked: a0=%p, mode=%lu, ptr=%p <<<", a0, (unsigned long)a1, a2);
    return 0;
}

extern "C" void* hle_heap_allocate(size_t, size_t);
extern "C" void* scimitar_alloc_hook(size_t, size_t, void*);

// [HOOK-572] Dummy Wwise CAkAudioMgr & Command Allocator (0x43528c20 / 0x4008203c)
alignas(16) static uint8_t s_dummy_audiomgr_572[1024];
// [HOOK-617] Dummy Wwise CAkRegistryMgr (0x435425a8 via GOT 0x43528730)
alignas(16) static uint8_t s_dummy_regmgr_617[1024];
alignas(16) static uint8_t s_wwise_ring_572[64 * 1024];
static volatile uint32_t s_wwise_ring_idx_572 = 0;
extern "C" void* wwise_dummy_cmd_572() {
    uint32_t idx = __atomic_fetch_add(&s_wwise_ring_idx_572, 1, __ATOMIC_RELAXED);
    void* p = s_wwise_ring_572 + (idx & 63u) * 1024u;
    memset(p, 0, 128);
    return p;
}

// [HOOK-567] Dummy Wwise SoundBank Manager for ignored audio (0x435425d0)
extern "C" uint32_t g_guard_hits_743[16] = {0};
static uint64_t dummy_wwise_ret0_567() {
    __atomic_add_fetch(&g_guard_hits_743[9], 1, __ATOMIC_RELAXED);
    return 0;
}
alignas(16) static uint64_t s_dummy_bnk_vtbl_567[64];
alignas(16) static uint64_t s_dummy_bnk_obj_567[64];

// [GUARD-570] Missing Forge ID NULL-Entry Guard for 0x40a831fc (0xa8328c / 0xa832dc)
extern "C" uint32_t guard_a8328c_570(void* mgr, uint32_t forge_id, uint32_t hash, uint32_t unlock_flag) {
    static volatile uint32_t s_cnt = 0;
    uint32_t n = __atomic_add_fetch(&s_cnt, 1, __ATOMIC_RELAXED);
    if (n <= 16 || (n % 500) == 0) {
        int32_t f48c = mgr ? *(int32_t*)((uintptr_t)mgr + 0x48c) : -99;
        uint32_t fd8 = mgr ? *(uint32_t*)((uintptr_t)mgr + 0xd8) : 0;
        uint32_t cnt = (fd8 >> 16) & 0x3fffu;
        LOGW("[GUARD-570 #%u] 0x40a831fc missing forge_id=%u (mgr=%p +0x48c=%d entries=%u) hash=0x%x unlock=%u",
             n, forge_id, mgr, f48c, cnt, hash, unlock_flag);
    }
    if (unlock_flag && mgr) {
        void* mtx = *(void**)((uintptr_t)mgr + 0xe0);
        if (mtx) {
            typedef void (*UnlockMtxFn)(void*);
            ((UnlockMtxFn)(g_main_base + 0x1f3a250ULL))(mtx);
        }
    }
    return 0;
}

// [HOOK-565] Property Map (0x439b14b8) Lookup Fallback for missing 0xecf5ef4a
static void* g_orig_a21320_tramp = nullptr;
extern "C" void* prop_lookup_hook_565(uint64_t* out, void* map, uint32_t key) {
    typedef void* (*OrigLookupFn)(uint64_t*, void*, uint32_t);
    void* ret = ((OrigLookupFn)g_orig_a21320_tramp)(out, map, key);
    if (map == (void*)(g_main_base + 0x39b14b8ULL) && out) {
        uint64_t end0 = *(uint64_t*)((uintptr_t)map + 0x40);
        uint64_t end1 = *(uint64_t*)((uintptr_t)map + 0x48);
        bool not_found = (out[4] == 0) || (out[1] == end0 && out[2] == end1 && out[3] == end1);
        if (not_found) {
            if (key == 0xecf5ef4aU) {
                static uint64_t s_fake_entry_ecf5[2] = { 0xecf5ef4aULL, g_main_base + 0x3388690ULL };
                out[0] = (uint64_t)map;
                out[1] = end0 ^ 0x10ULL;
                out[2] = end1 ^ 0x10ULL;
                out[3] = end1 ^ 0x10ULL;
                out[4] = (uint64_t)s_fake_entry_ecf5;
                static int s_hit_cnt = 0;
                if (s_hit_cnt < 5) {
                    LOGI("[HOOK-565] Supplied 0xecf5ef4a -> 0x43388690 in 0xa21320 (hit #%d)", s_hit_cnt + 1);
                }
                s_hit_cnt++;
            } else {
                static int s_miss_cnt = 0;
                if (s_miss_cnt < 25) {
                    LOGW("[PROP-MISS-565] map=0x439b14b8 key=0x%08x NOT FOUND (#%d)", key, s_miss_cnt + 1);
                }
                s_miss_cnt++;
            }
        }
    }
    return ret;
}

// [FIX-579] 0x409f125c is Scimitar's FREE thunk: x0=obj, x1=type, x2=ptr, x3=arena
extern "C" void* hle_heap_allocate(size_t, size_t);
extern "C" bool hle_heap_try_free(void*);

static inline bool is_elf_addr(uint64_t a) {
    return (a >= g_main_base && a < g_main_end) || (a >= g_sdk_base && a < g_sdk_end);
}

extern "C" void thunk_9f125c_hook(void* obj, uint64_t type, void* ptr, void* arena) {
    (void)obj; (void)type;
    static volatile uint64_t s_free_cnt = 0;
    uint64_t n = __atomic_add_fetch(&s_free_cnt, 1, __ATOMIC_RELAXED);
    if (!ptr) return;
    if ((uintptr_t)arena <= 0x1000ULL) {
        hle_heap_try_free(ptr);
        if (n <= 5 || (n % 50000) == 0) {
            LOGI("[FREE-9F125C #%llu] freed HLE ptr=%p (arena=%p)", (unsigned long long)n, ptr, arena);
        }
        return;
    }
    if ((uintptr_t)arena < 0x40000000ULL || (uintptr_t)arena >= 0x8000000000ULL) {
        return;
    }
    if ((uintptr_t)ptr < 0x40000000ULL || (uintptr_t)ptr >= 0x8000000000ULL) return;
    if ((uintptr_t)ptr >= g_main_base && (uintptr_t)ptr < g_main_base + 0x2bd1000ULL) return;
    {
        void** vtbl = *(void***)arena;
        if (vtbl && (uintptr_t)vtbl >= 0x40000000ULL && (uintptr_t)vtbl < 0x10000000000ULL && vtbl[6]) {
            typedef void (*FreeFn)(void*, void*);
            ((FreeFn)vtbl[6])(arena, ptr);
        }
        uint32_t* counter = (uint32_t*)((char*)arena + 8);
        __atomic_sub_fetch(counter, 1, __ATOMIC_RELAXED);
        if (n <= 5 || (n % 50000) == 0) {
            LOGI("[FREE-9F125C #%llu] freed arena ptr=%p via arena=%p", (unsigned long long)n, ptr, arena);
        }
    }
}


// Unified Safe Dispatcher & Idle Guard for Thread Task Queue
extern "C" void safe_worker_dispatch_hook(void* obj) {
    if (!obj) return;
    uintptr_t v_addr = *(uintptr_t*)obj;
    if (is_elf_addr(v_addr)) {
        void** vtbl = (void**)v_addr;
        uintptr_t fn_addr = (uintptr_t)vtbl[2];
        // 0x40a1ffdc attempts to write to [x1 + 0x28] in read-only .text. Safely bypass it!
        if (fn_addr == g_main_base + 0xa1ffdcULL) {
            return;
        }
        if (is_elf_addr(fn_addr)) {
            typedef void (*WorkerFn)(void*);
            ((WorkerFn)fn_addr)(obj);
        }
    }
}

extern "C" uint64_t safe_worker_idle_hook(void* obj) {
    if (!obj) return 0;
    uintptr_t v_addr = *(uintptr_t*)obj;
    if (is_elf_addr(v_addr)) {
        void** vtbl = (void**)v_addr;
        uintptr_t fn_addr = (uintptr_t)vtbl[3];
        if (is_elf_addr(fn_addr)) {
            typedef uint64_t (*IdleFn)(void*);
            return ((IdleFn)fn_addr)(obj);
        }
    }
    return 0; // Continue thread, do not exit
}

static uint64_t g_dlsym_hits   = 0;
static uint64_t g_hle_hits     = 0;
static uint64_t g_unresolved   = 0;

static LoadedImage* g_sdk_for_resolve = nullptr;
static uint64_t     g_sdk_symbol_max  = 0;

static void* lookup_in_image(const LoadedImage& img, uint64_t max_sym, const char* name) {
    if (!img.loaded) return nullptr;
    for (uint64_t i = 1; i <= max_sym; ++i) {
        const Elf64_Sym* s = img.dyn_sym(i);
        const char* nm = img.dyn_str(s->st_name);
        if (nm && nm[0] && s->st_value != 0 && strcmp(nm, name) == 0) {
            return (void*)(img.load_base + s->st_value);
        }
    }
    return nullptr;
}

static std::vector<std::string> g_kernel_prefixes;
static bool g_kernel_prefixes_loaded = false;

static void load_kernel_prefixes() {
    if (g_kernel_prefixes_loaded) return;
    g_kernel_prefixes_loaded = true;
    FILE* f = fopen(ac2_paths::kmod_txt(), "r");
    if (!f) {
        fprintf(stderr, "[W] cannot load kernel_modules.txt\n");
        return;
    }
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        size_t n = strlen(line);
        while (n > 0 && (line[n-1] == '\n' || line[n-1] == '\r')) line[--n] = 0;
        if (n > 0) g_kernel_prefixes.push_back(std::string(line));
    }
    fclose(f);
    fprintf(stdout, "[I] loaded %zu kernel-module prefixes\n", g_kernel_prefixes.size());
}

static bool is_kernel_module(const char* name) {
    for (auto& p : g_kernel_prefixes) {
        if (strncmp(name, p.c_str(), p.size()) == 0) return true;
    }
    return false;
}


// =========================================================================
// [FIX-559] Isolated Per-Thread TPIDR_EL0 Virtualization for main.elf
// Prevents game TLS writes (0x10..0x828+) from corrupting Android/Scudo TSD
// =========================================================================
#include <atomic>
#include <mutex>

struct Ac2TlsSlot {
    std::atomic<uint64_t> real_tp;
    uint64_t fake_tp;
};
static Ac2TlsSlot g_ac2_tls_table[1024];
static std::mutex g_ac2_tls_alloc_mtx;
static uint64_t g_ac2_tls_resolver_addr = 0;

static uint64_t ac2_tls_alloc_for_thread(uint64_t real_tp) {
    std::lock_guard<std::mutex> lk(g_ac2_tls_alloc_mtx);
    uint32_t idx = (uint32_t)(((real_tp >> 12) ^ (real_tp >> 4)) & 0x3ffU);
    for (uint32_t step = 0; step < 1024; ++step) {
        uint32_t pos = (idx + step) & 0x3ffU;
        uint64_t cur = g_ac2_tls_table[pos].real_tp.load(std::memory_order_relaxed);
        if (cur == real_tp) {
            return g_ac2_tls_table[pos].fake_tp;
        }
        if (cur == 0) {
            void* mem = mmap(nullptr, 0x4000, PROT_READ | PROT_WRITE,
                             MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            if (mem == MAP_FAILED) {
                LOGE("[TLS-ISO] mmap failed for real_tp=0x%lx", (unsigned long)real_tp);
                return real_tp;
            }
            g_ac2_tls_table[pos].fake_tp = (uint64_t)mem;
            std::atomic_thread_fence(std::memory_order_release);
            g_ac2_tls_table[pos].real_tp.store(real_tp, std::memory_order_release);
            static std::atomic<int> s_cnt{0};
            int n = ++s_cnt;
            if (n <= 32) {
                LOGI("[TLS-ISO] Isolated TLS #%d mapped: real_tp=0x%lx -> fake_tp=%p (16KB)",
                     n, (unsigned long)real_tp, mem);
            }
            return (uint64_t)mem;
        }
    }
    LOGE("[TLS-ISO] g_ac2_tls_table full!");
    return real_tp;
}

static uint64_t install_isolated_tls_patch(const LoadedImage& img) {
    uint8_t* arena = nullptr;
    size_t arena_sz = 0x40000; // 256 KB
    for (uint64_t hint = g_main_base + 0x4000000ULL; hint < g_main_base + 0x7000000ULL; hint += 0x100000ULL) {
        void* m = mmap((void*)hint, arena_sz, PROT_READ | PROT_WRITE | PROT_EXEC,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        if (m != MAP_FAILED) { arena = (uint8_t*)m; break; }
    }
    if (!arena) {
        for (uint64_t hint = 0x3fc00000ULL; hint >= 0x39000000ULL; hint -= 0x100000ULL) {
            void* m = mmap((void*)hint, arena_sz, PROT_READ | PROT_WRITE | PROT_EXEC,
                           MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
            if (m != MAP_FAILED) { arena = (uint8_t*)m; break; }
        }
    }
    if (!arena) {
        LOGE("[TLS-ISO] Failed to mmap stub arena within +-128MB!");
        return 0;
    }

    static const uint32_t kResolverInsns[78] = {
        0xa9bd0be1, 0xa90113e3, 0xd53b4201, 0xa90207e5, 0xd53bd041, 0x580008a2, 0xd34cfc23, 0xca411063,
        0x92402463, 0x8b031045, 0xc8dffca0, 0xeb01001f, 0x540000a0, 0xb4000140, 0x91000463, 0x92402463,
        0x17fffff9, 0xf94004a0, 0xa94207e5, 0xd51b4201, 0xa94113e3, 0xa8c30be1, 0xd65f03c0, 0xa9b91fe6,
        0xa90127e8, 0xa9022fea, 0xa90337ec, 0xa9043fee, 0xa90547f0, 0xa9067bf2, 0xadb007e0, 0xad010fe2,
        0xad0217e4, 0xad031fe6, 0xad0427e8, 0xad052fea, 0xad0637ec, 0xad073fee, 0xad0847f0, 0xad094ff2,
        0xad0a57f4, 0xad0b5ff6, 0xad0c67f8, 0xad0d6ffa, 0xad0e77fc, 0xad0f7ffe, 0xaa0103e0, 0x580003b0,
        0xd63f0200, 0xad410fe2, 0xad4217e4, 0xad431fe6, 0xad4427e8, 0xad452fea, 0xad4637ec, 0xad473fee,
        0xad4847f0, 0xad494ff2, 0xad4a57f4, 0xad4b5ff6, 0xad4c67f8, 0xad4d6ffa, 0xad4e77fc, 0xad4f7ffe,
        0xacd007e0, 0xa94127e8, 0xa9422fea, 0xa94337ec, 0xa9443fee, 0xa94547f0, 0xa9467bf2, 0xa8c71fe6,
        0x17ffffca, 0xd503201f, 0x00000000, 0x00000000, 0x00000000, 0x00000000
    };
    memcpy(arena, kResolverInsns, sizeof(kResolverInsns));
    uint64_t tbl_addr = (uint64_t)&g_ac2_tls_table[0];
    uint64_t slow_addr = (uint64_t)&ac2_tls_alloc_for_thread;
    memcpy(arena + 0x128, &tbl_addr, 8);
    memcpy(arena + 0x130, &slow_addr, 8);
    uint64_t resolver_va = (uint64_t)arena;

    uint8_t* slot_cur = arena + 0x140;
    uint8_t* arena_end = arena + arena_sz;
    size_t patched = 0;

    for (const auto& seg : img.segments) {
        if (!(seg.flags & 0x1)) continue; // PF_X only
        uint64_t seg_start = img.load_base + seg.vaddr;
        uint64_t page_start = seg_start & ~0xFFFULL;
        uint64_t page_len = ((seg_start + seg.filesz + 0xFFFULL) & ~0xFFFULL) - page_start;
        mprotect((void*)page_start, page_len, PROT_READ | PROT_WRITE | PROT_EXEC);

        uint32_t* code = (uint32_t*)seg_start;
        size_t n_words = seg.filesz / 4;
        for (size_t i = 0; i < n_words; ++i) {
            uint32_t w = code[i];
            if ((w & 0xffffffe0U) != 0xd53bd040U) continue;
            uint32_t rt = w & 0x1fU;
            if (rt == 31) continue;
            uint64_t site_va = seg_start + i * 4;
            if (site_va >= img.load_base + 0x1f3a000ULL) continue;
            if (slot_cur + 20 > arena_end) {
                LOGE("[TLS-ISO] Arena exhausted after %zu sites!", patched);
                break;
            }
            int64_t d_res = (int64_t)resolver_va - (int64_t)(uint64_t)(slot_cur + 4);
            int64_t d_ret = (int64_t)(site_va + 4) - (int64_t)(uint64_t)(slot_cur + 16);
            int64_t d_in  = (int64_t)(uint64_t)slot_cur - (int64_t)site_va;
            if (llabs(d_res) >= (128LL << 20) || llabs(d_ret) >= (128LL << 20) || llabs(d_in) >= (128LL << 20)) {
                LOGE("[TLS-ISO] Branch out of +-128MB range at 0x%lx!", (unsigned long)site_va);
                continue;
            }
            uint32_t* st = (uint32_t*)slot_cur;
            st[0] = 0xa9bf7be0U; // stp x0, x30, [sp, #-16]!
            st[1] = 0x94000000U | ((uint32_t)(d_res >> 2) & 0x03ffffffU); // bl resolver
            if (rt == 0) {
                st[2] = 0xf94007feU; // ldr x30, [sp, #8]
                st[3] = 0x910043ffU; // add sp, sp, #16
            } else {
                st[2] = 0xaa0003e0U | rt; // mov X<rt>, x0
                st[3] = 0xa8c17be0U;      // ldp x0, x30, [sp], #16
            }
            st[4] = 0x14000000U | ((uint32_t)(d_ret >> 2) & 0x03ffffffU); // b site+4

            code[i] = 0x14000000U | ((uint32_t)(d_in >> 2) & 0x03ffffffU); // b slot_cur
            slot_cur += 20;
            patched++;
        }
        __builtin___clear_cache((char*)seg_start, (char*)(seg_start + seg.filesz));
    }
    __builtin___clear_cache((char*)arena, (char*)slot_cur);
    LOGI("[FIX-559] Isolated TPIDR_EL0 installed: %zu sites patched, arena=%p..%p",
         patched, arena, slot_cur);
    return resolver_va;
}

static void* resolve_symbol(const char* name, uint32_t) {
    if (name && strstr(name, "nvnBootstrapLoader")) {
        return (void*)&nvn_BootstrapLoader;
    }
    if ((name && (strncmp(name, "_ZNSt3__112basic_stringI", 24) == 0 ||
                  strncmp(name, "_ZNKSt3__112basic_stringI", 25) == 0)) ||
        strstr(name, "InitializeGraphics") || strstr(name, "SetGraphicsAllocator") ||
        strstr(name, "GetTlsValue") || strstr(name, "SetTlsValue") ||
        strstr(name, "AllocateTlsSlot") || strstr(name, "FreeTlsSlot") ||
        strcmp(name, "malloc") == 0 || strcmp(name, "calloc") == 0 ||
        strcmp(name, "realloc") == 0 || strcmp(name, "free") == 0 ||
        strcmp(name, "memalign") == 0 || strcmp(name, "posix_memalign") == 0 ||
        strcmp(name, "valloc") == 0) {
        void* t = hle::resolve(name);
        if (t) { g_hle_hits++; return t; }
    }

    load_kernel_prefixes();

    if (strncmp(name, "_ZN2nn2os12SdkMutexType10InitializeEv", 40) == 0 ||
        strncmp(name, "_ZN2nn2os21SdkRecursiveMutexType10InitializeEv", 47) == 0 ||
        strncmp(name, "_ZN2nn2os6detail38InternalConditionVariableImplByHorizon10InitializeEv", 68) == 0) {
        if (g_sdk_for_resolve) {
            void* s = lookup_in_image(*g_sdk_for_resolve, g_sdk_symbol_max, name);
            if (s) { g_dlsym_hits++; return s; }
        }
    }

    if (strncmp(name, "_ZN2nn", 6) == 0 && is_kernel_module(name)) {
        void* t = hle::resolve(name);
        if (t) { g_hle_hits++; return t; }
    }

    void* h = dlsym(RTLD_DEFAULT, name);
    if (h) { g_dlsym_hits++; return h; }

    if (g_sdk_for_resolve) {
        void* s = lookup_in_image(*g_sdk_for_resolve, g_sdk_symbol_max, name);
        if (s) { g_dlsym_hits++; return s; }
    }

    void* t = hle::resolve(name);
    if (t) { g_hle_hits++; return t; }

    g_unresolved++;
    return nullptr;
}

static uint64_t find_symbol_in_dynsym(const LoadedImage& img, const char* want) {
    uint64_t base = img.load_base;
    uint64_t max_sym = 0;
    uint64_t n_rela = img.dyn_relasz / sizeof(Elf64_Rela);
    auto rela = reinterpret_cast<Elf64_Rela*>(img.dyn_rela);
    for (uint64_t i = 0; i < n_rela; ++i) {
        uint32_t s = ELF64_R_SYM(rela[i].r_info);
        if (s > max_sym) max_sym = s;
    }
    uint64_t n_plt = img.dyn_pltrelsz / sizeof(Elf64_Rela);
    auto plt = reinterpret_cast<Elf64_Rela*>(img.dyn_jmprel);
    for (uint64_t i = 0; i < n_plt; ++i) {
        uint32_t s = ELF64_R_SYM(plt[i].r_info);
        if (s > max_sym) max_sym = s;
    }
    if (max_sym < 1024) max_sym = 1024;
    LOGI("  scanning dynsym[0..%lu]...", (unsigned long)max_sym);
    for (uint64_t i = 1; i <= max_sym; ++i) {
        const Elf64_Sym* s = img.dyn_sym(i);
        const char* name = img.dyn_str(s->st_name);
        if (name && strcmp(name, want) == 0) {
            uint64_t vaddr = s->st_value;
            uint64_t addr  = base + vaddr;
            LOGI("  found %s: idx=%lu st_value=0x%lx -> 0x%lx (bind=%u, type=%u, ndx=%u)",
                 want, (unsigned long)i,
                 (unsigned long)vaddr, (unsigned long)addr,
                 (unsigned)(s->st_info >> 4), (unsigned)(s->st_info & 0xF),
                 s->st_shndx);
            return addr;
        }
    }
    return 0;
}

static void crash_handler(int sig, siginfo_t* info, void* ctx) {
    ucontext_t* uc = (ucontext_t*)ctx;
    uint64_t pc = uc->uc_mcontext.pc;
    uint64_t fault = (uint64_t)info->si_addr;
    LOGE("[FATAL CRASH] Signal %d at fault_addr=0x%lx, pc=0x%lx", sig, fault, pc);
    uint64_t lr = uc->uc_mcontext.regs[30];
    if (pc >= g_main_base && pc < g_main_end) {
        LOGE("  [TRACE] PC in main.elf + 0x%lx", (unsigned long)(pc - g_main_base));
    } else if (pc >= g_sdk_base && pc < g_sdk_end) {
        LOGE("  [TRACE] PC in sdk.elf + 0x%lx", (unsigned long)(pc - g_sdk_base));
    }
    if (lr >= g_main_base && lr < g_main_end) {
        LOGE("  [TRACE] LR in main.elf + 0x%lx", (unsigned long)(lr - g_main_base));
    } else if (lr >= g_sdk_base && lr < g_sdk_end) {
        LOGE("  [TRACE] LR in sdk.elf + 0x%lx", (unsigned long)(lr - g_sdk_base));
    }
    uint64_t* fp = (uint64_t*)uc->uc_mcontext.regs[29];
    for (int f_i = 0; f_i < 8 && fp && ((uintptr_t)fp > 0x10000ULL); ++f_i) {
        uint64_t ret_addr = fp[1];
        if (ret_addr >= g_main_base && ret_addr < g_main_end) {
            LOGE("  [STACK #%d] ret=0x%lx (main.elf + 0x%lx)", f_i, (unsigned long)ret_addr, (unsigned long)(ret_addr - g_main_base));
        } else if (ret_addr >= g_sdk_base && ret_addr < g_sdk_end) {
            LOGE("  [STACK #%d] ret=0x%lx (sdk.elf + 0x%lx)", f_i, (unsigned long)ret_addr, (unsigned long)(ret_addr - g_sdk_base));
        } else {
            Dl_info f_info;
            if (dladdr((void*)ret_addr, &f_info) && f_info.dli_fname) {
                LOGE("  [STACK #%d] ret=0x%lx (%s + 0x%lx)", f_i, (unsigned long)ret_addr, f_info.dli_fname, (uintptr_t)ret_addr - (uintptr_t)f_info.dli_fbase);
            } else {
                LOGE("  [STACK #%d] ret=0x%lx", f_i, (unsigned long)ret_addr);
            }
        }
        fp = (uint64_t*)fp[0];
    }
    Dl_info pc_info, lr_info;
    if (dladdr((void*)pc, &pc_info) && pc_info.dli_fname) {
        LOGE("  [TRACE] PC in %s (%s + 0x%lx)", pc_info.dli_fname,
                pc_info.dli_sname ? pc_info.dli_sname : "<unknown>",
                pc_info.dli_saddr ? (uintptr_t)pc - (uintptr_t)pc_info.dli_saddr : 0);
    }
    if (dladdr((void*)lr, &lr_info) && lr_info.dli_fname) {
        LOGE("  [TRACE] LR in %s (%s + 0x%lx)", lr_info.dli_fname,
                lr_info.dli_sname ? lr_info.dli_sname : "<unknown>",
                lr_info.dli_saddr ? (uintptr_t)lr - (uintptr_t)lr_info.dli_saddr : 0);
    }
    for (int i = 0; i < 30; i += 2) {
        fprintf(stderr, "  x%02d=0x%016llx  x%02d=0x%016llx\n",
                i, (unsigned long long)uc->uc_mcontext.regs[i],
                i+1, (unsigned long long)uc->uc_mcontext.regs[i+1]);
    }
    fprintf(stderr, "  x30(LR)=0x%016llx  sp=0x%016llx\n",
            (unsigned long long)uc->uc_mcontext.regs[30],
            (unsigned long long)uc->uc_mcontext.sp);
    fflush(stderr);
    _exit(139);
}

// [PROBE] Global callback for VI Display Gate
extern "C" void vi_probe_callback(uint64_t w23_val, void* x25_ptr) {
    LOGI("[VI-GATE-PROBE] >>> REACHED DISPLAY SETUP at 0x40cd1350! w23=%lu, x25=%p <<<",
         (unsigned long)w23_val, x25_ptr);
}



// [PROBES] Startup Pipeline Diagnostic Probes
extern "C" void probe_subsystems_done(void* x21) {
    LOGI("[STARTUP-PROBE] (1) Subsystems built! x21=%p", x21);
}
extern "C" void probe_display_call(void* x8, void* x20) {
    LOGI("[STARTUP-PROBE] (2) Calling Display Init blr x8=%p, cfg_x20=%p", x8, x20);
}
extern "C" void probe_display_returned(uint64_t w8_val) {
    LOGI("[STARTUP-PROBE] (3) Display Init Returned! flag_w8=%lu", (unsigned long)w8_val);
}


static inline size_t get_tegra_gob_offset(int x, int y, int width, int bpp, int block_height) {
    size_t gobs_in_width = (width * bpp + 63) / 64;
    size_t block_h_lines = 8 * block_height;
    size_t block_size = 512 * block_height;
    size_t block_y = y / block_h_lines;
    size_t block_x = (x * bpp) / 64;
    size_t gob_y_in_block = (y % block_h_lines) / 8;
    size_t gob_addr = block_y * (block_size * gobs_in_width) + block_x * block_size + gob_y_in_block * 512;
    size_t x_bytes = x * bpp;
    size_t in_gob = ((x_bytes % 64) / 32) * 256 + ((y % 8) / 2) * 64 + ((x_bytes % 32) / 16) * 32 + (y % 2) * 16 + (x_bytes % 16);
    return gob_addr + in_gob;
}

static void save_direct_frame(const char* filename, void* pixel_data, int width, int height) {
    if (!pixel_data) return;
    FILE* f = fopen(filename, "wb");
    if (!f) return;
    uint32_t row_size = ((width * 3 + 3) & ~3);
    uint32_t image_size = row_size * height;
    uint32_t file_size = 54 + image_size;
    uint8_t header[54] = {
        0x42, 0x4D,
        (uint8_t)(file_size), (uint8_t)(file_size >> 8), (uint8_t)(file_size >> 16), (uint8_t)(file_size >> 24),
        0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0,
        (uint8_t)(width), (uint8_t)(width >> 8), (uint8_t)(width >> 16), (uint8_t)(width >> 24),
        (uint8_t)(height), (uint8_t)(height >> 8), (uint8_t)(height >> 16), (uint8_t)(height >> 24),
        1, 0, 24, 0, 0, 0, 0, 0,
        (uint8_t)(image_size), (uint8_t)(image_size >> 8), (uint8_t)(image_size >> 16), (uint8_t)(image_size >> 24),
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    fwrite(header, 1, 54, f);
    uint8_t* row = (uint8_t*)malloc(row_size);
    uint8_t* src_raw = (uint8_t*)pixel_data;

    // فك التجانب الرياضي (Block-Linear Deswizzle) مباشرة أثناء حفظ الصفوف
    for (int y = height - 1; y >= 0; y--) {
        for (int x = 0; x < width; x++) {
            // استخدام Block Height = 8 للحصول على أبعاد هندسية مستقيمة 100%
            size_t off = get_tegra_gob_offset(x, y, width, 4, 8);
            uint32_t c = *(uint32_t*)(src_raw + off);
            // تصحيح BGR المعياري: إرجاع الأزرق والأحمر لأماكنهما الصحيحة
            row[x * 3 + 0] = (uint8_t)(c >> 16); // Blue
            row[x * 3 + 1] = (uint8_t)(c >> 8);  // Green
            row[x * 3 + 2] = (uint8_t)(c);        // Red
        }
        fwrite(row, 1, row_size, f);
    }
    free(row);
    fclose(f);
    LOGI("[FRAME-CAPTURE] >>> Native Deswizzled Frame Saved to %s! (%dx%d) <<<", filename, width, height);
}

void* s_active_nvn_pool_addr = nullptr;


static void save_linear_rgba_bmp(const char* filename, void* pixel_data, int width, int height) {
    if (!pixel_data) return;
    FILE* f = fopen(filename, "wb");
    if (!f) return;
    uint32_t row_size = ((width * 3 + 3) & ~3);
    uint32_t image_size = row_size * height;
    uint32_t file_size = 54 + image_size;
    uint8_t header[54] = {
        0x42, 0x4D,
        (uint8_t)(file_size), (uint8_t)(file_size >> 8), (uint8_t)(file_size >> 16), (uint8_t)(file_size >> 24),
        0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0,
        (uint8_t)(width), (uint8_t)(width >> 8), (uint8_t)(width >> 16), (uint8_t)(width >> 24),
        (uint8_t)(height), (uint8_t)(height >> 8), (uint8_t)(height >> 16), (uint8_t)(height >> 24),
        1, 0, 24, 0, 0, 0, 0, 0,
        (uint8_t)(image_size), (uint8_t)(image_size >> 8), (uint8_t)(image_size >> 16), (uint8_t)(image_size >> 24),
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    fwrite(header, 1, 54, f);
    uint8_t* row = (uint8_t*)malloc(row_size);
    uint8_t* src = (uint8_t*)pixel_data;
    // BMP is bottom-up format
    for (int y = height - 1; y >= 0; y--) {
        for (int x = 0; x < width; x++) {
            uint8_t* px = src + (y * width + x) * 4;
            row[x * 3 + 0] = px[0]; // B
            row[x * 3 + 1] = px[1]; // G
            row[x * 3 + 2] = px[2]; // R
        }
        fwrite(row, 1, row_size, f);
    }
    free(row);
    fclose(f);
    LOGI("[FRAME-CAPTURE] >>> Saved Pure Linear Bink Video BMP Frame to %s! <<<", filename);
}


static void save_bink_yuv_bmp(const char* filename, uint8_t* y_plane, uint8_t* cr_plane, uint8_t* cb_plane, int width, int height) {
    if (!y_plane) return;
    FILE* f = fopen(filename, "wb");
    if (!f) return;
    uint32_t row_size = ((width * 3 + 3) & ~3);
    uint32_t image_size = row_size * height;
    uint32_t file_size = 54 + image_size;
    uint8_t header[54] = {
        0x42, 0x4D,
        (uint8_t)(file_size), (uint8_t)(file_size >> 8), (uint8_t)(file_size >> 16), (uint8_t)(file_size >> 24),
        0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0,
        (uint8_t)(width), (uint8_t)(width >> 8), (uint8_t)(width >> 16), (uint8_t)(width >> 24),
        (uint8_t)(height), (uint8_t)(height >> 8), (uint8_t)(height >> 16), (uint8_t)(height >> 24),
        1, 0, 24, 0, 0, 0, 0, 0,
        (uint8_t)(image_size), (uint8_t)(image_size >> 8), (uint8_t)(image_size >> 16), (uint8_t)(image_size >> 24),
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    fwrite(header, 1, 54, f);
    uint8_t* row = (uint8_t*)malloc(row_size);
    for (int y = height - 1; y >= 0; y--) {
        for (int x = 0; x < width; x++) {
            int Y = (int)y_plane[y * width + x];
            int R = Y, G = Y, B = Y;
            if (cr_plane && cb_plane) {
                int U = (int)cb_plane[(y / 2) * (width / 2) + (x / 2)] - 128;
                int V = (int)cr_plane[(y / 2) * (width / 2) + (x / 2)] - 128;
                R = Y + (1402 * V) / 1000;
                G = Y - (344 * U + 714 * V) / 1000;
                B = Y + (1772 * U) / 1000;
                if (R < 0) R = 0; if (R > 255) R = 255;
                if (G < 0) G = 0; if (G > 255) G = 255;
                if (B < 0) B = 0; if (B > 255) B = 255;
            }
            row[x * 3 + 0] = (uint8_t)B;
            row[x * 3 + 1] = (uint8_t)G;
            row[x * 3 + 2] = (uint8_t)R;
        }
        fwrite(row, 1, row_size, f);
    }
    free(row);
    fclose(f);
    LOGI("[DIRECT-BINK] >>> *** SAVED FULL-COLOR YUV BMP TO %s! *** <<<", filename);
}


extern "C" void* g_real_bink_frame_buffer;
extern "C" size_t g_real_bink_frame_size;

// ====================================================================
// [RUN 524] Authentic Bink 0x280000 Buffer Capture
// ====================================================================
extern "C" void update_x11_frame(const uint8_t* luma);
extern void* g_real_bink_frame_buffer;
extern size_t g_real_bink_frame_size;
extern void* s_active_nvn_pool_addr;

static void dump_probe_bmp(const uint8_t* data, int width, int height, const char* path) {
    FILE* fb = fopen(path, "wb");
    if (!fb) return;
    uint32_t fsize = 54 + width * height * 3;
    uint8_t h[54] = {'B','M'};
    *(uint32_t*)&h[2] = fsize;
    *(uint32_t*)&h[10] = 54;
    *(uint32_t*)&h[14] = 40;
    *(int32_t*)&h[18] = width;
    *(int32_t*)&h[22] = -height;
    *(uint16_t*)&h[26] = 1;
    *(uint16_t*)&h[28] = 24;
    fwrite(h, 1, 54, fb);
    for (int p = 0; p < width * height; p++) {
        uint8_t val = data[p];
        fwrite(&val, 1, 1, fb);
        fwrite(&val, 1, 1, fb);
        fwrite(&val, 1, 1, fb);
    }
    fclose(fb);
    LOGI("[HONEYPOT] >>> *** CLEAN FRAME CAPTURED & SAVED TO %s! *** <<<", path);
}

static void log_540_loop_exit(void* x19, uint32_t idx, uint32_t total, uint32_t rem) {
    static uint32_t s_hits = 0;
    s_hits++;
    if (s_hits <= 10 || s_hits % 1000 == 0) {
        LOGI("[FIX-540 #%u] Breaking out-of-bounds chunk loop! x19=%p idx=%u total=%u rem_w20=0x%x",
             s_hits, x19, idx, total, rem);
    }
}

extern "C" void hle_dump_blocked_threads();
static void* g_real_stream_ptr = nullptr;
static pthread_t g_nnmain_tid = 0;
static volatile sig_atomic_t g_sigusr2_done = 0;
static volatile uintptr_t g_main_pc = 0;
static volatile uintptr_t g_main_lr = 0;
static volatile uintptr_t g_main_bt[6] = {0};

static void sigusr2_main_sampler(int, siginfo_t*, void* uctx) {
    if (uctx) {
        ucontext_t* uc = (ucontext_t*)uctx;
        g_main_pc = (uintptr_t)uc->uc_mcontext.pc;
        g_main_lr = (uintptr_t)uc->uc_mcontext.regs[30];
        uintptr_t fp = (uintptr_t)uc->uc_mcontext.regs[29];
        for (int i = 0; i < 6; i++) {
            if (fp < 0x10000000ULL || fp > 0x7fffffffffffULL || (fp & 7)) {
                g_main_bt[i] = 0;
                break;
            }
            uintptr_t* fptr = (uintptr_t*)fp;
            g_main_bt[i] = fptr[1];
            fp = fptr[0];
        }
    }
    g_sigusr2_done = 1;
}

static void probe_bad_job_547(void* job, uintptr_t fp) {
    static uint32_t s_cnt = 0;
    s_cnt++;
    uintptr_t base = 0;
    uint32_t j_id = 0, sz = 0;
    if ((uintptr_t)job >= 0x10000000ULL && (uintptr_t)job <= 0x7fffffffffffULL) {
        base = *(uintptr_t*)((uint8_t*)job + 0x00);
        j_id = *(uint32_t*)((uint8_t*)job + 0x08);
        sz   = *(uint32_t*)((uint8_t*)job + 0x0c);
    }
    if (s_cnt <= 8 || sz == 0x404 || base == 0x209000ULL || base == 0xffffffffffffffffULL || sz == 0) {
        uintptr_t cur_fp = fp;
        uintptr_t bt[5] = {0};
        for (int i = 0; i < 5; i++) {
            if (cur_fp < 0x10000000ULL || cur_fp > 0x7fffffffffffULL || (cur_fp & 7)) break;
            uintptr_t* fptr = (uintptr_t*)cur_fp;
            uintptr_t ra = fptr[1];
            bt[i] = (ra >= g_main_base && ra < g_main_end) ? (ra - g_main_base) : ra;
            cur_fp = fptr[0];
        }
        LOGI("[JOB-547 #%u] job=%p base=0x%lx id=0x%x sz=0x%x | bt: 0x%lx <- 0x%lx <- 0x%lx <- 0x%lx <- 0x%lx",
             s_cnt, job, (unsigned long)base, j_id, sz,
             (unsigned long)bt[0], (unsigned long)bt[1], (unsigned long)bt[2],
             (unsigned long)bt[3], (unsigned long)bt[4]);
    }
}

static void clamp_a13214_fn(uint32_t bad_w1) {
    static uint32_t s_cnt = 0;
    s_cnt++;
    if (s_cnt <= 15 || s_cnt % 1000 == 0) {
        LOGI("[CLAMP-546 #%u] Clamped corrupt Skip size w1=0x%x -> 0 at 0x40a13214!", s_cnt, bad_w1);
    }
}

static void probe_a13208_fn(void* obj, uint32_t* p_val, uintptr_t fn, uint32_t phase) {
    static uint32_t s_cnt = 0;
    s_cnt++;
    uint32_t v = p_val ? *p_val : 0xdeadbeef;
    if (s_cnt <= 12 || v > 0x1000000U) {
        uintptr_t rel_fn = (fn >= g_main_base && fn < g_main_end) ? (fn - g_main_base) : fn;
        LOGI("[PROBE-A13 #%u phase=%u] obj=%p fn=main.elf+0x%lx val=0x%x",
             s_cnt, phase, obj, (unsigned long)rel_fn, v);
    }
}

static void*    g_io_mgr_ptr = nullptr;
static uint32_t g_ea0c_calls = 0;
static uint32_t g_ed18_calls = 0;
static uint32_t g_ed18_ok    = 0;
static uint32_t g_ed18_fail  = 0;
static uint64_t g_last_ea0c_off = 0;
static uint32_t g_last_ea0c_sz  = 0;
static uint64_t g_last_5884_off = 0;
static uint32_t g_last_5884_sz  = 0;
static uint32_t g_last_ed18_ret = 0;
static uint32_t g_ea0c_qd8_snap = 0;

static void probe_9e5884_fn(void* mgr, uint64_t off, uint32_t sz) {
    if (mgr) g_io_mgr_ptr = mgr;
    g_last_5884_off = off;
    g_last_5884_sz  = sz;
}

static void probe_a7ea0c_fn(void* st, void* slot, uint64_t off, uint32_t sz) {
    (void)slot;
    g_ea0c_calls++;
    g_last_ea0c_off = off;
    g_last_ea0c_sz  = sz;
    if ((uintptr_t)st >= 0x10000000ULL && (uintptr_t)st <= 0x7fffffffffffULL) {
        g_ea0c_qd8_snap = *(uint32_t*)((uint8_t*)st + 0xd8);
    }
}

static void probe_a7ed18_fn(uint32_t ret_w0, void* st) {
    g_ed18_calls++;
    g_last_ed18_ret = ret_w0;
    if (ret_w0) g_ed18_ok++;
    else {
        g_ed18_fail++;
        if (g_ed18_fail <= 5) {
            uint32_t qd8 = ((uintptr_t)st >= 0x10000000ULL) ? *(uint32_t*)((uint8_t*)st + 0xd8) : 0xdeadbeef;
            LOGI("[ED18-FAIL #%u] 0x9e5884 returned 0! q_d8=0x%x off=0x%lx sz=0x%x",
                 g_ed18_fail, qd8, (unsigned long)g_last_5884_off, g_last_5884_sz);
        }
    }
}

struct LastA82DccInfo {
    uint32_t count;
    uint32_t idx, w1, w2, w3, w4;
    uintptr_t j_base, rel_lr;
    uint32_t j_sz;
    uintptr_t bt[4];
};
static LastA82DccInfo g_last_dcc = {};

static void probe_a82dcc_fn(void* mgr, uint32_t w1_id, uint32_t w2_id, uint32_t w3_off, uint32_t w4_sz, void* x5_dst, uintptr_t lr, uintptr_t fp) {
    static uint32_t s_404_cnt = 0;
    if ((uintptr_t)mgr < 0x10000000ULL || (uintptr_t)mgr > 0x7fffffffffffULL) return;
    uint32_t idx = *(uint32_t*)((uint8_t*)mgr + 0x480);
    if (idx > 16) return;
    uint8_t* st = (uint8_t*)mgr + (size_t)idx * 0x1b8 + 0x110;
    void* cur_job = *(void**)(st + 0x180);
    uintptr_t j_base = 0xdeadbeefULL;
    uint32_t  j_sz   = 0xdeadbeefU;
    if ((uintptr_t)cur_job >= 0x10000000ULL && (uintptr_t)cur_job <= 0x7fffffffffffULL) {
        j_base = *(uintptr_t*)((uint8_t*)cur_job + 0x00);
        j_sz   = *(uint32_t*)((uint8_t*)cur_job + 0x0c);
    }
    {
        uintptr_t rel = (lr >= 0x40000000ULL && lr < 0x44000000ULL) ? (lr - g_main_base) : lr;
        uintptr_t cur_fp = fp;
        uintptr_t bt[4] = {0};
        for (int i = 0; i < 4; i++) {
            if (cur_fp < 0x10000000ULL || cur_fp > 0x7fffffffffffULL || (cur_fp & 7)) break;
            uintptr_t* fptr = (uintptr_t*)cur_fp;
            uintptr_t ra = fptr[1];
            bt[i] = (ra >= g_main_base && ra < g_main_end) ? (ra - g_main_base) : ra;
            cur_fp = fptr[0];
        }
        g_last_dcc.count++;
        g_last_dcc.idx = idx; g_last_dcc.w1 = w1_id; g_last_dcc.w2 = w2_id;
        g_last_dcc.w3 = w3_off; g_last_dcc.w4 = w4_sz;
        g_last_dcc.j_base = j_base; g_last_dcc.j_sz = j_sz; g_last_dcc.rel_lr = rel;
        for (int i = 0; i < 4; i++) g_last_dcc.bt[i] = bt[i];
    }
    if (j_sz == 0x404 || j_base == 0x209000ULL || j_base == 0xffffffffffffffffULL || j_sz == 0 || idx != 0) {
        s_404_cnt++;
        if (s_404_cnt <= 40) {
            uint32_t cursor = *(uint32_t*)(st + 0x190);
            uint32_t avail  = *(uint32_t*)(st + 0x1a8);
            uint8_t* chnk_p = *(uint8_t**)(st + 0x1a0);
            uint64_t peek8 = 0;
            if ((uintptr_t)chnk_p >= 0x10000000ULL && (uintptr_t)chnk_p <= 0x7fffffffffffULL && avail > 0) {
                memcpy(&peek8, chnk_p, 8);
            }
            uintptr_t rel = (lr >= 0x40000000ULL && lr < 0x44000000ULL) ? (lr - g_main_base) : lr;
            uintptr_t cur_fp = fp;
            uintptr_t bt[5] = {0};
            for (int i = 0; i < 5; i++) {
                if (cur_fp < 0x10000000ULL || cur_fp > 0x7fffffffffffULL || (cur_fp & 7)) break;
                uintptr_t* fptr = (uintptr_t*)cur_fp;
                uintptr_t ra = fptr[1];
                bt[i] = (ra >= g_main_base && ra < g_main_end) ? (ra - g_main_base) : ra;
                cur_fp = fptr[0];
            }
            LOGI("[READ-404 #%u] lr=0x%lx id1=0x%x id2=0x%x off_w3=0x%x req_w4=0x%x dst=%p cursor=0x%x avail=0x%x peek=0x%016lx | bt: 0x%lx <- 0x%lx <- 0x%lx <- 0x%lx",
                 s_404_cnt, (unsigned long)rel, w1_id, w2_id, w3_off, w4_sz, x5_dst, cursor, avail, (unsigned long)peek8,
                 (unsigned long)bt[0], (unsigned long)bt[1], (unsigned long)bt[2], (unsigned long)bt[3]);
        }
    }
}

static void probe_a7fbfc_fn(void* stream, uint32_t sz, uintptr_t lr, uintptr_t fp) {
    if (stream) g_real_stream_ptr = stream;
    static uint64_t s_cnt = 0;
    s_cnt++;
    if (s_cnt == 1000 || s_cnt == 100000) {
        uintptr_t cur_fp = fp;
        uintptr_t bt[6] = {0};
        for (int i = 0; i < 6; i++) {
            if (cur_fp < 0x10000000ULL || cur_fp > 0x7fffffffffffULL || (cur_fp & 7)) break;
            uintptr_t* fptr = (uintptr_t*)cur_fp;
            uintptr_t ret_addr = fptr[1];
            bt[i] = (ret_addr >= 0x40000000ULL && ret_addr < 0x44000000ULL) ? (ret_addr - g_main_base) : ret_addr;
            cur_fp = fptr[0];
        }
        LOGI("[LOOP-BT #%llu] 0x%lx <- 0x%lx <- 0x%lx <- 0x%lx <- 0x%lx <- 0x%lx",
             (unsigned long long)s_cnt,
             (unsigned long)bt[0], (unsigned long)bt[1], (unsigned long)bt[2],
             (unsigned long)bt[3], (unsigned long)bt[4], (unsigned long)bt[5]);
    }
    bool is_404 = false;
    if ((uintptr_t)stream >= 0x10000000ULL && (uintptr_t)stream <= 0x7fffffffffffULL) {
        void* cj = *(void**)((uint8_t*)stream + 0x180);
        if ((uintptr_t)cj >= 0x10000000ULL && (uintptr_t)cj <= 0x7fffffffffffULL) {
            if (*(uint32_t*)((uint8_t*)cj + 0x0c) == 0x404 || *(uintptr_t*)cj == 0x209000ULL) is_404 = true;
        }
    }
    if (s_cnt <= 5 || s_cnt == 500 || (s_cnt % 100000 == 0) || is_404) {
        uintptr_t rel = (lr >= 0x40000000ULL && lr < 0x44000000ULL) ? (lr - g_main_base) : lr;
        uint8_t* st = (uint8_t*)stream;
        if ((uintptr_t)st >= 0x10000000ULL && (uintptr_t)st <= 0x7fffffffffffULL) {
            uint16_t n_chunks = *(uint16_t*)(st + 0x32) & 0x3fff;
            void* cur_req  = *(void**)(st + 0x110);
            void* cur_job  = *(void**)(st + 0x180);
            uint32_t cursor = *(uint32_t*)(st + 0x190);
            void* cur_chnk = *(void**)(st + 0x198);
            uint32_t avail = *(uint32_t*)(st + 0x1a8);
            LOGI("[PROBE-A7FBFC #%llu] caller=main.elf+0x%lx stream=%p sz=0x%x chunks=%u cur_req=%p cur_job=%p cursor=0x%x chnk=%p avail=0x%x",
                 (unsigned long long)s_cnt, (unsigned long)rel, stream, sz, (unsigned)n_chunks,
                 cur_req, cur_job, cursor, cur_chnk, avail);
            if (s_cnt == 100000 && (uintptr_t)cur_job >= 0x10000000ULL && (uintptr_t)cur_job <= 0x7fffffffffffULL) {
                uintptr_t j_ptr = *(uintptr_t*)((uint8_t*)cur_job + 0x00);
                uint32_t  j_sz  = *(uint32_t*)((uint8_t*)cur_job + 0x0c);
                uint32_t  j_msk = *(uint32_t*)((uint8_t*)cur_job + 0x10);
                LOGI("[PROBE-A7FBFC-JOB] base=0x%lx sz=0x%x mask=0x%x target=0x%lx",
                     (unsigned long)j_ptr, j_sz, j_msk, (unsigned long)(j_ptr + cursor));
            }
        }
    }
}

static void capture_bink_logo(void* hbink) {
    if (!hbink) return;
    uintptr_t base = (uintptr_t)hbink;
    LOGI("[HONEYPOT-527] === TARGETING TRACK 0 & NVN GPU MEMORY (Base: %p) ===", hbink);

    bool frame_captured = false;

    // [1] فحص كائن مسار الفيديو track0 عند الإزاحة +0x1b8
    uintptr_t track_array = *(uintptr_t*)(base + 0x1b8);
    if (track_array >= 0x10000000ULL && track_array <= 0x7fffffffffffULL) {
        LOGI("[HONEYPOT-527] Track 0 Object located at %p. Probing inner plane pointers...", (void*)track_array);
        
        // الإزاحات المبرهنة من لغة الآلة داخل كائن المسار (+0x00, +0x10, +0x20, +0x28, +0x30, +0x38)
        uintptr_t track_inner_offsets[] = { 0x00, 0x10, 0x20, 0x28, 0x30, 0x38, 0x40 };
        for (size_t t = 0; t < sizeof(track_inner_offsets)/sizeof(track_inner_offsets[0]); t++) {
            uintptr_t toff = track_inner_offsets[t];
            uintptr_t plane_ptr = *(uintptr_t*)(track_array + toff);
            
            // استبعاد بافر الملف +0x6b0 نهائياً
            uintptr_t file_buf = *(uintptr_t*)(base + 0x6b0);
            if (plane_ptr >= 0x10000000ULL && plane_ptr <= 0x7fffffffffffULL && plane_ptr != file_buf) {
                uint8_t* candidate = (uint8_t*)plane_ptr;
                size_t nz = 0;
                for (size_t k = 0; k < 921600; k++) {
                    if (candidate[k] != 0) nz++;
                }
                double density = (double)nz * 100.0 / 921600.0;
                LOGI("[HONEYPOT-TRACK0] Offset +0x%02zx -> Ptr: %p | Active: %zu / 921600 (%.2f%%)",
                     toff, candidate, nz, density);

                if (nz > 10000 && !frame_captured) {
                    LOGI("[HONEYPOT-527] >>> SUCCESS! Decoded Plane caught from Track0+0x%02zx! <<<", toff);
                    update_x11_frame(candidate);
                    dump_probe_bmp(candidate, 1280, 720, "/sdcard/Download/ubi_logo_decoded.bmp");
                    frame_captured = true;
                    return;
                }
            }
        }
    }

    // [2] فحص مسبح ذاكرة الرسوميات 256MB لكرت الشاشة (s_active_nvn_pool_addr)
    if (!frame_captured && s_active_nvn_pool_addr) {
        LOGI("[HONEYPOT-527] Probing 256MB NVN GPU Pool at %p...", s_active_nvn_pool_addr);
        uint8_t* pool = (uint8_t*)s_active_nvn_pool_addr;
        
        for (size_t off = 0; off < 32 * 1024 * 1024; off += 1280 * 720) {
            uint8_t* candidate = pool + off;
            size_t sample_nz = 0;
            for (size_t k = 0; k < 10000; k++) {
                if (candidate[k] != 0) sample_nz++;
            }
            if (sample_nz > 1500 && sample_nz < 8500) {
                LOGI("[HONEYPOT-527] >>> FOUND ACTIVE GPU TEXTURE at pool+0x%zx! (Sample: %zu/10000) <<<",
                     off, sample_nz);
                update_x11_frame(candidate);
                dump_probe_bmp(candidate, 1280, 720, "/sdcard/Download/ubi_logo_decoded.bmp");
                frame_captured = true;
                return;
            }
        }
    }
}


extern "C" {
int g_saved_argc = 0;
char** g_saved_argv = nullptr;
}

extern "C" int ac2_engine_main(int argc, char** argv) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = crash_handler;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, nullptr);
    sigaction(SIGBUS,  &sa, nullptr);
    sigaction(SIGILL,  &sa, nullptr);
    sigaction(SIGABRT, &sa, nullptr);
    sigaction(SIGFPE,  &sa, nullptr);

    // تفريغ إحصائيات الـ HLE فور انتهاء أمر timeout
    struct sigaction sa_term;
    memset(&sa_term, 0, sizeof(sa_term));
    sa_term.sa_handler = [](int) {
        
    // [NVN-POOL-AUDIT] Scan the entire 256MB unified memory pool for active framebuffers
    if (s_active_nvn_pool_addr) {
        uint8_t* pool = (uint8_t*)s_active_nvn_pool_addr;
        size_t non_zero_bytes = 0;
        size_t first_non_zero = (size_t)-1;
        size_t pool_sz = 256 * 1024 * 1024;
        for (size_t off = 0; off < pool_sz; off += 4096) {
            bool has_data = false;
            uint64_t* p64 = (uint64_t*)(pool + off);
            for (int i = 0; i < 512; i++) {
                if (p64[i] != 0) {
                    has_data = true;
                    if (first_non_zero == (size_t)-1) {
                        first_non_zero = off + i * 8;
                    }
                    break;
                }
            }
            if (has_data) non_zero_bytes += 4096;
        }
        LOGI("[NVN-POOL-AUDIT] 256MB Pool Scan: %zu KB non-zero (~%zu MB). First data at offset 0x%zx (RAM %p)",
             non_zero_bytes / 1024, non_zero_bytes / (1024 * 1024), first_non_zero,
             (void*)(pool + (first_non_zero != (size_t)-1 ? first_non_zero : 0)));

        if (first_non_zero != (size_t)-1) {
            save_direct_frame("/sdcard/Download/frame_001.bmp", pool + first_non_zero, 1280, 720);
        }
    }

    LOGI("[SHUTDOWN] Timeout reached: Dumping Game Loop HLE summary stats...");
        hle::dump_stats();
        _exit(0);
    };
    // SIGTERM handled by Android lifecycle
    // SIGINT handled by Android lifecycle

    g_saved_argc = argc;
    g_saved_argv = argv;

    const char* path = (argc > 1) ? argv[1] : "main.elf";
    const char* tag  = (argc > 2) ? argv[2] : "001";

    LOGI("===========================================");
    LOGI("  AC2 Switch -> Android - Loader + HLE");
    LOGI("  run tag: %s", tag);
    LOGI("===========================================");

    hle::init(ac2_paths::logs_dir(), tag);
    init_visual_display();

    // خيط مراقبة آمن يلتقط الفريمات المتتالية في الرام
    std::thread watchdog([]() {
        for (int sec = 5; sec <= 600; sec += (sec < 60 ? 5 : 10)) {
            std::this_thread::sleep_for(std::chrono::seconds(sec <= 60 ? 5 : 10));
            size_t pool_nz = 0;
            if (s_active_nvn_pool_addr) {
                uint64_t* p64 = (uint64_t*)s_active_nvn_pool_addr;
                for (size_t i = 0; i < (16 * 1024 * 1024) / 8; i += 64) {
                    if (p64[i] != 0) pool_nz++;
                }
            }
            extern void* g_ac2_stream_mutex;
            extern uint64_t g_ac2_trylock_hits;
            extern uint64_t g_ac2_twe_hits;
            extern void hle_get_heap_stats(size_t*, size_t*, size_t*, size_t*);
            size_t lcnt = 0, lbytes = 0, fcnt = 0, fbytes = 0, vk_tex = 0, vk_rt = 0, vk_freed = 0;
            hle_get_heap_stats(&lcnt, &lbytes, &fcnt, &fbytes);
            nvn_vk::get_mem_stats(&vk_tex, &vk_rt, &vk_freed);

            uint8_t flag_b20 = *(volatile uint8_t*)(g_main_base + 0x32c2b20ULL);
            LOGI("[WATCHDOG-534 t=%ds] NVN pool=%p (nz=%zu) | trylock=%llu twe=%llu wsys=%llu wthr=%llu b20=%u | large=%zu(%.1fMB) freed=%zu(%.1fMB) | vk_tex=%zu vk_rt=%zu vk_freed=%zu",
                 sec, s_active_nvn_pool_addr, pool_nz,
                 (unsigned long long)g_ac2_trylock_hits, (unsigned long long)g_ac2_twe_hits,
                 (unsigned long long)ac2_get_wait_sys_hits(),
                 (unsigned long long)ac2_get_wait_thread_hits(),
                 (unsigned)flag_b20,
                 lcnt, (double)lbytes / (1024.0 * 1024.0), fcnt, (double)fbytes / (1024.0 * 1024.0),
                 vk_tex, vk_rt, vk_freed);
            if (sec >= 5) {
                LOGI("[LAST-A82DCC t=%ds] cnt=%u idx=%u lr=0x%lx w1=0x%x w2=0x%x w3=0x%x w4=0x%x j_base=0x%lx j_sz=0x%x bt=0x%lx<-0x%lx<-0x%lx<-0x%lx",
                     sec, g_last_dcc.count, g_last_dcc.idx, (unsigned long)g_last_dcc.rel_lr,
                     g_last_dcc.w1, g_last_dcc.w2, g_last_dcc.w3, g_last_dcc.w4,
                     (unsigned long)g_last_dcc.j_base, g_last_dcc.j_sz,
                     (unsigned long)g_last_dcc.bt[0], (unsigned long)g_last_dcc.bt[1],
                     (unsigned long)g_last_dcc.bt[2], (unsigned long)g_last_dcc.bt[3]);
                hle_dump_blocked_threads();
                if (g_nnmain_tid) {
                    struct sigaction sa = {};
                    sa.sa_sigaction = sigusr2_main_sampler;
                    sigemptyset(&sa.sa_mask);
                    sa.sa_flags = SA_SIGINFO;
                    sigaction(SIGUSR2, &sa, nullptr);
                    g_sigusr2_done = 0;
                    pthread_kill(g_nnmain_tid, SIGUSR2);
                    for (int k = 0; k < 20 && !g_sigusr2_done; k++) usleep(1000);
                    if (g_sigusr2_done) {
                        auto rel_of = [](uintptr_t a) -> uintptr_t {
                            return (a >= g_main_base && a < g_main_end) ? (a - g_main_base) : a;
                        };
                        LOGI("[MAIN-BT-554] pc=0x%lx lr=0x%lx | bt: 0x%lx <- 0x%lx <- 0x%lx <- 0x%lx <- 0x%lx <- 0x%lx",
                             (unsigned long)rel_of(g_main_pc), (unsigned long)rel_of(g_main_lr),
                             (unsigned long)rel_of(g_main_bt[0]), (unsigned long)rel_of(g_main_bt[1]),
                             (unsigned long)rel_of(g_main_bt[2]), (unsigned long)rel_of(g_main_bt[3]),
                             (unsigned long)rel_of(g_main_bt[4]), (unsigned long)rel_of(g_main_bt[5]));
                    }
                }
            }
            if (g_real_stream_ptr && (sec == 5 || sec == 15 || sec == 25)) {
                uint8_t* st = (uint8_t*)g_real_stream_ptr;
                uint16_t n_chunks = *(uint16_t*)(st + 0x32) & 0x3fff;
                void* cur_req  = *(void**)(st + 0x110);
                void* cur_job  = *(void**)(st + 0x180);
                uint32_t cursor = *(uint32_t*)(st + 0x190);
                void* cur_chnk = *(void**)(st + 0x198);
                uint32_t avail = *(uint32_t*)(st + 0x1a8);
                uint32_t q_d8  = *(uint32_t*)(st + 0xd8);
                uint32_t q_dc  = *(uint32_t*)(st + 0xdc);
                LOGI("[STREAM-XRAY-543] st=%p chunks=%u q_d8=0x%x q_dc=0x%x cur_req=%p cur_job=%p cursor=0x%x chnk=%p avail=0x%x",
                     st, (unsigned)n_chunks, q_d8, q_dc, cur_req, cur_job, cursor, cur_chnk, avail);
                if ((uintptr_t)cur_job >= 0x10000000ULL && (uintptr_t)cur_job <= 0x7fffffffffffULL) {
                    uintptr_t j_ptr = *(uintptr_t*)((uint8_t*)cur_job + 0x00);
                    uint32_t  j_sz  = *(uint32_t*)((uint8_t*)cur_job + 0x0c);
                    uint32_t  j_msk = *(uint32_t*)((uint8_t*)cur_job + 0x10);
                    LOGI("[STREAM-XRAY-543] cur_job: base=0x%lx sz=0x%x mask=0x%x target=0x%lx",
                         (unsigned long)j_ptr, j_sz, j_msk, (unsigned long)(j_ptr + cursor));
                }
                uint8_t* arr = *(uint8_t**)(st + 0x28);
                LOGI("[IO-XRAY-552] ea0c_calls=%u (last off=0x%lx sz=0x%x qd8_snap=%u) | ed18_calls=%u ok=%u fail=%u last_ret=%u (5884 last off=0x%lx sz=0x%x)",
                     g_ea0c_calls, (unsigned long)g_last_ea0c_off, g_last_ea0c_sz, g_ea0c_qd8_snap,
                     g_ed18_calls, g_ed18_ok, g_ed18_fail, g_last_ed18_ret,
                     (unsigned long)g_last_5884_off, g_last_5884_sz);
                if ((uintptr_t)g_io_mgr_ptr >= 0x10000000ULL && (uintptr_t)g_io_mgr_ptr <= 0x7fffffffffffULL) {
                    uint8_t* m = (uint8_t*)g_io_mgr_ptr;
                    void* c20 = *(void**)(m + 0xc20);
                    void* ad0 = *(void**)(m + 0xad0);
                    void* af0 = *(void**)(m + 0xaf0);
                    void* ab0 = *(void**)(m + 0xab0);
                    uint32_t c50 = *(uint32_t*)(m + 0xc50);
                    uint32_t c78 = *(uint32_t*)(m + 0xc78);
                    uint32_t a48 = *(uint32_t*)(m + 0xa48);
                    uint32_t n_sub = *(uint32_t*)(m + 0x9dc);
                    uint32_t n_done = *(uint32_t*)(m + 0x9cc);
                    uint32_t n_nonode = *(uint32_t*)(m + 0x9bc);
                    uint32_t c20_st = 0xffffffff;
                    uint64_t c20_off = 0;
                    uint32_t c20_sz = 0;
                    if ((uintptr_t)c20 >= 0x10000000ULL && (uintptr_t)c20 <= 0x7fffffffffffULL) {
                        c20_st  = *(uint32_t*)((uint8_t*)c20 + 0x48);
                        c20_off = *(uint64_t*)((uint8_t*)c20 + 0x10);
                        c20_sz  = *(uint32_t*)((uint8_t*)c20 + 0x54);
                    }
                    LOGI("[IO-XRAY-552] mgr=%p c20=%p (st=%u off=0x%lx sz=0x%x) rem_c50=0x%x c78=%u a48=%u | ad0=%p af0=%p ab0=%p | sub=%u done=%u no_node=%u",
                         m, c20, c20_st, (unsigned long)c20_off, c20_sz, c50, c78, a48,
                         ad0, af0, ab0, n_sub, n_done, n_nonode);
                }
                if ((uintptr_t)arr >= 0x10000000ULL && (uintptr_t)arr <= 0x7fffffffffffULL) {
                    int lim = (n_chunks < 4 ? n_chunks : 4);
                    for (int i = 0; i < lim; i++) {
                        uint8_t* e = arr + i * 0x48;
                        LOGI("[STREAM-XRAY-543] slot[%d]: base=0x%lx sz=0x%x busy=%u mask=0x%x",
                             i, (unsigned long)*(uintptr_t*)(e + 0x00), *(uint32_t*)(e + 0x08),
                             *(uint32_t*)(e + 0x18), *(uint32_t*)(e + 0x30));
                    }
                }
            }

            // [RUN 530] UBI_LOGO verified 100%; free full CPU/time for TitleScreen & Forge!
            static bool s_video_decoded_once = false;
            if (false && !s_video_decoded_once && sec >= 1) {
                s_video_decoded_once = true;

                const char* target_video = "UBI_LOGO.bik";
                typedef void* (*BinkOpenFn)(const char*, uint32_t);
                BinkOpenFn bink_open = (BinkOpenFn)(g_main_base + 0x150230ULL);
                LOGI("[DIRECT-BINK] >>> CALLING BinkOpen('%s') at 0x%llx <<<",
                     target_video, g_main_base + 0x150230ULL);
                void* hbink = bink_open(target_video, 0x82100);
                LOGI("[DIRECT-BINK] <<< BinkOpen RETURNED hbink=%p! <<<", hbink);

                if (hbink) {
                    uint32_t* p = (uint32_t*)hbink;
                    LOGI("[DIRECT-BINK] >>> BINK VIDEO READY: %ux%u, %u frames, cur=%u <<<",
                         p[0], p[1], p[2], p[3]);

                    // [RUN 528] Authentic Bink 2 FrameBuffers Registration + Async Video Decode
                    typedef void (*BinkGetFBInfoFn)(void*, void*);
                    typedef int32_t (*BinkAllocFBFn)(void*, void*, uint32_t);
                    typedef void (*BinkRegFBFn)(void*, void*);
                    typedef int32_t (*BinkStartAsyncFn)(int32_t, void*);
                    typedef int32_t (*BinkDoFrameAsyncFn)(void*, int32_t, int32_t);
                    typedef int32_t (*BinkDoFrameAsyncWaitFn)(void*, int32_t);
                    typedef void (*BinkNextFrameFn)(void*);

                    auto bink_get_fb_info = (BinkGetFBInfoFn)(g_main_base + 0x14fe90ULL);
                    auto bink_alloc_fb    = (BinkAllocFBFn)(g_main_base + 0x14fff0ULL);
                    auto bink_reg_fb      = (BinkRegFBFn)(g_main_base + 0x14ffd0ULL);
                    auto bink_start_async = (BinkStartAsyncFn)(g_main_base + 0x155b00ULL);
                    auto bink_do_async    = (BinkDoFrameAsyncFn)(g_main_base + 0x155e60ULL);
                    auto bink_wait_async  = (BinkDoFrameAsyncWaitFn)(g_main_base + 0x155ea0ULL);
                    auto bink_next_frame  = (BinkNextFrameFn)(g_main_base + 0x1528b0ULL);

                    uint8_t* fb = (uint8_t*)hle_heap_allocate(0x200, 16);
                    memset(fb, 0, 0x200);
                    bink_get_fb_info(hbink, fb);

                    int32_t total_fbs = *(int32_t*)(fb + 0x00);
                    uint32_t ya_w = *(uint32_t*)(fb + 0x04);
                    uint32_t ya_h = *(uint32_t*)(fb + 0x08);
                    int32_t alloc_ok = -1;
                    if (*(uintptr_t*)(fb + 0x18) == 0) {
                        alloc_ok = bink_alloc_fb(hbink, fb, 64);
                    }
                    bink_reg_fb(hbink, fb);

                    uintptr_t hb_base = (uintptr_t)hbink;
                    LOGI("[BINK-528] FB Info: Total=%d, YAxH=%ux%u, alloc_ok=%d, fb[0].Y=%p, pitch=%u | hb+0x44=%u, hb+0xb0=%p, hb+0x1c0=%p",
                         total_fbs, ya_w, ya_h, alloc_ok,
                         *(void**)(fb + 0x18), *(uint32_t*)(fb + 0x24),
                         *(uint32_t*)(hb_base + 0x44), *(void**)(hb_base + 0xb0), *(void**)(hb_base + 0x1c0));

                    int32_t t0 = bink_start_async(0, nullptr);
                    int32_t t1 = bink_start_async(1, nullptr);
                    LOGI("[BINK-528] Async threads started: t0=%d, t1=%d", t0, t1);

                    int count = (total_fbs > 0 && total_fbs <= 3) ? total_fbs : 2;
                    uint8_t* clean_luma = (uint8_t*)hle_heap_allocate(1280 * 720, 16);
                    uint8_t* best_luma  = (uint8_t*)hle_heap_allocate(1280 * 720, 16);
                    size_t best_bright = 0;
                    int best_frame = -1;

                    LOGI("[BINK-529] >>> Playing ALL 150 frames LIVE to Termux-X11 <<<");
                    for (int fr = 0; fr < 150; fr++) {
                        uint32_t target_idx = *(uint32_t*)(fb + 0x14);
                        if (target_idx >= (uint32_t)count) target_idx = 0;

                        int32_t d_ok = bink_do_async(hbink, 0, 1);
                        int32_t w_ok = bink_wait_async(hbink, 500000);

                        uint8_t* y_ptr = *(uint8_t**)(fb + 0x18 + target_idx * 0x50);
                        uint32_t y_pitch = *(uint32_t*)(fb + 0x24 + target_idx * 0x50);
                        if (y_ptr && y_pitch >= 1280) {
                            for (int row = 0; row < 720; row++) {
                                memcpy(clean_luma + row * 1280, y_ptr + (size_t)row * y_pitch, 1280);
                            }
                            update_x11_frame(clean_luma);

                            size_t bright = 0;
                            for (size_t k = 0; k < 1280 * 720; k += 4) {
                                if (clean_luma[k] > 32) bright++;
                            }
                            if (bright > best_bright) {
                                best_bright = bright;
                                best_frame = fr;
                                memcpy(best_luma, clean_luma, 1280 * 720);
                            }
                            if (fr == 90 || fr == 110 || fr == 125 || fr == 140) {
                                char fpath[128];
                                snprintf(fpath, sizeof(fpath), "/sdcard/Download/ubi_logo_f%03d.bmp", fr);
                                dump_probe_bmp(clean_luma, 1280, 720, fpath);
                                LOGI("[BINK-529] Frame %d/150: do=%d wait=%d bright=%zu -> saved %s",
                                     fr, d_ok, w_ok, bright, fpath);
                            }
                        }
                        if (fr < 149) {
                            bink_next_frame(hbink);
                        }
                        std::this_thread::sleep_for(std::chrono::milliseconds(18));
                    }

                    if (best_frame >= 0) {
                        dump_probe_bmp(best_luma, 1280, 720, "/sdcard/Download/ubi_logo_decoded.bmp");
                        LOGI("[BINK-529] >>> PEAK UBISOFT LOGO FRAME #%d (bright=%zu) saved to /sdcard/Download/ubi_logo_decoded.bmp! <<<",
                             best_frame, best_bright);
                    }
                }
            }
        }
    });
    watchdog.detach();


    static LoadedImage sdk_img;
    static LoadedImage img;

    const char* sdk_path = ac2_paths::sdk_elf();
    if (elf_load_library(sdk_path, g_sdk_base, sdk_img, nullptr)) {
        g_sdk_for_resolve = &sdk_img;
        uint64_t maxs = 0;
        uint64_t n_plt = sdk_img.dyn_pltrelsz / sizeof(Elf64_Rela);
        Elf64_Rela* plt = reinterpret_cast<Elf64_Rela*>(sdk_img.dyn_jmprel);
        for (uint64_t i = 0; i < n_plt; ++i) {
            uint32_t s = ELF64_R_SYM(plt[i].r_info);
            if (s > maxs) maxs = s;
        }
        g_sdk_symbol_max = maxs;
        LOGI("sdk.elf loaded: base=0x%lx, max_sym=%lu",
             (unsigned long)sdk_img.load_base, (unsigned long)maxs);

        // [FIX-737] Resolve sdk.elf self-PLT/RELA std::__sort & __tree_* calls to sdk.elf itself
        {
            uint64_t sdk_scan_max = maxs;
            uint64_t n_rela = sdk_img.dyn_relasz / sizeof(Elf64_Rela);
            Elf64_Rela* rela = reinterpret_cast<Elf64_Rela*>(sdk_img.dyn_rela);
            for (uint64_t i = 0; i < n_rela; ++i) {
                uint32_t s = ELF64_R_SYM(rela[i].r_info);
                if (s > sdk_scan_max) sdk_scan_max = s;
            }
            auto is_sdk_std_algo = [](const char* nm) -> bool {
                if (!nm) return false;
                return strncmp(nm, "_ZNSt3__16__sort", 16) == 0 ||
                       strncmp(nm, "_ZNSt3__17__sort", 16) == 0 ||
                       strncmp(nm, "_ZNSt3__118__insertion_sort", 27) == 0 ||
                       strncmp(nm, "_ZNSt3__127__insertion_sort", 27) == 0 ||
                       strncmp(nm, "_ZNSt3__113__tree_remove", 24) == 0 ||
                       strncmp(nm, "_ZNSt3__127__tree_balance_after_insert", 38) == 0;
            };
            size_t patched_sdk_std = 0;
            auto patch_relocs = [&](Elf64_Rela* arr, uint64_t cnt) {
                for (uint64_t i = 0; i < cnt; ++i) {
                    uint32_t tp = ELF64_R_TYPE(arr[i].r_info);
                    if (tp != R_AARCH64_JUMP_SLOT && tp != R_AARCH64_GLOB_DAT && tp != R_AARCH64_ABS64) continue;
                    uint32_t sym = ELF64_R_SYM(arr[i].r_info);
                    if (!sym) continue;
                    const Elf64_Sym* s = sdk_img.dyn_sym(sym);
                    const char* nm = sdk_img.dyn_str(s->st_name);
                    if (!is_sdk_std_algo(nm)) continue;
                    void* target = (s->st_value != 0)
                        ? (void*)(sdk_img.load_base + s->st_value)
                        : lookup_in_image(sdk_img, sdk_scan_max, nm);
                    if (target) {
                        *reinterpret_cast<uint64_t*>(sdk_img.load_base + arr[i].r_offset) =
                            (uint64_t)target + arr[i].r_addend;
                        patched_sdk_std++;
                    }
                }
            };
            patch_relocs(plt, n_plt);
            patch_relocs(rela, n_rela);
            LOGI("[FIX-737] Resolved %zu self-PLT/RELA std::__sort/__tree entries inside sdk.elf!", patched_sdk_std);
        }

        {
            uint8_t* patch = (uint8_t*)(sdk_img.load_base + 0x250);
            mprotect((void*)((uintptr_t)patch & ~0xFFFULL), 0x1000,
                     PROT_READ | PROT_WRITE | PROT_EXEC);
            patch[0] = 0x00; patch[1] = 0x00; patch[2] = 0x80; patch[3] = 0xD2; // mov x0, #0
            patch[4] = 0xC0; patch[5] = 0x03; patch[6] = 0x5F; patch[7] = 0xD6; // ret
            __builtin___clear_cache((char*)patch, (char*)patch + 8);
            LOGI("  patched __cxa_atexit at 0x%lx -> mov x0,#0; ret",
                 (unsigned long)(sdk_img.load_base + 0x250));
        }
        LOGI("running sdk.elf init_array...");
        elf_run_init_array(sdk_img);
    } else {
        LOGW("sdk.elf failed to load — continuing without it");
        g_sdk_for_resolve = nullptr;
    }

    if (!elf_read_file(path, img))  { LOGE("read failed");  return 1; }
    if (!elf_parse(img))            { LOGE("parse failed"); return 1; }
    if (!elf_map_segments(img))     { LOGE("map failed");   return 1; }

    LOGI("Memory mapped. Applying relocations...");
    if (!elf_apply_relocations(img, resolve_symbol)) {
        LOGE("reloc failed"); return 1;
    }

    LOGI("");
    g_ac2_tls_resolver_addr = install_isolated_tls_patch(img);
    LOGI("running main.elf init_array...");
    elf_run_init_array(img);

    LOGI("");
    LOGI("=== Symbol resolution summary ===");
    LOGI("  dlsym hits:      %lu", (unsigned long)g_dlsym_hits);
    LOGI("  HLE trampolines: %lu", (unsigned long)g_hle_hits);
    LOGI("  unresolved:      %lu", (unsigned long)g_unresolved);

    LOGI("");
    LOGI("=== Phase 3: locating entry points in .dynsym ===");

    uint64_t addr_init = find_symbol_in_dynsym(img, "nninitStartup");
    uint64_t addr_main = find_symbol_in_dynsym(img, "nnMain");

    if (!addr_init) LOGE("  nninitStartup NOT FOUND");
    if (!addr_main) LOGE("  nnMain NOT FOUND");

    if (addr_init) {
        LOGI("");
        LOGI("=== Phase 3.1: calling nninitStartup @ 0x%lx ===",
             (unsigned long)addr_init);
        typedef void (*init_fn_t)(uint64_t, uint64_t, void*, void*, void*);
        register uint64_t x18_val asm("x18");
        LOGI("  x18 before call = 0x%lx", (unsigned long)x18_val);
        init_fn_t fn = reinterpret_cast<init_fn_t>(addr_init);
        static uint8_t fake_tls[8192] __attribute__((aligned(16)));
        asm volatile("mov x18, %0" :: "r"((uint64_t)fake_tls));
        LOGI("  fake_tls at %p, x18 set", (void*)fake_tls);
        LOGI("  >>> calling...");
        fflush(stdout);
        fn(g_main_base, g_main_base, nullptr, nullptr, nullptr);
        LOGI("  <<< nninitStartup returned");
    }

    if (addr_main) {
        void** page_alloc_obj = (void**)(g_main_base + 0x35a4f60ULL);
        LOGI("[PROBE] page_alloc obj at %p = %p", page_alloc_obj, *page_alloc_obj);
        if (*page_alloc_obj) {
            void** vtbl = *(void***)page_alloc_obj;
            LOGI("[PROBE] page_alloc vtbl = %p, vtbl[2] = %p", vtbl, vtbl ? vtbl[2] : nullptr);
        }

        uint8_t* tramp_area = (uint8_t*)(g_main_base + 0x1f3c290ULL);
        mprotect((void*)((uintptr_t)tramp_area & ~4095ULL), 8192, PROT_READ | PROT_WRITE | PROT_EXEC);

        uint32_t insns[] = {
            0xa9bf7bfd, // 0:  stp x29, x30, [sp, #-16]!
            0x910003fd, // 4:  mov x29, sp
            0xd63f0100, // 8:  blr x8
            0xf100041f, // 12: cmp x0, #0x1
            0x540000a8, // 16: b.hi +20 (to ldp at offset 36)
            0x2a1903e0, // 20: mov w0, w25
            0x52820001, // 24: mov w1, #4096
            0x580000b0, // 28: ldr x16, +20 (to offset 48)
            0xd63f0200, // 32: blr x16
            0xa8c17bfd, // 36: ldp x29, x30, [sp], #16
            0xd65f03c0, // 40: ret
            0xd503201f  // 44: nop
        };
        memcpy(tramp_area, insns, sizeof(insns));
        uint64_t fn_alloc_addr = (uint64_t)&hle_heap_allocate;
        memcpy(tramp_area + sizeof(insns), &fn_alloc_addr, 8);
        __builtin___clear_cache((char*)tramp_area, (char*)tramp_area + sizeof(insns) + 8);

        uint8_t* call_site = (uint8_t*)(g_main_base + 0x9d07b4ULL);
        mprotect((void*)((uintptr_t)call_site & ~4095ULL), 8192, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t orig_blr_x8 = 0xd63f0100u; // Native Switch: blr x8
        memcpy(call_site, &orig_blr_x8, 4);
        __builtin___clear_cache((char*)call_site, (char*)call_site + 4);
        LOGI("[RESTORE] 0x409d07b4 restored to native 'blr x8' -> Engine manages Arenas natively!");

        uint8_t* target_thunk = (uint8_t*)(g_main_base + 0x9f12b8ULL);
        mprotect((void*)((uintptr_t)target_thunk & ~4095ULL), 8192, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t ldr_t = 0x58000050;
        uint32_t br_t  = 0xd61f0200;
        uint64_t hook_t_fn = (uint64_t)&thunk_9f12b8_hook;
        memcpy(target_thunk, &ldr_t, 4);
        memcpy(target_thunk + 4, &br_t, 4);
        memcpy(target_thunk + 8, &hook_t_fn, 8);
        __builtin___clear_cache((char*)target_thunk, (char*)target_thunk + 16);
        LOGI("[HOOK] Thunk Guard hook installed at %p -> %p", target_thunk, (void*)hook_t_fn);

        uint8_t* target_9f11f8 = (uint8_t*)(g_main_base + 0x9f11f8ULL);
        mprotect((void*)((uintptr_t)target_9f11f8 & ~4095ULL), 8192, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t ldr_th = 0x58000050;
        uint32_t br_th  = 0xd61f0200;
        uint64_t hook_th_fn = (uint64_t)&thunk_9f11f8_hook;
        memcpy(target_9f11f8, &ldr_th, 4);
        memcpy(target_9f11f8 + 4, &br_th, 4);
        memcpy(target_9f11f8 + 8, &hook_th_fn, 8);
        __builtin___clear_cache((char*)target_9f11f8, (char*)target_9f11f8 + 16);
        LOGI("[HOOK] Thunk 9f11f8 hook installed at %p -> %p", target_9f11f8, (void*)hook_th_fn);

        uint8_t* target_9f123c = (uint8_t*)(g_main_base + 0x9f123cULL);
        mprotect((void*)((uintptr_t)target_9f123c & ~4095ULL), 8192, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t ldr_c3 = 0x58000050;
        uint32_t br_c3  = 0xd61f0200;
        uint64_t hook_c3_fn = (uint64_t)&thunk_9f123c_hook;
        memcpy(target_9f123c, &ldr_c3, 4);
        memcpy(target_9f123c + 4, &br_c3, 4);
        memcpy(target_9f123c + 8, &hook_c3_fn, 8);
        __builtin___clear_cache((char*)target_9f123c, (char*)target_9f123c + 16);
        LOGI("[HOOK] Thunk 9f123c hook installed at %p -> %p", target_9f123c, (void*)hook_c3_fn);

        uint8_t* site_th7 = (uint8_t*)(g_main_base + 0x13d748ULL);
        mprotect((void*)((uintptr_t)site_th7 & ~4095ULL), 8192, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t nop_insn = 0xd503201f;
        memcpy(site_th7, &nop_insn, 4);
        __builtin___clear_cache((char*)site_th7, (char*)site_th7 + 4);
        LOGI("[HOOK] 0x4013d748 Game Loop Stream Enforcer active!");

        uint8_t* site_trap = (uint8_t*)(g_main_base + 0x9d3624ULL);
        mprotect((void*)((uintptr_t)site_trap & ~4095ULL), 8192, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t nop_insn_enforce = 0xd503201f;
        memcpy(site_trap, &nop_insn_enforce, 4);
        __builtin___clear_cache((char*)site_trap, (char*)site_trap + 4);
        LOGI("[HOOK] Scimitar Assert Trap at %p patched with NOP!", site_trap);

        uint8_t* target_alloc = (uint8_t*)(addr_main + 0x560ULL);
        mprotect((void*)((uintptr_t)target_alloc & ~4095ULL), 8192, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t ldr_x16 = 0x58000050;
        uint32_t br_x16  = 0xd61f0200;
        uint64_t hook_fn = (uint64_t)&scimitar_alloc_hook;
        memcpy(target_alloc, &ldr_x16, 4);
        memcpy(target_alloc + 4, &br_x16, 4);
        memcpy(target_alloc + 8, &hook_fn, 8);
        __builtin___clear_cache((char*)target_alloc, (char*)target_alloc + 16);
        LOGI("[HOOK] Scimitar Alloc hook installed at %p -> %p", target_alloc, (void*)hook_fn);

        uint8_t* target_alloc2 = (uint8_t*)(g_main_base + 0x8b8de0ULL);
        mprotect((void*)((uintptr_t)target_alloc2 & ~4095ULL), 8192, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t ldr_a2 = 0x58000050;
        uint32_t br_a2  = 0xd61f0200;
        uint64_t hook_a2_fn = (uint64_t)&scimitar_alloc2_hook;
        memcpy(target_alloc2, &ldr_a2, 4);
        memcpy(target_alloc2 + 4, &br_a2, 4);
        memcpy(target_alloc2 + 8, &hook_a2_fn, 8);
        __builtin___clear_cache((char*)target_alloc2, (char*)target_alloc2 + 16);
        LOGI("[HOOK] Scimitar Alloc2 hook installed at %p -> %p", target_alloc2, (void*)hook_a2_fn);

        // Install Safe Dispatcher (0x4013d770) and Safe Idle Guard (0x4013d7e0)
        uint8_t* site_q = (uint8_t*)(g_main_base + 0x13d770ULL);
        uint8_t* tramp_q = (uint8_t*)(g_main_base + 0x1f3c360ULL);
        uint8_t* site_idle = (uint8_t*)(g_main_base + 0x13d7e0ULL);
        uint8_t* tramp_idle = (uint8_t*)(g_main_base + 0x1f3c3b0ULL);

        mprotect((void*)((uintptr_t)site_q & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        mprotect((void*)((uintptr_t)site_idle & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        mprotect((void*)((uintptr_t)tramp_q & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        mprotect((void*)((uintptr_t)tramp_idle & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

        // Trampoline 1: Dispatcher (0x4013d770)
        uint32_t t1[] = { 0xaa1303e0, 0x580000b0, 0xd63f0200, 0x580000b0, 0xd61f0200, 0xd503201f };
        memcpy(tramp_q, t1, sizeof(t1));
        uint64_t fn1 = (uint64_t)&safe_worker_dispatch_hook;
        uint64_t ret1 = g_main_base + 0x13d780ULL;
        memcpy(tramp_q + 24, &fn1, 8);
        memcpy(tramp_q + 32, &ret1, 8);
        __builtin___clear_cache((char*)tramp_q, (char*)tramp_q + 40);

        uint32_t jmp1[] = { 0x58000050, 0xd61f0200 };
        uint64_t val1 = (uint64_t)tramp_q;
        memcpy(site_q, jmp1, 8);
        memcpy(site_q + 8, &val1, 8);
        __builtin___clear_cache((char*)site_q, (char*)site_q + 16);

        // Trampoline 2: Idle Guard (0x4013d7e0)
        uint32_t t2[] = { 0xaa1303e0, 0x580000b0, 0xd63f0200, 0x580000b0, 0xd61f0200, 0xd503201f };
        memcpy(tramp_idle, t2, sizeof(t2));
        uint64_t fn2 = (uint64_t)&safe_worker_idle_hook;
        uint64_t ret2 = g_main_base + 0x13d7f0ULL;
        memcpy(tramp_idle + 24, &fn2, 8);
        memcpy(tramp_idle + 32, &ret2, 8);
        __builtin___clear_cache((char*)tramp_idle, (char*)tramp_idle + 40);

        uint32_t jmp2[] = { 0x58000050, 0xd61f0200 };
        uint64_t val2 = (uint64_t)tramp_idle;
        memcpy(site_idle, jmp2, 8);
        memcpy(site_idle + 8, &val2, 8);
        __builtin___clear_cache((char*)site_idle, (char*)site_idle + 16);
        LOGI("[HOOK] Thread Dispatch & Idle Guards installed successfully!");

        LOGI("");
        LOGI("===========================================");
        
    // Safeguard for missing subsystem singleton at 0x439f30d8 (full 16KB + sub + dev + 0x3030)
    uintptr_t* slot_39f30d8 = (uintptr_t*)(g_main_base + 0x39f30d8ULL);
    if (*slot_39f30d8 == 0) {
        static uint64_t s_dummy_obj[2048] __attribute__((aligned(64))) = {0};
        static uint64_t s_dummy_sub[256] __attribute__((aligned(64))) = {0};
        static uint64_t s_dummy_dev[2048] __attribute__((aligned(64))) = {0};
        static uint64_t s_dummy_s3030[16] __attribute__((aligned(64))) = {0};
        static uint64_t s_dummy_x30[512] __attribute__((aligned(64))) = {0};
        s_dummy_dev[0x3030 / 8] = (uintptr_t)s_dummy_s3030;
        s_dummy_sub[0x8 / 8] = (uintptr_t)s_dummy_dev;
        s_dummy_sub[0x30 / 8] = (uintptr_t)s_dummy_x30;
        s_dummy_obj[0x8 / 8] = (uintptr_t)s_dummy_sub;
        s_dummy_obj[0x3c0 / 8] = (uintptr_t)s_dummy_sub;
        *slot_39f30d8 = (uintptr_t)s_dummy_obj;
        LOGI("[INIT] Populated missing singleton at 0x439f30d8 -> %p (sub=%p, dev=%p)", s_dummy_obj, s_dummy_sub, s_dummy_dev);
    }

        
    

            // [NATIVE] Blanket table stubbing removed - Native Dispatch Table Preserved!

    // Install Non-Null Guard for Asset Unpacker at 0x40a7ead0 [DIAG-743 id=7]
    uint8_t* site_ead0 = (uint8_t*)(g_main_base + 0xa7ead0ULL);
    uint8_t* tramp_ead0 = (uint8_t*)mmap(nullptr, 4096, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
    mprotect((void*)((uintptr_t)site_ead0 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    {
        uint32_t t_code[28]{};
        int idx = 0;
        t_code[idx++] = 0xf9408a89u;
        int i_cbz = idx++;
        t_code[idx++] = 0xf9400d28u;
        t_code[idx++] = 0xf9400d29u;
        t_code[idx++] = 0xb9429d38u;
        int i_lok = idx++; t_code[idx++] = 0xd61f0200u;
        int i_null = idx;
        t_code[idx++] = 0xa9bf47f0u;
        int i_lcnt = idx++;
        t_code[idx++] = 0xb9400211u; t_code[idx++] = 0x11000631u; t_code[idx++] = 0xb9000211u;
        t_code[idx++] = 0xa8c147f0u;
        t_code[idx++] = 0xaa1f03e8u; t_code[idx++] = 0x2a1f03f8u;
        int i_lnul = idx++; t_code[idx++] = 0xd61f0200u;
        if (idx & 1) t_code[idx++] = 0xd503201fu;
        int l_ok = idx; idx += 2; int l_cnt = idx; idx += 2; int l_nul = idx; idx += 2;
        t_code[i_cbz]  = 0xb4000009u | (((uint32_t)(i_null - i_cbz) & 0x7ffffu) << 5);
        t_code[i_lok]  = 0x58000010u | (((uint32_t)(l_ok   - i_lok)  & 0x7ffffu) << 5);
        t_code[i_lcnt] = 0x58000010u | (((uint32_t)(l_cnt  - i_lcnt) & 0x7ffffu) << 5);
        t_code[i_lnul] = 0x58000010u | (((uint32_t)(l_nul  - i_lnul) & 0x7ffffu) << 5);
        uint64_t addr_normal = g_main_base + 0xa7eae0ULL;
        uint64_t addr_null   = g_main_base + 0xa7eb10ULL;
        uint64_t addr_cnt    = (uint64_t)&g_guard_hits_743[7];
        memcpy(tramp_ead0, t_code, (size_t)idx * 4);
        memcpy(tramp_ead0 + l_ok  * 4, &addr_normal, 8);
        memcpy(tramp_ead0 + l_cnt * 4, &addr_cnt,    8);
        memcpy(tramp_ead0 + l_nul * 4, &addr_null,   8);
        __builtin___clear_cache((char*)tramp_ead0, (char*)tramp_ead0 + idx * 4);
    }

    // Patch site_ead0 (jump to tramp_ead0)
    uint32_t jmp_ead0[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp = (uint64_t)tramp_ead0;
    memcpy(site_ead0, jmp_ead0, 8);
    memcpy(site_ead0 + 8, &val_tramp, 8);
    __builtin___clear_cache((char*)site_ead0, (char*)site_ead0 + 16);
    LOGI("[HOOK] Asset Unpacker 0x40a7ead0 NULL-Guard installed successfully!");

                // Populate Missing Hash Buckets Table at 0x439c9e08 with Valid Empty Sentinel Nodes
        uintptr_t* p_buckets = (uintptr_t*)(g_main_base + 0x39c9e08ULL);
    if (*p_buckets == 0) {
        static void* s_hash_buckets[512] = {0};
        static uint64_t s_empty_bucket_node[16] = {0};
        static void* s_empty_entry_list[64] = {0};
        static uint8_t s_bucket_mutex[64] = {0};

        // Populate required pointers inside bucket node:
        s_empty_bucket_node[0x10 / 8] = (uint64_t)s_empty_entry_list; // entries pointer at offset 0x10
        s_empty_bucket_node[0x40 / 8] = (uint64_t)s_bucket_mutex;      // mutex pointer at offset 0x40

        for (int i = 0; i < 512; i++) {
            s_hash_buckets[i] = (void*)s_empty_bucket_node;
        }
        *p_buckets = (uintptr_t)s_hash_buckets;
            // Populate Missing Hash Container at 0x439c9e00
    uintptr_t* p_container = (uintptr_t*)(g_main_base + 0x39c9e00ULL);
    if (*p_container == 0) {
        static uint8_t s_dummy_container[256] = {0};
        *p_container = (uintptr_t)s_dummy_container;
        LOGI("[HASH] Initialized missing container at 0x439c9e00 -> %p", s_dummy_container);
    }
    LOGI("[HASH] Initialized 512 bucket sentinels with valid entries list at 0x439c9e08 -> %p", s_hash_buckets);

        // Populate Missing Graphics Device Context at 0x439c9e20
        uintptr_t* p_gfx_ctx = (uintptr_t*)(g_main_base + 0x39c9e20ULL);
        if (*p_gfx_ctx == 0) {
            static uint8_t s_dummy_gfx_ctx[2048] __attribute__((aligned(64))) = {0};
            *p_gfx_ctx = (uintptr_t)s_dummy_gfx_ctx;
            LOGI("[DISPLAY] Populated Graphics Device Context at 0x439c9e20 -> %p", s_dummy_gfx_ctx);

        // Populate Missing Display Context slots at 0x439c9e28 and 0x439c9e30
        uintptr_t* p_e28 = (uintptr_t*)(g_main_base + 0x39c9e28ULL);
        if (*p_e28 == 0) {
            static uint64_t s_dummy_e28[64] __attribute__((aligned(64))) = {0};
            static uint64_t s_dummy_e28_sub[32] __attribute__((aligned(64))) = {0};
            static uint64_t s_dummy_e28_tex[32] __attribute__((aligned(64))) = {0};
            s_dummy_e28_sub[0x20 / 8] = (uintptr_t)s_dummy_e28_tex;
            s_dummy_e28[0x10 / 8] = (uintptr_t)s_dummy_e28_sub;
            *p_e28 = (uintptr_t)s_dummy_e28;
        }
        uintptr_t* p_e30 = (uintptr_t*)(g_main_base + 0x39c9e30ULL);
        if (*p_e30 == 0) {
            static uint8_t s_dummy_e30[1024] __attribute__((aligned(64))) = {0};
            *p_e30 = (uintptr_t)s_dummy_e30;
            LOGI("[DISPLAY] Populated Display Context Slots (0x439c9e28 & 0x439c9e30) -> %p", s_dummy_e30);
        }


        // Populate Missing NVN Callback at 0x4359cc98
        uintptr_t* slot_c98 = (uintptr_t*)(g_main_base + 0x359cc98ULL);
        if (*slot_c98 == 0) {
            *slot_c98 = (uintptr_t)&nvn_safe_callback;
            LOGI("[NVN] Initialized NVN Device Callback at 0x4359cc98 -> %p", (void*)&nvn_safe_callback);

        // Populate Missing NVN Device Builder functions at 0x4359cc60 and 0x4359cc68
        uintptr_t* slot_c60 = (uintptr_t*)(g_main_base + 0x359cc60ULL);
        if (*slot_c60 == 0) {
            *slot_c60 = (uintptr_t)&nvn_builder_stub;
        }
        uintptr_t* slot_c68 = (uintptr_t*)(g_main_base + 0x359cc68ULL);
        if (*slot_c68 == 0) {
            *slot_c68 = (uintptr_t)&nvn_builder_stub;
            LOGI("[NVN] Initialized NVN Builder Slots (0x4359cc60 & 0x4359cc68) -> %p", (void*)&nvn_builder_stub);

        // Populate Real NVN Window Builder & Initialize slots
        *(uintptr_t*)(g_main_base + 0x359ce50ULL) = (uintptr_t)&nvn_WindowBuilderSetDevice;
        *(uintptr_t*)(g_main_base + 0x359ce58ULL) = (uintptr_t)&nvn_WindowBuilderSetDefaults;
        *(uintptr_t*)(g_main_base + 0x359ce60ULL) = (uintptr_t)&nvn_WindowBuilderSetNativeWindow;
        *(uintptr_t*)(g_main_base + 0x359ce68ULL) = (uintptr_t)&nvn_WindowBuilderSetTextures;
        *(uintptr_t*)(g_main_base + 0x359ce70ULL) = (uintptr_t)&nvn_WindowBuilderSetPresentInterval;
        *(uintptr_t*)(g_main_base + 0x359ceb0ULL) = (uintptr_t)&nvn_WindowInitialize;
        LOGI("[NVN] Wired all 6 NVN Window Builder & WindowInitialize slots (0x4359ce50 - 0x4359ceb0)!");

        }

        }

        }

    }
            // Install Safe Fast-Path Guard for Pool Allocator at 0x40a80820
    uint8_t* site_pool = (uint8_t*)(g_main_base + 0xa80820ULL);
    uint8_t* tramp_pool = (uint8_t*)(g_main_base + 0x1f3c4c0ULL);
    mprotect((void*)((uintptr_t)site_pool & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    mprotect((void*)((uintptr_t)tramp_pool & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    // Trampoline:
    // 1. ldr w8, [x19, #0x70]
    // 2. ldr x10, [x19, #0x18]
    // 3. if w8 <= 0 or x10 == 0 -> branch to slow path 0x40a80828 (allocate chunk)
    // 4. else branch to fast path 0x40a8099c
    // Trampoline: executes stolen instructions and jumps cleanly to 0x40a80830
    uint32_t t_code_pool[] = {
        0xb9407268, // 0:  ldr w8, [x19, #0x70]
        0xf9400e6a, // 4:  ldr x10, [x19, #0x18]
        0x7100011f, // 8:  cmp w8, #0
        0x5400008d, // 12: b.le +16 (to offset 28: slow_path)
        0xb400006a, // 16: cbz x10, +12 (to offset 28: slow_path)
        0x58000130, // 20: ldr x16, +36 (literal addr_fast at offset 56)
        0xd61f0200, // 24: br x16 (jump to fast path 0x40a8099c)
        // slow_path (offset 28): execute stolen instructions from a80828 & a8082c
        0xb9406e69, // 28: ldr w9, [x19, #0x6c] (stolen from a80828)
        0xb9406668, // 32: ldr w8, [x19, #0x64] (stolen from a8082c)
        0x580000f0, // 36: ldr x16, +28 (literal addr_slow at offset 64)
        0xd61f0200, // 40: br x16 (jump cleanly to 0x40a80830)
        0xd503201f, // 44: nop
        0xd503201f, // 48: nop
        0xd503201f  // 52: nop (align 8 for 64-bit literals)
    };
    memcpy(tramp_pool, t_code_pool, sizeof(t_code_pool));
    uint64_t addr_fast = g_main_base + 0xa8099cULL;
    uint64_t addr_slow = g_main_base + 0xa80830ULL; // Jump past the 16-byte hook to untouched code!
    memcpy(tramp_pool + 56, &addr_fast, 8);
    memcpy(tramp_pool + 64, &addr_slow, 8);
    __builtin___clear_cache((char*)tramp_pool, (char*)tramp_pool + 72);

    // Patch site_pool (jump to tramp_pool)
    uint32_t jmp_pool[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_pool = (uint64_t)tramp_pool;
    memcpy(site_pool, jmp_pool, 8);
    memcpy(site_pool + 8, &val_tramp_pool, 8);
    __builtin___clear_cache((char*)site_pool, (char*)site_pool + 16);
    LOGI("[HOOK] Pool Allocator Safe Fast-Path Guard installed at 0x40a80820!");

            

    // Install Non-Null Flag Guard for Asset Loader at 0x40a7e2a0 [DIAG-743 id=8]
    uint8_t* site_e2 = (uint8_t*)(g_main_base + 0xa7e2a0ULL);
    uint8_t* tramp_e2 = (uint8_t*)mmap(nullptr, 4096, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
    mprotect((void*)((uintptr_t)site_e2 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    {
        uint32_t t_e2[24]{};
        int idx = 0;
        int i_cbz = idx++;
        t_e2[idx++] = 0xb9401109u; t_e2[idx++] = 0x2a180129u; t_e2[idx++] = 0xb9001109u;
        int i_docall = idx;
        int i_lfn = idx++; t_e2[idx++] = 0xd63f0200u;
        int i_lret = idx++; t_e2[idx++] = 0xd61f0200u;
        int i_hit = idx;
        t_e2[idx++] = 0xa9bf47f0u;
        int i_lcnt = idx++;
        t_e2[idx++] = 0xb9400211u; t_e2[idx++] = 0x11000631u; t_e2[idx++] = 0xb9000211u;
        t_e2[idx++] = 0xa8c147f0u;
        int i_bcall = idx++;
        if (idx & 1) t_e2[idx++] = 0xd503201fu;
        int l_fn = idx; idx += 2; int l_ret = idx; idx += 2; int l_cnt = idx; idx += 2;
        t_e2[i_cbz]   = 0xb4000008u | (((uint32_t)(i_hit   - i_cbz)   & 0x7ffffu) << 5);
        t_e2[i_bcall] = 0x14000000u | (((uint32_t)(i_docall - i_bcall)) & 0x03ffffffu);
        t_e2[i_lfn]   = 0x58000010u | (((uint32_t)(l_fn    - i_lfn)   & 0x7ffffu) << 5);
        t_e2[i_lret]  = 0x58000010u | (((uint32_t)(l_ret   - i_lret)  & 0x7ffffu) << 5);
        t_e2[i_lcnt]  = 0x58000010u | (((uint32_t)(l_cnt   - i_lcnt)  & 0x7ffffu) << 5);
        uint64_t fn_a7ea0c  = g_main_base + 0xa7ea0cULL;
        uint64_t ret_a7e2b0 = g_main_base + 0xa7e2b0ULL;
        uint64_t addr_cnt   = (uint64_t)&g_guard_hits_743[8];
        memcpy(tramp_e2, t_e2, (size_t)idx * 4);
        memcpy(tramp_e2 + l_fn  * 4, &fn_a7ea0c,  8);
        memcpy(tramp_e2 + l_ret * 4, &ret_a7e2b0, 8);
        memcpy(tramp_e2 + l_cnt * 4, &addr_cnt,   8);
        __builtin___clear_cache((char*)tramp_e2, (char*)tramp_e2 + idx * 4);
    }

    // Patch site_e2 (16 bytes jump to tramp_e2)
    uint32_t jmp_e2[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_e2 = (uint64_t)tramp_e2;
    memcpy(site_e2, jmp_e2, 8);
    memcpy(site_e2 + 8, &val_e2, 8);
    __builtin___clear_cache((char*)site_e2, (char*)site_e2 + 16);
    LOGI("[HOOK] Asset Loader 0x40a7e2a0 Flags Guard installed successfully!");

            



            // [GUARD 1] Decisive direct jump to 0x40a59600 (bypass 0x1011 crash completely)
    uint8_t* site_a5 = (uint8_t*)(g_main_base + 0xa595e8ULL);
    mprotect((void*)((uintptr_t)site_a5 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    uint32_t b_a5 = 0x14000006; // b +24 (jump directly to 0x40a59600)
    memcpy(site_a5, &b_a5, 4);
    __builtin___clear_cache((char*)site_a5, (char*)site_a5 + 4);
    LOGI("[HOOK] 0x40a595e8 Unconditional Bypass installed successfully!");



            // Install Thunk 9f125c Hook at 0x409f125c
    uint8_t* target_9f125c = (uint8_t*)(g_main_base + 0x9f125cULL);
    mprotect((void*)((uintptr_t)target_9f125c & ~4095ULL), 8192, PROT_READ | PROT_WRITE | PROT_EXEC);
    uint64_t hook_fn_9f125c = (uint64_t)&thunk_9f125c_hook;
    uint32_t jmp_9f125c[] = {
        0x58000050, // ldr x16, #8
        0xd61f0200  // br x16
    };
    memcpy(target_9f125c, jmp_9f125c, 8);
    memcpy(target_9f125c + 8, &hook_fn_9f125c, 8);
    __builtin___clear_cache((char*)target_9f125c, (char*)target_9f125c + 16);
    LOGI("[HOOK] Thunk 9f125c hook installed at %p -> %p", target_9f125c, (void*)hook_fn_9f125c);
            
            // NOP out the dev check call at 0x408bb988 (bypass AbortImpl trigger completely)
    // [HOOK] 0x408bb8f4 NOP: Prevent skipping Graphics Subsystem setup!
    // [HOOK] 0x40a7d778 Task Queue Context Null Guard (skips safely to 0x40a7d934)

        // [PROBE] Failure Handler Interceptor at 0x408bd06c
    uint8_t* site_fail_8bd06c = (uint8_t*)(g_main_base + 0x8bd06cULL);
    static uint8_t* s_tramp_fail_8bd = nullptr;
    if (!s_tramp_fail_8bd) {
        s_tramp_fail_8bd = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    }
    mprotect((void*)((uintptr_t)site_fail_8bd06c & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    auto fn_fail_probe = [](void* ctx_x0) {
        LOGE("[ENGINE-FAILURE-TRAP] Subsystem setup failure handler 0x408bd06c hit! ctx=%p", ctx_x0);
    };

    uint32_t t_code_fail_8bd[] = {
        0xa9bf7bfd, // stp x29, x30, [sp, #-16]!
        0x580000d0, // ldr x16, [pc, #24] (to fn_fail_probe)
        0xd63f0200, // blr x16
        0xa8c17bfd, // ldp x29, x30, [sp], #16
        0xd10303ff, // sub sp, sp, #0xc0 (stolen from 0x8bd06c)
        0x58000090, // ldr x16, [pc, #16] (to target_ret)
        0xd61f0200  // br x16
    };
    memcpy(s_tramp_fail_8bd, t_code_fail_8bd, sizeof(t_code_fail_8bd));
    uint64_t fn_probe_addr = (uint64_t)+fn_fail_probe;
    uint64_t ret_fail_addr  = g_main_base + 0x8bd070ULL;
    memcpy(s_tramp_fail_8bd + 0x20, &fn_probe_addr, 8);
    memcpy(s_tramp_fail_8bd + 0x28, &ret_fail_addr, 8);
    __builtin___clear_cache((char*)s_tramp_fail_8bd, (char*)s_tramp_fail_8bd + 0x30);

    uint32_t jmp_fail[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_fail = (uint64_t)s_tramp_fail_8bd;
    memcpy(site_fail_8bd06c, jmp_fail, 8);
    memcpy(site_fail_8bd06c + 8, &val_tramp_fail, 8);
    __builtin___clear_cache((char*)site_fail_8bd06c, (char*)site_fail_8bd06c + 16);
    LOGI("[HOOK] 0x408bd06c Failure Handler Interceptor installed successfully");

    // [HOOK] 0x408bb8ec Force Display Success Flag & Trigger Graphics Subsystem
    uint8_t* site_gate_8bb8ec = (uint8_t*)(g_main_base + 0x8bb8ecULL);
    static uint8_t* s_tramp_8bb8ec = nullptr;
    if (!s_tramp_8bb8ec) {
        s_tramp_8bb8ec = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    }
    mprotect((void*)((uintptr_t)site_gate_8bb8ec & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    auto fn_display_trigger = [](void* x20_ptr) {
        LOGI("[GRAPHICS-LAUNCHER] >>> REACHED 0x408bb8ec! Triggering Mother Display 0x40cd07b8! <<<");
        typedef void* (*FnDisplayInit)(void*, uint64_t, uint64_t, uint64_t);
        FnDisplayInit fn_disp = (FnDisplayInit)(g_main_base + 0xcd07b8ULL);
        void* disp_obj = fn_disp(x20_ptr, 1, 1280, 720); // 720p Handheld (1280x720) for Mali-G57
        LOGI("[GRAPHICS-LAUNCHER] >>> Mother Display Initialized! obj=%p <<<", disp_obj);
    };

    uint32_t t_code_8bb8ec[] = {
        0xa9bf7bfd, // 0x00: stp x29, x30, [sp, #-16]!
        0xaa1403e0, // 0x04: mov x0, x20
        0x58000190, // 0x08: ldr x16, [pc, #48] (loads fn_trig_addr at 0x38)
        0xd63f0200, // 0x0c: blr x16
        0xa8c17bfd, // 0x10: ldp x29, x30, [sp], #16
        0x52800028, // 0x14: mov w8, #1 (FORCE FLAG w8 = 1!)
        0x58000157, // 0x18: ldr x23, [pc, #40] (loads absolute 0x439c7000 at 0x40!)
        0xf944d2e0, // 0x1c: ldr x0, [x23, #0x9a0] (stolen from 0x8bb8f8)
        0x58000150, // 0x20: ldr x16, [pc, #40] (loads ret_8bb8fc at 0x48)
        0xd61f0200, // 0x24: br x16
        0xd503201f, // 0x28: nop
        0xd503201f, // 0x2c: nop
        0xd503201f, // 0x30: nop
        0xd503201f  // 0x34: nop
    };
    memcpy(s_tramp_8bb8ec, t_code_8bb8ec, sizeof(t_code_8bb8ec));
    uint64_t fn_trig_addr = (uint64_t)+fn_display_trigger;
    uint64_t page_39c7000 = g_main_base + 0x39c7000ULL; // Absolute 0x439c7000!
    uint64_t ret_8bb8fc   = g_main_base + 0x8bb8fcULL;
    memcpy(s_tramp_8bb8ec + 0x38, &fn_trig_addr, 8);
    memcpy(s_tramp_8bb8ec + 0x40, &page_39c7000, 8);
    memcpy(s_tramp_8bb8ec + 0x48, &ret_8bb8fc, 8);
    __builtin___clear_cache((char*)s_tramp_8bb8ec, (char*)s_tramp_8bb8ec + 0x58);

    uint32_t jmp_8bb8ec[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_8bb = (uint64_t)s_tramp_8bb8ec;
    memcpy(site_gate_8bb8ec, jmp_8bb8ec, 8);
    memcpy(site_gate_8bb8ec + 8, &val_tramp_8bb, 8);
    __builtin___clear_cache((char*)site_gate_8bb8ec, (char*)site_gate_8bb8ec + 16);
    LOGI("[HOOK] 0x408bb8ec Graphics Subsystem Enforcer installed successfully!");

    // [HOOK] 0x40cd142c NOP Jump to allow flow into Texture Builder at 0x40cd1900
    uint8_t* site_cd142c = (uint8_t*)(g_main_base + 0xcd142cULL);
    mprotect((void*)((uintptr_t)site_cd142c & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    uint32_t nop_cd = 0xd503201f;
    memcpy(site_cd142c, &nop_cd, 4);
    __builtin___clear_cache((char*)site_cd142c, (char*)site_cd142c + 4);
    LOGI("[HOOK] 0x40cd142c patched with NOP -> Flowing directly into SwapChain Textures!");

    // [HOOK] 0x40cd16f8 Redirect to 0x40cd1738 (Force 1080p Framebuffer & Texture Builder)
    uint8_t* site_cd16f8 = (uint8_t*)(g_main_base + 0xcd16f8ULL);
    mprotect((void*)((uintptr_t)site_cd16f8 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    // b 0xcd1738 -> offset = (0xcd1738 - 0xcd16f8) = +0x40 = 64 bytes -> imm26 = 64 / 4 = 16 = 0x10
    // Opcode: 0x14000000 | 0x10 = 0x14000010
    uint32_t insn_b_1738 = 0x14000010;
    memcpy(site_cd16f8, &insn_b_1738, 4);
    __builtin___clear_cache((char*)site_cd16f8, (char*)site_cd16f8 + 4);
    LOGI("[HOOK] 0x40cd16f8 redirected to 0x40cd1738 -> 1080p SwapChain Textures UNLOCKED!");

    // [HOOK] 0x40cd141c Non-Null x23 Display Container Guard (executes all 4 stolen insns & returns to 0x40cd142c)
    uint8_t* site_cd141c = (uint8_t*)(g_main_base + 0xcd141cULL);
    static uint8_t* s_tramp_cd141c = nullptr;
    if (!s_tramp_cd141c) {
        s_tramp_cd141c = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                        MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    }
    mprotect((void*)((uintptr_t)site_cd141c & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_cd141c[] = {
        0xb5000097, // 0x00: cbnz x23, +16 (to 0x10: normal_path)
        0xaa1f03e0, // 0x04: mov x0, xzr
        0x58000150, // 0x08: ldr x16, [pc, #40] (loads safe_target 0x40cd16b4 at 0x30)
        0xd61f0200, // 0x0c: br x16
        // normal_path (0x10): execute all 4 stolen instructions (0xcd141c..0xcd1428)
        0xf9401ae0, // 0x10: ldr x0, [x23, #0x30]
        0x910042f6, // 0x14: add x22, x23, #0x10
        0xeb0002df, // 0x18: cmp x22, x0
        0xf9001aff, // 0x1c: str xzr, [x23, #0x30]
        0x580000d0, // 0x20: ldr x16, [pc, #24] (loads normal_ret 0x40cd142c at 0x38)
        0xd61f0200, // 0x24: br x16
        0xd503201f, // 0x28: nop
        0xd503201f  // 0x2c: nop
    };
    memcpy(s_tramp_cd141c, t_code_cd141c, sizeof(t_code_cd141c));
    uint64_t safe_target = g_main_base + 0xcd16b4ULL;
    uint64_t normal_ret  = g_main_base + 0xcd142cULL;
    memcpy(s_tramp_cd141c + 0x30, &safe_target, 8);
    memcpy(s_tramp_cd141c + 0x38, &normal_ret, 8);
    __builtin___clear_cache((char*)s_tramp_cd141c, (char*)s_tramp_cd141c + 0x48);

    uint32_t jmp_cd141c[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_141c = (uint64_t)s_tramp_cd141c;
    memcpy(site_cd141c, jmp_cd141c, 8);
    memcpy(site_cd141c + 8, &val_tramp_141c, 8);
    __builtin___clear_cache((char*)site_cd141c, (char*)site_cd141c + 16);
    LOGI("[HOOK] 0x40cd141c Display Container Guard installed successfully!");

    // [CLEANUP] site_present_gate removed - str x26 restored!

    // [HOOK] 0x40cd16fc Non-Null x23 Guard (executes all 4 stolen insns & returns to 0x40cd170c)
    uint8_t* site_cd16fc = (uint8_t*)(g_main_base + 0xcd16fcULL);
    static uint8_t* s_tramp_cd16fc = nullptr;
    if (!s_tramp_cd16fc) {
        s_tramp_cd16fc = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                        MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    }
    mprotect((void*)((uintptr_t)site_cd16fc & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_cd16fc[] = {
        0xb4000137, // 0x00: cbz x23, +36 (to 0x24: null_path)
        0xf9001af6, // 0x04: str x22, [x23, #0x30] (0xcd16fc)
        0xf9400008, // 0x08: ldr x8, [x0]          (0xcd1700)
        0xf9400d08, // 0x0c: ldr x8, [x8, #0x18]   (0xcd1704)
        0xaa1603e1, // 0x10: mov x1, x22           (0xcd1708)
        0x580000f0, // 0x14: ldr x16, [pc, #28]    (to 0x30: normal_ret 0x40cd170c)
        0xd61f0200, // 0x18: br x16
        0xd503201f, // 0x1c: nop
        0xd503201f, // 0x20: nop
        // null_path (0x24):
        0x580000b0, // 0x24: ldr x16, [pc, #20]    (to 0x38: target_textures 0x40cd1738)
        0xd61f0200, // 0x28: br x16
        0xd503201f  // 0x2c: nop
    };
    memcpy(s_tramp_cd16fc, t_code_cd16fc, sizeof(t_code_cd16fc));
    uint64_t normal_ret_170c = g_main_base + 0xcd170cULL;
    uint64_t target_textures = g_main_base + 0xcd1738ULL;
    memcpy(s_tramp_cd16fc + 0x30, &normal_ret_170c, 8);
    memcpy(s_tramp_cd16fc + 0x38, &target_textures, 8);
    __builtin___clear_cache((char*)s_tramp_cd16fc, (char*)s_tramp_cd16fc + 0x48);

    uint32_t jmp_cd16fc[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_16fc = (uint64_t)s_tramp_cd16fc;
    memcpy(site_cd16fc, jmp_cd16fc, 8);
    memcpy(site_cd16fc + 8, &val_tramp_16fc, 8);
    __builtin___clear_cache((char*)site_cd16fc, (char*)site_cd16fc + 16);
    LOGI("[HOOK] 0x40cd16fc Texture Builder Gateway Guard installed successfully!");

    // [HOOK] 0x40cd1954 Active nvnDevice Delivery Guard (connects device to window builder)
    uint8_t* site_cd1954 = (uint8_t*)(g_main_base + 0xcd1954ULL);
    static uint8_t* s_tramp_cd1954 = nullptr;
    if (!s_tramp_cd1954) {
        s_tramp_cd1954 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    }
    mprotect((void*)((uintptr_t)site_cd1954 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    extern void* g_active_nvn_device;
    uint32_t t_code_cd1954[] = {
        0xf9400fe8, // 0x00: ldr x8, [sp, #0x18]   (stolen from 0xcd1954)
        0x910103e0, // 0x04: add x0, sp, #0x40     (stolen from 0xcd1958: builder)
        0xb40000c8, // 0x08: cbz x8, +24           (to offset 0x20: fallback_device)
        0xf9400508, // 0x0c: ldr x8, [x8, #0x8]
        0xb4000088, // 0x10: cbz x8, +16           (to offset 0x20: fallback_device)
        0x9100c101, // 0x14: add x1, x8, #0x30     (stolen from 0xcd1960: device)
        0x580000d0, // 0x18: ldr x16, [pc, #24]    (loads ret_target 0x40cd1964 at 0x30)
        0xd61f0200, // 0x1c: br x16
        // fallback_device (offset 0x20):
        0x580000c1, // 0x20: ldr x1, [pc, #24]     (loads &g_active_nvn_device at 0x38)
        0xf9400021, // 0x24: ldr x1, [x1]          (load active device pointer!)
        0x58000050, // 0x28: ldr x16, [pc, #8]     (loads ret_target 0x40cd1964 at 0x30)
        0xd61f0200  // 0x2c: br x16
    };
    memcpy(s_tramp_cd1954, t_code_cd1954, sizeof(t_code_cd1954));
    uint64_t ret_cd1964 = g_main_base + 0xcd1964ULL;
    void** p_active_dev = &g_active_nvn_device;
    memcpy(s_tramp_cd1954 + 0x30, &ret_cd1964, 8);
    memcpy(s_tramp_cd1954 + 0x38, &p_active_dev, 8);
    __builtin___clear_cache((char*)s_tramp_cd1954, (char*)s_tramp_cd1954 + 0x40);

    uint32_t jmp_cd1954[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_1954 = (uint64_t)s_tramp_cd1954;
    memcpy(site_cd1954, jmp_cd1954, 8);
    memcpy(site_cd1954 + 8, &val_tramp_1954, 8);
    __builtin___clear_cache((char*)site_cd1954, (char*)site_cd1954 + 16);
    LOGI("[HOOK] 0x40cd1954 Active nvnDevice Delivery Guard installed successfully!");

    // [HOOK] 0x40b2095c & 0x40b31e78 NOP tbz w0, #0x2 -> Unconditional Frame Presentation!
    uint8_t* site_tbz_b2 = (uint8_t*)(g_main_base + 0xb2095cULL);
    mprotect((void*)((uintptr_t)site_tbz_b2 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    uint32_t nop_present_enforce = 0xd503201f;
    memcpy(site_tbz_b2, &nop_present_enforce, 4);
    __builtin___clear_cache((char*)site_tbz_b2, (char*)site_tbz_b2 + 4);

    uint8_t* site_tbz_b3 = (uint8_t*)(g_main_base + 0xb31e78ULL);
    mprotect((void*)((uintptr_t)site_tbz_b3 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    memcpy(site_tbz_b3, &nop_present_enforce, 4);
    __builtin___clear_cache((char*)site_tbz_b3, (char*)site_tbz_b3 + 4);

    // Wire real NVN QueuePresentTexture slot (0x359ce40) without corrupting 0x359d0b0/0x359cfc8
    *(uintptr_t*)(g_main_base + 0x359ce40ULL) = (uintptr_t)&nvn_QueuePresentTexture;
    LOGI("[HOOK] 0x40b2095c & 0x40b31e78 Present Gates UNLOCKED! Real slot 0x359ce40 wired to nvn_QueuePresentTexture!");

    // [HOOK] 0x409da1a0 Frame End Event & Present Probe (Method 0xf8)

    // [CLEANUP] site_c20 removed - 280 bytes of task dispatch & SignalEvent restored!

    
// [CLEANUP] site_f8_capture removed!

    // [CLEANUP] site_d8_resolver removed - original task loop preserved

    
    // [HOOK] 0x40a7d778 Smart Task Forwarding (keeps tasks alive, prevents 0x248 crash)
    uint8_t* site_a7d778 = (uint8_t*)(g_main_base + 0xa7d778ULL);
    static uint8_t* s_tramp_a7d778 = nullptr;
    if (!s_tramp_a7d778) {
        s_tramp_a7d778 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    }
    mprotect((void*)((uintptr_t)site_a7d778 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_a7d778[] = {
        0xf9401e88, // 0x00: ldr x8, [x20, #0x38]
        0x2a1f03f7, // 0x04: mov w23, wzr
        0xb4000108, // 0x08: cbz x8, +32 (to 0x28 skip_sub_queue)
        0xf9412508, // 0x0c: ldr x8, [x8, #0x248]
        0xb40000c8, // 0x10: cbz x8, +24 (to 0x28 skip_sub_queue)
        0xf9401515, // 0x14: ldr x21, [x8, #0x28]
        0x580000d0, // 0x18: ldr x16, [pc, #24] (to normal_target: 0x40a7d788)
        0xd61f0200, // 0x1c: br x16
        0xd503201f, // 0x20: nop
        0xd503201f, // 0x24: nop
        // skip_sub_queue: forward directly to 0x40a7d810 (DO NOT ABORT TASK!)
        0x58000090, // 0x28: ldr x16, [pc, #16] (to forward_target: 0x40a7d810)
        0xd61f0200  // 0x2c: br x16
    };
    memcpy(s_tramp_a7d778, t_code_a7d778, sizeof(t_code_a7d778));
    uint64_t normal_target_a7d778  = g_main_base + 0xa7d788ULL;
    uint64_t forward_target_a7d778 = g_main_base + 0xa7d934ULL; // Safe epilogue exit for null sub-queue
    memcpy(s_tramp_a7d778 + 0x30, &normal_target_a7d778, 8);
    memcpy(s_tramp_a7d778 + 0x38, &forward_target_a7d778, 8);
    __builtin___clear_cache((char*)s_tramp_a7d778, (char*)s_tramp_a7d778 + 0x40);

    uint32_t jmp_a7d778[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_a7d = (uint64_t)s_tramp_a7d778;
    memcpy(site_a7d778, jmp_a7d778, 8);
    memcpy(site_a7d778 + 8, &val_tramp_a7d, 8);
    __builtin___clear_cache((char*)site_a7d778, (char*)site_a7d778 + 16);
    LOGI("[HOOK] 0x40a7d778 Smart Task Forwarding installed (routes to 0x40a7d810 without aborting)!");



    // [FIX-585] Removed accidental NOP at 0x40adfac8 (was clobbering 'mov x28, x0' in 0xadfaa0!)
    LOGI("[FIX-585] 0x40adfac8 left original (mov x28, x0 preserved for 0xadfaa0)!");

    // [CLEANUP] site_prod_gate removed - cbz x8 restored!

    // [FIX-558] Restore ::Engine::Init (0x40fd09c4) to spawn TaskThread%d workers & populate *(0x43a42f88)
    uint8_t* site_check = (uint8_t*)(g_main_base + 0x8bb988ULL);
    mprotect((void*)((uintptr_t)site_check & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    uint32_t bl_fd09c4_insn = 0x941c540f; // bl 0xfd09c4 (::Engine::Init)
    memcpy(site_check, &bl_fd09c4_insn, 4);
    __builtin___clear_cache((char*)site_check, (char*)site_check + 4);
    LOGI("[FIX-558] 0x408bb988 RESTORED -> ::Engine::Init (0x40fd09c4) & TaskThread workers!");

    // [HOOK] 0x408bb98c NOP Startup Package Loader Barrier -> Direct flow into Display Init (0x408bb9d4)!
    uint8_t* site_b0ba30 = (uint8_t*)(g_main_base + 0x8bb98cULL);
    mprotect((void*)((uintptr_t)site_b0ba30 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    uint32_t nop_b0ba30_insn = 0x94094029; // bl 0xb0ba30 (RESTORED DataNX.forge Package Loader!)
    memcpy(site_b0ba30, &nop_b0ba30_insn, 4);
    __builtin___clear_cache((char*)site_b0ba30, (char*)site_b0ba30 + 4);
    LOGI("[HOOK] 0x408bb98c RESTORED -> Unpacking DataNX.forge into Graphics Engine & Graphics Subsystems (0x408bb9d4)!");

    // =========================================================================
    // [RUN 469] Bink Video 2 & UBI_LOGO Surgical Activation Pipeline
    // =========================================================================
    // [HOOK 1] 0x4058bcf4: [RUN 530 DISABLED - was breaking .forge decompressor!]
    if (false) {
        uint8_t* site_vskip = (uint8_t*)(g_main_base + 0x58bcf4ULL);
        mprotect((void*)((uintptr_t)site_vskip & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t nop_vskip = 0xd503201f; // nop
        memcpy(site_vskip, &nop_vskip, 4);
        __builtin___clear_cache((char*)site_vskip, (char*)site_vskip + 4);
        LOGI("[HOOK 469] 0x4058bcf4 patched with NOP: UBI_LOGO skip bypass eliminated!");
    }

    // [HOOK 2] 0x4058bb14: [RUN 530 DISABLED - was breaking .forge decompressor!]
    if (false) {
        uint8_t* site_vgate = (uint8_t*)(g_main_base + 0x58bb14ULL);
        mprotect((void*)((uintptr_t)site_vgate & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t b_vgate = 0x14000003; // b 0x0058bb20
        memcpy(site_vgate, &b_vgate, 4);
        __builtin___clear_cache((char*)site_vgate, (char*)site_vgate + 4);
        LOGI("[HOOK 469] 0x4058bb14 patched: Video Setup Pipeline Entry forced!");
    }


    // [HOOK] In-Place Atomic 4-byte Patches for Display Subsystem Success & Pipeline Entry:
    // 1. Force Display Success Flag w8 = 1 at 0x408bb9d8 (mov w8, #1)
    

    // 2. NOP the display abort check at 0x408bb9dc (cbz w8) to enter Engine Startup Pipeline
    





    // [HOOK] 0x408bb9dc Display Abort Bypass: NOP the cbz w8 to enter the real engine startup pipeline!

    // =========================================================================
    // [RUN 470] The Master Breakthrough: NOP Display Abort Check at 0x408bb9dc
    // =========================================================================
    {
        uint8_t* site_abort = (uint8_t*)(g_main_base + 0x8bb9dcULL);
        mprotect((void*)((uintptr_t)site_abort & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t nop_abort = 0xd503201f; // nop
        memcpy(site_abort, &nop_abort, 4);
        __builtin___clear_cache((char*)site_abort, (char*)site_abort + 4);
        LOGI("[HOOK 470] 0x408bb9dc Display Abort Check NOPed -> Real Engine Pipeline UNLOCKED!");

    // [RUN 515] Force BinkWait (0x40152830) to ALWAYS return 0
    uintptr_t bwait_page = (g_main_base + 0x152830ULL) & ~0xFFFULL;
    mprotect((void*)bwait_page, 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC);
    *(uint32_t*)(g_main_base + 0x152830ULL) = 0x2a1f03e0U; // mov w0, wzr
    *(uint32_t*)(g_main_base + 0x152834ULL) = 0xd65f03c0U; // ret
    __builtin___clear_cache((char*)bwait_page, (char*)bwait_page + 0x1000);
    LOGI("[HOOK 515] >>> BINKWAIT FORCED TO ZERO! FRAME READY GATES PERMANENTLY UNLOCKED! <<<");

    // [RUN 521] Bypass Audio Renderer Failure -> Force jump to Video Track Setup (0x15621c)!
    uintptr_t aud_page = (g_main_base + 0x1561f0ULL) & ~0xFFFULL;
    mprotect((void*)aud_page, 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC);
    *(uint32_t*)(g_main_base + 0x1561f0ULL) = 0x1400000bU; // b 0x15621c
    __builtin___clear_cache((char*)aud_page, (char*)aud_page + 0x1000);
    LOGI("[HOOK 521] >>> AUDIO FAILURE BARRIER ANNIHILATED! FORCED FLOW INTO VIDEO TRACK! <<<");

    // [RUN 522] Force Engine Task Dispatcher -> Unconditional Jump to blr x8 (0x9e2a48)!
    uintptr_t task_page = (g_main_base + 0x9e2a24ULL) & ~0xFFFULL;
    mprotect((void*)task_page, 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC);
    *(uint32_t*)(g_main_base + 0x9e2a24ULL) = 0x14000009U; // b 0x9e2a48
    __builtin___clear_cache((char*)task_page, (char*)task_page + 0x1000);
    LOGI("[HOOK 522] >>> ENGINE TASK DISPATCHER UNLOCKED! FORCED FLOW INTO BLR X8 (0x9e2a54)! <<<");

    // =========================================================================
    // [RUN 472] DIRECT INJECTION INTO TRUE VIDEO PLAYER (0x00f9cb38 / UBI_LOGO)
    // =========================================================================
    // 1. Force branch at 0x408bc35c to jump directly into Video Setup (b 0x408bc930)
    {
        uint8_t* site_vjump = (uint8_t*)(g_main_base + 0x8bc35cULL);
        mprotect((void*)((uintptr_t)site_vjump & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        // [RUN 530 DISABLED] Let engine pass 0x8bc35c naturally into GameFix & TitleScreen
        LOGI("[RUN 530] 0x408bc35c left original (no forced jump to video).");
    }

    // 2. NOP the skip branch at 0x408bc92c (b 0x008bcb14)
    {
        uint8_t* site_vskip2 = (uint8_t*)(g_main_base + 0x8bc92cULL);
        mprotect((void*)((uintptr_t)site_vskip2 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        // [RUN 530 DISABLED] Leave 0x408bc92c original
        LOGI("[RUN 530] 0x408bc92c left original.");

    // =========================================================================
    // [RUN 476] DEFINITIVE VIDEO MANAGER OBJECT & ZERO-CRASH PLAYBACK LAUNCH
    // =========================================================================
    // 1. Populate Video Manager Singleton at 0x43a3e418 with self-referencing offset 0x28
    {
        uint8_t** slot_vm = (uint8_t**)(g_main_base + 0x3a3e418ULL);
        mprotect((void*)((uintptr_t)slot_vm & ~4095ULL), 4096, PROT_READ | PROT_WRITE);
        static void* s_mock_vm = nullptr;
        if (!s_mock_vm) {
            s_mock_vm = hle_heap_allocate(0x2000, 16);
            memset(s_mock_vm, 0, 0x2000);
            *(uint64_t*)((uint8_t*)s_mock_vm + 0x28) = (uint64_t)s_mock_vm;
        }
        // [RUN 530 DISABLED] Let engine allocate its real Video Manager Singleton
        LOGI("[RUN 530] Video Manager Singleton 0x43a3e418 left original.");
    }

    // 2. Restore 0x40f9ccec to 'ldr x0, [x8, #0x28]' so x0 receives valid s_mock_vm!
    {
        uint8_t* site_ccec = (uint8_t*)(g_main_base + 0xf9ccecULL);
        mprotect((void*)((uintptr_t)site_ccec & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t ldr_x0 = 0xf9401500; // ldr x0, [x8, #0x28]
        memcpy(site_ccec, &ldr_x0, 4);
        __builtin___clear_cache((char*)site_ccec, (char*)site_ccec + 4);
        LOGI("[HOOK 476] 0x40f9ccec restored to original 'ldr x0, [x8, #0x28]' -> x0 gets s_mock_vm!");
    }

    }

    }

    // [HOOK] Probe 0x408bb9d8 to inspect display flag

            // Install Null-Listener Guard for Event Dispatcher at 0x40a5e170
    uint8_t* site_a5e1 = (uint8_t*)(g_main_base + 0xa5e170ULL);
    uint8_t* tramp_a5e1 = (uint8_t*)(g_main_base + 0x1f3c6a0ULL);
    mprotect((void*)((uintptr_t)site_a5e1 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    mprotect((void*)((uintptr_t)tramp_a5e1 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    // Trampoline: if x0 == NULL, restore registers and return cleanly
    uint32_t t_code_a5e1[] = {
        0xf9400280, // 0:  ldr x0, [x20] (stolen)
        0xaa1303e1, // 4:  mov x1, x19 (stolen)
        0xb40000c0, // 8:  cbz x0, +24 (to offset 32: null_return)
        0xf9400008, // 12: ldr x8, [x0] (stolen)
        0xa9437bfd, // 16: ldp x29, x30, [sp, #0x30] (stolen)
        0x58000130, // 20: ldr x16, +36 (literal addr_normal at 56)
        0xd61f0200, // 24: br x16 (jump to 0x40a5e180)
        0xd503201f, // 28: nop
        // null_return (offset 32): clean epilogue and ret
        0xa9437bfd, // 32: ldp x29, x30, [sp, #0x30]
        0xa9424ff4, // 36: ldp x20, x19, [sp, #0x20]
        0xa94157f6, // 40: ldp x22, x21, [sp, #0x10]
        0xa8c45ff8, // 44: ldp x24, x23, [sp], #0x40
        0xd65f03c0, // 48: ret
        0xd503201f  // 52: nop (align 8)
    };
    memcpy(tramp_a5e1, t_code_a5e1, sizeof(t_code_a5e1));
    uint64_t addr_normal_a5e1 = g_main_base + 0xa5e180ULL;
    memcpy(tramp_a5e1 + 56, &addr_normal_a5e1, 8);
    __builtin___clear_cache((char*)tramp_a5e1, (char*)tramp_a5e1 + 64);

    // Patch site_a5e1 (16 bytes jump to tramp_a5e1)
    uint32_t jmp_a5e1[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_a5e1 = (uint64_t)tramp_a5e1;
    memcpy(site_a5e1, jmp_a5e1, 8);
    memcpy(site_a5e1 + 8, &val_tramp_a5e1, 8);
    __builtin___clear_cache((char*)site_a5e1, (char*)site_a5e1 + 16);
        LOGI("[HOOK] Null-Listener Guard installed at 0x40a5e170!");

    // [HOOK] Method-0x60 x24 Non-Null Guard at 0x40a13318
    uint8_t* site_a13318 = (uint8_t*)(g_main_base + 0xa13318ULL);
    uint8_t* tramp_a13318 = (uint8_t*)(g_main_base + 0x1f3c700ULL);
    mprotect((void*)((uintptr_t)site_a13318 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    mprotect((void*)((uintptr_t)tramp_a13318 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_a13318[] = {
        0x6b0802ff, // 0x00: cmp w23, w8 (stolen)
        0x540000c1, // 0x04: b.ne +24 (to offset 0x1c: skip_target)
        0xb40000b8, // 0x08: cbz x24, +20 (to offset 0x1c: skip_target)
        0xf9400308, // 0x0c: ldr x8, [x24] (stolen)
        0xaa1803e0, // 0x10: mov x0, x24 (stolen)
        0x580000f0, // 0x14: ldr x16, +28 (to literal target_normal at 0x30)
        0xd61f0200, // 0x18: br x16
        0x580000f0, // 0x1c: ldr x16, +28 (to literal target_skip at 0x38)
        0xd61f0200, // 0x20: br x16
        0xd503201f, // 0x24: nop
        0xd503201f, // 0x28: nop
        0xd503201f  // 0x2c: nop
    };
    memcpy(tramp_a13318, t_code_a13318, sizeof(t_code_a13318));
    uint64_t target_normal_a13318 = g_main_base + 0xa13328ULL;
    uint64_t target_skip_a13318   = g_main_base + 0xa13334ULL;
    memcpy(tramp_a13318 + 0x30, &target_normal_a13318, 8);
    memcpy(tramp_a13318 + 0x38, &target_skip_a13318, 8);
    __builtin___clear_cache((char*)tramp_a13318, (char*)tramp_a13318 + 0x40);

    uint32_t jmp_a13318[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_a13318 = (uint64_t)tramp_a13318;
    memcpy(site_a13318, jmp_a13318, 8);
    memcpy(site_a13318 + 8, &val_tramp_a13318, 8);
    __builtin___clear_cache((char*)site_a13318, (char*)site_a13318 + 16);
        LOGI("[HOOK] 0x40a13318 Method-0x60 x24 Non-Null Guard installed successfully!");

    // [HOOK] Tail-Call x22 Non-Null Guard at 0x40a47ad0 (4-byte B hook; preserves 0xa47a34 -> 0xa47ad0 branch target!)
    uint8_t* site_a47ad0 = (uint8_t*)(g_main_base + 0xa47ad0ULL);
    uint8_t* tramp_a47acc = (uint8_t*)(g_main_base + 0x1f3c780ULL);
    mprotect((void*)((uintptr_t)site_a47ad0 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    mprotect((void*)((uintptr_t)tramp_a47acc & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    int64_t d_go_a47 = (int64_t)tramp_a47acc - (int64_t)site_a47ad0;
    int64_t d_ret_a47 = (int64_t)(site_a47ad0 + 4) - (int64_t)(tramp_a47acc + 8);
    uint32_t b_go_a47 = 0x14000000u | (((uint32_t)(d_go_a47 >> 2)) & 0x03ffffffu);
    uint32_t b_ret_a47 = 0x14000000u | (((uint32_t)(d_ret_a47 >> 2)) & 0x03ffffffu);

    uint32_t t_code_a47acc[] = {
        0xb4000076, // 0x00: cbz x22, +12 (to offset 0x0c: null_return)
        0xf94002c8, // 0x04: ldr x8, [x22] (stolen from 0xa47ad0)
        b_ret_a47,  // 0x08: b 0x40a47ad4
        // null_return (offset 0x0c): restore frame and cleanly return!
        0xa9437bfd, // 0x0c: ldp x29, x30, [sp, #0x30]
        0xa9424ff4, // 0x10: ldp x20, x19, [sp, #0x20]
        0xa94157f6, // 0x14: ldp x22, x21, [sp, #0x10]
        0xa8c45ff8, // 0x18: ldp x24, x23, [sp], #0x40
        0xd65f03c0  // 0x1c: ret
    };
    memcpy(tramp_a47acc, t_code_a47acc, sizeof(t_code_a47acc));
    __builtin___clear_cache((char*)tramp_a47acc, (char*)tramp_a47acc + sizeof(t_code_a47acc));

    memcpy(site_a47ad0, &b_go_a47, 4);
    __builtin___clear_cache((char*)site_a47ad0, (char*)site_a47ad0 + 4);
    LOGI("[HOOK] 0x40a47ad0 4-byte B Tail-Call x22 Non-Null Guard installed (b_go=0x%08x, b_ret=0x%08x)!", b_go_a47, b_ret_a47);

    // [HOOK-564] Fallback 0xecf5ef4a Property Object (0x43388690) at 0x418f168c (replaces mov x8, xzr)
    {
        uint8_t* site_18f168c = (uint8_t*)(g_main_base + 0x18f168cULL);
        uint8_t* tramp_18f168c = (uint8_t*)mmap((void*)(g_main_base + 0x4080000ULL), 4096,
                                                PROT_READ | PROT_WRITE | PROT_EXEC,
                                                MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
        if (tramp_18f168c != MAP_FAILED && llabs((int64_t)tramp_18f168c - (int64_t)site_18f168c) < 0x7f00000LL) {
            mprotect((void*)((uintptr_t)site_18f168c & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
            int64_t d_go  = (int64_t)tramp_18f168c - (int64_t)site_18f168c;
            int64_t d_ret = (int64_t)(g_main_base + 0x18f15bcULL) - (int64_t)(tramp_18f168c + 4);
            uint32_t b_go  = 0x14000000u | (((uint32_t)(d_go >> 2)) & 0x03ffffffu);
            uint32_t b_ret = 0x14000000u | (((uint32_t)(d_ret >> 2)) & 0x03ffffffu);
            uint32_t t_code[2] = {
                0x58000048u, // 0x00: ldr x8, [pc, #8] -> 0x43388690
                b_ret        // 0x04: b 0x418f15bc
            };
            uint64_t prop_obj = g_main_base + 0x3388690ULL;
            memcpy(tramp_18f168c, t_code, sizeof(t_code));
            memcpy(tramp_18f168c + 8, &prop_obj, 8);
            __builtin___clear_cache((char*)tramp_18f168c, (char*)tramp_18f168c + 16);

            memcpy(site_18f168c, &b_go, 4);
            __builtin___clear_cache((char*)site_18f168c, (char*)site_18f168c + 4);
            LOGI("[HOOK-564] 0x418f168c Property 0xecf5ef4a Fallback (0x43388690) installed -> tramp=%p", tramp_18f168c);

    // [HOOK-567] Populate Dummy Wwise SoundBank Manager (0x435425d0) & guard 0x7b460 / 0x7b510 / 0x7b5d4
    if (tramp_18f168c != MAP_FAILED) {
        for (int k = 0; k < 64; ++k) s_dummy_bnk_vtbl_567[k] = (uint64_t)&dummy_wwise_ret0_567;
        memset(s_dummy_bnk_obj_567, 0, sizeof(s_dummy_bnk_obj_567));
        s_dummy_bnk_obj_567[0] = (uint64_t)s_dummy_bnk_vtbl_567;
        *(volatile uint64_t*)(g_main_base + 0x35425d0ULL) = (uint64_t)s_dummy_bnk_obj_567;

        struct WwiseGuard { uint64_t off; uint32_t ldr_insn; };
        WwiseGuard wguards[3] = {
            { 0x7b460ULL, 0xf9400280u }, // ldr x0, [x20]
            { 0x7b510ULL, 0xf94002a0u }, // ldr x0, [x21]
            { 0x7b5d4ULL, 0xf94002c0u }  // ldr x0, [x22]
        };
        uint64_t dummy_addr = (uint64_t)s_dummy_bnk_obj_567;
        for (int idx = 0; idx < 3; ++idx) {
            uint8_t* site = (uint8_t*)(g_main_base + wguards[idx].off);
            uint8_t* tr   = tramp_18f168c + 0x100 + idx * 0x20;
            if (llabs((int64_t)tr - (int64_t)site) < 0x7f00000LL) {
                mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
                int64_t d_go  = (int64_t)tr - (int64_t)site;
                int64_t d_ret = (int64_t)(site + 4) - (int64_t)(tr + 0x10);
                uint32_t b_go  = 0x14000000u | (((uint32_t)(d_go >> 2)) & 0x03ffffffu);
                uint32_t b_ret = 0x14000000u | (((uint32_t)(d_ret >> 2)) & 0x03ffffffu);
                uint32_t str_insn = (wguards[idx].ldr_insn & ~0x00400000u); // ldr -> str (bit22=0)
                uint32_t tc[6] = {
                    wguards[idx].ldr_insn, // 0x00: ldr x0, [x20/21/22]
                    0xb5000060u,           // 0x04: cbnz x0, +12 (to 0x10)
                    0x58000080u,           // 0x08: ldr x0, [pc, #16] (to 0x18: dummy_addr)
                    str_insn,              // 0x0c: str x0, [x20/21/22]
                    b_ret,                 // 0x10: b site+4
                    0xd503201fu            // 0x14: nop
                };
                memcpy(tr, tc, sizeof(tc));
                memcpy(tr + 0x18, &dummy_addr, 8);
                __builtin___clear_cache((char*)tr, (char*)tr + 0x20);
                memcpy(site, &b_go, 4);
                __builtin___clear_cache((char*)site, (char*)site + 4);
            }
        }
        LOGI("[HOOK-567] Dummy Wwise SoundBank Manager (0x435425d0 -> %p) & 3 guards installed!", s_dummy_bnk_obj_567);

        // [GUARD-570] Guard 0x40a8328c (locked) & 0x40a832dc (unlocked) when x25==NULL
        {
            struct Guard570Site { uint64_t off; uint32_t unlock_flag; uint32_t tramp_off; };
            Guard570Site gs[2] = {
                { 0xa8328cULL, 1u, 0x200u },
                { 0xa832dcULL, 0u, 0x240u }
            };
            uint64_t fn570 = (uint64_t)&guard_a8328c_570;
            uint32_t ldr_x25_post = *(volatile uint32_t*)(g_main_base + 0xa83314ULL);
            for (int gi = 0; gi < 2; ++gi) {
                uint8_t* site = (uint8_t*)(g_main_base + gs[gi].off);
                uint8_t* tr   = tramp_18f168c + gs[gi].tramp_off;
                uint32_t orig = *(volatile uint32_t*)site;
                if (orig == 0xaa1f03f9u && llabs((int64_t)tr - (int64_t)site) < 0x7f00000LL) {
                    mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
                    uint32_t mov_w3 = gs[gi].unlock_flag ? 0x52800023u : 0x2a1f03e3u;
                    uint32_t stub[12] = {
                        0xaa1603e0u,  // 0x00: mov x0, x22
                        0x2a1803e1u,  // 0x04: mov w1, w24
                        0x2a1403e2u,  // 0x08: mov w2, w20
                        mov_w3,       // 0x0c: mov w3, #1 or wzr
                        0x58000110u,  // 0x10: ldr x16, [pc, #32] -> 0x30
                        0xd63f0200u,  // 0x14: blr x16
                        0xa9447bfdu,  // 0x18: ldp x29, x30, [sp, #0x40]
                        0xa9434ff4u,  // 0x1c: ldp x20, x19, [sp, #0x30]
                        0xa94257f6u,  // 0x20: ldp x22, x21, [sp, #0x20]
                        0xa9415ff8u,  // 0x24: ldp x24, x23, [sp, #0x10]
                        ldr_x25_post, // 0x28: ldr x25, [sp], #0x50
                        0xd65f03c0u   // 0x2c: ret
                    };
                    memcpy(tr, stub, sizeof(stub));
                    memcpy(tr + 0x30, &fn570, 8);
                    __builtin___clear_cache((char*)tr, (char*)tr + 0x38);
                    int64_t d_go = (int64_t)tr - (int64_t)site;
                    uint32_t b_go = 0x14000000u | (((uint32_t)(d_go >> 2)) & 0x03ffffffu);
                    memcpy(site, &b_go, 4);
                    __builtin___clear_cache((char*)site, (char*)site + 4);
                    LOGI("[GUARD-570] Installed at 0x40%lx (unlock=%u) -> tr=%p",
                         (unsigned long)gs[gi].off, gs[gi].unlock_flag, tr);
                } else {
                    LOGW("[GUARD-570] Skipped 0x40%lx (orig=0x%08x)", (unsigned long)gs[gi].off, orig);
                }
            }
        }

        // [HOOK-572] Inject Dummy CAkAudioMgr at *(0x43528c20) & redirect 0x4008203c
        {
            uint64_t* p_audiomgr_slot = *(uint64_t**)(g_main_base + 0x3528c20ULL);
            if (p_audiomgr_slot && *p_audiomgr_slot == 0) {
                memset(s_dummy_audiomgr_572, 0, sizeof(s_dummy_audiomgr_572));
                *(uint32_t*)(s_dummy_audiomgr_572 + 0x20) = 0x10000u;
                *p_audiomgr_slot = (uint64_t)s_dummy_audiomgr_572;
                LOGI("[HOOK-572] Injected s_dummy_audiomgr_572 (%p) into *0x43528c20 (%p)",
                     s_dummy_audiomgr_572, p_audiomgr_slot);
            }
            uint64_t* p_regmgr_slot = *(uint64_t**)(g_main_base + 0x3528730ULL);
            if (p_regmgr_slot && *p_regmgr_slot == 0) {
                memset(s_dummy_regmgr_617, 0, sizeof(s_dummy_regmgr_617));
                *p_regmgr_slot = (uint64_t)s_dummy_regmgr_617;
                LOGI("[HOOK-617] Injected s_dummy_regmgr_617 (%p) into *0x43528730 (%p)",
                     s_dummy_regmgr_617, p_regmgr_slot);
            }
            uint8_t* site_8203c = (uint8_t*)(g_main_base + 0x8203cULL);
            uint8_t* tr_8203c   = tramp_18f168c + 0x280;
            uint32_t orig_8203c = *(volatile uint32_t*)site_8203c;
            if ((orig_8203c & 0xff0003ffu) == 0xd10003ffu &&
                llabs((int64_t)tr_8203c - (int64_t)site_8203c) < 0x7f00000LL) {
                mprotect((void*)((uintptr_t)site_8203c & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
                uint32_t j_code[2] = { 0x58000050u, 0xd61f0200u }; // ldr x16, [pc, #8]; br x16
                uint64_t fn_cmd = (uint64_t)&wwise_dummy_cmd_572;
                memcpy(tr_8203c, j_code, 8);
                memcpy(tr_8203c + 8, &fn_cmd, 8);
                __builtin___clear_cache((char*)tr_8203c, (char*)tr_8203c + 16);
                int64_t d_go = (int64_t)tr_8203c - (int64_t)site_8203c;
                uint32_t b_go = 0x14000000u | (((uint32_t)(d_go >> 2)) & 0x03ffffffu);
                memcpy(site_8203c, &b_go, 4);
                __builtin___clear_cache((char*)site_8203c, (char*)site_8203c + 4);
                LOGI("[HOOK-572] 0x4008203c Wwise CAkCmdQueue::Reserve -> wwise_dummy_cmd_572 (tr=%p)", tr_8203c);
            } else {
                LOGW("[HOOK-572] Skipped 0x4008203c (orig=0x%08x)", orig_8203c);
            }
        }

        // [GUARD-573] Guard x24==NULL at 0x40a360e4 (ldr w11, [x24, #8] -> 0x40a3613c)
        {
            uint8_t* site_e4 = (uint8_t*)(g_main_base + 0xa360e4ULL);
            uint8_t* tr_e4   = tramp_18f168c + 0x2a0;
            uint32_t orig_e4 = *(volatile uint32_t*)site_e4;
            if (orig_e4 == 0xb9400b0bu && llabs((int64_t)tr_e4 - (int64_t)site_e4) < 0x7f00000LL) {
                mprotect((void*)((uintptr_t)site_e4 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
                int64_t d_cont = (int64_t)(g_main_base + 0xa360e8ULL) - (int64_t)(tr_e4 + 8);
                int64_t d_skip = (int64_t)(g_main_base + 0xa3613cULL) - (int64_t)(tr_e4 + 12);
                uint32_t b_cont = 0x14000000u | (((uint32_t)(d_cont >> 2)) & 0x03ffffffu);
                uint32_t b_skip = 0x14000000u | (((uint32_t)(d_skip >> 2)) & 0x03ffffffu);
                uint32_t t_e4[4] = {
                    0xb4000078u, // 0x00: cbz x24, +12 (to 0x0c)
                    orig_e4,     // 0x04: ldr w11, [x24, #8]
                    b_cont,      // 0x08: b 0x40a360e8
                    b_skip       // 0x0c: b 0x40a3613c
                };
                memcpy(tr_e4, t_e4, sizeof(t_e4));
                __builtin___clear_cache((char*)tr_e4, (char*)tr_e4 + 16);
                int64_t d_go = (int64_t)tr_e4 - (int64_t)site_e4;
                uint32_t b_go = 0x14000000u | (((uint32_t)(d_go >> 2)) & 0x03ffffffu);
                memcpy(site_e4, &b_go, 4);
                __builtin___clear_cache((char*)site_e4, (char*)site_e4 + 4);
                LOGI("[GUARD-573] Installed cbz x24 guard at 0x40a360e4 -> tr=%p", tr_e4);
            } else {
                LOGW("[GUARD-573] Skipped 0x40a360e4 (orig=0x%08x)", orig_e4);
            }
        }
    }

    // [HOOK-565] Install global Property Lookup Hook at 0x40a21320
    {
        uint8_t* site_a21320 = (uint8_t*)(g_main_base + 0xa21320ULL);
        uint8_t* tramp_a21320 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                               MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
        mprotect((void*)((uintptr_t)site_a21320 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        memcpy(tramp_a21320, site_a21320, 16); // str x21,[sp,#-0x30]!; stp x20,x19; stp x29,x30; add x29,sp,#0x20
        uint32_t ret_jmp[2] = { 0x58000050u, 0xd61f0200u };
        uint64_t ret_addr = g_main_base + 0xa21330ULL;
        memcpy(tramp_a21320 + 16, ret_jmp, 8);
        memcpy(tramp_a21320 + 24, &ret_addr, 8);
        __builtin___clear_cache((char*)tramp_a21320, (char*)tramp_a21320 + 32);
        g_orig_a21320_tramp = tramp_a21320;

        uint64_t fn_hook = (uint64_t)&prop_lookup_hook_565;
        memcpy(site_a21320, ret_jmp, 8);
        memcpy(site_a21320 + 8, &fn_hook, 8);
        __builtin___clear_cache((char*)site_a21320, (char*)site_a21320 + 16);
        LOGI("[HOOK-565] 0x40a21320 Global Property Lookup Hook installed (orig_tramp=%p)!", g_orig_a21320_tramp);
    }
        } else {
            LOGW("[HOOK-564] Failed to map near trampoline (got=%p)", tramp_18f168c);
        }
    }

    // [NATIVE] Startup Task Barrier NOPs removed - Native Decompression Wait RESTORED!

    // [HOOK] Smart Pointer Ref-Count Old-Object NULL Guard at 0x40b0eea4
    uint8_t* site_b0eea4 = (uint8_t*)(g_main_base + 0xb0eea4ULL);
    uint8_t* tramp_b0eea4 = (uint8_t*)(g_main_base + 0x1f3c800ULL);
    mprotect((void*)((uintptr_t)site_b0eea4 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    mprotect((void*)((uintptr_t)tramp_b0eea4 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_b0eea4[] = {
        0xf9400a80, // 0x00: ldr x0, [x20, #0x10] (stolen)
        0xb4000100, // 0x04: cbz x0, +32 (to offset 0x24: null_skip_path)
        0x91003008, // 0x08: add x8, x0, #0xc (stolen)
        0x885ffd09, // 0x0c: ldaxr w9, [x8] (stolen)
        0x51000529, // 0x10: sub w9, w9, #0x1 (stolen)
        0x580000f0, // 0x14: ldr x16, +28 (literal target_normal at 0x30)
        0xd61f0200, // 0x18: br x16
        0xd503201f, // 0x1c: nop
        0xd503201f, // 0x20: nop
        // null_skip_path (offset 0x24): skip decrement and jump straight to store at 0x40b0eec8
        0x580000b0, // 0x24: ldr x16, +20 (literal target_skip at 0x38)
        0xd61f0200, // 0x28: br x16
        0xd503201f  // 0x2c: nop
    };
    memcpy(tramp_b0eea4, t_code_b0eea4, sizeof(t_code_b0eea4));
    uint64_t target_normal_b0eea4 = g_main_base + 0xb0eeb4ULL;
    uint64_t target_skip_b0eea4   = g_main_base + 0xb0eec8ULL;
    memcpy(tramp_b0eea4 + 0x30, &target_normal_b0eea4, 8);
    memcpy(tramp_b0eea4 + 0x38, &target_skip_b0eea4, 8);
    __builtin___clear_cache((char*)tramp_b0eea4, (char*)tramp_b0eea4 + 0x40);

    uint32_t jmp_b0eea4[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_b0eea4 = (uint64_t)tramp_b0eea4;
    memcpy(site_b0eea4, jmp_b0eea4, 8);
    memcpy(site_b0eea4 + 8, &val_tramp_b0eea4, 8);
    __builtin___clear_cache((char*)site_b0eea4, (char*)site_b0eea4 + 16);
        LOGI("[HOOK] 0x40b0eea4 Smart Pointer Ref-Count Guard installed successfully!");

    // [HOOK] Smart Pointer Ref-Count Old-Object NULL Guard 2 at 0x40b0ef7c
    uint8_t* site_b0ef7c = (uint8_t*)(g_main_base + 0xb0ef7cULL);
    uint8_t* tramp_b0ef7c = (uint8_t*)(g_main_base + 0x1f3c850ULL);
    mprotect((void*)((uintptr_t)site_b0ef7c & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    mprotect((void*)((uintptr_t)tramp_b0ef7c & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_b0ef7c[] = {
        0xf9400a80, // 0x00: ldr x0, [x20, #0x10] (stolen)
        0xb4000100, // 0x04: cbz x0, +32 (to offset 0x24: null_skip_path)
        0x91003008, // 0x08: add x8, x0, #0xc (stolen)
        0x885ffd09, // 0x0c: ldaxr w9, [x8] (stolen)
        0x51000529, // 0x10: sub w9, w9, #0x1 (stolen)
        0x580000f0, // 0x14: ldr x16, +28 (literal target_normal at 0x30)
        0xd61f0200, // 0x18: br x16
        0xd503201f, // 0x1c: nop
        0xd503201f, // 0x20: nop
        // null_skip_path (offset 0x24): jump straight to store at 0x40b0efa0
        0x580000b0, // 0x24: ldr x16, +20 (literal target_skip at 0x38)
        0xd61f0200, // 0x28: br x16
        0xd503201f  // 0x2c: nop
    };
    memcpy(tramp_b0ef7c, t_code_b0ef7c, sizeof(t_code_b0ef7c));
    uint64_t target_normal_b0ef7c = g_main_base + 0xb0ef8cULL;
    uint64_t target_skip_b0ef7c   = g_main_base + 0xb0efa0ULL;
    memcpy(tramp_b0ef7c + 0x30, &target_normal_b0ef7c, 8);
    memcpy(tramp_b0ef7c + 0x38, &target_skip_b0ef7c, 8);
    __builtin___clear_cache((char*)tramp_b0ef7c, (char*)tramp_b0ef7c + 0x40);

    uint32_t jmp_b0ef7c[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_b0ef7c = (uint64_t)tramp_b0ef7c;
    memcpy(site_b0ef7c, jmp_b0ef7c, 8);
    memcpy(site_b0ef7c + 8, &val_tramp_b0ef7c, 8);
    __builtin___clear_cache((char*)site_b0ef7c, (char*)site_b0ef7c + 16);
        LOGI("[HOOK] 0x40b0ef7c Smart Pointer Guard 2 installed successfully!");

    // ============================================================
    //  MATHEMATICALLY ALIGNED MASTER REF-COUNT GUARDS (9 Sites)
    // ============================================================
    struct MasterRefGuard {
        uint64_t site_off;
        uint64_t tramp_off;
        uint32_t insn_ldr;
    };

    MasterRefGuard g_master_guards[] = {
        { 0xb0f184ULL, 0x1f3c8a0ULL, 0xf9400f20 }, // Site 3
        { 0xb0f1c4ULL, 0x1f3c900ULL, 0xf9401320 }, // Site 4
        { 0xb0f2a8ULL, 0x1f3c960ULL, 0xf9400a80 }, // Site 5
        { 0xb0f380ULL, 0x1f3c9c0ULL, 0xf9400a80 }, // Site 6
        { 0xb0f458ULL, 0x1f3ca20ULL, 0xf9400a80 }, // Site 10
        { 0xb0f4f8ULL, 0x1f3ca80ULL, 0xf94047e0 }, // Site 11
        { 0xb0f6a4ULL, 0x1f3cae0ULL, 0xf9400a80 }, // Site 12
        { 0xb0f844ULL, 0x1f3cb40ULL, 0xf9400a80 }, // Site 13
        { 0xb0fbdcULL, 0x1f3cba0ULL, 0xf9408680 }  // Site 14 (0xb0fbdc: ldr x0, [x20, #0x108])
    };

    for (int i = 0; i < 8; ++i) {
        uint8_t* site = (uint8_t*)(g_main_base + g_master_guards[i].site_off);
        uint8_t* tramp = (uint8_t*)(g_main_base + g_master_guards[i].tramp_off);
        mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        mprotect((void*)((uintptr_t)tramp & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

        uint32_t t_code[] = {
            g_master_guards[i].insn_ldr, // 0x00: ldr x0, [...]
            0xd35efc08,                  // 0x04: lsr x8, x0, #30
            0xb4000148,                  // 0x08: cbz x8, +40 (to 0x30: skip_path)
            0x91003008,                  // 0x0c: add x8, x0, #0xc
            0x885ffd09,                  // 0x10: ldaxr w9, [x8]
            0x51000529,                  // 0x14: sub w9, w9, #0x1
            0x880afd09,                  // 0x18: stlxr w10, w9, [x8]
            0x35ffffaa,                  // 0x1c: cbnz w10, -12 (retry to 0x10)
            0x72005d3f,                  // 0x20: tst w9, #0xffffff
            0x54000061,                  // 0x24: b.ne +12 (to 0x30: skip destructor)
            0x580000d0,                  // 0x28: ldr x16, [pc, #24] (to 0x40: target_dtor)
            0xd61f0200,                  // 0x2c: br x16
            0x580000d0,                  // 0x30: ldr x16, [pc, #24] (to 0x48: target_skip)
            0xd61f0200,                  // 0x34: br x16
            0xd503201f,                  // 0x38: nop
            0xd503201f                   // 0x3c: nop
        };
        memcpy(tramp, t_code, sizeof(t_code));
        uint64_t target_dtor = g_main_base + g_master_guards[i].site_off + 0x20ULL;
        uint64_t target_skip = g_main_base + g_master_guards[i].site_off + 0x24ULL;
        memcpy(tramp + 0x40, &target_dtor, 8);
        memcpy(tramp + 0x48, &target_skip, 8);
        __builtin___clear_cache((char*)tramp, (char*)tramp + 0x50);

        uint32_t jmp[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_tramp = (uint64_t)tramp;
        memcpy(site, jmp, 8);
        memcpy(site + 8, &val_tramp, 8);
        __builtin___clear_cache((char*)site, (char*)site + 16);
    }

    // Dedicated Guard for Site B (0xb0f4d8)
    uint8_t* site_b = (uint8_t*)(g_main_base + 0xb0f4d8ULL);
    uint8_t* tramp_b = (uint8_t*)(g_main_base + 0x1f3cc00ULL);
    mprotect((void*)((uintptr_t)site_b & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    mprotect((void*)((uintptr_t)tramp_b & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_b[] = {
        0xb4000100, // 0x00: cbz x0, +32 (to offset 0x20: skip_target)
        0x91003008, // 0x04: add x8, x0, #0xc
        0x885ffd09, // 0x08: ldaxr w9, [x8]
        0x51000529, // 0x0c: sub w9, w9, #0x1
        0x880afd09, // 0x10: stlxr w10, w9, [x8]
        0x580000f0, // 0x14: ldr x16, +28 (target_normal at 0x30)
        0xd61f0200, // 0x18: br x16
        0xd503201f, // 0x1c: nop
        0x580000d0, // 0x20: ldr x16, +24 (target_skip at 0x38)
        0xd61f0200, // 0x24: br x16
        0xd503201f, // 0x28: nop
        0xd503201f  // 0x2c: nop
    };
    memcpy(tramp_b, t_code_b, sizeof(t_code_b));
    uint64_t target_normal_b = g_main_base + 0xb0f4e8ULL;
    uint64_t target_skip_b   = g_main_base + 0xb0f4f8ULL;
    memcpy(tramp_b + 0x30, &target_normal_b, 8);
    memcpy(tramp_b + 0x38, &target_skip_b, 8);
    __builtin___clear_cache((char*)tramp_b, (char*)tramp_b + 0x40);

    uint32_t jmp_b[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_b = (uint64_t)tramp_b;
    memcpy(site_b, jmp_b, 8);
    memcpy(site_b + 8, &val_tramp_b, 8);
    __builtin___clear_cache((char*)site_b, (char*)site_b + 16);

    // Dedicated Guard for Subsystem Setup x21 (0xba83dc) + Isolated TPIDR_EL0
    uint8_t* site_ba83dc = (uint8_t*)(g_main_base + 0xba83dcULL);
    uint8_t* tramp_ba83dc = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                           MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    mprotect((void*)((uintptr_t)site_ba83dc & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_ba83dc[] = {
        0xd35efea8, // 0x00: lsr x8, x21, #30
        0xb40001a8, // 0x04: cbz x8, +52 (to offset 0x38: null_skip_path)
        0xa9bf7be0, // 0x08: stp x0, x30, [sp, #-16]!
        0x58000230, // 0x0c: ldr x16, +68 (to offset 0x50: g_ac2_tls_resolver_addr)
        0xd63f0200, // 0x10: blr x16
        0xaa0003e8, // 0x14: mov x8, x0
        0xa8c17be0, // 0x18: ldp x0, x30, [sp], #16
        0xb9400ea9, // 0x1c: ldr w9, [x21, #0xc]
        0x8b000108, // 0x20: add x8, x8, x0
        0xf9403508, // 0x24: ldr x8, [x8, #0x68]
        0x580000d0, // 0x28: ldr x16, +24 (to offset 0x40: target_normal)
        0xd61f0200, // 0x2c: br x16
        0xd503201f, // 0x30: nop
        0xd503201f, // 0x34: nop
        0x58000090, // 0x38: ldr x16, +16 (to offset 0x48: target_skip)
        0xd61f0200  // 0x3c: br x16
    };
    memcpy(tramp_ba83dc, t_code_ba83dc, sizeof(t_code_ba83dc));
    uint64_t target_normal_ba83dc = g_main_base + 0xba83ecULL;
    uint64_t target_skip_ba83dc   = g_main_base + 0xba8480ULL;
    memcpy(tramp_ba83dc + 0x40, &target_normal_ba83dc, 8);
    memcpy(tramp_ba83dc + 0x48, &target_skip_ba83dc, 8);
    memcpy(tramp_ba83dc + 0x50, &g_ac2_tls_resolver_addr, 8);
    __builtin___clear_cache((char*)tramp_ba83dc, (char*)tramp_ba83dc + 0x58);

    uint32_t jmp_ba83dc[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_ba83dc = (uint64_t)tramp_ba83dc;
    memcpy(site_ba83dc, jmp_ba83dc, 8);
    memcpy(site_ba83dc + 8, &val_tramp_ba83dc, 8);
    __builtin___clear_cache((char*)site_ba83dc, (char*)site_ba83dc + 16);

    // Dedicated Guard for Factory Creator blr x8 at 0xb0fba4 [DIAG-743 id=5]
    uint8_t* site_fba4 = (uint8_t*)(g_main_base + 0xb0fba4ULL);
    uint8_t* tramp_fba4 = (uint8_t*)mmap(nullptr, 4096, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
    mprotect((void*)((uintptr_t)site_fba4 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    {
        uint32_t tc[24]{};
        int idx = 0;
        tc[idx++] = 0x2a1f03e0u; tc[idx++] = 0xaa1f03e1u;
        int i_cbz1 = idx++;
        tc[idx++] = 0xf9404908u;
        int i_cbz2 = idx++;
        tc[idx++] = 0xd63f0100u;
        int i_lok1 = idx++; tc[idx++] = 0xd61f0200u;
        int i_skip = idx;
        tc[idx++] = 0xa9bf47f0u;
        int i_lcnt = idx++;
        tc[idx++] = 0xb9400211u; tc[idx++] = 0x11000631u; tc[idx++] = 0xb9000211u;
        tc[idx++] = 0xa8c147f0u;
        tc[idx++] = 0xaa1f03e0u;
        int i_lok2 = idx++; tc[idx++] = 0xd61f0200u;
        if (idx & 1) tc[idx++] = 0xd503201fu;
        int l_ret = idx; idx += 2; int l_cnt = idx; idx += 2;
        tc[i_cbz1] = 0xb4000008u | (((uint32_t)(i_skip - i_cbz1) & 0x7ffffu) << 5);
        tc[i_cbz2] = 0xb4000008u | (((uint32_t)(i_skip - i_cbz2) & 0x7ffffu) << 5);
        tc[i_lok1] = 0x58000010u | (((uint32_t)(l_ret  - i_lok1) & 0x7ffffu) << 5);
        tc[i_lok2] = 0x58000010u | (((uint32_t)(l_ret  - i_lok2) & 0x7ffffu) << 5);
        tc[i_lcnt] = 0x58000010u | (((uint32_t)(l_cnt  - i_lcnt) & 0x7ffffu) << 5);
        uint64_t target_ret_fba4 = g_main_base + 0xb0fbb4ULL;
        uint64_t addr_cnt = (uint64_t)&g_guard_hits_743[5];
        memcpy(tramp_fba4, tc, (size_t)idx * 4);
        memcpy(tramp_fba4 + l_ret * 4, &target_ret_fba4, 8);
        memcpy(tramp_fba4 + l_cnt * 4, &addr_cnt, 8);
        __builtin___clear_cache((char*)tramp_fba4, (char*)tramp_fba4 + idx * 4);
    }

    uint32_t jmp_fba4[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_fba4 = (uint64_t)tramp_fba4;
    memcpy(site_fba4, jmp_fba4, 8);
    memcpy(site_fba4 + 8, &val_tramp_fba4, 8);
    __builtin___clear_cache((char*)site_fba4, (char*)site_fba4 + 16);

        LOGI("[HOOK] Factory Creator 0xb0fba4 Guard + Site 14 (0xb0fbdc) installed successfully!");
    // Dedicated Guard for Site 14 (0xb0fbdc) protecting against null x20
    uint8_t* site_fbdc = (uint8_t*)(g_main_base + 0xb0fbdcULL);
    uint8_t* tramp_fbdc = (uint8_t*)(g_main_base + 0x1f3cba0ULL);
    mprotect((void*)((uintptr_t)site_fbdc & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    mprotect((void*)((uintptr_t)tramp_fbdc & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_fbdc[] = {
        0xb40001f4, // 0x00: cbz x20, +0x3c (to 0x3c: null x20 -> 0x40b0fc44)
        0xf9408680, // 0x04: ldr x0, [x20, #0x108] (stolen)
        0xd35efc08, // 0x08: lsr x8, x0, #30
        0xb4000148, // 0x0c: cbz x8, +0x28 (to 0x34: bad x0 -> 0x40b0fc00)
        0x91003008, // 0x10: add x8, x0, #0xc
        0x885ffd09, // 0x14: ldaxr w9, [x8]
        0x51000529, // 0x18: sub w9, w9, #0x1
        0x880afd09, // 0x1c: stlxr w10, w9, [x8]
        0x35ffffaa, // 0x20: cbnz w10, -12 (to 0x14)
        0x72005d3f, // 0x24: tst w9, #0xffffff
        0x54000061, // 0x28: b.ne +0x0c (to 0x34: skip dtor -> 0x40b0fc00)
        // dtor target (0x2c) -> 0x40b0fbfc at 0x48
        0x580000f0, // 0x2c: ldr x16, [pc, #0x1c]
        0xd61f0200, // 0x30: br x16
        // skip dtor target (0x34) -> 0x40b0fc00 at 0x50
        0x580000f0, // 0x34: ldr x16, [pc, #0x1c]
        0xd61f0200, // 0x38: br x16
        // null x20 exit (0x3c) -> 0x40b0fc44 at 0x58
        0x580000f0, // 0x3c: ldr x16, [pc, #0x1c]
        0xd61f0200, // 0x40: br x16
        0xd503201f  // 0x44: nop
    };
    memcpy(tramp_fbdc, t_code_fbdc, sizeof(t_code_fbdc));
    uint64_t target_dtor_fbdc = g_main_base + 0xb0fbfcULL;
    uint64_t target_skip_fbdc = g_main_base + 0xb0fc00ULL;
    uint64_t target_exit_fbdc = g_main_base + 0xb0fc44ULL;
    memcpy(tramp_fbdc + 0x48, &target_dtor_fbdc, 8);
    memcpy(tramp_fbdc + 0x50, &target_skip_fbdc, 8);
    memcpy(tramp_fbdc + 0x58, &target_exit_fbdc, 8);
    __builtin___clear_cache((char*)tramp_fbdc, (char*)tramp_fbdc + 0x60);

    uint32_t jmp_fbdc[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_fbdc = (uint64_t)tramp_fbdc;
    memcpy(site_fbdc, jmp_fbdc, 8);
    memcpy(site_fbdc + 8, &val_tramp_fbdc, 8);
    __builtin___clear_cache((char*)site_fbdc, (char*)site_fbdc + 16);


    // [RUN 556 RESTORED] Second Task Barrier Call at 0x40b0fb54 -> bl 0xa626c8 (Wait for DataNX.forge load!)
    {
        uint8_t* site_b54 = (uint8_t*)(g_main_base + 0xb0fb54ULL);
        mprotect((void*)((uintptr_t)site_b54 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t orig_b54 = 0x97fd4add; // bl 0xa626c8
        memcpy(site_b54, &orig_b54, 4);
        __builtin___clear_cache((char*)site_b54, (char*)site_b54 + 4);
        LOGI("[RUN 556] Restored Task Barrier bl 0xa626c8 at 0x40b0fb54!");
    }

    // [RUN 557] Twin Null Factory & x20 Guards at 0x40b0fc90 & 0x40b0fcc8 (mirrors 0xb0fba4 & 0xb0fbdc)
    {
        uint8_t* site_fc90 = (uint8_t*)(g_main_base + 0xb0fc90ULL);
        static uint8_t* s_tramp_fc90 = nullptr;
        if (!s_tramp_fc90) s_tramp_fc90 = (uint8_t*)mmap(nullptr, 4096, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site_fc90 & ~4095ULL), 4096, PROT_READ|PROT_WRITE|PROT_EXEC);
        uint32_t t_fc90[24]{};
        int idx = 0;
        t_fc90[idx++] = 0x2a1f03e0u; t_fc90[idx++] = 0xaa1f03e1u;
        int i_cbz1 = idx++;
        t_fc90[idx++] = 0xf9404908u;
        int i_cbz2 = idx++;
        t_fc90[idx++] = 0xd63f0100u;
        int i_lok1 = idx++; t_fc90[idx++] = 0xd61f0200u;
        int i_skip = idx;
        t_fc90[idx++] = 0xa9bf47f0u;
        int i_lcnt = idx++;
        t_fc90[idx++] = 0xb9400211u; t_fc90[idx++] = 0x11000631u; t_fc90[idx++] = 0xb9000211u;
        t_fc90[idx++] = 0xa8c147f0u;
        t_fc90[idx++] = 0xaa1f03e0u;
        int i_lok2 = idx++; t_fc90[idx++] = 0xd61f0200u;
        if (idx & 1) t_fc90[idx++] = 0xd503201fu;
        int l_ret = idx; idx += 2; int l_cnt = idx; idx += 2;
        t_fc90[i_cbz1] = 0xb4000008u | (((uint32_t)(i_skip - i_cbz1) & 0x7ffffu) << 5);
        t_fc90[i_cbz2] = 0xb4000008u | (((uint32_t)(i_skip - i_cbz2) & 0x7ffffu) << 5);
        t_fc90[i_lok1] = 0x58000010u | (((uint32_t)(l_ret  - i_lok1) & 0x7ffffu) << 5);
        t_fc90[i_lok2] = 0x58000010u | (((uint32_t)(l_ret  - i_lok2) & 0x7ffffu) << 5);
        t_fc90[i_lcnt] = 0x58000010u | (((uint32_t)(l_cnt  - i_lcnt) & 0x7ffffu) << 5);
        uint64_t ret_fca0 = g_main_base + 0xb0fca0ULL;
        uint64_t addr_cnt = (uint64_t)&g_guard_hits_743[6];
        memcpy(s_tramp_fc90, t_fc90, (size_t)idx * 4);
        memcpy(s_tramp_fc90 + l_ret * 4, &ret_fca0, 8);
        memcpy(s_tramp_fc90 + l_cnt * 4, &addr_cnt, 8);
        __builtin___clear_cache((char*)s_tramp_fc90, (char*)s_tramp_fc90 + idx * 4);
        uint32_t jmp_fc90[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_fc90 = (uint64_t)s_tramp_fc90;
        memcpy(site_fc90, jmp_fc90, 8);
        memcpy(site_fc90 + 8, &val_fc90, 8);
        __builtin___clear_cache((char*)site_fc90, (char*)site_fc90 + 16);
    }
    {
        uint8_t* site_fcc8 = (uint8_t*)(g_main_base + 0xb0fcc8ULL);
        static uint8_t* s_tramp_fcc8 = nullptr;
        if (!s_tramp_fcc8) s_tramp_fcc8 = (uint8_t*)mmap(nullptr, 4096, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site_fcc8 & ~4095ULL), 4096, PROT_READ|PROT_WRITE|PROT_EXEC);
        uint32_t t_fcc8[] = {
            0xb40001f4, // 0x00: cbz x20, +0x3c (to 0x3c: null x20 -> 0x40b0fd28)
            0xf9408680, // 0x04: ldr x0, [x20, #0x108] (stolen)
            0xd35efc08, // 0x08: lsr x8, x0, #30
            0xb4000148, // 0x0c: cbz x8, +0x28 (to 0x34: skip_dtor -> 0x40b0fcec)
            0x91003008, // 0x10: add x8, x0, #0xc (stolen)
            0x885ffd09, // 0x14: ldaxr w9, [x8] (stolen)
            0x51000529, // 0x18: sub w9, w9, #0x1 (stolen)
            0x880afd09, // 0x1c: stlxr w10, w9, [x8]
            0x35ffffaa, // 0x20: cbnz w10, -12 (to 0x14)
            0x72005d3f, // 0x24: tst w9, #0xffffff
            0x54000061, // 0x28: b.ne +0x0c (to 0x34: skip_dtor)
            0x580000f0, // 0x2c: ldr x16, [pc, #0x1c] (0x48: 0x40b0fce8)
            0xd61f0200, // 0x30: br x16
            0x580000f0, // 0x34: ldr x16, [pc, #0x1c] (0x50: 0x40b0fcec)
            0xd61f0200, // 0x38: br x16
            0x580000f0, // 0x3c: ldr x16, [pc, #0x1c] (0x58: 0x40b0fd28)
            0xd61f0200, // 0x40: br x16
            0xd503201f  // 0x44: nop
        };
        memcpy(s_tramp_fcc8, t_fcc8, sizeof(t_fcc8));
        uint64_t ret_fce8 = g_main_base + 0xb0fce8ULL;
        uint64_t ret_fcec = g_main_base + 0xb0fcecULL;
        uint64_t ret_fd28 = g_main_base + 0xb0fd28ULL;
        memcpy(s_tramp_fcc8 + 0x48, &ret_fce8, 8);
        memcpy(s_tramp_fcc8 + 0x50, &ret_fcec, 8);
        memcpy(s_tramp_fcc8 + 0x58, &ret_fd28, 8);
        __builtin___clear_cache((char*)s_tramp_fcc8, (char*)s_tramp_fcc8 + 0x60);
        uint32_t jmp_fcc8[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_fcc8 = (uint64_t)s_tramp_fcc8;
        memcpy(site_fcc8, jmp_fcc8, 8);
        memcpy(site_fcc8 + 8, &val_fcc8, 8);
        __builtin___clear_cache((char*)site_fcc8, (char*)site_fcc8 + 16);
        LOGI("[RUN 557] Installed twin factory & x20 guards at 0x40b0fc90 & 0x40b0fcc8!");
    }

    // [HOOK] Null Resource Guard at 0x40a12bc4
    uint8_t* site_a12bc4 = (uint8_t*)(g_main_base + 0xa12bc4ULL);
    uint8_t* tramp_a12bc4 = (uint8_t*)(g_main_base + 0x1f3cde0ULL);
    mprotect((void*)((uintptr_t)site_a12bc4 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    mprotect((void*)((uintptr_t)tramp_a12bc4 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_a12bc4[] = {
        0xf942ffe8, // 0x00: ldr x8, [sp, #0x5f8] (stolen)
        0xf90057e8, // 0x04: str x8, [sp, #0xa8] (stolen)
        0xb40000e8, // 0x08: cbz x8, +28 (to offset 0x24: null_skip_exit)
        0x79402508, // 0x0c: ldrh w8, [x8, #0x12] (stolen)
        0xf9404bf7, // 0x10: ldr x23, [sp, #0x90] (stolen from 0xa12bd0)
        0x580000f0, // 0x14: ldr x16, [pc, #28] (to 0x30: target_normal_a12bc4)
        0xd61f0200, // 0x18: br x16
        0xd503201f, // 0x1c: nop
        0xd503201f, // 0x20: nop
        // null_skip_exit (offset 0x24):
        0x580000b0, // 0x24: ldr x16, [pc, #20] (to 0x38: target_skip_a12bc4)
        0xd61f0200, // 0x28: br x16
        0xd503201f  // 0x2c: nop
    };
    memcpy(tramp_a12bc4, t_code_a12bc4, sizeof(t_code_a12bc4));
    uint64_t target_normal_a12bc4 = g_main_base + 0xa12bd4ULL;
    uint64_t target_skip_a12bc4   = g_main_base + 0xa12dbcULL;
    memcpy(tramp_a12bc4 + 0x30, &target_normal_a12bc4, 8);
    memcpy(tramp_a12bc4 + 0x38, &target_skip_a12bc4, 8);
    __builtin___clear_cache((char*)tramp_a12bc4, (char*)tramp_a12bc4 + 0x40);

    uint32_t jmp_a12bc4[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_a12bc4 = (uint64_t)tramp_a12bc4;
    memcpy(site_a12bc4, jmp_a12bc4, 8);
    memcpy(site_a12bc4 + 8, &val_tramp_a12bc4, 8);
    __builtin___clear_cache((char*)site_a12bc4, (char*)site_a12bc4 + 16);

            LOGI("[HOOK] 0x40a12bc4 Null Resource Guard installed successfully!");

    // [HOOK 593] Full Pointer Range Guard at 0x40adbbc0 (x23 in [0x40000000, 0x10000000000))
    {
        uint8_t* site_adbbc0 = (uint8_t*)(g_main_base + 0xadbbc0ULL);
        static uint8_t* s_tramp_adbbc0 = nullptr;
        if (!s_tramp_adbbc0) {
            s_tramp_adbbc0 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                            MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        }
        mprotect((void*)((uintptr_t)site_adbbc0 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t t_adbbc0[] = {
            0xd368fef0, // 0x00: lsr x16, x23, #40
            0xb5000170, // 0x04: cbnz x16, +44 (to 0x30: target_end)
            0xd35efef0, // 0x08: lsr x16, x23, #30
            0xb4000130, // 0x0c: cbz x16, +36 (to 0x30: target_end)
            0xb94006ea, // 0x10: ldr w10, [x23, #0x4] (stolen 0xadbbc0)
            0x6b0a013f, // 0x14: cmp w9, w10          (stolen 0xadbbc4)
            0x3a419944, // 0x18: ccmn w10, #1, #4, ls (stolen 0xadbbc8)
            0x540000e0, // 0x1c: b.eq +28             (to 0x38: target_loop)
            0x58000110, // 0x20: ldr x16, [pc, #32]   (to 0x40: target_cont)
            0xd61f0200, // 0x24: br x16
            0xd503201f, // 0x28: nop
            0xd503201f, // 0x2c: nop
            0x580000d0, // 0x30: ldr x16, [pc, #24]   (to 0x48: target_end)
            0xd61f0200, // 0x34: br x16
            0x580000d0, // 0x38: ldr x16, [pc, #24]   (to 0x50: target_loop)
            0xd61f0200  // 0x3c: br x16
        };
        memcpy(s_tramp_adbbc0, t_adbbc0, sizeof(t_adbbc0));
        uint64_t t_cont = g_main_base + 0xadbbd0ULL;
        uint64_t t_end  = g_main_base + 0xadbc78ULL;
        uint64_t t_loop = g_main_base + 0xadbbb4ULL;
        memcpy(s_tramp_adbbc0 + 0x40, &t_cont, 8);
        memcpy(s_tramp_adbbc0 + 0x48, &t_end, 8);
        memcpy(s_tramp_adbbc0 + 0x50, &t_loop, 8);
        __builtin___clear_cache((char*)s_tramp_adbbc0, (char*)s_tramp_adbbc0 + 0x58);
        uint32_t jmp_adbbc0[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_t = (uint64_t)s_tramp_adbbc0;
        memcpy(site_adbbc0, jmp_adbbc0, 8);
        memcpy(site_adbbc0 + 8, &val_t, 8);
        __builtin___clear_cache((char*)site_adbbc0, (char*)site_adbbc0 + 16);
        LOGI("[HOOK 593] 0x40adbbc0 Full Pointer Guard installed!");
    }

    // [HOOK 690] Free() Next-Chunk Pointer Range Guard at 0x409d3904
    {
        uint8_t* site_9d3904 = (uint8_t*)(g_main_base + 0x9d3904ULL);
        static uint8_t* s_tramp_9d3904 = nullptr;
        if (!s_tramp_9d3904) {
            s_tramp_9d3904 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                            MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        }
        mprotect((void*)((uintptr_t)site_9d3904 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t t_9d3904[] = {
            0xd368fef0, // 0x00: lsr x16, x23, #40
            0xb50001b0, // 0x04: cbnz x16, +0x34 (0x38: bad_ptr)
            0xd35efef0, // 0x08: lsr x16, x23, #30
            0xb4000170, // 0x0c: cbz x16, +0x2c (0x38: bad_ptr)
            0xf2400aff, // 0x10: tst x23, #0x7
            0x54000121, // 0x14: b.ne +0x24 (0x38: bad_ptr)
            0xf94006ea, // 0x18: ldr x10, [x23, #0x8] (stolen 0x9d3904)
            0x360000ea, // 0x1c: tbz w10, #0x0, +0x1c (0x38: bad_ptr)
            0x3708010a, // 0x20: tbnz w10, #0x1, +0x20 (0x40: target_984)
            0xf9404668, // 0x24: ldr x8, [x19, #0x88] (stolen 0x9d3910)
            0x58000110, // 0x28: ldr x16, [pc, #0x20] (0x48: target_cont)
            0xd61f0200, // 0x2c: br x16
            0xd503201f, // 0x30: nop
            0xd503201f, // 0x34: nop
            0x580000d0, // 0x38: ldr x16, [pc, #0x18] (0x50: target_end)
            0xd61f0200, // 0x3c: br x16
            0x580000d0, // 0x40: ldr x16, [pc, #0x18] (0x58: target_984)
            0xd61f0200  // 0x44: br x16
        };
        memcpy(s_tramp_9d3904, t_9d3904, sizeof(t_9d3904));
        uint64_t t_cont = g_main_base + 0x9d3914ULL;
        uint64_t t_end  = g_main_base + 0x9d3b18ULL;
        uint64_t t_984  = g_main_base + 0x9d3984ULL;
        memcpy(s_tramp_9d3904 + 0x48, &t_cont, 8);
        memcpy(s_tramp_9d3904 + 0x50, &t_end, 8);
        memcpy(s_tramp_9d3904 + 0x58, &t_984, 8);
        __builtin___clear_cache((char*)s_tramp_9d3904, (char*)s_tramp_9d3904 + 0x60);
        uint32_t jmp_9d3904[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_t = (uint64_t)s_tramp_9d3904;
        memcpy(site_9d3904, jmp_9d3904, 8);
        memcpy(site_9d3904 + 8, &val_t, 8);
        __builtin___clear_cache((char*)site_9d3904, (char*)site_9d3904 + 16);
        LOGI("[HOOK 690] 0x409d3904 Free() Pointer Guard installed!");
    }

    // [HOOK 691-A] Allocator page-table lookup range guard at 0x409d04c0 (x8 in [0x40000000, 0x8000000000))
    {
        uint8_t* site_9d04c0 = (uint8_t*)(g_main_base + 0x9d04c0ULL);
        static uint8_t* s_tramp_9d04c0 = nullptr;
        if (!s_tramp_9d04c0) {
            s_tramp_9d04c0 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                            MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        }
        mprotect((void*)((uintptr_t)site_9d04c0 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t t_9d04c0[] = {
            0xd367fd10, // 0x00: lsr x16, x8, #39
            0xb5000170, // 0x04: cbnz x16, +0x2c (0x30: target_520)
            0xd35efd10, // 0x08: lsr x16, x8, #30
            0xb4000130, // 0x0c: cbz x16, +0x24 (0x30: target_520)
            0xd358fd0a, // 0x10: lsr x10, x8, #24         (stolen 0x9d04c0)
            0x8b2a4e6d, // 0x14: add x13, x19, w10, uxtw #3 (stolen 0x9d04c4)
            0xf941bdae, // 0x18: ldr x14, [x13, #0x378]   (stolen 0x9d04c8)
            0xb40000ae, // 0x1c: cbz x14, +0x14 (0x30: target_520)
            0x58000110, // 0x20: ldr x16, [pc, #0x20]     (0x40: t_cont)
            0xd61f0200, // 0x24: br x16
            0xd503201f, // 0x28: nop
            0xd503201f, // 0x2c: nop
            0x580000d0, // 0x30: ldr x16, [pc, #0x18]     (0x48: t_520)
            0xd61f0200, // 0x34: br x16
            0xd503201f, // 0x38: nop
            0xd503201f  // 0x3c: nop
        };
        memcpy(s_tramp_9d04c0, t_9d04c0, sizeof(t_9d04c0));
        uint64_t t_cont = g_main_base + 0x9d04d0ULL;
        uint64_t t_520  = g_main_base + 0x9d0520ULL;
        memcpy(s_tramp_9d04c0 + 0x40, &t_cont, 8);
        memcpy(s_tramp_9d04c0 + 0x48, &t_520, 8);
        __builtin___clear_cache((char*)s_tramp_9d04c0, (char*)s_tramp_9d04c0 + 0x50);
        uint32_t jmp_9d04c0[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_t = (uint64_t)s_tramp_9d04c0;
        memcpy(site_9d04c0, jmp_9d04c0, 8);
        memcpy(site_9d04c0 + 8, &val_t, 8);
        __builtin___clear_cache((char*)site_9d04c0, (char*)site_9d04c0 + 16);
        LOGI("[HOOK 691-A] 0x409d04c0 Allocator Table Guard installed!");
    }

    // [HOOK 713-A] Smart Selective Occlusion Guard at 0x40c56e9c..0x40c56eac
    {
        uint64_t base = g_main_base;
        uint8_t* site = (uint8_t*)(base + 0xc56e9cULL);
        uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

        auto fn_occ_guard = +[](uint64_t x27, uint64_t x8, uint64_t x20, uint64_t x22, uint64_t x25, uint64_t qrec) -> uint32_t {
            (void)x25;
            auto valid_ptr = [](uint64_t p) -> bool { return p >= 0x40000000ULL && p < 0x8000000000ULL; };
            uint64_t arr = valid_ptr(x22) ? *(const uint64_t*)(x22 + 0x4b8ULL) : 0ULL;
            uint32_t slot = valid_ptr(qrec) ? *(const uint32_t*)(qrec + 0x2cULL) : 0u;
            uint32_t arr_val = valid_ptr(arr) ? *(const uint32_t*)(arr + ((uint64_t)slot << 2)) : 0u;
            uint64_t q_samples = 0ULL;
            bool q_valid = false;
            if (valid_ptr(qrec)) {
                uint64_t cobj = *(const uint64_t*)(qrec + 0x10ULL);
                if (valid_ptr(cobj)) {
                    uint64_t buf = *(const uint64_t*)(cobj + 0x08ULL);
                    uint64_t off0 = *(const uint64_t*)(cobj + 0x10ULL);
                    if (valid_ptr(buf)) {
                        uint64_t base_cpu = *(const uint64_t*)(buf + 0x60ULL);
                        uint32_t slot32 = *(const uint32_t*)(qrec + 0x18ULL);
                        uint64_t q_addr = base_cpu + ((uint64_t)slot32 << 5) + off0;
                        if (valid_ptr(base_cpu) && valid_ptr(q_addr)) {
                            q_samples = *(const uint64_t*)q_addr;
                            q_valid = true;
                            static int s_qdbg = 0;
                            if (s_qdbg < 8) {
                                s_qdbg++;
                                LOGI("[OCC-QADDR #%d] q_addr=0x%llx q_samples=%llu arr_val=%u",
                                     s_qdbg, (unsigned long long)q_addr, (unsigned long long)q_samples, arr_val);
                            }
                        }
                    }
                }
            }
            uint32_t w9_orig = (arr_val > 0u || (q_valid && q_samples > 0ULL)) ? 1u : (!q_valid && !valid_ptr(arr) ? 1u : 0u);

            uint32_t f0_bits = valid_ptr(x27) ? *(const uint32_t*)x27 : 0u;
            uint64_t vt8     = valid_ptr(x8)  ? *(const uint64_t*)x8  : 0ULL;
            uint64_t d8      = valid_ptr(x27) ? *(const uint64_t*)(x27 + 0xd8ULL) : 0ULL;
            uint32_t w24     = valid_ptr(x20) ? *(const uint32_t*)(x20 + 0x28ULL) : 0u;
            uint32_t fno     = valid_ptr(x22) ? *(const uint32_t*)(x22 + 0x4b0ULL) : 0u;

            struct VisEntry { uint64_t ptr; uint32_t pass_cnt; uint32_t last_f; };
            static VisEntry s_vis[4096]{};
            struct OccCat { uint64_t vt8, d8; uint32_t f0_bits, w24, pass, cull, guarded; };
            static OccCat s_cats[64]{};
            static int s_num_cats = 0;
            static uint32_t s_last_dump_f = 0;
            static volatile int s_spin = 0;
            while (__sync_lock_test_and_set(&s_spin, 1)) {}

            uint32_t h = (uint32_t)(((x27 >> 4) * 11400714819323198485ULL) >> 52) & 4095u;
            bool was_visible = false;
            if (valid_ptr(x27)) {
                if (w9_orig > 0) {
                    int empty_i = -1;
                    for (uint32_t st = 0; st < 16; st++) {
                        uint32_t idx = (h + st) & 4095u;
                        if (s_vis[idx].ptr == x27) {
                            s_vis[idx].pass_cnt++;
                            s_vis[idx].last_f = fno;
                            was_visible = true;
                            break;
                        }
                        if (s_vis[idx].ptr == 0 && empty_i < 0) empty_i = (int)idx;
                    }
                    if (!was_visible && empty_i >= 0) {
                        s_vis[empty_i] = {x27, 1u, fno};
                        was_visible = true;
                    }
                } else {
                    for (uint32_t st = 0; st < 16; st++) {
                        uint32_t idx = (h + st) & 4095u;
                        if (s_vis[idx].ptr == x27) {
                            was_visible = (s_vis[idx].pass_cnt >= 1u) && (fno <= s_vis[idx].last_f + 3u);
                            break;
                        }
                        if (s_vis[idx].ptr == 0) break;
                    }
                }
            }

            bool is_static_room = ((w24 == 1u || w24 == 3u) && (d8 & 0xffULL) == 0x21ULL && f0_bits >= 0x43480000u && f0_bits <= 0x45800000u);
            uint32_t ret = (w9_orig > 0) ? w9_orig : ((!is_static_room || was_visible) ? 1u : 0u);

            int ci_cat = -1;
            for (int i = 0; i < s_num_cats; i++) {
                if (s_cats[i].vt8 == vt8 && (s_cats[i].d8 & 0xffULL) == (d8 & 0xffULL) &&
                    s_cats[i].f0_bits == f0_bits && s_cats[i].w24 == w24) {
                    ci_cat = i;
                    break;
                }
            }
            if (ci_cat < 0 && s_num_cats < 64) {
                ci_cat = s_num_cats++;
                s_cats[ci_cat] = {vt8, d8, f0_bits, w24, 0, 0, 0};
            }
            if (ci_cat >= 0) {
                if (w9_orig > 0) s_cats[ci_cat].pass++;
                else if (ret > 0) s_cats[ci_cat].guarded++;
                else s_cats[ci_cat].cull++;
            }
            if (fno >= 600 && (((fno % 100) == 0 && fno <= 2000) || (fno % 300) == 0) && fno != s_last_dump_f) {
                s_last_dump_f = fno;
                LOGI("[OCC-GUARD-713 f=%u cats=%d]", fno, s_num_cats);
                for (int i = 0; i < s_num_cats; i++) {
                    LOGI("  [%02d] vt8=0x%llx d8=0x%llx f0=0x%08x w24=%u pass=%u guard=%u cull=%u",
                         i, (unsigned long long)s_cats[i].vt8, (unsigned long long)s_cats[i].d8,
                         s_cats[i].f0_bits, s_cats[i].w24,
                         s_cats[i].pass, s_cats[i].guarded, s_cats[i].cull);
                }
            }
            __sync_lock_release(&s_spin);
            return ret;
        };

        auto enc_stp = [](uint32_t rt1, uint32_t rt2, int imm_bytes) -> uint32_t {
            uint32_t imm7 = ((uint32_t)(imm_bytes / 8)) & 0x7fu;
            return 0xa90003e0u | (imm7 << 15) | (rt2 << 10) | rt1;
        };
        auto enc_ldp = [](uint32_t rt1, uint32_t rt2, int imm_bytes) -> uint32_t {
            uint32_t imm7 = ((uint32_t)(imm_bytes / 8)) & 0x7fu;
            return 0xa94003e0u | (imm7 << 15) | (rt2 << 10) | rt1;
        };
        auto enc_q_stp = [](uint32_t qt1, uint32_t qt2, int imm_bytes) -> uint32_t {
            uint32_t imm7 = ((uint32_t)(imm_bytes / 16)) & 0x7fu;
            return 0xad0003e0u | (imm7 << 15) | (qt2 << 10) | qt1;
        };
        auto enc_q_ldp = [](uint32_t qt1, uint32_t qt2, int imm_bytes) -> uint32_t {
            uint32_t imm7 = ((uint32_t)(imm_bytes / 16)) & 0x7fu;
            return 0xad4003e0u | (imm7 << 15) | (qt2 << 10) | qt1;
        };

        uint32_t code[64]{};
        int idx = 0;
        code[idx++] = 0xd10443ffu; // sub sp, sp, #0x110
        for (int i = 0; i < 8; i++) code[idx++] = enc_stp((uint32_t)(i * 2), (uint32_t)(i * 2 + 1), i * 16);
        code[idx++] = enc_stp(29, 30, 0x80);
        for (int i = 0; i < 4; i++) code[idx++] = enc_q_stp((uint32_t)(i * 2), (uint32_t)(i * 2 + 1), 0x90 + i * 16);

        code[idx++] = 0xaa1b03e0u; // mov x0, x27
        code[idx++] = 0xaa0803e1u; // mov x1, x8
        code[idx++] = 0xaa1403e2u; // mov x2, x20
        code[idx++] = 0xaa1603e3u; // mov x3, x22
        code[idx++] = 0xaa1903e4u; // mov x4, x25
        code[idx++] = 0xaa0903e5u; // mov x5, x9
        int idx_ldr_fn = idx++;
        code[idx++] = 0xd63f0200u; // blr x16
        code[idx++] = 0x2a0003f1u; // mov w17, w0

        for (int i = 0; i < 4; i++) code[idx++] = enc_q_ldp((uint32_t)(i * 2), (uint32_t)(i * 2 + 1), 0x90 + i * 16);
        code[idx++] = enc_ldp(29, 30, 0x80);
        for (int i = 0; i < 8; i++) code[idx++] = enc_ldp((uint32_t)(i * 2), (uint32_t)(i * 2 + 1), i * 16);
        code[idx++] = 0x910443ffu; // add sp, sp, #0x110

        int idx_cbz = idx++;
        int idx_ldr_eac = idx++;
        code[idx++] = 0xd61f0200u; // br x16
        int idx_cull = idx;
        int idx_ldr_7124 = idx++;
        code[idx++] = 0xd61f0200u; // br x16

        if (idx & 1) code[idx++] = 0xd503201fu; // nop align to 8 bytes
        int lit_fn   = idx; idx += 2;
        int lit_eac  = idx; idx += 2;
        int lit_7124 = idx; idx += 2;

        code[idx_ldr_fn]   = 0x58000010u | (((uint32_t)(lit_fn   - idx_ldr_fn)   & 0x7ffffu) << 5);
        code[idx_cbz]      = 0x34000011u | (((uint32_t)(idx_cull - idx_cbz)      & 0x7ffffu) << 5);
        code[idx_ldr_eac]  = 0x58000010u | (((uint32_t)(lit_eac  - idx_ldr_eac)  & 0x7ffffu) << 5);
        code[idx_ldr_7124] = 0x58000010u | (((uint32_t)(lit_7124 - idx_ldr_7124) & 0x7ffffu) << 5);

        uint64_t v_fn   = (uint64_t)(uintptr_t)fn_occ_guard;
        uint64_t v_eac  = base + 0xc56eacu;
        uint64_t v_7124 = base + 0xc57124u;
        memcpy(tr, code, (size_t)idx * 4);
        memcpy(tr + lit_fn * 4,   &v_fn,   8);
        memcpy(tr + lit_eac * 4,  &v_eac,  8);
        memcpy(tr + lit_7124 * 4, &v_7124, 8);
        __builtin___clear_cache((char*)tr, (char*)tr + idx * 4);

        uint32_t jmp_occ[] = { 0x58000050u, 0xd61f0200u };
        uint64_t vt = (uint64_t)(uintptr_t)tr;
        memcpy(site, jmp_occ, 8);
        memcpy(site + 8, &vt, 8);
        __builtin___clear_cache((char*)site, (char*)site + 16);
        LOGI("[HOOK 713-A] 0x40c56e9c Smart Selective Occlusion Guard installed!");
    }

    // [HOOK 738] superseded by [HOOK 702-A] + [HOOK 739] below

    // [HOOK 693-A / 699-A] Unified Free() Chunk Size & Kernel Mapped-Page Guard at 0x409d3768
    {
        uint8_t* site_9d3768 = (uint8_t*)(g_main_base + 0x9d3768ULL);
        static uint8_t* s_tramp_9d3768 = nullptr;
        if (!s_tramp_9d3768) {
            s_tramp_9d3768 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                            MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        }
        mprotect((void*)((uintptr_t)site_9d3768 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        auto fn_probe_chunk = +[](uint64_t p_chunk, uint64_t p_next) -> uint64_t {
            static int s_pfd[2] = {-1, -1};
            static volatile int s_spin = 0;
            while (__sync_lock_test_and_set(&s_spin, 1)) {}
            if (s_pfd[0] < 0) {
                if (pipe(s_pfd) != 0) { __sync_lock_release(&s_spin); return 0; }
            }
            char tmp[16];
            bool ok = (write(s_pfd[1], (const void*)p_chunk, 16) == 16 &&
                       read(s_pfd[0], tmp, 16) == 16 &&
                       write(s_pfd[1], (const void*)p_next, 16) == 16 &&
                       read(s_pfd[0], tmp, 16) == 16);
            __sync_lock_release(&s_spin);
            return ok ? 1ULL : 0ULL;
        };
        uint32_t t_9d3768[] = {
            0x927ef536, // 0x00: and x22, x9, #0xfffffffffffffffc (stolen 0x9d3768)
            0xd35cfed0, // 0x04: lsr x16, x22, #28
            0xb5000430, // 0x08: cbnz x16, +0x84 (0x8c: bad_end)
            0xf10082df, // 0x0c: cmp x22, #0x20
            0x540003e3, // 0x10: b.lo +0x7c (0x8c: bad_end)
            0x91018275, // 0x14: add x21, x19, #0x60 (stolen 0x9d376c)
            0x8b160297, // 0x18: add x23, x20, x22 (stolen 0x9d3770)
            0xd367fef0, // 0x1c: lsr x16, x23, #39
            0xb5000370, // 0x20: cbnz x16, +0x6c (0x8c: bad_end)
            0xd35efef0, // 0x24: lsr x16, x23, #30
            0xb4000330, // 0x28: cbz x16, +0x64 (0x8c: bad_end)
            0xd367fe90, // 0x2c: lsr x16, x20, #39
            0xb50002f0, // 0x30: cbnz x16, +0x5c (0x8c: bad_end)
            0xd354fed0, // 0x34: lsr x16, x22, #20 (>= 1MB?)
            0xb4000170, // 0x38: cbz x16, +0x2c (0x64: fast_ok)
            0xa9be27e8, // 0x3c: stp x8, x9, [sp, #-0x20]!
            0xa9017bfd, // 0x40: stp x29, x30, [sp, #0x10]
            0xaa1403e0, // 0x44: mov x0, x20
            0xaa1703e1, // 0x48: mov x1, x23
            0x580002b0, // 0x4c: ldr x16, [pc, #0x54] (0xa0: fn_probe)
            0xd63f0200, // 0x50: blr x16
            0xa9417bfd, // 0x54: ldp x29, x30, [sp, #0x10]
            0xa8c227e8, // 0x58: ldp x8, x9, [sp], #0x20
            0x34000180, // 0x5c: cbz w0, +0x30 (0x8c: bad_end)
            0xd503201f, // 0x60: nop
            0x37000189, // 0x64: tbnz w9, #0x0, +0x30 (0x94: jump_8fc)
            0xf940028b, // 0x68: ldr x11, [x20]
            0xd35cfd70, // 0x6c: lsr x16, x11, #28
            0xb50000f0, // 0x70: cbnz x16, +0x1c (0x8c: bad_end)
            0xcb0b0290, // 0x74: sub x16, x20, x11
            0xeb08021f, // 0x78: cmp x16, x8
            0x54000083, // 0x7c: b.lo +0x10 (0x8c: bad_end)
            0x58000150, // 0x80: ldr x16, [pc, #0x28] (0xa8: t_cont)
            0xd61f0200, // 0x84: br x16
            0xd503201f, // 0x88: nop
            0x58000130, // 0x8c: ldr x16, [pc, #0x24] (0xb0: t_end)
            0xd61f0200, // 0x90: br x16
            0x58000130, // 0x94: ldr x16, [pc, #0x24] (0xb8: t_8fc)
            0xd61f0200, // 0x98: br x16
            0xd503201f  // 0x9c: nop
        };
        memcpy(s_tramp_9d3768, t_9d3768, sizeof(t_9d3768));
        uint64_t fn_p   = (uint64_t)fn_probe_chunk;
        uint64_t t_cont = g_main_base + 0x9d3778ULL;
        uint64_t t_end  = g_main_base + 0x9d3b18ULL;
        uint64_t t_8fc  = g_main_base + 0x9d38fcULL;
        memcpy(s_tramp_9d3768 + 0xa0, &fn_p, 8);
        memcpy(s_tramp_9d3768 + 0xa8, &t_cont, 8);
        memcpy(s_tramp_9d3768 + 0xb0, &t_end, 8);
        memcpy(s_tramp_9d3768 + 0xb8, &t_8fc, 8);
        __builtin___clear_cache((char*)s_tramp_9d3768, (char*)s_tramp_9d3768 + 0xc0);
        uint32_t jmp_9d3768[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_t = (uint64_t)s_tramp_9d3768;
        memcpy(site_9d3768, jmp_9d3768, 8);
        memcpy(site_9d3768 + 8, &val_t, 8);
        __builtin___clear_cache((char*)site_9d3768, (char*)site_9d3768 + 16);
        LOGI("[HOOK 699-A] 0x409d3768 Unified Free() + Kernel Mapped-Page Guard installed!");
    }

    // [HOOK 693-B] Switch SwapChain Textures (0xcd1744..0xcd18c4) from 1920x1080 -> 1280x720
    {
        uint64_t base = g_main_base;
        uint32_t mov_w24_720 = 0x52805a18; // mov w24, #0x2d0 (720)
        uint32_t mov_w0_1280 = 0x5280a000; // mov w0,  #0x500 (1280)
        uint64_t h_site = base + 0xcd1744ULL;
        uint64_t w_sites[4] = { base + 0xcd175cULL, base + 0xcd17d4ULL, base + 0xcd1848ULL, base + 0xcd18c4ULL };
        mprotect((void*)(h_site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        memcpy((void*)h_site, &mov_w24_720, 4);
        for (int i = 0; i < 4; i++) memcpy((void*)w_sites[i], &mov_w0_1280, 4);
        __builtin___clear_cache((char*)(base + 0xcd1740ULL), (char*)(base + 0xcd18d0ULL));
        LOGI("[HOOK 693-B] SwapChain Textures patched to 1280x720!");
    }

    // [HOOK 694-A] Scale Main Engine RenderTarget Pool (0xc66f94..0xc674b4) to true 720p (2/3)
    {
        uint64_t base = g_main_base;
        mprotect((void*)((base + 0xc66000ULL) & ~4095ULL), 8192, PROT_READ | PROT_WRITE | PROT_EXEC);
        auto p32 = [&](uint64_t off, uint32_t insn) {
            memcpy((void*)(base + off), &insn, 4);
        };
        // 1920x1080 -> 1280x720
        p32(0xc66f94ULL, 0x52805a16u); // mov w22, #0x2d0 (720)
        uint64_t w1280_sites[] = { 0xc66fb4ULL, 0xc67008ULL, 0xc6705cULL, 0xc67164ULL, 0xc671b8ULL, 0xc67408ULL, 0xc67464ULL };
        for (uint64_t o : w1280_sites) p32(o, 0x5280a000u); // mov w0, #0x500 (1280)
        // 960x540 -> 640x360
        p32(0xc670a0ULL, 0x52802d17u); // mov w23, #0x168 (360)
        uint64_t w640_sites[] = { 0xc670b8ULL, 0xc67114ULL, 0xc67308ULL };
        for (uint64_t o : w640_sites) p32(o, 0x52805000u); // mov w0, #0x280 (640)
        // 480x270 -> 320x180
        p32(0xc6734cULL, 0x52801697u); // mov w23, #0xb4 (180)
        p32(0xc67364ULL, 0x52802800u); // mov w0, #0x140 (320)
        p32(0xc674b4ULL, 0x52802800u); // mov w0, #0x140 (320)
        // 240x135 -> 160x90
        p32(0xc673b0ULL, 0x52800b41u); // mov w1, #0x5a (90)
        p32(0xc673bcULL, 0x52801400u); // mov w0, #0xa0 (160)
        __builtin___clear_cache((char*)(base + 0xc66f90ULL), (char*)(base + 0xc674c0ULL));
        LOGI("[HOOK 694-A] Engine RT Pool (0xc66f94..0xc674b4) scaled to 1280x720!");
    }

    // [HOOK 694-B] Patch Display/Viewport Rect (0xcebaf4..0xcebb38) from 1920x1080 -> 1280x720
    {
        uint64_t base = g_main_base;
        mprotect((void*)((base + 0xcebaf4ULL) & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        auto p32 = [&](uint64_t off, uint32_t insn) {
            memcpy((void*)(base + off), &insn, 4);
        };
        p32(0xcebaf4ULL, 0x710b411fu); // cmp w8, #0x2d0 (720)
        p32(0xcebb00ULL, 0x7114011fu); // cmp w8, #0x500 (1280)
        p32(0xcebb34ULL, 0xd280a008u); // mov x8, #0x500 (1280)
        p32(0xcebb38ULL, 0xf2c05a08u); // movk x8, #0x2d0, lsl #32 (720)
        __builtin___clear_cache((char*)(base + 0xcebaf0ULL), (char*)(base + 0xcebb40ULL));
        LOGI("[HOOK 694-B] Display/Crop Rect (0xcebaf4..0xcebb38) patched to 1280x720!");
    }

    // [HOOK 695-A] Patch 0xcd2678..0xcd267c float2(1920.0f, 1080.0f) -> float2(1280.0f, 720.0f)
    {
        uint64_t base = g_main_base;
        mprotect((void*)((base + 0xcd2678ULL) & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t mov_1280f = 0xd2a89408u; // mov x8, #0x44a00000 (1280.0f)
        uint32_t movk_720f = 0xf2e88688u; // movk x8, #0x4434, lsl #48 (720.0f)
        memcpy((void*)(base + 0xcd2678ULL), &mov_1280f, 4);
        memcpy((void*)(base + 0xcd267cULL), &movk_720f, 4);
        __builtin___clear_cache((char*)(base + 0xcd2670ULL), (char*)(base + 0xcd2688ULL));
        LOGI("[HOOK 695-A] UI/Canvas float2 (0xcd2678..0xcd267c) patched to 1280.0f x 720.0f!");
    }

    // [HOOK 695-B] Patch Half-Res Rect (0xcf141c..0xcf1460) from 960x540 -> 640x360
    {
        uint64_t base = g_main_base;
        mprotect((void*)((base + 0xcf141cULL) & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        auto p32 = [&](uint64_t off, uint32_t insn) {
            memcpy((void*)(base + off), &insn, 4);
        };
        p32(0xcf141cULL, 0x7105a11fu); // cmp w8, #0x168 (360)
        p32(0xcf1428ULL, 0x710a011fu); // cmp w8, #0x280 (640)
        p32(0xcf145cULL, 0xd2805008u); // mov x8, #0x280 (640)
        p32(0xcf1460ULL, 0xf2c02d08u); // movk x8, #0x168, lsl #32 (360)
        __builtin___clear_cache((char*)(base + 0xcf1418ULL), (char*)(base + 0xcf1468ULL));
        LOGI("[HOOK 695-B] Half-Res Rect (0xcf141c..0xcf1460) patched to 640x360!");
    }

    // [HOOK 697-A] Tree-Bin Null/Corrupt Pointer Guard at 0x409d30b0 (prevents Animus 0x9d30b4 Signal 11)
    {
        uint8_t* site_9d30b0 = (uint8_t*)(g_main_base + 0x9d30b0ULL);
        static uint8_t* s_tramp_9d30b0 = nullptr;
        if (!s_tramp_9d30b0) {
            s_tramp_9d30b0 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                            MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        }
        mprotect((void*)((uintptr_t)site_9d30b0 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t t_9d30b0[] = {
            0xd367fd50, // 0x00: lsr x16, x10, #39
            0xb5000170, // 0x04: cbnz x16, +0x2c (0x30: bad_ret)
            0xd35efd50, // 0x08: lsr x16, x10, #30
            0xb4000130, // 0x0c: cbz x16, +0x24 (0x30: bad_ret)
            0xaa0a03e8, // 0x10: mov x8, x10 (stolen 0x9d30b0)
            0xf940054a, // 0x14: ldr x10, [x10, #0x8] (stolen 0x9d30b4)
            0x927ef54a, // 0x18: and x10, x10, #0xfffffffffffffffc (stolen 0x9d30b8)
            0xeb02015f, // 0x1c: cmp x10, x2 (stolen 0x9d30bc)
            0x580000d0, // 0x20: ldr x16, [pc, #0x18] (0x38: t_cont = 0x409d30c0)
            0xd61f0200, // 0x24: br x16
            0xd503201f, // 0x28: nop
            0xd503201f, // 0x2c: nop
            0x58000090, // 0x30: ldr x16, [pc, #0x10] (0x40: t_ret = 0x409d30f4)
            0xd61f0200  // 0x34: br x16
        };
        memcpy(s_tramp_9d30b0, t_9d30b0, sizeof(t_9d30b0));
        uint64_t t_cont = g_main_base + 0x9d30c0ULL;
        uint64_t t_ret  = g_main_base + 0x9d30f4ULL;
        memcpy(s_tramp_9d30b0 + 0x38, &t_cont, 8);
        memcpy(s_tramp_9d30b0 + 0x40, &t_ret, 8);
        __builtin___clear_cache((char*)s_tramp_9d30b0, (char*)s_tramp_9d30b0 + 0x48);
        uint32_t jmp_9d30b0[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_t = (uint64_t)s_tramp_9d30b0;
        memcpy(site_9d30b0, jmp_9d30b0, 8);
        memcpy(site_9d30b0 + 8, &val_t, 8);
        __builtin___clear_cache((char*)site_9d30b0, (char*)site_9d30b0 + 16);
        LOGI("[HOOK 697-A] 0x409d30b0 Tree-Bin Null Guard installed!");
    }

    // [HOOK 698-A] Neutralize dlmalloc RTCHECK traps (0xe7ffdefe) in 0x9d2c30..0x9d3de4
    {
        uint64_t base = g_main_base;
        mprotect((void*)(base + 0x9d2000ULL), 8192, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t nop = 0xd503201fu;
        uint64_t trap_sites[] = {
            0x9d2ca4ULL, 0x9d2ce4ULL, 0x9d2d54ULL, 0x9d2d80ULL,
            0x9d313cULL, 0x9d37e0ULL, 0x9d397cULL, 0x9d3d04ULL, 0x9d3de4ULL
        };
        for (uint64_t off : trap_sites) {
            memcpy((void*)(base + off), &nop, 4);
        }
        uint32_t b_unlock = 0x14000027u; // 0x9d3a7c -> b 0x9d3b18 (UnlockMutex & ret)
        memcpy((void*)(base + 0x9d3a7cULL), &b_unlock, 4);
        __builtin___clear_cache((char*)(base + 0x9d2c00ULL), (char*)(base + 0x9d3e00ULL));
        LOGI("[HOOK 698-A] Allocator RTCHECK traps (0x9d2ca4..0x9d3de4) neutralized!");
    }

    // [HOOK 700-A/B/C/D] Malloc() Treebin & Smallbin Corrupt Pointer Guards -> clean fallback 0x409d4140
    {
        uint64_t base = g_main_base;
        uint64_t t_4140 = base + 0x9d4140ULL;

        // 700-A: 0x409d3fbc (treebin x9)
        {
            uint8_t* site = (uint8_t*)(base + 0x9d3fbcULL);
            uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
            uint32_t code[] = {
                0xd367fd30, // 0x00: lsr x16, x9, #39
                0xb50001d0, // 0x04: cbnz x16, +0x38 (0x3c)
                0xd35efd30, // 0x08: lsr x16, x9, #30
                0xb4000190, // 0x0c: cbz x16, +0x30 (0x3c)
                0xf240093f, // 0x10: tst x9, #0x7
                0x54000141, // 0x14: b.ne +0x28 (0x3c)
                0xf9400528, // 0x18: ldr x8, [x9, #0x8]
                0x927ef508, // 0x1c: and x8, x8, #0xfffffffffffffffc
                0xcb190108, // 0x20: sub x8, x8, x25
                0xeb14011f, // 0x24: cmp x8, x20
                0x58000110, // 0x28: ldr x16, [pc, #0x20] (0x48: t_cont)
                0xd61f0200, // 0x2c: br x16
                0xd503201f, // 0x30: nop
                0xd503201f, // 0x34: nop
                0xd503201f, // 0x38: nop
                0x580000b0, // 0x3c: ldr x16, [pc, #0x14] (0x50: t_4140)
                0xd61f0200, // 0x40: br x16
                0xd503201f  // 0x44: nop
            };
            memcpy(tr, code, sizeof(code));
            uint64_t t_cont = base + 0x9d3fccULL;
            memcpy(tr + 0x48, &t_cont, 8);
            memcpy(tr + 0x50, &t_4140, 8);
            __builtin___clear_cache((char*)tr, (char*)tr + 0x58);
            uint32_t jmp[] = { 0x58000050, 0xd61f0200 };
            uint64_t vt = (uint64_t)tr;
            memcpy(site, jmp, 8); memcpy(site + 8, &vt, 8);
            __builtin___clear_cache((char*)site, (char*)site + 16);
        }

        // 700-B: 0x409d3ee8 (treebin x21)
        {
            uint8_t* site = (uint8_t*)(base + 0x9d3ee8ULL);
            uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
            uint32_t code[] = {
                0xd367feb0, // 0x00: lsr x16, x21, #39
                0xb50001d0, // 0x04: cbnz x16, +0x38 (0x3c)
                0xd35efeb0, // 0x08: lsr x16, x21, #30
                0xb4000190, // 0x0c: cbz x16, +0x30 (0x3c)
                0xf2400abf, // 0x10: tst x21, #0x7
                0x54000141, // 0x14: b.ne +0x28 (0x3c)
                0xf94006ad, // 0x18: ldr x13, [x21, #0x8]
                0x927ef5ad, // 0x1c: and x13, x13, #0xfffffffffffffffc
                0xcb1901ad, // 0x20: sub x13, x13, x25
                0xeb1401bf, // 0x24: cmp x13, x20
                0x58000110, // 0x28: ldr x16, [pc, #0x20] (0x48: t_cont)
                0xd61f0200, // 0x2c: br x16
                0xd503201f, // 0x30: nop
                0xd503201f, // 0x34: nop
                0xd503201f, // 0x38: nop
                0x580000b0, // 0x3c: ldr x16, [pc, #0x14] (0x50: t_4140)
                0xd61f0200, // 0x40: br x16
                0xd503201f  // 0x44: nop
            };
            memcpy(tr, code, sizeof(code));
            uint64_t t_cont = base + 0x9d3ef8ULL;
            memcpy(tr + 0x48, &t_cont, 8);
            memcpy(tr + 0x50, &t_4140, 8);
            __builtin___clear_cache((char*)tr, (char*)tr + 0x58);
            uint32_t jmp[] = { 0x58000050, 0xd61f0200 };
            uint64_t vt = (uint64_t)tr;
            memcpy(site, jmp, 8); memcpy(site + 8, &vt, 8);
            __builtin___clear_cache((char*)site, (char*)site + 16);
        }

        // 700-C: 0x409d3ce8 (smallbin x9 / x12)
        {
            uint8_t* site = (uint8_t*)(base + 0x9d3ce8ULL);
            uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
            uint32_t code[] = {
                0xd367fd30, // 0x00: lsr x16, x9, #39
                0xb5000270, // 0x04: cbnz x16, +0x4c (0x50)
                0xd35efd30, // 0x08: lsr x16, x9, #30
                0xb4000230, // 0x0c: cbz x16, +0x44 (0x50)
                0xf240093f, // 0x10: tst x9, #0x7
                0x540001e1, // 0x14: b.ne +0x3c (0x50)
                0xaa0903f6, // 0x18: mov x22, x9
                0xf8410ecc, // 0x1c: ldr x12, [x22, #0x10]!
                0xd367fd90, // 0x20: lsr x16, x12, #39
                0xb5000170, // 0x24: cbnz x16, +0x2c (0x50)
                0xd35efd90, // 0x28: lsr x16, x12, #30
                0xb4000130, // 0x2c: cbz x16, +0x24 (0x50)
                0xf240099f, // 0x30: tst x12, #0x7
                0x540000e1, // 0x34: b.ne +0x1c (0x50)
                0xeb0b019f, // 0x38: cmp x12, x11
                0x54000060, // 0x3c: b.eq +0x0c (0x48: is_eq)
                0x580000d0, // 0x40: ldr x16, [pc, #0x18] (0x58: t_cont)
                0xd61f0200, // 0x44: br x16
                0x580000d0, // 0x48: ldr x16, [pc, #0x18] (0x60: t_eq)
                0xd61f0200, // 0x4c: br x16
                0x580000d0, // 0x50: ldr x16, [pc, #0x18] (0x68: t_4140)
                0xd61f0200  // 0x54: br x16
            };
            memcpy(tr, code, sizeof(code));
            uint64_t t_cont = base + 0x9d3cf8ULL;
            uint64_t t_eq   = base + 0x9d3decULL;
            memcpy(tr + 0x58, &t_cont, 8);
            memcpy(tr + 0x60, &t_eq, 8);
            memcpy(tr + 0x68, &t_4140, 8);
            __builtin___clear_cache((char*)tr, (char*)tr + 0x70);
            uint32_t jmp[] = { 0x58000050, 0xd61f0200 };
            uint64_t vt = (uint64_t)tr;
            memcpy(site, jmp, 8); memcpy(site + 8, &vt, 8);
            __builtin___clear_cache((char*)site, (char*)site + 16);
        }

        // 700-D: 0x409d3dc8 (smallbin x10 / x12)
        {
            uint8_t* site = (uint8_t*)(base + 0x9d3dc8ULL);
            uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
            uint32_t code[] = {
                0xd367fd50, // 0x00: lsr x16, x10, #39
                0xb5000270, // 0x04: cbnz x16, +0x4c (0x50)
                0xd35efd50, // 0x08: lsr x16, x10, #30
                0xb4000230, // 0x0c: cbz x16, +0x44 (0x50)
                0xf240095f, // 0x10: tst x10, #0x7
                0x540001e1, // 0x14: b.ne +0x3c (0x50)
                0xaa0a03f6, // 0x18: mov x22, x10
                0xf8410ecc, // 0x1c: ldr x12, [x22, #0x10]!
                0xd367fd90, // 0x20: lsr x16, x12, #39
                0xb5000170, // 0x24: cbnz x16, +0x2c (0x50)
                0xd35efd90, // 0x28: lsr x16, x12, #30
                0xb4000130, // 0x2c: cbz x16, +0x24 (0x50)
                0xf240099f, // 0x30: tst x12, #0x7
                0x540000e1, // 0x34: b.ne +0x1c (0x50)
                0xeb0b019f, // 0x38: cmp x12, x11
                0x54000060, // 0x3c: b.eq +0x0c (0x48: is_eq)
                0x580000d0, // 0x40: ldr x16, [pc, #0x18] (0x58: t_cont)
                0xd61f0200, // 0x44: br x16
                0x580000d0, // 0x48: ldr x16, [pc, #0x18] (0x60: t_eq)
                0xd61f0200, // 0x4c: br x16
                0x580000d0, // 0x50: ldr x16, [pc, #0x18] (0x68: t_4140)
                0xd61f0200  // 0x54: br x16
            };
            memcpy(tr, code, sizeof(code));
            uint64_t t_cont = base + 0x9d3dd8ULL;
            uint64_t t_eq   = base + 0x9d4324ULL;
            memcpy(tr + 0x58, &t_cont, 8);
            memcpy(tr + 0x60, &t_eq, 8);
            memcpy(tr + 0x68, &t_4140, 8);
            __builtin___clear_cache((char*)tr, (char*)tr + 0x70);
            uint32_t jmp[] = { 0x58000050, 0xd61f0200 };
            uint64_t vt = (uint64_t)tr;
            memcpy(site, jmp, 8); memcpy(site + 8, &vt, 8);
            __builtin___clear_cache((char*)site, (char*)site + 16);
        }
        LOGI("[HOOK 700-A/B/C/D] Malloc() Treebin & Smallbin Corrupt Pointer Guards installed!");
    }

    // [HOOK 701-A / 702-A] Complete Treebin Node Validator for coalesce (0x9d3928) & unlink_large_chunk (0x9d2c30)
    {
        uint64_t base = g_main_base;
        auto fn_validate_node = +[](uint64_t x21_ptr, uint64_t node) -> uint64_t {
            auto ok_ptr = [](uint64_t p) -> bool {
                if (p < 0x40000000ULL || p >= 0x8000000000ULL || (p & 7ULL) != 0) return false;
                if (p >= g_main_base && p < g_main_base + 0x2bd1000ULL) return false;
                if (p >= g_sdk_base  && p < g_sdk_base  + 0xc15000ULL)  return false;
                return true;
            };
            auto heal_tree = [&](uint64_t bad_n) {
                if (ok_ptr(x21_ptr)) {
                    uint64_t* tbins = (uint64_t*)(x21_ptr + 0x250ULL);
                    uint32_t* tmap  = (uint32_t*)(x21_ptr + 0x04ULL);
                    for (uint32_t k = 0; k < 32u; k++) {
                        if (tbins[k] == bad_n) {
                            tbins[k] = 0;
                            *tmap &= ~(1u << k);
                        }
                    }
                }
            };
            if (!ok_ptr(x21_ptr)) return 0;
            if (!ok_ptr(node)) { heal_tree(node); return 0; }
            static int s_pfd[2] = {-1, -1};
            static volatile int s_spin = 0;
            auto can_read64 = [&](uint64_t p) -> bool {
                if (!ok_ptr(p)) return false;
                while (__sync_lock_test_and_set(&s_spin, 1)) {}
                if (s_pfd[0] < 0) {
                    if (pipe(s_pfd) != 0) { __sync_lock_release(&s_spin); return false; }
                }
                char tmp[64];
                bool ok = (write(s_pfd[1], (const void*)p, 64) == 64 && read(s_pfd[0], tmp, 64) == 64);
                __sync_lock_release(&s_spin);
                return ok;
            };
            if (!can_read64(node)) { heal_tree(node); return 0; }
            uint64_t least = *(const uint64_t*)(x21_ptr + 0x18ULL);
            const uint64_t* nw = (const uint64_t*)node;
            uint32_t idx = *(const uint32_t*)(node + 0x38ULL);
            if (idx >= 32u) { heal_tree(node); return 0; }
            uint64_t fd = nw[2], bk = nw[3], c0 = nw[4], c1 = nw[5], par = nw[6];
            if (!ok_ptr(fd) || fd < least || !can_read64(fd)) { heal_tree(node); return 0; }
            if (!ok_ptr(bk) || bk < least || !can_read64(bk)) { heal_tree(node); return 0; }
            uint64_t bin_head = x21_ptr + 0x250ULL + (uint64_t)idx * 8ULL;
            if (par != 0 && par != bin_head) {
                if (!ok_ptr(par) || par < least || !can_read64(par)) { heal_tree(node); return 0; }
            }
            if (c0 != 0 && (!ok_ptr(c0) || c0 < least || !can_read64(c0))) { heal_tree(node); return 0; }
            if (c1 != 0 && (!ok_ptr(c1) || c1 < least || !can_read64(c1))) { heal_tree(node); return 0; }
            return 1;
        };

        // 701-A: 0x409d3928
        {
            uint8_t* site = (uint8_t*)(base + 0x9d3928ULL);
            uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
            uint32_t code[] = {
                0x927ef548, // 0x00: and x8, x10, #0xfffffffffffffffc
                0xd358fd10, // 0x04: lsr x16, x8, #24
                0xb50002d0, // 0x08: cbnz x16, +0x58 (0x60: bad_end)
                0xf100811f, // 0x0c: cmp x8, #0x20
                0x54000283, // 0x10: b.lo +0x50 (0x60: bad_end)
                0xf103fd1f, // 0x14: cmp x8, #0xff
                0x540000c8, // 0x18: b.hi +0x18 (0x30: large_check)
                0x8b160116, // 0x1c: add x22, x8, x22
                0x58000250, // 0x20: ldr x16, [pc, #0x48] (0x68: t_cont)
                0xd61f0200, // 0x24: br x16
                0xd503201f, // 0x28: nop
                0xd503201f, // 0x2c: nop
                // large_check (0x30):
                0xa9be27e8, // 0x30: stp x8, x9, [sp, #-0x20]!
                0xa9017bfd, // 0x34: stp x29, x30, [sp, #0x10]
                0xaa1503e0, // 0x38: mov x0, x21
                0xaa1703e1, // 0x3c: mov x1, x23
                0x580001d0, // 0x40: ldr x16, [pc, #0x38] (0x78: fn_val)
                0xd63f0200, // 0x44: blr x16
                0xa9417bfd, // 0x48: ldp x29, x30, [sp, #0x10]
                0xa8c227e8, // 0x4c: ldp x8, x9, [sp], #0x20
                0x34000080, // 0x50: cbz w0, +0x10 (0x60: bad_end)
                0x8b160116, // 0x54: add x22, x8, x22
                0x580000d0, // 0x58: ldr x16, [pc, #0x18] (0x70: t_b40)
                0xd61f0200, // 0x5c: br x16
                // bad_end (0x60):
                0x58000110, // 0x60: ldr x16, [pc, #0x20] (0x80: t_end)
                0xd61f0200  // 0x64: br x16
            };
            memcpy(tr, code, sizeof(code));
            uint64_t t_cont = base + 0x9d3938ULL;
            uint64_t t_b40  = base + 0x9d3b40ULL;
            uint64_t fn_val = (uint64_t)fn_validate_node;
            uint64_t t_end  = base + 0x9d3b18ULL;
            memcpy(tr + 0x68, &t_cont, 8);
            memcpy(tr + 0x70, &t_b40, 8);
            memcpy(tr + 0x78, &fn_val, 8);
            memcpy(tr + 0x80, &t_end, 8);
            __builtin___clear_cache((char*)tr, (char*)tr + 0x88);
            uint32_t jmp[] = { 0x58000050, 0xd61f0200 };
            uint64_t vt = (uint64_t)tr;
            memcpy(site, jmp, 8); memcpy(site + 8, &vt, 8);
            __builtin___clear_cache((char*)site, (char*)site + 16);
        }

        // 702-A: 0x409d2c30 (unlink_large_chunk entry validator)
        {
            uint8_t* site = (uint8_t*)(base + 0x9d2c30ULL);
            uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
            uint32_t code[] = {
                0xa9be07e0, // 0x00: stp x0, x1, [sp, #-0x20]!
                0xa9017bfd, // 0x04: stp x29, x30, [sp, #0x10]
                0x580001f0, // 0x08: ldr x16, [pc, #0x3c] (0x44: fn_val)
                0xd63f0200, // 0x0c: blr x16
                0xa9417bfd, // 0x10: ldp x29, x30, [sp, #0x10]
                0xa8c207e0, // 0x14: ldp x0, x1, [sp], #0x20
                0x34000120, // 0x18: cbz w0, +0x24 (0x3c: bad_ret)
                0xf9400c29, // 0x1c: ldr x9, [x1, #0x18]
                0xeb01013f, // 0x20: cmp x9, x1
                0xf9401828, // 0x24: ldr x8, [x1, #0x30]
                0x54000060, // 0x28: b.eq +0x0c (0x34: is_eq)
                0x58000110, // 0x2c: ldr x16, [pc, #0x20] (0x4c: t_cont)
                0xd61f0200, // 0x30: br x16
                // is_eq (0x34):
                0x58000110, // 0x34: ldr x16, [pc, #0x20] (0x54: t_eq)
                0xd61f0200, // 0x38: br x16
                // bad_ret (0x3c):
                0x58000110, // 0x3c: ldr x16, [pc, #0x20] (0x5c: t_ret)
                0xd61f0200  // 0x40: br x16
            };
            memcpy(tr, code, sizeof(code));
            uint64_t fn_val = (uint64_t)fn_validate_node;
            uint64_t t_cont = base + 0x9d2c40ULL;
            uint64_t t_eq   = base + 0x9d2c60ULL;
            uint64_t t_ret  = base + 0x9d2d84ULL;
            memcpy(tr + 0x44, &fn_val, 8);
            memcpy(tr + 0x4c, &t_cont, 8);
            memcpy(tr + 0x54, &t_eq, 8);
            memcpy(tr + 0x5c, &t_ret, 8);
            __builtin___clear_cache((char*)tr, (char*)tr + 0x64);
            uint32_t jmp[] = { 0x58000050, 0xd61f0200 };
            uint64_t vt = (uint64_t)tr;
            memcpy(site, jmp, 8); memcpy(site + 8, &vt, 8);
            __builtin___clear_cache((char*)site, (char*)site + 16);
        }
        LOGI("[HOOK 702-A] Treebin Node Validator installed at 0x409d3928 & 0x409d2c30!");
    }

    // [HOOK 701-B] Guard unlink_large_chunk fd/bk pointers at 0x409d2c44
    {
        uint64_t base = g_main_base;
        uint8_t* site = (uint8_t*)(base + 0x9d2c44ULL);
        uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

        uint32_t code[48]{};
        int idx = 0;
        // Validate x10 in [0x40000000, 0x8000000000), 8B aligned
        code[idx++] = 0xd367fd50u; // lsr x16, x10, #39
        int b_x10_hi = idx++;
        code[idx++] = 0xd35efd50u; // lsr x16, x10, #30
        int b_x10_lo = idx++;
        code[idx++] = 0xf240095fu; // tst x10, #7
        int b_x10_al = idx++;
        // Validate x9 in [0x40000000, 0x8000000000), 8B aligned
        code[idx++] = 0xd367fd30u; // lsr x16, x9, #39
        int b_x9_hi = idx++;
        code[idx++] = 0xd35efd30u; // lsr x16, x9, #30
        int b_x9_lo = idx++;
        code[idx++] = 0xf240093fu; // tst x9, #7
        int b_x9_al = idx++;
        // Reject x10 inside [g_main_base, g_main_base + 0x2bd1000) (.text/.rodata)
        int l_lo1 = idx++;         // ldr x17, lit_elf_lo
        code[idx++] = 0xcb110150u; // sub x16, x10, x17
        int l_sz1 = idx++;         // ldr x17, lit_elf_sz
        code[idx++] = 0xeb11021fu; // cmp x16, x17
        int b_x10_ro = idx++;      // b.lo bad
        // Reject x9 inside [g_main_base, g_main_base + 0x2bd1000) (.text/.rodata)
        int l_lo2 = idx++;         // ldr x17, lit_elf_lo
        code[idx++] = 0xcb110130u; // sub x16, x9, x17
        int l_sz2 = idx++;         // ldr x17, lit_elf_sz
        code[idx++] = 0xeb11021fu; // cmp x16, x17
        int b_x9_ro = idx++;       // b.lo bad
        // Stolen logic from 0x9d2c44..0x9d2c50
        code[idx++] = 0xf9400c0bu; // ldr x11, [x0, #0x18]
        code[idx++] = 0xeb0a017fu; // cmp x11, x10
        int b_hi_bad = idx++;      // b.hi bad
        code[idx++] = 0xf9000d49u; // str x9, [x10, #0x18]
        int l_cont = idx++;        // ldr x16, lit_cont
        code[idx++] = 0xd61f0200u; // br x16
        // bad:
        int i_bad = idx;
        int l_ca8 = idx++;         // ldr x16, lit_ca8
        code[idx++] = 0xd61f0200u; // br x16
        if (idx & 1) code[idx++] = 0xd503201fu; // align literals to 8B
        int lit_elf_lo = idx; idx += 2;
        int lit_elf_sz = idx; idx += 2;
        int lit_cont   = idx; idx += 2;
        int lit_ca8    = idx; idx += 2;

        auto enc_cbnz = [&](int at, int tgt, uint32_t rt) { code[at] = 0xb5000000u | rt | (((uint32_t)(tgt - at) & 0x7ffffu) << 5); };
        auto enc_cbz  = [&](int at, int tgt, uint32_t rt) { code[at] = 0xb4000000u | rt | (((uint32_t)(tgt - at) & 0x7ffffu) << 5); };
        auto enc_bcond= [&](int at, int tgt, uint32_t c)  { code[at] = 0x54000000u | c  | (((uint32_t)(tgt - at) & 0x7ffffu) << 5); };
        auto enc_ldrl = [&](int at, int lit, uint32_t rt) { code[at] = 0x58000000u | rt | (((uint32_t)(lit - at) & 0x7ffffu) << 5); };

        enc_cbnz(b_x10_hi, i_bad, 16);
        enc_cbz (b_x10_lo, i_bad, 16);
        enc_bcond(b_x10_al, i_bad, 1);  // b.ne
        enc_cbnz(b_x9_hi,  i_bad, 16);
        enc_cbz (b_x9_lo,  i_bad, 16);
        enc_bcond(b_x9_al, i_bad, 1);   // b.ne
        enc_ldrl(l_lo1, lit_elf_lo, 17);
        enc_ldrl(l_sz1, lit_elf_sz, 17);
        enc_bcond(b_x10_ro, i_bad, 3);  // b.lo
        enc_ldrl(l_lo2, lit_elf_lo, 17);
        enc_ldrl(l_sz2, lit_elf_sz, 17);
        enc_bcond(b_x9_ro,  i_bad, 3);  // b.lo
        enc_bcond(b_hi_bad, i_bad, 8);  // b.hi
        enc_ldrl(l_cont, lit_cont, 16);
        enc_ldrl(l_ca8,  lit_ca8,  16);

        uint64_t v_lo = base;
        uint64_t v_sz = 0x2bd1000ULL;
        uint64_t t_cont = base + 0x9d2c54ULL;
        uint64_t t_ca8  = base + 0x9d2d84ULL;
        memcpy(tr, code, (size_t)idx * 4);
        memcpy(tr + lit_elf_lo * 4, &v_lo, 8);
        memcpy(tr + lit_elf_sz * 4, &v_sz, 8);
        memcpy(tr + lit_cont   * 4, &t_cont, 8);
        memcpy(tr + lit_ca8    * 4, &t_ca8, 8);
        __builtin___clear_cache((char*)tr, (char*)tr + idx * 4);

        uint32_t jmp[] = { 0x58000050u, 0xd61f0200u };
        uint64_t vt = (uint64_t)(uintptr_t)tr;
        memcpy(site, jmp, 8);
        memcpy(site + 8, &vt, 8);
        __builtin___clear_cache((char*)site, (char*)site + 16);
        LOGI("[HOOK 701-B] Verified offset-computed guard + rodata reject at 0x409d2c44 (i_bad=%d, sz=%dB)!", i_bad * 4, idx * 4);
    }

    // [HOOK 739] unlink_large_chunk Mid-Function Guards at 0x409d2d14 (x8 parent) & 0x409d2d34 (x9 R)
    {
        uint64_t base = g_main_base;
        uint64_t t_ret = base + 0x9d2d84ULL;

        // 739-A: Guard x8 (parent) at 0x409d2d14..0x409d2d23 before [x8, #0x20/#0x28]
        {
            uint8_t* site = (uint8_t*)(base + 0x9d2d14ULL);
            uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

            uint32_t code[24]{};
            int idx = 0;
            code[idx++] = 0xd367fd10u; // lsr x16, x8, #39
            int idx_cbnz = idx++;
            code[idx++] = 0xd35efd10u; // lsr x16, x8, #30
            int idx_cbz  = idx++;
            code[idx++] = 0xf240091fu; // tst x8, #0x7
            int idx_bne  = idx++;
            // Stolen 0x9d2d14..0x9d2d20:
            code[idx++] = 0xf940110au; // ldr x10, [x8, #0x20]
            code[idx++] = 0xeb01015fu; // cmp x10, x1
            int idx_beq  = idx++;      // b.eq 0x9d2d2c
            code[idx++] = 0xf9001509u; // str x9, [x8, #0x28]
            int idx_ldr_d24 = idx++;
            code[idx++] = 0xd61f0200u; // br x16 -> 0x9d2d24
            int idx_eq = idx;
            int idx_ldr_d2c = idx++;
            code[idx++] = 0xd61f0200u; // br x16 -> 0x9d2d2c
            int idx_bad = idx;
            int idx_ldr_ret = idx++;
            code[idx++] = 0xd61f0200u; // br x16 -> 0x9d2d84 (ret)

            if (idx & 1) code[idx++] = 0xd503201fu;
            int lit_d24 = idx; idx += 2;
            int lit_d2c = idx; idx += 2;
            int lit_ret = idx; idx += 2;

            code[idx_cbnz]    = 0xb5000010u | (((uint32_t)(idx_bad - idx_cbnz)    & 0x7ffffu) << 5);
            code[idx_cbz]     = 0xb4000010u | (((uint32_t)(idx_bad - idx_cbz)     & 0x7ffffu) << 5);
            code[idx_bne]     = 0x54000001u | (((uint32_t)(idx_bad - idx_bne)     & 0x7ffffu) << 5);
            code[idx_beq]     = 0x54000000u | (((uint32_t)(idx_eq  - idx_beq)     & 0x7ffffu) << 5);
            code[idx_ldr_d24] = 0x58000010u | (((uint32_t)(lit_d24 - idx_ldr_d24) & 0x7ffffu) << 5);
            code[idx_ldr_d2c] = 0x58000010u | (((uint32_t)(lit_d2c - idx_ldr_d2c) & 0x7ffffu) << 5);
            code[idx_ldr_ret] = 0x58000010u | (((uint32_t)(lit_ret - idx_ldr_ret) & 0x7ffffu) << 5);

            uint64_t v_d24 = base + 0x9d2d24ULL;
            uint64_t v_d2c = base + 0x9d2d2cULL;
            memcpy(tr, code, (size_t)idx * 4);
            memcpy(tr + lit_d24 * 4, &v_d24, 8);
            memcpy(tr + lit_d2c * 4, &v_d2c, 8);
            memcpy(tr + lit_ret * 4, &t_ret, 8);
            __builtin___clear_cache((char*)tr, (char*)tr + idx * 4);

            uint32_t jmp[] = { 0x58000050u, 0xd61f0200u };
            uint64_t vt = (uint64_t)(uintptr_t)tr;
            memcpy(site, jmp, 8);
            memcpy(site + 8, &vt, 8);
            __builtin___clear_cache((char*)site, (char*)site + 16);
        }

        // 739-B: Guard x9 (R) at 0x409d2d34..0x409d2d43 before str x8, [x9, #0x30]
        {
            uint8_t* site = (uint8_t*)(base + 0x9d2d34ULL);
            uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

            uint32_t code[24]{};
            int idx = 0;
            code[idx++] = 0xd367fd30u; // lsr x16, x9, #39
            int idx_cbnz = idx++;
            code[idx++] = 0xd35efd30u; // lsr x16, x9, #30
            int idx_cbz  = idx++;
            code[idx++] = 0xf240093fu; // tst x9, #0x7
            int idx_bne  = idx++;
            // Stolen 0x9d2d34..0x9d2d40:
            code[idx++] = 0xf9400c0au; // ldr x10, [x0, #0x18]
            code[idx++] = 0xeb09015fu; // cmp x10, x9
            int idx_bhi  = idx++;      // b.hi bad_ret
            code[idx++] = 0xf9001928u; // str x8, [x9, #0x30]
            int idx_ldr_d44 = idx++;
            code[idx++] = 0xd61f0200u; // br x16 -> 0x9d2d44
            int idx_bad = idx;
            int idx_ldr_ret = idx++;
            code[idx++] = 0xd61f0200u; // br x16 -> 0x9d2d84 (ret)

            if (idx & 1) code[idx++] = 0xd503201fu;
            int lit_d44 = idx; idx += 2;
            int lit_ret = idx; idx += 2;

            code[idx_cbnz]    = 0xb5000010u | (((uint32_t)(idx_bad - idx_cbnz)    & 0x7ffffu) << 5);
            code[idx_cbz]     = 0xb4000010u | (((uint32_t)(idx_bad - idx_cbz)     & 0x7ffffu) << 5);
            code[idx_bne]     = 0x54000001u | (((uint32_t)(idx_bad - idx_bne)     & 0x7ffffu) << 5);
            code[idx_bhi]     = 0x54000008u | (((uint32_t)(idx_bad - idx_bhi)     & 0x7ffffu) << 5);
            code[idx_ldr_d44] = 0x58000010u | (((uint32_t)(lit_d44 - idx_ldr_d44) & 0x7ffffu) << 5);
            code[idx_ldr_ret] = 0x58000010u | (((uint32_t)(lit_ret - idx_ldr_ret) & 0x7ffffu) << 5);

            uint64_t v_d44 = base + 0x9d2d44ULL;
            memcpy(tr, code, (size_t)idx * 4);
            memcpy(tr + lit_d44 * 4, &v_d44, 8);
            memcpy(tr + lit_ret * 4, &t_ret, 8);
            __builtin___clear_cache((char*)tr, (char*)tr + idx * 4);

            uint32_t jmp[] = { 0x58000050u, 0xd61f0200u };
            uint64_t vt = (uint64_t)(uintptr_t)tr;
            memcpy(site, jmp, 8);
            memcpy(site + 8, &vt, 8);
            __builtin___clear_cache((char*)site, (char*)site + 16);
        }

        LOGI("[HOOK 739] 0x409d2d14 (x8) & 0x409d2d34 (x9) unlink_large_chunk Guards installed!");
    }

    // [HOOK 741] Spatial/Collision Query x0/vtable Guard at 0x40df0620..0x40df062f -> clean return 0 (0x40df06c0)
    {
        uint64_t base = g_main_base;
        uint8_t* site = (uint8_t*)(base + 0xdf0620ULL);
        uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

        uint32_t code[40]{};
        int idx = 0;
        // Stolen 0xdf0620..0xdf0628:
        code[idx++] = 0x910003e2u; // mov x2, sp
        code[idx++] = 0x4d409100u; // ld1 { v0.s }[3], [x8]
        code[idx++] = 0x3d801be0u; // str q0, [sp, #0x60]

        // Validate x0 in [0x40000000, 0x8000000000) & 8-byte aligned
        code[idx++] = 0xd367fc10u; // lsr x16, x0, #39
        int idx_cbnz0 = idx++;
        code[idx++] = 0xd35efc10u; // lsr x16, x0, #30
        int idx_cbz0  = idx++;
        code[idx++] = 0xf240081fu; // tst x0, #0x7
        int idx_bne0  = idx++;

        // Stolen 0xdf062c: ldr x8, [x0]
        code[idx++] = 0xf9400008u;

        // Validate vtable x8 in [0x40000000, 0x8000000000) & 8-byte aligned
        code[idx++] = 0xd367fd10u; // lsr x16, x8, #39
        int idx_cbnz8 = idx++;
        code[idx++] = 0xd35efd10u; // lsr x16, x8, #30
        int idx_cbz8  = idx++;
        code[idx++] = 0xf240091fu; // tst x8, #0x7
        int idx_bne8  = idx++;

        // Pre-validate method slot x17 = [x8, #0x30] in [0x40000000, 0x8000000000)
        code[idx++] = 0xf9401911u; // ldr x17, [x8, #0x30]
        code[idx++] = 0xd367fe30u; // lsr x16, x17, #39
        int idx_cbnz17 = idx++;
        code[idx++] = 0xd35efe30u; // lsr x16, x17, #30
        int idx_cbz17  = idx++;

        // Normal path -> 0x40df0630
        int idx_ldr_ok = idx++;
        code[idx++] = 0xd61f0200u; // br x16

        // Safe return 0 path -> 0x40df06c0 [DIAG-743 id=3]
        int idx_bad = idx;
        code[idx++] = 0xa9bf47f0u;
        int idx_lcnt = idx++;
        code[idx++] = 0xb9400211u; code[idx++] = 0x11000631u; code[idx++] = 0xb9000211u;
        code[idx++] = 0xa8c147f0u;
        code[idx++] = 0x2a1f03e0u; // mov w0, wzr
        int idx_ldr_bad = idx++;
        code[idx++] = 0xd61f0200u; // br x16

        if (idx & 1) code[idx++] = 0xd503201fu;
        int lit_ok  = idx; idx += 2;
        int lit_bad = idx; idx += 2;
        int lit_cnt = idx; idx += 2;
        code[idx_lcnt] = 0x58000010u | (((uint32_t)(lit_cnt - idx_lcnt) & 0x7ffffu) << 5);
        uint64_t v_cnt = (uint64_t)&g_guard_hits_743[3];

        code[idx_cbnz0]  = 0xb5000010u | (((uint32_t)(idx_bad - idx_cbnz0)  & 0x7ffffu) << 5);
        code[idx_cbz0]   = 0xb4000010u | (((uint32_t)(idx_bad - idx_cbz0)   & 0x7ffffu) << 5);
        code[idx_bne0]   = 0x54000001u | (((uint32_t)(idx_bad - idx_bne0)   & 0x7ffffu) << 5);
        code[idx_cbnz8]  = 0xb5000010u | (((uint32_t)(idx_bad - idx_cbnz8)  & 0x7ffffu) << 5);
        code[idx_cbz8]   = 0xb4000010u | (((uint32_t)(idx_bad - idx_cbz8)   & 0x7ffffu) << 5);
        code[idx_bne8]   = 0x54000001u | (((uint32_t)(idx_bad - idx_bne8)   & 0x7ffffu) << 5);
        code[idx_cbnz17] = 0xb5000010u | (((uint32_t)(idx_bad - idx_cbnz17) & 0x7ffffu) << 5);
        code[idx_cbz17]  = 0xb4000010u | (((uint32_t)(idx_bad - idx_cbz17)  & 0x7ffffu) << 5);
        code[idx_ldr_ok]  = 0x58000010u | (((uint32_t)(lit_ok  - idx_ldr_ok)  & 0x7ffffu) << 5);
        code[idx_ldr_bad] = 0x58000010u | (((uint32_t)(lit_bad - idx_ldr_bad) & 0x7ffffu) << 5);

        uint64_t v_ok  = base + 0xdf0630ULL;
        uint64_t v_bad = base + 0xdf06c0ULL;
        memcpy(tr, code, (size_t)idx * 4);
        memcpy(tr + lit_ok  * 4, &v_ok,  8);
        memcpy(tr + lit_bad * 4, &v_bad, 8);
        memcpy(tr + lit_cnt * 4, &v_cnt, 8);
        __builtin___clear_cache((char*)tr, (char*)tr + idx * 4);

        uint32_t jmp[] = { 0x58000050u, 0xd61f0200u };
        uint64_t vt = (uint64_t)(uintptr_t)tr;
        memcpy(site, jmp, 8);
        memcpy(site + 8, &vt, 8);
        __builtin___clear_cache((char*)site, (char*)site + 16);
        LOGI("[HOOK 741] 0x40df0620 Spatial Query x0/vtable Guard installed!");
    }

    // [HOOK 762-A] Null Pointer Guard at 0x40e58b30..0x40e58b3c (fixes 0xe58b34 Signal 11 fault_addr=0x0)
    {
        uint64_t base = g_main_base;
        uint8_t* site = (uint8_t*)(base + 0xe58b30ULL);
        uint32_t orig0 = *(volatile uint32_t*)site;
        if (orig0 == 0xf86d4a6du) {
            uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
            uint32_t code[24]{};
            int idx = 0;
            code[idx++] = 0xf86d4a6du; // ldr x13, [x19, w13, uxtw] (0xe58b30)
            code[idx++] = 0xd367fdb0u; // lsr x16, x13, #39
            int i_c0 = idx++;
            code[idx++] = 0xd35efdb0u; // lsr x16, x13, #30
            int i_c1 = idx++;
            code[idx++] = 0x394001adu; // ldrb w13, [x13]            (0xe58b34)
            code[idx++] = 0xf86d7b6du; // ldr x13, [x27, x13, lsl #3] (0xe58b38)
            code[idx++] = 0xd367fdb0u; // lsr x16, x13, #39
            int i_c2 = idx++;
            code[idx++] = 0xd35efdb0u; // lsr x16, x13, #30
            int i_c3 = idx++;
            code[idx++] = 0x3980c1adu; // ldrsb x13, [x13, #0x30]    (0xe58b3c)
            int i_lok = idx++; code[idx++] = 0xd61f0200u; // br x16 -> 0xe58b40
            int i_bad = idx;
            code[idx++] = 0x9100114au; // add x10, x10, #0x4         (0xe58b0c)
            int i_lskip = idx++; code[idx++] = 0xd61f0200u; // br x16 -> 0xe58b14
            if (idx & 1) code[idx++] = 0xd503201fu;
            int l_ok = idx; idx += 2;
            int l_skip = idx; idx += 2;
            code[i_c0]    = 0xb5000010u | (((uint32_t)(i_bad - i_c0) & 0x7ffffu) << 5);
            code[i_c1]    = 0xb4000010u | (((uint32_t)(i_bad - i_c1) & 0x7ffffu) << 5);
            code[i_c2]    = 0xb5000010u | (((uint32_t)(i_bad - i_c2) & 0x7ffffu) << 5);
            code[i_c3]    = 0xb4000010u | (((uint32_t)(i_bad - i_c3) & 0x7ffffu) << 5);
            code[i_lok]   = 0x58000010u | (((uint32_t)(l_ok   - i_lok)   & 0x7ffffu) << 5);
            code[i_lskip] = 0x58000010u | (((uint32_t)(l_skip - i_lskip) & 0x7ffffu) << 5);
            uint64_t v_ok = base + 0xe58b40ULL;
            uint64_t v_sk = base + 0xe58b14ULL;
            memcpy(tr, code, (size_t)idx * 4);
            memcpy(tr + l_ok   * 4, &v_ok, 8);
            memcpy(tr + l_skip * 4, &v_sk, 8);
            __builtin___clear_cache((char*)tr, (char*)tr + idx * 4);
            uint32_t jmp[] = { 0x58000050u, 0xd61f0200u };
            uint64_t vt = (uint64_t)(uintptr_t)tr;
            memcpy(site, jmp, 8);
            memcpy(site + 8, &vt, 8);
            __builtin___clear_cache((char*)site, (char*)site + 16);
            LOGI("[HOOK 762-A] 0x40e58b30 NULL Entry Guard installed!");
        }
    }

    // [HOOK 773-A] Guard unlink_large_chunk bin index w10 < 32 at 0x409d2cc4 (fixes 0x9d2ccc crash)
    {
        uint64_t base = g_main_base;
        uint8_t* site = (uint8_t*)(base + 0x9d2cc4ULL);
        if (*(volatile uint32_t*)site == 0xb940382au) {
            uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
            uint32_t code[16]{};
            int idx = 0;
            code[idx++] = 0xb940382au; // ldr w10, [x1, #0x38]
            code[idx++] = 0x7100815fu; // cmp w10, #0x20
            int i_bhs = idx++;         // b.hs bad_ret
            code[idx++] = 0x8b0a0c0bu; // add x11, x0, x10, lsl #3
            code[idx++] = 0xf941296cu; // ldr x12, [x11, #0x250]
            code[idx++] = 0xeb01019fu; // cmp x12, x1
            int i_lok = idx++; code[idx++] = 0xd61f0200u;
            int i_bad = idx;
            int i_lbad = idx++; code[idx++] = 0xd61f0200u;
            if (idx & 1) code[idx++] = 0xd503201fu;
            int l_ok  = idx; idx += 2;
            int l_bad = idx; idx += 2;
            code[i_bhs]  = 0x54000002u | (((uint32_t)(i_bad - i_bhs)  & 0x7ffffu) << 5);
            code[i_lok]  = 0x58000010u | (((uint32_t)(l_ok  - i_lok)  & 0x7ffffu) << 5);
            code[i_lbad] = 0x58000010u | (((uint32_t)(l_bad - i_lbad) & 0x7ffffu) << 5);
            uint64_t v_ok  = base + 0x9d2cd4ULL;
            uint64_t v_bad = base + 0x9d2d84ULL;
            memcpy(tr, code, (size_t)idx * 4);
            memcpy(tr + l_ok  * 4, &v_ok,  8);
            memcpy(tr + l_bad * 4, &v_bad, 8);
            __builtin___clear_cache((char*)tr, (char*)tr + idx * 4);
            uint32_t jmp[] = { 0x58000050u, 0xd61f0200u };
            uint64_t vt = (uint64_t)(uintptr_t)tr;
            memcpy(site, jmp, 8);
            memcpy(site + 8, &vt, 8);
            __builtin___clear_cache((char*)site, (char*)site + 16);
            LOGI("[HOOK 773-A] 0x409d2cc4 unlink_large_chunk w10<32 Guard installed!");
        }
    }

    // [HOOK 773-B] Guard RB-Tree node x9 pointer at 0x40c65178..0x40c65187 (fixes 0xc65178 Florence crash)
    {
        uint64_t base = g_main_base;
        uint8_t* site = (uint8_t*)(base + 0xc65178ULL);
        if (*(volatile uint32_t*)site == 0xf940112au) {
            uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
            uint32_t code[24]{};
            int idx = 0;
            code[idx++] = 0xd367fd30u; // lsr x16, x9, #39
            int i_c0 = idx++;
            code[idx++] = 0xd35efd30u; // lsr x16, x9, #30
            int i_c1 = idx++;
            code[idx++] = 0xf240093fu; // tst x9, #0x7
            int i_c2 = idx++;
            code[idx++] = 0xf940112au; // ldr x10, [x9, #0x20]
            code[idx++] = 0xeb08015fu; // cmp x10, x8
            code[idx++] = 0x1a9f27eau; // cset w10, lo
            code[idx++] = 0x9a8932d6u; // csel x22, x22, x9, lo
            int i_lok = idx++; code[idx++] = 0xd61f0200u;
            int i_bad = idx;
            int i_lbad = idx++; code[idx++] = 0xd61f0200u;
            if (idx & 1) code[idx++] = 0xd503201fu;
            int l_ok  = idx; idx += 2;
            int l_bad = idx; idx += 2;
            code[i_c0]   = 0xb5000010u | (((uint32_t)(i_bad - i_c0)   & 0x7ffffu) << 5);
            code[i_c1]   = 0xb4000010u | (((uint32_t)(i_bad - i_c1)   & 0x7ffffu) << 5);
            code[i_c2]   = 0x54000001u | (((uint32_t)(i_bad - i_c2)   & 0x7ffffu) << 5);
            code[i_lok]  = 0x58000010u | (((uint32_t)(l_ok  - i_lok)  & 0x7ffffu) << 5);
            code[i_lbad] = 0x58000010u | (((uint32_t)(l_bad - i_lbad) & 0x7ffffu) << 5);
            uint64_t v_ok  = base + 0xc65188ULL;
            uint64_t v_bad = base + 0xc65138ULL;
            memcpy(tr, code, (size_t)idx * 4);
            memcpy(tr + l_ok  * 4, &v_ok,  8);
            memcpy(tr + l_bad * 4, &v_bad, 8);
            __builtin___clear_cache((char*)tr, (char*)tr + idx * 4);
            uint32_t jmp[] = { 0x58000050u, 0xd61f0200u };
            uint64_t vt = (uint64_t)(uintptr_t)tr;
            memcpy(site, jmp, 8);
            memcpy(site + 8, &vt, 8);
            __builtin___clear_cache((char*)site, (char*)site + 16);
            LOGI("[HOOK 773-B] 0x40c65178 Florence RB-Tree Node Guard installed!");
        }
    }

    // [HOOK 742] Type-Manager Table (0x43a71430, 60 entries) Bounds & Vtable Guard at 0x4124a0f4..0x4124a103
    {
        uint64_t base = g_main_base;
        uint8_t* site = (uint8_t*)(base + 0x124a0f4ULL);
        uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

        uint32_t code[48]{};
        int idx = 0;

        // 1. Validate x1 in [0x40000000, 0x8000000000)
        code[idx++] = 0xd367fc30u; // lsr x16, x1, #39
        int idx_cbnz1 = idx++;
        code[idx++] = 0xd35efc30u; // lsr x16, x1, #30
        int idx_cbz1  = idx++;

        // 2. Stolen 0x124a0f4: ldrb w8, [x1] & bounds check w8 < 60 (0x1e0 / 8)
        code[idx++] = 0x39400028u; // ldrb w8, [x1]
        code[idx++] = 0x7100f11fu; // cmp w8, #0x3c
        int idx_bhs8  = idx++;

        // 3. Stolen 0x124a0f8: ldr x0, [x21, x8, lsl #3] & validate x0
        code[idx++] = 0xf8687aa0u; // ldr x0, [x21, x8, lsl #3]
        code[idx++] = 0xd367fc10u; // lsr x16, x0, #39
        int idx_cbnz0 = idx++;
        code[idx++] = 0xd35efc10u; // lsr x16, x0, #30
        int idx_cbz0  = idx++;
        code[idx++] = 0xf240081fu; // tst x0, #0x7
        int idx_bne0  = idx++;

        // 4. Stolen 0x124a0fc: ldr x8, [x0] (vtable) & validate x8
        code[idx++] = 0xf9400008u; // ldr x8, [x0]
        code[idx++] = 0xd367fd10u; // lsr x16, x8, #39
        int idx_cbnzv = idx++;
        code[idx++] = 0xd35efd10u; // lsr x16, x8, #30
        int idx_cbzv  = idx++;
        code[idx++] = 0xf240091fu; // tst x8, #0x7
        int idx_bnev  = idx++;

        // 5. Stolen 0x124a100: ldr x8, [x8, #0x50] & validate fn ptr x8
        code[idx++] = 0xf9402908u; // ldr x8, [x8, #0x50]
        code[idx++] = 0xd367fd10u; // lsr x16, x8, #39
        int idx_cbnzf = idx++;
        code[idx++] = 0xd35efd10u; // lsr x16, x8, #30
        int idx_cbzf  = idx++;
        code[idx++] = 0xf240051fu; // tst x8, #0x3
        int idx_bnef  = idx++;

        // Valid -> 0x4124a104 (blr x8)
        int idx_ldr_ok = idx++;
        code[idx++] = 0xd61f0200u; // br x16

        // Invalid -> 0x4124a108 [DIAG-743 id=4]
        int idx_bad = idx;
        code[idx++] = 0xa9bf47f0u;
        int idx_lcnt = idx++;
        code[idx++] = 0xb9400211u; code[idx++] = 0x11000631u; code[idx++] = 0xb9000211u;
        code[idx++] = 0xa8c147f0u;
        int idx_ldr_skip = idx++;
        code[idx++] = 0xd61f0200u; // br x16

        if (idx & 1) code[idx++] = 0xd503201fu;
        int lit_ok   = idx; idx += 2;
        int lit_skip = idx; idx += 2;
        int lit_cnt  = idx; idx += 2;
        code[idx_lcnt] = 0x58000010u | (((uint32_t)(lit_cnt - idx_lcnt) & 0x7ffffu) << 5);
        uint64_t v_cnt = (uint64_t)&g_guard_hits_743[4];

        auto br_bad_cbnz = [&](int at) { code[at] = 0xb5000010u | (((uint32_t)(idx_bad - at) & 0x7ffffu) << 5); };
        auto br_bad_cbz  = [&](int at) { code[at] = 0xb4000010u | (((uint32_t)(idx_bad - at) & 0x7ffffu) << 5); };
        auto br_bad_bne  = [&](int at) { code[at] = 0x54000001u | (((uint32_t)(idx_bad - at) & 0x7ffffu) << 5); };
        auto br_bad_bhs  = [&](int at) { code[at] = 0x54000002u | (((uint32_t)(idx_bad - at) & 0x7ffffu) << 5); };

        br_bad_cbnz(idx_cbnz1); br_bad_cbz(idx_cbz1);
        br_bad_bhs(idx_bhs8);
        br_bad_cbnz(idx_cbnz0); br_bad_cbz(idx_cbz0); br_bad_bne(idx_bne0);
        br_bad_cbnz(idx_cbnzv); br_bad_cbz(idx_cbzv); br_bad_bne(idx_bnev);
        br_bad_cbnz(idx_cbnzf); br_bad_cbz(idx_cbzf); br_bad_bne(idx_bnef);

        code[idx_ldr_ok]   = 0x58000010u | (((uint32_t)(lit_ok   - idx_ldr_ok)   & 0x7ffffu) << 5);
        code[idx_ldr_skip] = 0x58000010u | (((uint32_t)(lit_skip - idx_ldr_skip) & 0x7ffffu) << 5);

        uint64_t v_ok   = base + 0x124a104ULL;
        uint64_t v_skip = base + 0x124a108ULL;
        memcpy(tr, code, (size_t)idx * 4);
        memcpy(tr + lit_ok   * 4, &v_ok,   8);
        memcpy(tr + lit_skip * 4, &v_skip, 8);
        memcpy(tr + lit_cnt  * 4, &v_cnt,  8);
        __builtin___clear_cache((char*)tr, (char*)tr + idx * 4);

        uint32_t jmp[] = { 0x58000050u, 0xd61f0200u };
        uint64_t vt = (uint64_t)(uintptr_t)tr;
        memcpy(site, jmp, 8);
        memcpy(site + 8, &vt, 8);
        __builtin___clear_cache((char*)site, (char*)site + 16);
        LOGI("[HOOK 742] 0x4124a0f4 Type-Manager Table Bounds & Vtable Guard installed!");
    }

    // [HOOK 744-A] Guard malloc() second treebin search root load at 0x9d40ac..0x9d40bb
    {
        uint64_t base = g_main_base;
        auto fn_heal_treebin = +[](uint64_t m_ptr, uint32_t idx) {
            if (m_ptr >= 0x40000000ULL && m_ptr < 0x8000000000ULL && idx < 32u) {
                *(uint32_t*)(m_ptr + 0x64ULL) &= ~(1u << idx);
                *(uint64_t*)(m_ptr + 0x2b0ULL + (uint64_t)idx * 8ULL) = 0;
            }
        };
        uint8_t* site = (uint8_t*)(base + 0x9d40acULL);
        uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

        uint32_t code[36]{};
        int idx = 0;
        code[idx++] = 0x2a0803f1u; // mov w17, w8 (save bin idx)
        code[idx++] = 0x8b284e68u; // add x8, x19, w8, uxtw #3 (stolen 0x9d40ac)
        code[idx++] = 0xf9415915u; // ldr x21, [x8, #0x2b0]     (stolen 0x9d40b0)
        code[idx++] = 0xd367feb0u; // lsr x16, x21, #39
        int i_cbnz = idx++;
        code[idx++] = 0xd35efeb0u; // lsr x16, x21, #30
        int i_cbz = idx++;
        code[idx++] = 0xf2400abfu; // tst x21, #0x7
        int i_bne = idx++;
        int i_lro0 = idx++;        // ldr x16, [pc, #lit_ro0]
        code[idx++] = 0xeb1002bfu; // cmp x21, x16
        int i_blo_ok = idx++;      // b.lo ok
        int i_lro1 = idx++;        // ldr x16, [pc, #lit_ro1]
        code[idx++] = 0xeb1002bfu; // cmp x21, x16
        int i_blo_bad = idx++;     // b.lo bad
        int i_ok = idx;
        code[idx++] = 0xf94006a8u; // ldr x8, [x21, #0x8]       (stolen 0x9d40b4)
        code[idx++] = 0x927ef508u; // and x8, x8, #~3ULL        (stolen 0x9d40b8)
        int i_lcont = idx++;
        code[idx++] = 0xd61f0200u; // br x16 -> 0x9d40bc
        int i_bad = idx;
        code[idx++] = 0xa9be07e0u; // stp x0, x1, [sp, #-0x20]!
        code[idx++] = 0xa9017bfdu; // stp x29, x30, [sp, #0x10]
        code[idx++] = 0xaa1303e0u; // mov x0, x19
        code[idx++] = 0x2a1103e1u; // mov w1, w17
        int i_lheal = idx++;
        code[idx++] = 0xd63f0200u; // blr x16 -> fn_heal_treebin
        code[idx++] = 0xa9417bfdu; // ldp x29, x30, [sp, #0x10]
        code[idx++] = 0xa8c207e0u; // ldp x0, x1, [sp], #0x20
        int i_l4140 = idx++;
        code[idx++] = 0xd61f0200u; // br x16 -> 0x9d4140

        if (idx & 1) code[idx++] = 0xd503201fu;
        int lit_ro0  = idx; idx += 2;
        int lit_ro1  = idx; idx += 2;
        int lit_cont = idx; idx += 2;
        int lit_heal = idx; idx += 2;
        int lit_4140 = idx; idx += 2;

        code[i_cbnz]    = 0xb5000010u | (((uint32_t)(i_bad - i_cbnz)    & 0x7ffffu) << 5);
        code[i_cbz]     = 0xb4000010u | (((uint32_t)(i_bad - i_cbz)     & 0x7ffffu) << 5);
        code[i_bne]     = 0x54000001u | (((uint32_t)(i_bad - i_bne)     & 0x7ffffu) << 5);
        code[i_blo_ok]  = 0x54000003u | (((uint32_t)(i_ok  - i_blo_ok)  & 0x7ffffu) << 5);
        code[i_blo_bad] = 0x54000003u | (((uint32_t)(i_bad - i_blo_bad) & 0x7ffffu) << 5);
        code[i_lro0]    = 0x58000010u | (((uint32_t)(lit_ro0  - i_lro0)  & 0x7ffffu) << 5);
        code[i_lro1]    = 0x58000010u | (((uint32_t)(lit_ro1  - i_lro1)  & 0x7ffffu) << 5);
        code[i_lcont]   = 0x58000010u | (((uint32_t)(lit_cont - i_lcont) & 0x7ffffu) << 5);
        code[i_lheal]   = 0x58000010u | (((uint32_t)(lit_heal - i_lheal) & 0x7ffffu) << 5);
        code[i_l4140]   = 0x58000010u | (((uint32_t)(lit_4140 - i_l4140) & 0x7ffffu) << 5);

        uint64_t v_ro0  = base;
        uint64_t v_ro1  = base + 0x2bd1000ULL;
        uint64_t v_cont = base + 0x9d40bcULL;
        uint64_t v_heal = (uint64_t)(uintptr_t)fn_heal_treebin;
        uint64_t v_4140 = base + 0x9d4140ULL;
        memcpy(tr, code, (size_t)idx * 4);
        memcpy(tr + lit_ro0  * 4, &v_ro0,  8);
        memcpy(tr + lit_ro1  * 4, &v_ro1,  8);
        memcpy(tr + lit_cont * 4, &v_cont, 8);
        memcpy(tr + lit_heal * 4, &v_heal, 8);
        memcpy(tr + lit_4140 * 4, &v_4140, 8);
        __builtin___clear_cache((char*)tr, (char*)tr + idx * 4);

        uint32_t jmp[] = { 0x58000050u, 0xd61f0200u };
        uint64_t vt = (uint64_t)(uintptr_t)tr;
        memcpy(site, jmp, 8); memcpy(site + 8, &vt, 8);
        __builtin___clear_cache((char*)site, (char*)site + 16);
        LOGI("[HOOK 744-A] 0x9d40ac Second Treebin Root Guard installed!");
    }

    // [HOOK 744-B] Guard inlined PointerToArena lookups at 0x1354698 & 0x13554bc
    {
        uint64_t base = g_main_base;
        auto install_p2a_guard = [&](uint64_t site_off, uint64_t cont_off, uint64_t bad_off) {
            uint8_t* site = (uint8_t*)(base + site_off);
            uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
            uint32_t code[20]{};
            int idx = 0;
            code[idx++] = 0xd367fc50u; // lsr x16, x2, #39
            int i_c0 = idx++;
            code[idx++] = 0xd35efc50u; // lsr x16, x2, #30
            int i_c1 = idx++;
            code[idx++] = 0xd367fd10u; // lsr x16, x8, #39
            int i_c2 = idx++;
            code[idx++] = 0xd35efd10u; // lsr x16, x8, #30
            int i_c3 = idx++;
            code[idx++] = 0xd358fc49u; // lsr x9, x2, #24
            code[idx++] = 0x8b294d09u; // add x9, x8, w9, uxtw #3
            code[idx++] = 0xf941bd29u; // ldr x9, [x9, #0x378]
            int i_c4 = idx++;          // cbz x9, bad
            int i_lcont = idx++;
            code[idx++] = 0xd61f0200u; // br x16 -> cont
            int i_bad = idx;
            int i_lbad = idx++;
            code[idx++] = 0xd61f0200u; // br x16 -> bad
            if (idx & 1) code[idx++] = 0xd503201fu;
            int l_cont = idx; idx += 2;
            int l_bad  = idx; idx += 2;
            code[i_c0]    = 0xb5000010u | (((uint32_t)(i_bad - i_c0) & 0x7ffffu) << 5);
            code[i_c1]    = 0xb4000010u | (((uint32_t)(i_bad - i_c1) & 0x7ffffu) << 5);
            code[i_c2]    = 0xb5000010u | (((uint32_t)(i_bad - i_c2) & 0x7ffffu) << 5);
            code[i_c3]    = 0xb4000010u | (((uint32_t)(i_bad - i_c3) & 0x7ffffu) << 5);
            code[i_c4]    = 0xb4000009u | (((uint32_t)(i_bad - i_c4) & 0x7ffffu) << 5);
            code[i_lcont] = 0x58000010u | (((uint32_t)(l_cont - i_lcont) & 0x7ffffu) << 5);
            code[i_lbad]  = 0x58000010u | (((uint32_t)(l_bad  - i_lbad)  & 0x7ffffu) << 5);
            uint64_t vc = base + cont_off, vb = base + bad_off;
            memcpy(tr, code, (size_t)idx * 4);
            memcpy(tr + l_cont * 4, &vc, 8);
            memcpy(tr + l_bad  * 4, &vb, 8);
            __builtin___clear_cache((char*)tr, (char*)tr + idx * 4);
            uint32_t jmp[] = { 0x58000050u, 0xd61f0200u };
            uint64_t vt = (uint64_t)(uintptr_t)tr;
            memcpy(site, jmp, 8); memcpy(site + 8, &vt, 8);
            __builtin___clear_cache((char*)site, (char*)site + 16);
        };
        install_p2a_guard(0x1354698ULL, 0x13546a8ULL, 0x13546c0ULL);
        install_p2a_guard(0x13554bcULL, 0x13554ccULL, 0x13554e4ULL);
        LOGI("[HOOK 744-B] 0x1354698 & 0x13554bc PointerToArena Guards installed!");
    }

    // [HOOK 703-A] Guard malloc() treebin split-remainder bounds at 0x409d4004 + NOP 0x9d413c / 0x9d4420
    {
        uint64_t base = g_main_base;
        mprotect((void*)(base + 0x9d4000ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t nop = 0xd503201fu;
        memcpy((void*)(base + 0x9d413cULL), &nop, 4);
        memcpy((void*)(base + 0x9d4420ULL), &nop, 4);

        auto fn_probe3 = +[](uint64_t c, uint64_t rem, uint64_t endp) -> uint64_t {
            auto ok_ptr = [](uint64_t p) -> bool {
                return p >= 0x40000000ULL && p < 0x8000000000ULL && (p & 7ULL) == 0;
            };
            if (!ok_ptr(c) || !ok_ptr(rem) || !ok_ptr(endp) || endp < rem) return 0;
            static int s_pfd[2] = {-1, -1};
            static volatile int s_spin = 0;
            auto can_read16 = [&](uint64_t p) -> bool {
                while (__sync_lock_test_and_set(&s_spin, 1)) {}
                if (s_pfd[0] < 0) {
                    if (pipe(s_pfd) != 0) { __sync_lock_release(&s_spin); return false; }
                }
                char tmp[16];
                bool ok = (write(s_pfd[1], (const void*)p, 16) == 16 && read(s_pfd[0], tmp, 16) == 16);
                __sync_lock_release(&s_spin);
                return ok;
            };
            if (!can_read16(c) || !can_read16(rem) || !can_read16(endp)) return 0;
            return 1;
        };

        uint8_t* site = (uint8_t*)(base + 0x9d4004ULL);
        uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        uint32_t code[] = {
            0x8b1902b6, // 0x00: add x22, x21, x25
            0xeb1502df, // 0x04: cmp x22, x21
            0x54000289, // 0x08: b.ls +0x50 (0x58: bad_4140)
            0x8b190288, // 0x0c: add x8, x20, x25
            0xd350fd09, // 0x10: lsr x9, x8, #16 (>= 64KB?)
            0xb40001a9, // 0x14: cbz x9, +0x34 (0x48: fast_ok)
            0xa9bf7bfd, // 0x18: stp x29, x30, [sp, #-0x10]!
            0xaa1503e0, // 0x1c: mov x0, x21
            0xaa1603e1, // 0x20: mov x1, x22
            0x8b1402c2, // 0x24: add x2, x22, x20
            0x580001d0, // 0x28: ldr x16, [pc, #0x38] (0x60: fn_probe3)
            0xd63f0200, // 0x2c: blr x16
            0xa8c17bfd, // 0x30: ldp x29, x30, [sp], #0x10
            0x34000120, // 0x34: cbz w0, +0x24 (0x58: bad_4140)
            0xd503201f, // 0x38: nop
            0xd503201f, // 0x3c: nop
            0xd503201f, // 0x40: nop
            0xd503201f, // 0x44: nop
            // fast_ok (0x48):
            0x91018277, // 0x48: add x23, x19, #0x60
            0x580000f0, // 0x4c: ldr x16, [pc, #0x1c] (0x68: t_cont)
            0xd61f0200, // 0x50: br x16
            0xd503201f, // 0x54: nop
            // bad_4140 (0x58):
            0x580000d0, // 0x58: ldr x16, [pc, #0x18] (0x70: t_4140)
            0xd61f0200  // 0x5c: br x16
        };
        memcpy(tr, code, sizeof(code));
        uint64_t fn_p   = (uint64_t)fn_probe3;
        uint64_t t_cont = base + 0x9d4014ULL;
        uint64_t t_4140 = base + 0x9d4140ULL;
        memcpy(tr + 0x60, &fn_p, 8);
        memcpy(tr + 0x68, &t_cont, 8);
        memcpy(tr + 0x70, &t_4140, 8);
        __builtin___clear_cache((char*)tr, (char*)tr + 0x78);
        uint32_t jmp[] = { 0x58000050, 0xd61f0200 };
        uint64_t vt = (uint64_t)tr;
        memcpy(site, jmp, 8); memcpy(site + 8, &vt, 8);
        __builtin___clear_cache((char*)base + 0x9d4000ULL, (char*)base + 0x9d4430ULL);
        LOGI("[HOOK 703-A] 0x409d4004 Remainder Split Mapped-Page Guard installed!");
    }

    // [HOOK 705-A/B] Free() Smallbin Unlink Pointer Guards at 0x409d37a4 & 0x409d3938
    {
        uint64_t base = g_main_base;
        uint64_t t_end = base + 0x9d3b18ULL;

        // 705-A: 0x409d37a4 (prev chunk smallbin fd/bk x9, x10)
        {
            uint8_t* site = (uint8_t*)(base + 0x9d37a4ULL);
            uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
            uint32_t code[] = {
                0xa9412a89, // 0x00: ldp x9, x10, [x20, #0x10]
                0xd367fd30, // 0x04: lsr x16, x9, #39
                0xb5000230, // 0x08: cbnz x16, +0x44 (0x4c: bad_end)
                0xd35efd30, // 0x0c: lsr x16, x9, #30
                0xb40001f0, // 0x10: cbz x16, +0x3c (0x4c)
                0xf240093f, // 0x14: tst x9, #0x7
                0x540001a1, // 0x18: b.ne +0x34 (0x4c)
                0xd367fd50, // 0x1c: lsr x16, x10, #39
                0xb5000170, // 0x20: cbnz x16, +0x2c (0x4c)
                0xd35efd50, // 0x24: lsr x16, x10, #30
                0xb4000130, // 0x28: cbz x16, +0x24 (0x4c)
                0xf240095f, // 0x2c: tst x10, #0x7
                0x540000e1, // 0x30: b.ne +0x1c (0x4c)
                0xd343fd6b, // 0x34: lsr x11, x11, #3
                0xeb0a013f, // 0x38: cmp x9, x10
                0x540000c0, // 0x3c: b.eq +0x18 (0x54: is_eq)
                0x58000110, // 0x40: ldr x16, [pc, #0x20] (0x60: t_cont)
                0xd61f0200, // 0x44: br x16
                0xd503201f, // 0x48: nop
                0x580000f0, // 0x4c: ldr x16, [pc, #0x1c] (0x68: t_end)
                0xd61f0200, // 0x50: br x16
                0x580000f0, // 0x54: ldr x16, [pc, #0x1c] (0x70: t_eq)
                0xd61f0200  // 0x58: br x16
            };
            memcpy(tr, code, sizeof(code));
            uint64_t t_cont = base + 0x9d37b4ULL;
            uint64_t t_eq   = base + 0x9d38d4ULL;
            memcpy(tr + 0x60, &t_cont, 8);
            memcpy(tr + 0x68, &t_end, 8);
            memcpy(tr + 0x70, &t_eq, 8);
            __builtin___clear_cache((char*)tr, (char*)tr + 0x78);
            uint32_t jmp[] = { 0x58000050, 0xd61f0200 };
            uint64_t vt = (uint64_t)tr;
            memcpy(site, jmp, 8); memcpy(site + 8, &vt, 8);
            __builtin___clear_cache((char*)site, (char*)site + 16);
        }

        // 705-B: 0x409d3938 (next chunk smallbin fd/bk x8, x9)
        {
            uint8_t* site = (uint8_t*)(base + 0x9d3938ULL);
            uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
            uint32_t code[] = {
                0xa94126e8, // 0x00: ldp x8, x9, [x23, #0x10]
                0xd367fd10, // 0x04: lsr x16, x8, #39
                0xb5000230, // 0x08: cbnz x16, +0x44 (0x4c: bad_end)
                0xd35efd10, // 0x0c: lsr x16, x8, #30
                0xb40001f0, // 0x10: cbz x16, +0x3c (0x4c)
                0xf240091f, // 0x14: tst x8, #0x7
                0x540001a1, // 0x18: b.ne +0x34 (0x4c)
                0xd367fd30, // 0x1c: lsr x16, x9, #39
                0xb5000170, // 0x20: cbnz x16, +0x2c (0x4c)
                0xd35efd30, // 0x24: lsr x16, x9, #30
                0xb4000130, // 0x28: cbz x16, +0x24 (0x4c)
                0xf240093f, // 0x2c: tst x9, #0x7
                0x540000e1, // 0x30: b.ne +0x1c (0x4c)
                0xd343fd4a, // 0x34: lsr x10, x10, #3
                0xeb09011f, // 0x38: cmp x8, x9
                0x540000c0, // 0x3c: b.eq +0x18 (0x54: is_eq)
                0x58000110, // 0x40: ldr x16, [pc, #0x20] (0x60: t_cont)
                0xd61f0200, // 0x44: br x16
                0xd503201f, // 0x48: nop
                0x580000f0, // 0x4c: ldr x16, [pc, #0x1c] (0x68: t_end)
                0xd61f0200, // 0x50: br x16
                0x580000f0, // 0x54: ldr x16, [pc, #0x1c] (0x70: t_eq)
                0xd61f0200  // 0x58: br x16
            };
            memcpy(tr, code, sizeof(code));
            uint64_t t_cont = base + 0x9d3948ULL;
            uint64_t t_eq   = base + 0x9d3b50ULL;
            memcpy(tr + 0x60, &t_cont, 8);
            memcpy(tr + 0x68, &t_end, 8);
            memcpy(tr + 0x70, &t_eq, 8);
            __builtin___clear_cache((char*)tr, (char*)tr + 0x78);
            uint32_t jmp[] = { 0x58000050, 0xd61f0200 };
            uint64_t vt = (uint64_t)tr;
            memcpy(site, jmp, 8); memcpy(site + 8, &vt, 8);
            __builtin___clear_cache((char*)site, (char*)site + 16);
        }
        LOGI("[HOOK 705-A/B] 0x409d37a4 & 0x409d3938 Smallbin Unlink Guards installed!");
    }

    // [HOOK 790] dlmalloc unlink_large_chunk Treebin Pointer Guard at 0x409d2c78 (fixes 0x9d2c84 Signal 11)
    {
        uint64_t base = g_main_base;
        uint8_t* site = (uint8_t*)(base + 0x9d2c78ULL);
        uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t code[] = {
            // Validate child pointer x11: in [0x40000000, 0x8000000000) and (x11 & 7) == 0
            0xd367fd10u, // 0x00: lsr x16, x11, #39
            0xb5000170u, // 0x04: cbnz x16, +0x2c (to 0x30: bad_ptr)
            0xd35efd10u, // 0x08: lsr x16, x11, #30
            0xb4000130u, // 0x0c: cbz x16, +0x24 (to 0x30: bad_ptr)
            0xf240097fu, // 0x10: tst x11, #0x7
            0x540000e1u, // 0x14: b.ne +0x1c (to 0x30: bad_ptr)
            // Valid child: execute stolen instructions
            0xaa0a03ecu, // 0x18: mov x12, x10
            0xaa0b03eau, // 0x1c: mov x10, x11
            0xaa0b03e9u, // 0x20: mov x9, x11
            0xf8428d4bu, // 0x24: ldr x11, [x10, #0x28]!
            0x58000090u, // 0x28: ldr x16, [pc, #16] (to 0x38: t_cont)
            0xd61f0200u, // 0x2c: br x16
            // bad_ptr: stop traversal safely -> branch to 0x9d2cbc (mov x9, xzr)
            0x58000090u, // 0x30: ldr x16, [pc, #16] (to 0x40: t_stop)
            0xd61f0200u, // 0x34: br x16
        };
        uint64_t t_cont = base + 0x9d2c88ULL;
        uint64_t t_stop = base + 0x9d2cbcULL;
        memcpy(tr, code, sizeof(code));
        memcpy(tr + 0x38, &t_cont, 8);
        memcpy(tr + 0x40, &t_stop, 8);
        __builtin___clear_cache((char*)tr, (char*)tr + 0x48);

        uint32_t jmp[] = { 0x58000050u, 0xd61f0200u };
        uint64_t vt = (uint64_t)(uintptr_t)tr;
        memcpy(site, jmp, 8);
        memcpy(site + 8, &vt, 8);
        __builtin___clear_cache((char*)site, (char*)site + 16);
        LOGI("[HOOK 790] 0x409d2c78 Treebin Pointer Guard installed (eliminates 0x9d2c84 crash)!");
    }

    // [HOOK 791] Null x0 Guard at 0x40af01c4 (fixes run_790 Signal 11 fault_addr=0x40)
    {
        uint64_t base = g_main_base;
        uint8_t* site = (uint8_t*)(base + 0xaf01c4ULL);
        uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

        uint32_t code[] = {
            0xb4000100u, // 0x00: cbz x0, +0x20 (to 0x20: safe_exit)
            0xb9404008u, // 0x04: ldr w8, [x0, #0x40] (stolen)
            0x531d7108u, // 0x08: lsl w8, w8, #3      (stolen)
            0xf9402409u, // 0x0c: ldr x9, [x0, #0x48] (stolen)
            0xf8684928u, // 0x10: ldr x8, [x9, w8, uxtw] (stolen)
            0x580000f0u, // 0x14: ldr x16, [pc, #28]  (to 0x30: t_cont)
            0xd61f0200u, // 0x18: br x16
            0xd503201fu, // 0x1c: nop
            // safe_exit (0x20):
            0x580000d0u, // 0x20: ldr x16, [pc, #24]  (to 0x38: t_skip)
            0xd61f0200u, // 0x24: br x16
            0xd503201fu, // 0x28: nop
            0xd503201fu, // 0x2c: nop (align literal pool to 8B)
        };
        uint64_t t_cont = base + 0xaf01d4ULL;
        uint64_t t_skip = base + 0xaf02d8ULL;
        memcpy(tr, code, sizeof(code));
        memcpy(tr + 0x30, &t_cont, 8);
        memcpy(tr + 0x38, &t_skip, 8);
        __builtin___clear_cache((char*)tr, (char*)tr + 0x40);

        uint32_t jmp[] = { 0x58000050u, 0xd61f0200u };
        uint64_t vt = (uint64_t)(uintptr_t)tr;
        memcpy(site, jmp, 8);
        memcpy(site + 8, &vt, 8);
        __builtin___clear_cache((char*)site, (char*)site + 16);
        LOGI("[HOOK 791] 0x40af01c4 Null x0 Guard installed (eliminates 0xaf01c4 crash)!");
    }

    // [HOOK 792] dlmalloc best-fit treebin search guard at 0x409d40cc (fixes run_802 Signal 11)
    {
        uint64_t base = g_main_base;
        uint8_t* site = (uint8_t*)(base + 0x9d40ccULL);
        uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t code[] = {
            0xd367fd10u, // 0x00: lsr x16, x8, #39
            0xb5000170u, // 0x04: cbnz x16, +0x2c (to 0x30: bad)
            0xd35efd10u, // 0x08: lsr x16, x8, #30
            0xb4000130u, // 0x0c: cbz x16, +0x24 (to 0x30: bad)
            0xf240091fu, // 0x10: tst x8, #0x7
            0x540000e1u, // 0x14: b.ne +0x1c (to 0x30: bad)
            0xf9400509u, // 0x18: ldr x9, [x8, #0x8]              (stolen 0x9d40cc)
            0x927ef529u, // 0x1c: and x9, x9, #0xfffffffffffffffc (stolen 0x9d40d0)
            0xcb190129u, // 0x20: sub x9, x9, x25                 (stolen 0x9d40d4)
            0xeb16013fu, // 0x24: cmp x9, x22                     (stolen 0x9d40d8)
            0x58000090u, // 0x28: ldr x16, [pc, #16]              (to 0x38: t_cont)
            0xd61f0200u, // 0x2c: br x16
            // bad (0x30):
            0x58000090u, // 0x30: ldr x16, [pc, #16]              (to 0x40: t_exit)
            0xd61f0200u, // 0x34: br x16
        };
        uint64_t t_cont = base + 0x9d40dcULL;
        uint64_t t_exit = base + 0x9d40f8ULL;
        memcpy(tr, code, sizeof(code));
        memcpy(tr + 0x38, &t_cont, 8);
        memcpy(tr + 0x40, &t_exit, 8);
        __builtin___clear_cache((char*)tr, (char*)tr + 0x48);

        uint32_t jmp[] = { 0x58000050u, 0xd61f0200u };
        uint64_t vt = (uint64_t)(uintptr_t)tr;
        memcpy(site, jmp, 8);
        memcpy(site + 8, &vt, 8);
        __builtin___clear_cache((char*)site, (char*)site + 16);
        LOGI("[HOOK 792] 0x409d40cc Treebin Best-Fit Search Guard installed!");
    }

    // [HOOK 793] Smart-ptr target guard at 0x41354800 (fixes run_806 Signal 11 @ 0x1354808 fault_addr=0x150118)
    {
        uint64_t base = g_main_base;
        uint8_t* site = (uint8_t*)(base + 0x1354800ULL);
        uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t code[] = {
            0xf9400273u, // 0x00: ldr x19, [x19]                (stolen 0x1354800)
            0xd367fe70u, // 0x04: lsr x16, x19, #39
            0xb5000190u, // 0x08: cbnz x16, +0x30 (to 0x38: bad)
            0xd35efe70u, // 0x0c: lsr x16, x19, #30
            0xb4000150u, // 0x10: cbz x16, +0x28  (to 0x38: bad)
            0xf2400a7fu, // 0x14: tst x19, #0x7
            0x54000101u, // 0x18: b.ne +0x20      (to 0x38: bad)
            0x91002268u, // 0x1c: add x8, x19, #0x8             (stolen 0x1354804)
            0x885ffd09u, // 0x20: ldaxr w9, [x8]                (stolen 0x1354808)
            0x71000529u, // 0x24: subs w9, w9, #0x1             (stolen 0x135480c)
            0x880afd09u, // 0x28: stlxr w10, w9, [x8]           (stolen 0x1354810)
            0x35ffffaau, // 0x2c: cbnz w10, -12   (to 0x20)     (stolen 0x1354814)
            0x58000090u, // 0x30: ldr x16, [pc, #16] (to 0x40: t_cont) - preserves NZCV
            0xd61f0200u, // 0x34: br x16
            // bad (0x38):
            0x58000090u, // 0x38: ldr x16, [pc, #16] (to 0x48: t_exit)
            0xd61f0200u, // 0x3c: br x16
        };
        uint64_t t_cont = base + 0x1354818ULL;
        uint64_t t_exit = base + 0x1354828ULL;
        memcpy(tr, code, sizeof(code));
        memcpy(tr + 0x40, &t_cont, 8);
        memcpy(tr + 0x48, &t_exit, 8);
        __builtin___clear_cache((char*)tr, (char*)tr + 0x50);

        uint32_t jmp[] = { 0x58000050u, 0xd61f0200u };
        uint64_t vt = (uint64_t)(uintptr_t)tr;
        memcpy(site, jmp, 8);
        memcpy(site + 8, &vt, 8);
        __builtin___clear_cache((char*)site, (char*)site + 16);
        LOGI("[HOOK 793] 0x41354800 Smart-Ptr RefDec Guard installed!");
    }

    // [HOOK 794] Null x8 Guard at 0x41bacde8 (fixes run_823 Firenze cinematic Signal 11 @ 0x1bacdf0 fault_addr=0x8)
    {
        uint64_t base = g_main_base;
        uint8_t* site = (uint8_t*)(base + 0x1bacde8ULL);
        uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

        uint32_t code[24]{};
        int idx = 0;
        code[idx++] = 0xf27d3557u; // ands x23, x10, #0x1fff8  (stolen 0x1bacde8)
        int b_eq0 = idx++;         // b.eq skip_e50
        int b_n8  = idx++;         // cbz  x8, skip_e50
        code[idx++] = 0xd367fd10u; // lsr  x16, x8, #39
        int b_hi8 = idx++;         // cbnz x16, skip_e50
        code[idx++] = 0xd35efd10u; // lsr  x16, x8, #30
        int b_lo8 = idx++;         // cbz  x16, skip_e50
        code[idx++] = 0xb9400918u; // ldr  w24, [x8, #0x8]      (stolen 0x1bacdf0)
        code[idx++] = 0xaa1f03f6u; // mov  x22, xzr             (stolen 0x1bacdf4)
        int l_cont = idx++;        // ldr  x16, lit_cont
        code[idx++] = 0xd61f0200u; // br   x16
        int i_skip = idx;
        int l_e50 = idx++;         // ldr  x16, lit_e50
        code[idx++] = 0xd61f0200u; // br   x16
        if (idx & 1) code[idx++] = 0xd503201fu; // align literal pool to 8B
        int lit_cont = idx; idx += 2;
        int lit_e50  = idx; idx += 2;

        code[b_eq0]  = 0x54000000u | (((uint32_t)(i_skip - b_eq0) & 0x7ffffu) << 5); // b.eq
        code[b_n8]   = 0xb4000008u | (((uint32_t)(i_skip - b_n8)  & 0x7ffffu) << 5); // cbz x8
        code[b_hi8]  = 0xb5000010u | (((uint32_t)(i_skip - b_hi8) & 0x7ffffu) << 5); // cbnz x16
        code[b_lo8]  = 0xb4000010u | (((uint32_t)(i_skip - b_lo8) & 0x7ffffu) << 5); // cbz x16
        code[l_cont] = 0x58000010u | (((uint32_t)(lit_cont - l_cont) & 0x7ffffu) << 5);
        code[l_e50]  = 0x58000010u | (((uint32_t)(lit_e50  - l_e50)  & 0x7ffffu) << 5);

        uint64_t t_cont = base + 0x1bacdf8ULL;
        uint64_t t_e50  = base + 0x1bace50ULL;
        memcpy(tr, code, (size_t)idx * 4);
        memcpy(tr + lit_cont * 4, &t_cont, 8);
        memcpy(tr + lit_e50  * 4, &t_e50,  8);
        __builtin___clear_cache((char*)tr, (char*)tr + idx * 4);

        uint32_t jmp[] = { 0x58000050u, 0xd61f0200u };
        uint64_t vt = (uint64_t)(uintptr_t)tr;
        memcpy(site, jmp, 8);
        memcpy(site + 8, &vt, 8);
        __builtin___clear_cache((char*)site, (char*)site + 16);
        LOGI("[HOOK 794] 0x41bacde8 Null x8 Guard installed (i_skip=%d, sz=%dB)!", i_skip * 4, idx * 4);
    }





    // [FIX-LOAD-RESTORE] Prevent skipping mission and character restoration on SaveGame Load (0x17ba440 NOP)
    {
        uint8_t* site_rest = (uint8_t*)(g_main_base + 0x17ba440ULL);
        mprotect((void*)((uintptr_t)site_rest & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t nop_rest = 0xd503201fu; // nop (replaces 'cbnz w9, 0x17ba428')
        memcpy(site_rest, &nop_rest, 4);
        __builtin___clear_cache((char*)site_rest, (char*)site_rest + 4);
        LOGI("[FIX-LOAD-RESTORE] 0x417ba440 Mission Restore Gate NOPed -> Restoration ALWAYS runs!");
    }

    // [FIX-CLEAN-BOOT] Restore original instruction at 0x8bc824 (strb w9, [x8, #0x451])
    {
        uint64_t base = g_main_base;
        uint8_t* site_451 = (uint8_t*)(base + 0x8bc824ULL);
        mprotect((void*)((uintptr_t)site_451 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t orig_451 = 0x39114509u; // strb w9, [x8, #0x451]
        memcpy(site_451, &orig_451, 4);
        __builtin___clear_cache((char*)site_451, (char*)site_451 + 4);
        LOGI("[FIX-CLEAN-BOOT] Restored natural sequence boot state at 0x408bc824!");
    }

    // [HOOK 706-A] Null x21 Guard at 0x417b4388 (prevents Load SaveGame 0x17b4514 NULL deref)
    {
        uint64_t base = g_main_base;
        uint8_t* site = (uint8_t*)(base + 0x17b4388ULL);
        uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t code[40]{};
        int idx = 0;
        int i_x26 = idx++;
        int i_cbz21 = idx++;
        int i_cbzw8 = idx++;
        int i_tbz23 = idx++;
        int i_lc = idx++; code[idx++] = 0xd61f0200u;
        int i_w0 = idx; int i_l508 = idx++; code[idx++] = 0xd61f0200u;
        int i_3b = idx; int i_l3bc = idx++; code[idx++] = 0xd61f0200u;
        int i_n21 = idx;
        code[idx++] = 0xa9bf47f0u;
        int i_lcnt = idx++;
        code[idx++] = 0xb9400211u; code[idx++] = 0x11000631u; code[idx++] = 0xb9000211u;
        code[idx++] = 0xa8c147f0u;
        int i_nw8 = idx++;
        int i_l414 = idx++; code[idx++] = 0xd61f0200u;
        int i_588p = idx; int i_l588 = idx++; code[idx++] = 0xd61f0200u;
        if (idx & 1) code[idx++] = 0xd503201fu;
        int l_x26 = idx; idx += 2; int l_c = idx; idx += 2; int l_508 = idx; idx += 2;
        int l_3bc = idx; idx += 2; int l_414 = idx; idx += 2; int l_588 = idx; idx += 2; int l_cnt = idx; idx += 2;
        code[i_x26]   = 0x5800001au | (((uint32_t)(l_x26 - i_x26)  & 0x7ffffu) << 5);
        code[i_cbz21] = 0xb4000015u | (((uint32_t)(i_n21 - i_cbz21)& 0x7ffffu) << 5);
        code[i_cbzw8] = 0x34000008u | (((uint32_t)(i_w0  - i_cbzw8)& 0x7ffffu) << 5);
        code[i_tbz23] = 0x36000017u | (((uint32_t)(i_3b  - i_tbz23)& 0x7ffffu) << 5);
        code[i_nw8]   = 0x34000008u | (((uint32_t)(i_588p- i_nw8)  & 0x7ffffu) << 5);
        code[i_lc]    = 0x58000010u | (((uint32_t)(l_c   - i_lc)   & 0x7ffffu) << 5);
        code[i_l508]  = 0x58000010u | (((uint32_t)(l_508 - i_l508) & 0x7ffffu) << 5);
        code[i_l3bc]  = 0x58000010u | (((uint32_t)(l_3bc - i_l3bc) & 0x7ffffu) << 5);
        code[i_l414]  = 0x58000010u | (((uint32_t)(l_414 - i_l414) & 0x7ffffu) << 5);
        code[i_l588]  = 0x58000010u | (((uint32_t)(l_588 - i_l588) & 0x7ffffu) << 5);
        code[i_lcnt]  = 0x58000010u | (((uint32_t)(l_cnt - i_lcnt) & 0x7ffffu) << 5);
        uint64_t val_x26 = base + 0x39b1da0ULL;
        uint64_t t_cont  = base + 0x17b4398ULL;
        uint64_t t_508   = base + 0x17b4508ULL;
        uint64_t t_3bc   = base + 0x17b43bcULL;
        uint64_t t_414   = base + 0x17b4414ULL;
        uint64_t t_588   = base + 0x17b4588ULL;
        uint64_t v_cnt   = (uint64_t)&g_guard_hits_743[0];
        memcpy(tr, code, (size_t)idx * 4);
        memcpy(tr + l_x26 * 4, &val_x26, 8); memcpy(tr + l_c   * 4, &t_cont, 8);
        memcpy(tr + l_508 * 4, &t_508,   8); memcpy(tr + l_3bc * 4, &t_3bc,  8);
        memcpy(tr + l_414 * 4, &t_414,   8); memcpy(tr + l_588 * 4, &t_588,  8);
        memcpy(tr + l_cnt * 4, &v_cnt,   8);
        __builtin___clear_cache((char*)tr, (char*)tr + idx * 4);
        uint32_t jmp[] = { 0x58000050, 0xd61f0200 };
        uint64_t vt = (uint64_t)tr;
        memcpy(site, jmp, 8); memcpy(site + 8, &vt, 8);
        __builtin___clear_cache((char*)site, (char*)site + 16);
        LOGI("[HOOK 706-A] 0x417b4388 Null x21 Session-Load Guard installed!");
    }

    // [HOOK 707-A] Null x20 Guard at 0x417b5b34 (prevents 0x17b5b3c NULL deref during SaveGame Load)
    {
        uint64_t base = g_main_base;
        uint8_t* site = (uint8_t*)(base + 0x17b5b34ULL);
        uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t code[24]{};
        int idx = 0;
        int i_cbz = idx++;
        code[idx++] = 0x52800020u;
        int i_lfn = idx++; code[idx++] = 0xd63f0200u;
        code[idx++] = 0xf9400288u; code[idx++] = 0x911542e1u;
        int i_lc = idx++; code[idx++] = 0xd61f0200u;
        int i_n20 = idx;
        code[idx++] = 0xa9bf47f0u;
        int i_lcnt = idx++;
        code[idx++] = 0xb9400211u; code[idx++] = 0x11000631u; code[idx++] = 0xb9000211u;
        code[idx++] = 0xa8c147f0u;
        int i_ls = idx++; code[idx++] = 0xd61f0200u;
        if (idx & 1) code[idx++] = 0xd503201fu;
        int l_fn = idx; idx += 2; int l_c = idx; idx += 2; int l_s = idx; idx += 2; int l_cnt = idx; idx += 2;
        code[i_cbz]  = 0xb4000014u | (((uint32_t)(i_n20  - i_cbz)  & 0x7ffffu) << 5);
        code[i_lfn]  = 0x58000010u | (((uint32_t)(l_fn   - i_lfn)  & 0x7ffffu) << 5);
        code[i_lc]   = 0x58000010u | (((uint32_t)(l_c    - i_lc)   & 0x7ffffu) << 5);
        code[i_ls]   = 0x58000010u | (((uint32_t)(l_s    - i_ls)   & 0x7ffffu) << 5);
        code[i_lcnt] = 0x58000010u | (((uint32_t)(l_cnt  - i_lcnt) & 0x7ffffu) << 5);
        uint64_t fn_a3d8a8 = base + 0xa3d8a8ULL;
        uint64_t t_cont    = base + 0x17b5b44ULL;
        uint64_t t_skip    = base + 0x17b5b58ULL;
        uint64_t v_cnt     = (uint64_t)&g_guard_hits_743[1];
        memcpy(tr, code, (size_t)idx * 4);
        memcpy(tr + l_fn  * 4, &fn_a3d8a8, 8); memcpy(tr + l_c   * 4, &t_cont, 8);
        memcpy(tr + l_s   * 4, &t_skip,    8); memcpy(tr + l_cnt * 4, &v_cnt,  8);
        __builtin___clear_cache((char*)tr, (char*)tr + idx * 4);
        uint32_t jmp[] = { 0x58000050, 0xd61f0200 };
        uint64_t vt = (uint64_t)tr;
        memcpy(site, jmp, 8); memcpy(site + 8, &vt, 8);
        __builtin___clear_cache((char*)site, (char*)site + 16);
        LOGI("[HOOK 707-A] 0x417b5b34 Null x20 Session-Load Guard installed!");
    }

    // [HOOK 708-A] Null x20/x19 Guard at 0x41379080 [DIAG-743 id=2]
    {
        uint64_t base = g_main_base;
        uint8_t* site = (uint8_t*)(base + 0x1379080ULL);
        uint8_t* tr = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t code[24]{};
        int idx = 0;
        int i_cbz20 = idx++;
        code[idx++] = 0xf9401e93u;
        int i_cbz19 = idx++;
        code[idx++] = 0xb9401268u;
        int i_cbzw8 = idx++;
        code[idx++] = 0x91002268u;
        int i_lc = idx++; code[idx++] = 0xd61f0200u;
        int i_retp = idx;
        code[idx++] = 0xa9bf47f0u;
        int i_lcnt = idx++;
        code[idx++] = 0xb9400211u; code[idx++] = 0x11000631u; code[idx++] = 0xb9000211u;
        code[idx++] = 0xa8c147f0u;
        int i_lr = idx++; code[idx++] = 0xd61f0200u;
        if (idx & 1) code[idx++] = 0xd503201fu;
        int l_c = idx; idx += 2; int l_r = idx; idx += 2; int l_cnt = idx; idx += 2;
        code[i_cbz20] = 0xb4000014u | (((uint32_t)(i_retp - i_cbz20) & 0x7ffffu) << 5);
        code[i_cbz19] = 0xb4000013u | (((uint32_t)(i_retp - i_cbz19) & 0x7ffffu) << 5);
        code[i_cbzw8] = 0x34000008u | (((uint32_t)(i_retp - i_cbzw8) & 0x7ffffu) << 5);
        code[i_lc]    = 0x58000010u | (((uint32_t)(l_c    - i_lc)    & 0x7ffffu) << 5);
        code[i_lr]    = 0x58000010u | (((uint32_t)(l_r    - i_lr)    & 0x7ffffu) << 5);
        code[i_lcnt]  = 0x58000010u | (((uint32_t)(l_cnt  - i_lcnt)  & 0x7ffffu) << 5);
        uint64_t t_cont = base + 0x1379090ULL;
        uint64_t t_ret  = base + 0x1379160ULL;
        uint64_t v_cnt  = (uint64_t)&g_guard_hits_743[2];
        memcpy(tr, code, (size_t)idx * 4);
        memcpy(tr + l_c   * 4, &t_cont, 8);
        memcpy(tr + l_r   * 4, &t_ret,  8);
        memcpy(tr + l_cnt * 4, &v_cnt,  8);
        __builtin___clear_cache((char*)tr, (char*)tr + idx * 4);
        uint32_t jmp[] = { 0x58000050, 0xd61f0200 };
        uint64_t vt = (uint64_t)tr;
        memcpy(site, jmp, 8); memcpy(site + 8, &vt, 8);
        __builtin___clear_cache((char*)site, (char*)site + 16);
        LOGI("[HOOK 708-A] 0x41379080 Null x20/x19 Session-Reset Guard installed!");
    }

    // [CLEANUP] loop patch removed

    // [HOOK] In-Place Atomic 4-Byte Patches for Game Loop Render & Present
    // [CLEANUP] loop patch removed

    // [CLEANUP] loop patch removed

    // [CLEANUP] loop patch removed

    // [HOOK] In-Place Atomic Patches to Permanently Prevent Game Loop Early Exit:
    // [CLEANUP] loop patch removed

    // [CLEANUP] loop patch removed









    

    

    

    // [RUN 547] Probe cur_job assignment at 0x40a82d1c to catch base=-1 origin
    {
        uint8_t* site_d1c = (uint8_t*)(g_main_base + 0xa82d1cULL);
        static uint8_t* s_tramp_d1c = nullptr;
        if (!s_tramp_d1c) {
            s_tramp_d1c = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        }
        mprotect((void*)((uintptr_t)site_d1c & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t t_d1c[] = {
            0xd10203ff, // 0x00: sub sp, sp, #0x80
            0xa90007e0, // 0x04: stp x0, x1, [sp, #0x00]
            0xa9010fe2, // 0x08: stp x2, x3, [sp, #0x10]
            0xa90227e8, // 0x0c: stp x8, x9, [sp, #0x20]
            0xa9032fea, // 0x10: stp x10, x11, [sp, #0x30]
            0xa90437ec, // 0x14: stp x12, x13, [sp, #0x40]
            0xa9053fee, // 0x18: stp x14, x15, [sp, #0x50]
            0xf90033fe, // 0x1c: str x30, [sp, #0x60]
            0xaa0f03e0, // 0x20: mov x0, x15
            0xaa1d03e1, // 0x24: mov x1, x29
            0x58000250, // 0x28: ldr x16, [pc, #72] (0x70: fn_bad_job)
            0xd63f0200, // 0x2c: blr x16
            0xa94007e0, // 0x30: ldp x0, x1, [sp, #0x00]
            0xa9410fe2, // 0x34: ldp x2, x3, [sp, #0x10]
            0xa94227e8, // 0x38: ldp x8, x9, [sp, #0x20]
            0xa9432fea, // 0x3c: ldp x10, x11, [sp, #0x30]
            0xa94437ec, // 0x40: ldp x12, x13, [sp, #0x40]
            0xa9453fee, // 0x44: ldp x14, x15, [sp, #0x50]
            0xf94033fe, // 0x48: ldr x30, [sp, #0x60]
            0x910203ff, // 0x4c: add sp, sp, #0x80
            0x52803708, // 0x50: mov w8, #0x1b8
            0x9b0852e8, // 0x54: madd x8, x23, x8, x20
            0xf901490f, // 0x58: str x15, [x8, #0x290]
            0x52800028, // 0x5c: mov w8, #0x1
            0x580000d0, // 0x60: ldr x16, [pc, #24] (0x78: ret_a82d2c)
            0xd61f0200, // 0x64: br x16
            0xd503201f, // 0x68: nop
            0xd503201f  // 0x6c: nop
        };
        memcpy(s_tramp_d1c, t_d1c, sizeof(t_d1c));
        uint64_t fn_job  = (uint64_t)&probe_bad_job_547;
        uint64_t ret_d2c = g_main_base + 0xa82d2cULL;
        memcpy(s_tramp_d1c + 0x70, &fn_job, 8);
        memcpy(s_tramp_d1c + 0x78, &ret_d2c, 8);
        uint32_t jmp_d1c[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_d1c = (uint64_t)s_tramp_d1c;
        memcpy(site_d1c, jmp_d1c, 8);
        memcpy(site_d1c + 8, &val_d1c, 8);
        __builtin___clear_cache((char*)site_d1c, (char*)site_d1c + 16);
        LOGI("[RUN 547] 0x40a82d1c Job Probe installed!");
    }

    // [RUN 551] Trace all sequential reads on 0x404 PerlinNoise asset at 0x40a82dcc
    {
        uint8_t* site_dcc = (uint8_t*)(g_main_base + 0xa82dccULL);
        static uint8_t* s_tramp_dcc = nullptr;
        if (!s_tramp_dcc) {
            s_tramp_dcc = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        }
        mprotect((void*)((uintptr_t)site_dcc & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t t_dcc[] = {
            0xd10143ff, // 0x00: sub sp, sp, #0x50
            0xa90007e0, // 0x04: stp x0, x1, [sp, #0x00]
            0xa9010fe2, // 0x08: stp x2, x3, [sp, #0x10]
            0xa90217e4, // 0x0c: stp x4, x5, [sp, #0x20]
            0xa9031fe6, // 0x10: stp x6, x7, [sp, #0x30]
            0xf90023fe, // 0x14: str x30, [sp, #0x40]
            0xaa1e03e6, // 0x18: mov x6, x30
            0xaa1d03e7, // 0x1c: mov x7, x29
            0x58000250, // 0x20: ldr x16, [pc, #0x48] (0x68: fn_probe)
            0xd63f0200, // 0x24: blr x16
            0xa94007e0, // 0x28: ldp x0, x1, [sp, #0x00]
            0xa9410fe2, // 0x2c: ldp x2, x3, [sp, #0x10]
            0xa94217e4, // 0x30: ldp x4, x5, [sp, #0x20]
            0xa9431fe6, // 0x34: ldp x6, x7, [sp, #0x30]
            0xf94023fe, // 0x38: ldr x30, [sp, #0x40]
            0x910143ff, // 0x3c: add sp, sp, #0x50
            0xd101c3ff, // 0x40: sub sp, sp, #0x70
            0xa9016ffc, // 0x44: stp x28, x27, [sp, #0x10]
            0xa90267fa, // 0x48: stp x26, x25, [sp, #0x20]
            0xa9035ff8, // 0x4c: stp x24, x23, [sp, #0x30]
            0x58000110, // 0x50: ldr x16, [pc, #0x20] (0x70: ret_a82ddc)
            0xd61f0200, // 0x54: br x16
            0xd503201f, // 0x58: nop
            0xd503201f, // 0x5c: nop
            0xd503201f, // 0x60: nop
            0xd503201f  // 0x64: nop
        };
        memcpy(s_tramp_dcc, t_dcc, sizeof(t_dcc));
        uint64_t fn_dcc = (uint64_t)&probe_a82dcc_fn;
        uint64_t ret_dcc = g_main_base + 0xa82ddcULL;
        memcpy(s_tramp_dcc + 0x68, &fn_dcc, 8);
        memcpy(s_tramp_dcc + 0x70, &ret_dcc, 8);
        uint32_t jmp_dcc[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_dcc = (uint64_t)s_tramp_dcc;
        memcpy(site_dcc, jmp_dcc, 8);
        memcpy(site_dcc + 8, &val_dcc, 8);
        __builtin___clear_cache((char*)site_dcc, (char*)site_dcc + 16);
        LOGI("[RUN 551] 0x40a82dcc 404-Read Probe installed at %p!", s_tramp_dcc);
    }

    // [RUN 552] IO Manager & Async Read Submit Probes (0x409e5884, 0x40a7ea0c, 0x40a7ed18)
    {
        uint8_t* site_5884 = (uint8_t*)(g_main_base + 0x9e5884ULL);
        static uint8_t* s_tramp_5884 = nullptr;
        if (!s_tramp_5884) s_tramp_5884 = (uint8_t*)mmap(nullptr, 4096, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site_5884 & ~4095ULL), 4096, PROT_READ|PROT_WRITE|PROT_EXEC);
        uint32_t t_5884[] = {
            0xd10143ff, // 0x00: sub sp, sp, #0x50
            0xa90007e0, // 0x04: stp x0, x1, [sp, #0x00]
            0xa9010fe2, // 0x08: stp x2, x3, [sp, #0x10]
            0xa90217e4, // 0x0c: stp x4, x5, [sp, #0x20]
            0xa9031fe6, // 0x10: stp x6, x7, [sp, #0x30]
            0xf90023fe, // 0x14: str x30, [sp, #0x40]
            0xaa0503e1, // 0x18: mov x1, x5 (off)
            0x2a0403e2, // 0x1c: mov w2, w4 (sz)
            0x58000250, // 0x20: ldr x16, [pc, #0x48] (0x68: fn)
            0xd63f0200, // 0x24: blr x16
            0xa94007e0, // 0x28: ldp x0, x1, [sp, #0x00]
            0xa9410fe2, // 0x2c: ldp x2, x3, [sp, #0x10]
            0xa94217e4, // 0x30: ldp x4, x5, [sp, #0x20]
            0xa9431fe6, // 0x34: ldp x6, x7, [sp, #0x30]
            0xf94023fe, // 0x38: ldr x30, [sp, #0x40]
            0x910143ff, // 0x3c: add sp, sp, #0x50
            0xf81a0ffb, // 0x40: str x27, [sp, #-0x60]!
            0xa90167fa, // 0x44: stp x26, x25, [sp, #0x10]
            0xa9025ff8, // 0x48: stp x24, x23, [sp, #0x20]
            0xa90357f6, // 0x4c: stp x22, x21, [sp, #0x30]
            0x58000110, // 0x50: ldr x16, [pc, #0x20] (0x70: ret)
            0xd61f0200, // 0x54: br x16
            0xd503201f, 0xd503201f, 0xd503201f, 0xd503201f
        };
        memcpy(s_tramp_5884, t_5884, sizeof(t_5884));
        uint64_t fn_5884 = (uint64_t)&probe_9e5884_fn;
        uint64_t ret_5884 = g_main_base + 0x9e5894ULL;
        memcpy(s_tramp_5884 + 0x68, &fn_5884, 8);
        memcpy(s_tramp_5884 + 0x70, &ret_5884, 8);
        uint32_t jmp_5884[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_5884 = (uint64_t)s_tramp_5884;
        memcpy(site_5884, jmp_5884, 8);
        memcpy(site_5884 + 8, &val_5884, 8);
        __builtin___clear_cache((char*)site_5884, (char*)site_5884 + 16);
    }
    {
        uint8_t* site_ea0c = (uint8_t*)(g_main_base + 0xa7ea0cULL);
        static uint8_t* s_tramp_ea0c = nullptr;
        if (!s_tramp_ea0c) s_tramp_ea0c = (uint8_t*)mmap(nullptr, 4096, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site_ea0c & ~4095ULL), 4096, PROT_READ|PROT_WRITE|PROT_EXEC);
        uint32_t t_ea0c[] = {
            0xd10103ff, // 0x00: sub sp, sp, #0x40
            0xa90007e0, // 0x04: stp x0, x1, [sp, #0x00]
            0xa9010fe2, // 0x08: stp x2, x3, [sp, #0x10]
            0xf90013fe, // 0x0c: str x30, [sp, #0x20]
            0x58000210, // 0x10: ldr x16, [pc, #0x40] (0x50: fn)
            0xd63f0200, // 0x14: blr x16
            0xa94007e0, // 0x18: ldp x0, x1, [sp, #0x00]
            0xa9410fe2, // 0x1c: ldp x2, x3, [sp, #0x10]
            0xf94013fe, // 0x20: ldr x30, [sp, #0x20]
            0x910103ff, // 0x24: add sp, sp, #0x40
            0xd101c3ff, // 0x28: sub sp, sp, #0x70
            0xf9000bfb, // 0x2c: str x27, [sp, #0x10]
            0xa90267fa, // 0x30: stp x26, x25, [sp, #0x20]
            0xa9035ff8, // 0x34: stp x24, x23, [sp, #0x30]
            0x58000110, // 0x38: ldr x16, [pc, #0x20] (0x58: ret)
            0xd61f0200, // 0x3c: br x16
            0xd503201f, 0xd503201f, 0xd503201f, 0xd503201f
        };
        memcpy(s_tramp_ea0c, t_ea0c, sizeof(t_ea0c));
        uint64_t fn_ea0c = (uint64_t)&probe_a7ea0c_fn;
        uint64_t ret_ea0c = g_main_base + 0xa7ea1cULL;
        memcpy(s_tramp_ea0c + 0x50, &fn_ea0c, 8);
        memcpy(s_tramp_ea0c + 0x58, &ret_ea0c, 8);
        uint32_t jmp_ea0c[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_ea0c = (uint64_t)s_tramp_ea0c;
        memcpy(site_ea0c, jmp_ea0c, 8);
        memcpy(site_ea0c + 8, &val_ea0c, 8);
        __builtin___clear_cache((char*)site_ea0c, (char*)site_ea0c + 16);
    }
    {
        uint8_t* site_ed18 = (uint8_t*)(g_main_base + 0xa7ed18ULL);
        static uint8_t* s_tramp_ed18 = nullptr;
        if (!s_tramp_ed18) s_tramp_ed18 = (uint8_t*)mmap(nullptr, 4096, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site_ed18 & ~4095ULL), 4096, PROT_READ|PROT_WRITE|PROT_EXEC);
        uint32_t t_ed18[] = {
            0xd10103ff, // 0x00: sub sp, sp, #0x40
            0xa90007e0, // 0x04: stp x0, x1, [sp, #0x00]
            0xa9010fe2, // 0x08: stp x2, x3, [sp, #0x10]
            0xf90013fe, // 0x0c: str x30, [sp, #0x20]
            0xaa1403e1, // 0x10: mov x1, x20 (stream)
            0x58000230, // 0x14: ldr x16, [pc, #0x44] (0x58: fn)
            0xd63f0200, // 0x18: blr x16
            0xa94007e0, // 0x1c: ldp x0, x1, [sp, #0x00]
            0xa9410fe2, // 0x20: ldp x2, x3, [sp, #0x10]
            0xf94013fe, // 0x24: ldr x30, [sp, #0x20]
            0x910103ff, // 0x28: add sp, sp, #0x40
            0x2a0003f5, // 0x2c: mov w21, w0
            0x34000080, // 0x30: cbz w0, +16 (0x40)
            0xf9400ee8, // 0x34: ldr x8, [x23, #0x18]
            0x8b1a0108, // 0x38: add x8, x8, x26
            0xf9000ee8, // 0x3c: str x8, [x23, #0x18]
            0x58000110, // 0x40: ldr x16, [pc, #0x20] (0x60: ret)
            0xd61f0200, // 0x44: br x16
            0xd503201f, 0xd503201f, 0xd503201f, 0xd503201f
        };
        memcpy(s_tramp_ed18, t_ed18, sizeof(t_ed18));
        uint64_t fn_ed18 = (uint64_t)&probe_a7ed18_fn;
        uint64_t ret_ed18 = g_main_base + 0xa7ed2cULL;
        memcpy(s_tramp_ed18 + 0x58, &fn_ed18, 8);
        memcpy(s_tramp_ed18 + 0x60, &ret_ed18, 8);
        uint32_t jmp_ed18[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_ed18 = (uint64_t)s_tramp_ed18;
        memcpy(site_ed18, jmp_ed18, 8);
        memcpy(site_ed18 + 8, &val_ed18, 8);
        __builtin___clear_cache((char*)site_ed18, (char*)site_ed18 + 16);
        LOGI("[RUN 552] IO-XRAY Probes installed (5884/ea0c/ed18)!");
    }

    // [RUN 546] Clamp corrupt skip >= 16MB (e.g. 0x7f742d6b) at 0x40a1320c before Skip(w1)
    {
        uint8_t* site_320c = (uint8_t*)(g_main_base + 0xa1320cULL);
        static uint8_t* s_tramp_320c = nullptr;
        if (!s_tramp_320c) {
            s_tramp_320c = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        }
        mprotect((void*)((uintptr_t)site_320c & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t t_320c[] = {
            0xf94157e0, // 0x00: ldr x0, [sp, #0x2a8]
            0xb945fbe1, // 0x04: ldr w1, [sp, #0x5f8]
            0x53187c28, // 0x08: lsr w8, w1, #24
            0x34000188, // 0x0c: cbz w8, +48 (0x3c: normal_path)
            0xd10083ff, // 0x10: sub sp, sp, #0x20
            0xa9007be0, // 0x14: stp x0, x30, [sp, #0x00]
            0x2a0103e0, // 0x18: mov w0, w1
            0x580001f0, // 0x1c: ldr x16, [pc, #60] (0x58: fn_clamp)
            0xd63f0200, // 0x20: blr x16
            0x2a1f03e1, // 0x24: mov w1, wzr
            0xa9407be0, // 0x28: ldp x0, x30, [sp, #0x00]
            0x910083ff, // 0x2c: add sp, sp, #0x20
            0x14000003, // 0x30: b +12 (0x3c: normal_path)
            0xd503201f, // 0x34: nop
            0xd503201f, // 0x38: nop
            // normal_path (0x3c):
            0xf9400008, // 0x3c: ldr x8, [x0]
            0xf9404108, // 0x40: ldr x8, [x8, #0x80]
            0x58000070, // 0x44: ldr x16, [pc, #12] (0x50: ret_a1321c)
            0xd61f0200, // 0x48: br x16
            0xd503201f  // 0x4c: nop
        };
        memcpy(s_tramp_320c, t_320c, sizeof(t_320c));
        uint64_t ret_321c = g_main_base + 0xa1321cULL;
        uint64_t fn_clamp = (uint64_t)&clamp_a13214_fn;
        memcpy(s_tramp_320c + 0x50, &ret_321c, 8);
        memcpy(s_tramp_320c + 0x58, &fn_clamp, 8);
        uint32_t jmp_320c[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_320c = (uint64_t)s_tramp_320c;
        memcpy(site_320c, jmp_320c, 8);
        memcpy(site_320c + 8, &val_320c, 8);
        __builtin___clear_cache((char*)site_320c, (char*)site_320c + 16);
        LOGI("[RUN 546] 0x40a1320c Corrupt-Skip Clamp Guard installed!");
    }

    // [RUN 545 DISABLED] Probe 0x40a131f8
    if (false) {
        uint8_t* site_a13 = (uint8_t*)(g_main_base + 0xa131f8ULL);
        static uint8_t* s_tramp_a13 = nullptr;
        if (!s_tramp_a13) {
            s_tramp_a13 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        }
        mprotect((void*)((uintptr_t)site_a13 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t t_a13[] = {
            0xf94157e0, // 0x00: ldr x0, [sp, #0x2a8]
            0x9117e3e1, // 0x04: add x1, sp, #0x5f8
            0xf9400008, // 0x08: ldr x8, [x0]
            0xf9402108, // 0x0c: ldr x8, [x8, #0x40]
            0xd10103ff, // 0x10: sub sp, sp, #0x40
            0xa90007e0, // 0x14: stp x0, x1, [sp, #0x00]
            0xa9017be8, // 0x18: stp x8, x30, [sp, #0x10]
            0xaa0803e2, // 0x1c: mov x2, x8
            0x2a1f03e3, // 0x20: mov w3, wzr
            0x580001f0, // 0x24: ldr x16, [pc, #60] (0x60: fn_log)
            0xd63f0200, // 0x28: blr x16
            0xa94007e0, // 0x2c: ldp x0, x1, [sp, #0x00]
            0xa9417be8, // 0x30: ldp x8, x30, [sp, #0x10]
            0xd63f0100, // 0x34: blr x8
            0xa94007e0, // 0x38: ldp x0, x1, [sp, #0x00]
            0xf9400be2, // 0x3c: ldr x2, [sp, #0x10]
            0x52800023, // 0x40: mov w3, #1
            0x580000f0, // 0x44: ldr x16, [pc, #28] (0x60: fn_log)
            0xd63f0200, // 0x48: blr x16
            0xf9400ffe, // 0x4c: ldr x30, [sp, #0x18]
            0x910103ff, // 0x50: add sp, sp, #0x40
            0x580000b0, // 0x54: ldr x16, [pc, #20] (0x68: ret_a1320c)
            0xd61f0200, // 0x58: br x16
            0xd503201f  // 0x5c: nop
        };
        memcpy(s_tramp_a13, t_a13, sizeof(t_a13));
        uint64_t fn_a13  = (uint64_t)&probe_a13208_fn;
        uint64_t ret_a13 = g_main_base + 0xa1320cULL;
        memcpy(s_tramp_a13 + 0x60, &fn_a13, 8);
        memcpy(s_tramp_a13 + 0x68, &ret_a13, 8);
        uint32_t jmp_a13[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_a13 = (uint64_t)s_tramp_a13;
        memcpy(site_a13, jmp_a13, 8);
        memcpy(site_a13 + 8, &val_a13, 8);
        __builtin___clear_cache((char*)site_a13, (char*)site_a13 + 16);
        LOGI("[RUN 544] 0x40a131f8 Probe installed!");
    }

    // [RUN 540] Break Infinite Out-of-Bounds Chunk Loop at 0x40a05110 (b.hs -> exit 0x40a051a4)
    {
        uint8_t* site_5110 = (uint8_t*)(g_main_base + 0xa05110ULL);
        static uint8_t* s_tramp_5110 = nullptr;
        if (!s_tramp_5110) {
            s_tramp_5110 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        }
        mprotect((void*)((uintptr_t)site_5110 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t t_5110[] = {
            0x6b09015f, // 0x00: cmp w10, w9
            0x54000102, // 0x04: b.hs +32 (0x24: overflow_exit)
            0xf9401a6b, // 0x08: ldr x11, [x19, #0x30]
            0x531e754a, // 0x0c: lsl w10, w10, #2
            0x2a1f03e9, // 0x10: mov w9, wzr
            0x786a496a, // 0x14: ldrh w10, [x11, w10, uxtw]
            0x580003d0, // 0x18: ldr x16, [pc, #120] (0x90: target_5098)
            0xd61f0200, // 0x1c: br x16
            0xd503201f, // 0x20: nop
            // overflow_exit (0x24):
            0xd10203ff, // 0x24: sub sp, sp, #0x80
            0xa90007e0, // 0x28: stp x0, x1, [sp, #0x00]
            0xa9010fe2, // 0x2c: stp x2, x3, [sp, #0x10]
            0xa90227e8, // 0x30: stp x8, x9, [sp, #0x20]
            0xa9032fea, // 0x34: stp x10, x11, [sp, #0x30]
            0xa90437ec, // 0x38: stp x12, x13, [sp, #0x40]
            0xa9053fee, // 0x3c: stp x14, x15, [sp, #0x50]
            0xf90033fe, // 0x40: str x30, [sp, #0x60]
            0xaa1303e0, // 0x44: mov x0, x19
            0x2a0a03e1, // 0x48: mov w1, w10
            0x2a0903e2, // 0x4c: mov w2, w9
            0x2a1403e3, // 0x50: mov w3, w20
            0x58000230, // 0x54: ldr x16, [pc, #68] (0x98: fn_log_540)
            0xd63f0200, // 0x58: blr x16
            0xa94007e0, // 0x5c: ldp x0, x1, [sp, #0x00]
            0xa9410fe2, // 0x60: ldp x2, x3, [sp, #0x10]
            0xa94227e8, // 0x64: ldp x8, x9, [sp, #0x20]
            0xa9432fea, // 0x68: ldp x10, x11, [sp, #0x30]
            0xa94437ec, // 0x6c: ldp x12, x13, [sp, #0x40]
            0xa9453fee, // 0x70: ldp x14, x15, [sp, #0x50]
            0xf94033fe, // 0x74: ldr x30, [sp, #0x60]
            0x910203ff, // 0x78: add sp, sp, #0x80
            0x58000070, // 0x7c: ldr x16, [pc, #12] (0x88: target_51a4)
            0xd61f0200, // 0x80: br x16
            0xd503201f  // 0x84: nop
        };
        memcpy(s_tramp_5110, t_5110, sizeof(t_5110));
        uint64_t t_51a4 = g_main_base + 0xa051a4ULL;
        uint64_t t_5098 = g_main_base + 0xa05098ULL;
        uint64_t fn_540 = (uint64_t)&log_540_loop_exit;
        memcpy(s_tramp_5110 + 0x88, &t_51a4, 8);
        memcpy(s_tramp_5110 + 0x90, &t_5098, 8);
        memcpy(s_tramp_5110 + 0x98, &fn_540, 8);
        uint32_t jmp_5110[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_5110 = (uint64_t)s_tramp_5110;
        memcpy(site_5110, jmp_5110, 8);
        memcpy(site_5110 + 8, &val_5110, 8);
        __builtin___clear_cache((char*)site_5110, (char*)site_5110 + 16);
        LOGI("[RUN 540] 0x40a05110 Chunk Loop Exit Guard installed!");
    }

    // [RUN 538] Safe Probe at 0x40a7fbfc to inspect real BigFileAsynchStream & caller
    {
        uint8_t* site_fbfc = (uint8_t*)(g_main_base + 0xa7fbfcULL);
        static uint8_t* s_tramp_fbfc = nullptr;
        if (!s_tramp_fbfc) {
            s_tramp_fbfc = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                          MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        }
        mprotect((void*)((uintptr_t)site_fbfc & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t t_fbfc[] = {
            0xd10103ff, // 0x00: sub sp, sp, #0x40
            0xa90007e0, // 0x04: stp x0, x1, [sp, #0x00]
            0xa9010fe2, // 0x08: stp x2, x3, [sp, #0x10]
            0xf90013fe, // 0x0c: str x30, [sp, #0x20]
            0xaa1e03e2, // 0x10: mov x2, x30
            0xaa1d03e3, // 0x14: mov x3, x29
            0x58000190, // 0x18: ldr x16, [pc, #48] (0x48: probe_fn)
            0xd63f0200, // 0x1c: blr x16
            0xa94007e0, // 0x20: ldp x0, x1, [sp, #0x00]
            0xa9410fe2, // 0x24: ldp x2, x3, [sp, #0x10]
            0xf94013fe, // 0x28: ldr x30, [sp, #0x20]
            0x910103ff, // 0x2c: add sp, sp, #0x40
            0xa9bd57f6, // 0x30: stp x22, x21, [sp, #-0x30]!
            0xa9014ff4, // 0x34: stp x20, x19, [sp, #0x10]
            0xa9027bfd, // 0x38: stp x29, x30, [sp, #0x20]
            0x910083fd, // 0x3c: add x29, sp, #0x20
            0x58000090, // 0x40: ldr x16, [pc, #16] (0x50: ret_a7fc0c)
            0xd61f0200  // 0x44: br x16
        };
        memcpy(s_tramp_fbfc, t_fbfc, sizeof(t_fbfc));
        uint64_t fn_probe = (uint64_t)&probe_a7fbfc_fn;
        uint64_t ret_fbfc = g_main_base + 0xa7fc0cULL;
        memcpy(s_tramp_fbfc + 0x48, &fn_probe, 8);
        memcpy(s_tramp_fbfc + 0x50, &ret_fbfc, 8);
        uint32_t jmp_fbfc[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_fbfc = (uint64_t)s_tramp_fbfc;
        memcpy(site_fbfc, jmp_fbfc, 8);
        memcpy(site_fbfc + 8, &val_fbfc, 8);
        __builtin___clear_cache((char*)site_fbfc, (char*)site_fbfc + 16);
        LOGI("[RUN 538] 0x40a7fbfc Safe Stream Probe installed at %p!", s_tramp_fbfc);
    }

    // [RUN 541] Safe NULL-Dst Skip at 0x40a82f14 (skips memcpy ONLY, preserves [x22]/[x28] cursor advance at 0x40a82f24!)
    {
        uint8_t* site_f14 = (uint8_t*)(g_main_base + 0xa82f14ULL);
        static uint8_t* s_tramp_f14 = nullptr;
        if (!s_tramp_f14) {
            s_tramp_f14 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        }
        mprotect((void*)((uintptr_t)site_f14 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t t_f14[] = {
            0xb40000f5, // 0x00: cbz x21, +28 (0x1c: skip memcpy, advance cursors at 0xa82f24)
            0x8b090101, // 0x04: add x1, x8, x9
            0xaa1503e0, // 0x08: mov x0, x21
            0xaa1703e2, // 0x0c: mov x2, x23
            0x58000110, // 0x10: ldr x16, [pc, #32] (0x30: memcpy@plt)
            0xd63f0200, // 0x14: blr x16
            0xd503201f, // 0x18: nop
            0x58000070, // 0x1c: ldr x16, [pc, #12] (0x28: ret_a82f24)
            0xd61f0200, // 0x20: br x16
            0xd503201f  // 0x24: nop
        };
        memcpy(s_tramp_f14, t_f14, sizeof(t_f14));
        uint64_t ret_f24 = g_main_base + 0xa82f24ULL;
        uint64_t fn_mcpy = g_main_base + 0x1f3a150ULL;
        memcpy(s_tramp_f14 + 0x28, &ret_f24, 8);
        memcpy(s_tramp_f14 + 0x30, &fn_mcpy, 8);
        uint32_t jmp_f14[] = { 0x58000050, 0xd61f0200 };
        uint64_t val_f14 = (uint64_t)s_tramp_f14;
        memcpy(site_f14, jmp_f14, 8);
        memcpy(site_f14 + 8, &val_f14, 8);
        __builtin___clear_cache((char*)site_f14, (char*)site_f14 + 16);
        LOGI("[RUN 541] 0x40a82f14 NULL-dst memcpy guard installed (keeps stream cursor synced)!");
    }

    // [HOOK] Safe Memcpy Size Guard at 0x40a82f04 (Bypass negative/huge copy sizes)
    uint8_t* site_cpy = (uint8_t*)(g_main_base + 0xa82f04ULL);
    uint8_t* tramp_cpy = (uint8_t*)(g_main_base + 0x1f3ce40ULL);
    mprotect((void*)((uintptr_t)site_cpy & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    mprotect((void*)((uintptr_t)tramp_cpy & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_cpy[] = {
        0x7100027f, // 0x00: cmp w19, #0
        0x5400010d, // 0x04: b.le +32 (to 0x24: skip_memcpy_path)
        0x6b08027f, // 0x08: cmp w19, w8 (stolen)
        0x1a88b277, // 0x0c: csel w23, w19, w8, lt (stolen)
        0xf9400808, // 0x10: ldr x8, [x0, #0x10] (stolen)
        0xf9400389, // 0x14: ldr x9, [x28] (stolen)
        0x580000d0, // 0x18: ldr x16, [pc, #24] (to 0x30: target_normal_cpy)
        0xd61f0200, // 0x1c: br x16
        0xd503201f, // 0x20: nop
        0x2a1f03f7, // 0x24: mov w23, wzr
        0x58000090, // 0x28: ldr x16, [pc, #16] (to 0x38: target_skip_cpy)
        0xd61f0200  // 0x2c: br x16
    };
    memcpy(tramp_cpy, t_code_cpy, sizeof(t_code_cpy));
    uint64_t target_normal_cpy = g_main_base + 0xa82f14ULL; // القفز للسطر السليم 0x40a82f14!
    uint64_t target_skip_cpy   = g_main_base + 0xa82f3cULL; // تجاوز memcpy بأمان
    memcpy(tramp_cpy + 0x30, &target_normal_cpy, 8);
    memcpy(tramp_cpy + 0x38, &target_skip_cpy, 8);
    __builtin___clear_cache((char*)tramp_cpy, (char*)tramp_cpy + 0x48);

    uint32_t jmp_cpy[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_cpy = (uint64_t)tramp_cpy;
    memcpy(site_cpy, jmp_cpy, 8);
    memcpy(site_cpy + 8, &val_tramp_cpy, 8);
    __builtin___clear_cache((char*)site_cpy, (char*)site_cpy + 16);

        LOGI("[HOOK] 0x40a82f04 Safe Memcpy Size Guard installed successfully!");








                // [LIVE-AUDIT] Dump Runtime Subsystem Registry from Live RAM at 0x439b1498
    LOGI("=== DUMPING RUNTIME SUBSYSTEM REGISTRY (0x439b1498) ===");
    struct SubEntry { uint32_t id; uint32_t flags; uint64_t factory; };
    SubEntry* tbl = (SubEntry*)(g_main_base + 0x39b1498ULL);
    for (int i = 0; i < 48; ++i) {
        if (tbl[i].id == 0 && tbl[i].factory == 0) break;
        LOGI("  [SUB #%02d] ID: 0x%08x | Flags: 0x%08x | Factory: %p",
             i, tbl[i].id, tbl[i].flags, (void*)tbl[i].factory);
    }
    LOGI("==========================================================");

    // [HOOK] Graphics Handle Null Guard at 0x40a7ea2c (Skips to 0x40a7eb10 safe path!)
    uint8_t* site_ea2c = (uint8_t*)(g_main_base + 0xa7ea2cULL);
    uint8_t* tramp_ea2c = (uint8_t*)(g_main_base + 0x1f3cfa0ULL);
    mprotect((void*)((uintptr_t)site_ea2c & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    mprotect((void*)((uintptr_t)tramp_ea2c & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_ea2c[] = {
        0xf9408808, // 0x00: ldr x8, [x0, #0x110] (stolen)
        0xaa0003f4, // 0x04: mov x20, x0 (stolen)
        0x2a0303f6, // 0x08: mov w22, w3 (stolen)
        0xaa0203f5, // 0x0c: mov x21, x2 (stolen)
        0xb40000c8, // 0x10: cbz x8, +24 (to 0x28: null_exit to 0x40a7eb10)
        // normal_path (offset 0x14):
        0x58000130, // 0x14: ldr x16, [pc, #36] (to 0x38: target_normal 0x40a7ea3c)
        0xd61f0200, // 0x18: br x16
        0xd503201f, // 0x1c: nop
        0xd503201f, // 0x20: nop
        0xd503201f, // 0x24: nop
        // null_exit (offset 0x28):
        0xaa0103f3, // 0x28: mov x19, x1 (preserve x19)
        0x580000b0, // 0x2c: ldr x16, [pc, #20] (to 0x40: target_null 0x40a7eb10)
        0xd61f0200, // 0x30: br x16
        0xd503201f  // 0x34: nop
    };
    memcpy(tramp_ea2c, t_code_ea2c, sizeof(t_code_ea2c));
    uint64_t target_normal_ea2c = g_main_base + 0xa7ea3cULL;
    uint64_t target_null_ea2c   = g_main_base + 0xa7eb10ULL;
    memcpy(tramp_ea2c + 0x38, &target_normal_ea2c, 8);
    memcpy(tramp_ea2c + 0x40, &target_null_ea2c, 8);
    __builtin___clear_cache((char*)tramp_ea2c, (char*)tramp_ea2c + 0x48);

    uint32_t jmp_ea2c[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_ea2c = (uint64_t)tramp_ea2c;
    memcpy(site_ea2c, jmp_ea2c, 8);
    memcpy(site_ea2c + 8, &val_tramp_ea2c, 8);
    __builtin___clear_cache((char*)site_ea2c, (char*)site_ea2c + 16);

    LOGI("[HOOK] 0x40a7ea2c Graphics Handle Null Guard installed successfully!");

    // [HOOK] Graphics Context Null Guard at 0x40a7ec18 (Skips to 0x40a7ed2c safe path!)
    uint8_t* site_ec18 = (uint8_t*)(g_main_base + 0xa7ec18ULL);
    static uint8_t* s_tramp_ec18 = nullptr;
    if (!s_tramp_ec18) {
        s_tramp_ec18 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    }
    uint8_t* tramp_ec18 = s_tramp_ec18;
    mprotect((void*)((uintptr_t)site_ec18 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_ec18[] = {
        0xf9408a88, // 0x00: ldr x8, [x20, #0x110] (stolen)
        0xb4000108, // 0x04: cbz x8, +32 (to 0x24: null_exit to 0x40a7ed2c)
        // normal_path (offset 0x08):
        0xf9400d08, // 0x08: ldr x8, [x8, #0x18] (stolen)
        0xf9412517, // 0x0c: ldr x23, [x8, #0x248] (stolen)
        0xf9400a78, // 0x10: ldr x24, [x19, #0x10] (stolen)
        0x58000130, // 0x14: ldr x16, [pc, #36] (to 0x38: target_normal 0x40a7ec28)
        0xd61f0200, // 0x18: br x16
        0xd503201f, // 0x1c: nop
        0xd503201f, // 0x20: nop
        // null_exit (offset 0x24):
        0x2a1f03f5, // 0x24: mov w21, wzr ([RUN 542] Do NOT fake success on NULL handle!)
        0x580000d0, // 0x28: ldr x16, [pc, #24] (to 0x40: target_null 0x40a7ed2c)
        0xd61f0200, // 0x2c: br x16
        0xd503201f, // 0x30: nop
        0xd503201f  // 0x34: nop
    };
    memcpy(tramp_ec18, t_code_ec18, sizeof(t_code_ec18));
    uint64_t target_normal_ec18 = g_main_base + 0xa7ec28ULL;
    uint64_t target_null_ec18   = g_main_base + 0xa7ed2cULL;
    memcpy(tramp_ec18 + 0x38, &target_normal_ec18, 8);
    memcpy(tramp_ec18 + 0x40, &target_null_ec18, 8);
    __builtin___clear_cache((char*)tramp_ec18, (char*)tramp_ec18 + 0x48);

    uint32_t jmp_ec18[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_ec18 = (uint64_t)tramp_ec18;
    memcpy(site_ec18, jmp_ec18, 8);
    memcpy(site_ec18 + 8, &val_tramp_ec18, 8);
    __builtin___clear_cache((char*)site_ec18, (char*)site_ec18 + 16);

    LOGI("[HOOK] 0x40a7ec18 Graphics Context Null Guard installed successfully!");

    // [HOOK] 0x40a7e054 Graphics Flags x9 Null Guard (prevents fault_addr=0x10)
    uint8_t* site_e054 = (uint8_t*)(g_main_base + 0xa7e054ULL);
    static uint8_t* s_tramp_e054 = nullptr;
    if (!s_tramp_e054) {
        s_tramp_e054 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    }
    mprotect((void*)((uintptr_t)site_e054 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_e054[] = {
        0xf9408a69, // 0x00: ldr x9, [x19, #0x110]
        0xb9011a6a, // 0x04: str w10, [x19, #0x118]
        0xb40000c9, // 0x08: cbz x9, +24 (to offset 0x20: skip_flags -> target_e068)
        0xb940112a, // 0x0c: ldr w10, [x9, #0x10]
        0x2a080148, // 0x10: orr w8, w10, w8
        0xb9001128, // 0x14: str w8, [x9, #0x10]
        0x580000d0, // 0x18: ldr x16, [pc, #24] (target_e068 at 0x30)
        0xd61f0200, // 0x1c: br x16
        0x58000090, // 0x20: ldr x16, [pc, #16] (target_e068 at 0x30)
        0xd61f0200, // 0x24: br x16
        0xd503201f, // 0x28: nop
        0xd503201f  // 0x2c: nop
    };
    memcpy(s_tramp_e054, t_code_e054, sizeof(t_code_e054));
    uint64_t target_e068 = g_main_base + 0xa7e068ULL;
    memcpy(s_tramp_e054 + 0x30, &target_e068, 8);
    __builtin___clear_cache((char*)s_tramp_e054, (char*)s_tramp_e054 + 0x38);

    uint32_t jmp_e054[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_e054 = (uint64_t)s_tramp_e054;
    memcpy(site_e054, jmp_e054, 8);
    memcpy(site_e054 + 8, &val_tramp_e054, 8);
    __builtin___clear_cache((char*)site_e054, (char*)site_e054 + 16);
    LOGI("[HOOK] 0x40a7e054 Graphics Flags Null Guard installed successfully!");

    // [HOOK] 0x408bb9dc NOP cbz w8 to bypass abort and enter Full World/Gfx Pipeline
    uint8_t* site_abort_gate = (uint8_t*)(g_main_base + 0x8bb9dcULL);
    mprotect((void*)((uintptr_t)site_abort_gate & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    uint32_t nop_val_abort = 0xd503201f; // NOP
    memcpy(site_abort_gate, &nop_val_abort, 4);
    __builtin___clear_cache((char*)site_abort_gate, (char*)site_abort_gate + 4);
    LOGI("[HOOK] 0x408bb9dc patched with NOP -> Full Engine World/Scene Pipeline UNLOCKED!");
    

    // [RUN 556 RESTORED] Restore 0x40a62728 & 0x40a62730 queue wait branches inside 0xa626c8
    {
        uint8_t* site_gate_b1 = (uint8_t*)(g_main_base + 0xa62728ULL);
        uint8_t* site_gate_b2 = (uint8_t*)(g_main_base + 0xa62730ULL);
        mprotect((void*)((uintptr_t)site_gate_b1 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
        uint32_t orig_b1 = 0x54fffdec; // b.gt 0xa626e4
        uint32_t orig_b2 = 0x54fffdac; // b.gt 0xa626e4
        memcpy(site_gate_b1, &orig_b1, 4);
        memcpy(site_gate_b2, &orig_b2, 4);
        __builtin___clear_cache((char*)site_gate_b1, (char*)site_gate_b1 + 32);
        LOGI("[RUN 556] Restored 0x40a62728 & 0x40a62730 wait branches inside 0xa626c8!");
    }
    





    // [HOOK] Graphics Flag Null Guard at 0x40a7e36c (Skips to 0x40a7e37c!)
    uint8_t* site_e36c = (uint8_t*)(g_main_base + 0xa7e36cULL);
    static uint8_t* s_tramp_e36c = nullptr;
    if (!s_tramp_e36c) {
        s_tramp_e36c = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    }
    uint8_t* tramp_e36c = s_tramp_e36c;
    mprotect((void*)((uintptr_t)site_e36c & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_e36c[] = {
        0xf9408a68, // 0x00: ldr x8, [x19, #0x110]
        0xb4000088, // 0x04: cbz x8, +16
        0xb9401109, // 0x08: ldr w9, [x8, #0x10]
        0x0a380129, // 0x0c: bic w9, w9, w24
        0xb9001109, // 0x10: str w9, [x8, #0x10]
        0x580000b0, // 0x14: ldr x16, [pc, #20] (to 0x28: target_e37c)
        0xd61f0200, // 0x18: br x16
        0xd503201f, // 0x1c: nop
        0xd503201f, // 0x20: nop
        0xd503201f  // 0x24: nop
    };
    memcpy(tramp_e36c, t_code_e36c, sizeof(t_code_e36c));
    uint64_t target_e37c = g_main_base + 0xa7e37cULL;
    memcpy(tramp_e36c + 0x28, &target_e37c, 8);
    __builtin___clear_cache((char*)tramp_e36c, (char*)tramp_e36c + 0x38);

    uint32_t jmp_e36c[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_e36c = (uint64_t)tramp_e36c;
    memcpy(site_e36c, jmp_e36c, 8);
    memcpy(site_e36c + 8, &val_tramp_e36c, 8);
    __builtin___clear_cache((char*)site_e36c, (char*)site_e36c + 16);

    LOGI("[HOOK] 0x40a7e36c Graphics Flag Null Guard installed successfully!");

    // [HOOK] Graphics Flag Null Guard 2 at 0x40a7e354 (Skips to 0x40a7e364!)
    uint8_t* site_e354 = (uint8_t*)(g_main_base + 0xa7e354ULL);
    static uint8_t* s_tramp_e354 = nullptr;
    if (!s_tramp_e354) {
        s_tramp_e354 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                      MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    }
    uint8_t* tramp_e354 = s_tramp_e354;
    mprotect((void*)((uintptr_t)site_e354 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_e354[] = {
        0xf9408a68, // 0x00: ldr x8, [x19, #0x110]
        0xb4000088, // 0x04: cbz x8, +16 (إذا كان صفراً يقفز لتخطي تفريغ العلم)
        0xb9401109, // 0x08: ldr w9, [x8, #0x10] (stolen)
        0x0a3a0129, // 0x0c: bic w9, w9, w26     (stolen)
        0xb9001109, // 0x10: str w9, [x8, #0x10] (stolen)
        0x580000b0, // 0x14: ldr x16, [pc, #20]  (to 0x28: target_e364)
        0xd61f0200, // 0x18: br x16
        0xd503201f, // 0x1c: nop
        0xd503201f, // 0x20: nop
        0xd503201f  // 0x24: nop
    };
    memcpy(tramp_e354, t_code_e354, sizeof(t_code_e354));
    uint64_t target_e364 = g_main_base + 0xa7e364ULL;
    memcpy(tramp_e354 + 0x28, &target_e364, 8);
    __builtin___clear_cache((char*)tramp_e354, (char*)tramp_e354 + 0x38);

    uint32_t jmp_e354[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_e354 = (uint64_t)tramp_e354;
    memcpy(site_e354, jmp_e354, 8);
    memcpy(site_e354 + 8, &val_tramp_e354, 8);
    __builtin___clear_cache((char*)site_e354, (char*)site_e354 + 16);
    LOGI("[HOOK] 0x40a7e354 Graphics Flag Null Guard 2 installed successfully!");

    // [HOOK] Asset Loader Flags Guard at 0x40a7e160 (Protects x8 == NULL and calls 0xa7ea0c safely!)
    uint8_t* site_e160 = (uint8_t*)(g_main_base + 0xa7e160ULL);
    static uint8_t* s_tramp_e160 = nullptr;
    if (!s_tramp_e160) {
        s_tramp_e160 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                      MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    }
    uint8_t* tramp_e160 = s_tramp_e160;
    mprotect((void*)((uintptr_t)site_e160 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    uint32_t t_code_e160[] = {
        0xb4000088, // 0x00: cbz x8, +16 (إذا كان صفراً يتخطى تعديل الأعلام ويذهب فوراً لـ 0x10)
        0xb9401109, // 0x04: ldr w9, [x8, #0x10] (stolen)
        0x2a1a0129, // 0x08: orr w9, w9, w26     (stolen)
        0xb9001109, // 0x0c: str w9, [x8, #0x10] (stolen)
        // call_target (offset 0x10)
        0x58000090, // 0x10: ldr x16, [pc, #16] (to fn_a7ea0c at offset 0x20)
        0xd63f0200, // 0x14: blr x16
        0x58000090, // 0x18: ldr x16, [pc, #16] (to ret_a7e170 at offset 0x28)
        0xd61f0200  // 0x1c: br x16
    };
    memcpy(tramp_e160, t_code_e160, sizeof(t_code_e160));
    uint64_t fn_a7ea0c_160 = g_main_base + 0xa7ea0cULL;
    uint64_t ret_a7e170    = g_main_base + 0xa7e170ULL;
    memcpy(tramp_e160 + 0x20, &fn_a7ea0c_160, 8);
    memcpy(tramp_e160 + 0x28, &ret_a7e170, 8);
    __builtin___clear_cache((char*)tramp_e160, (char*)tramp_e160 + 0x30);

    uint32_t jmp_e160[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_e160 = (uint64_t)tramp_e160;
    memcpy(site_e160, jmp_e160, 8);
    memcpy(site_e160 + 8, &val_tramp_e160, 8);
    __builtin___clear_cache((char*)site_e160, (char*)site_e160 + 16);
    LOGI("[HOOK] 0x40a7e160 Asset Loader Flags Guard installed successfully!");








    // [HOOK] 0x40cd1350 NOP cbz w23: FORCE Display Initialization Pipeline!
    uint8_t* site_vi_nop = (uint8_t*)(g_main_base + 0xcd1350ULL);
    mprotect((void*)((uintptr_t)site_vi_nop & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    uint32_t nop_vi_insn = 0xd503201f; // NOP
    memcpy(site_vi_nop, &nop_vi_insn, 4);
    __builtin___clear_cache((char*)site_vi_nop, (char*)site_vi_nop + 4);
    LOGI("[HOOK] 0x40cd1350 patched with NOP -> Display Pipeline (OpenDefaultDisplay) FORCED!");

    // [HOOK] 0x40cd1940 NOP Window Init Skip Gate -> Enforces full nvnWindowInitialize pipeline!
    uint8_t* site_win_nop = (uint8_t*)(g_main_base + 0xcd1940ULL);
    mprotect((void*)((uintptr_t)site_win_nop & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    uint32_t insn_win_nop = 0xd503201f; // NOP
    memcpy(site_win_nop, &insn_win_nop, 4);
    __builtin___clear_cache((char*)site_win_nop, (char*)site_win_nop + 4);
    LOGI("[HOOK] 0x40cd1940 patched with NOP -> nvnWindowInitialize pipeline UNLOCKED!");

    // [PROBE-WIN-INIT] Direct Hook at 0x40cd1a50 to enforce and verify nvnWindowInitialize
    uint8_t* site_winit = (uint8_t*)(g_main_base + 0xcd1a50ULL);
    static uint8_t* s_tramp_winit = nullptr;
    if (!s_tramp_winit) {
        s_tramp_winit = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    }
    mprotect((void*)((uintptr_t)site_winit & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    auto fn_winit_callback = [](void* win_ptr, void* bld_ptr) {
        LOGI("[NVN-WIN-TRIGGER] >>> Executing nvnWindowInitialize! window=%p, builder=%p <<<", win_ptr, bld_ptr);
        nvn_WindowInitialize(win_ptr, bld_ptr);
    };

    uint32_t t_code_winit[] = {
        0x91014280, // 0x00: add x0, x20, #0x50 (stolen: window)
        0x910103e1, // 0x04: add x1, sp, #0x40  (stolen: builder)
        0xa9bf7bfd, // 0x08: stp x29, x30, [sp, #-16]!
        0x580000d0, // 0x0c: ldr x16, [pc, #24] (to fn_winit_callback at 0x24)
        0xd63f0200, // 0x10: blr x16
        0xa8c17bfd, // 0x14: ldp x29, x30, [sp], #16
        0x39076298, // 0x18: strb w24, [x20, #0x1d8] (stolen: mark initialized)
        0x58000090, // 0x1c: ldr x16, [pc, #16] (to target_ret at 0x2c)
        0xd61f0200  // 0x20: br x16
    };
    memcpy(s_tramp_winit, t_code_winit, sizeof(t_code_winit));
    uint64_t fn_winit_addr = (uint64_t)+fn_winit_callback;
    uint64_t target_ret_winit = g_main_base + 0xcd1a60ULL; // Return to untouched 0x40cd1a60!
    memcpy(s_tramp_winit + 0x24, &fn_winit_addr, 8);
    memcpy(s_tramp_winit + 0x2c, &target_ret_winit, 8);
    __builtin___clear_cache((char*)s_tramp_winit, (char*)s_tramp_winit + 0x38);

    uint32_t jmp_winit[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_win = (uint64_t)s_tramp_winit;
    memcpy(site_winit, jmp_winit, 8);
    memcpy(site_winit + 8, &val_tramp_win, 8);
    __builtin___clear_cache((char*)site_winit, (char*)site_winit + 16);
    LOGI("[HOOK] 0x40cd1a50 nvnWindowInitialize Enforcer installed successfully!");




    // [HOOK] 0x40ae0358 Airtight NVN RingBuffer & Storage Guard
    uint8_t* site_ae0358 = (uint8_t*)(g_main_base + 0xae0358ULL);
    static uint8_t* s_tramp_ae0358 = nullptr;
    if (!s_tramp_ae0358) {
        s_tramp_ae0358 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    }
    mprotect((void*)((uintptr_t)site_ae0358 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

    static uint8_t s_fallback_ring_buffer[0x20000] __attribute__((aligned(64))) = {0};
    uint32_t t_code_ae0358[] = {
        0xf94012a8, // 0x00: ldr x8, [x21, #0x20]   (stolen 0xae0358)
        0xd35efd10, // 0x04: lsr x16, x8, #30        (check if >= 0x40000000)
        0x35000070, // 0x08: cbnz x16, +12           (to offset 0x14: valid_buffer)
        0x580000e8, // 0x0c: ldr x8, [pc, #28]       (load fallback_ptr at 0x28)
        0xf90012a8, // 0x10: str x8, [x21, #0x20]   (save valid buffer)
        // valid_buffer (offset 0x14):
        0x52807d09, // 0x14: mov w9, #0x3e8          (stolen 0xae035c)
        0xa900251f, // 0x18: stp xzr, x9, [x8]       (stolen 0xae0360)
        0xf9000794, // 0x1c: str x20, [x28, #0x8]    (stolen 0xae0364)
        0x58000090, // 0x20: ldr x16, [pc, #16]      (to target_ret at 0x30)
        0xd61f0200, // 0x24: br x16
    };
    memcpy(s_tramp_ae0358, t_code_ae0358, sizeof(t_code_ae0358));
    uint64_t fallback_ptr = (uint64_t)s_fallback_ring_buffer;
    uint64_t target_ret_clean = g_main_base + 0xae0368ULL; // Return cleanly to untouched 0x40ae0368!
    memcpy(s_tramp_ae0358 + 0x28, &fallback_ptr, 8);
    memcpy(s_tramp_ae0358 + 0x30, &target_ret_clean, 8);
    __builtin___clear_cache((char*)s_tramp_ae0358, (char*)s_tramp_ae0358 + 0x40);

    uint32_t jmp_ae0358[] = { 0x58000050, 0xd61f0200 };
    uint64_t val_tramp_ae = (uint64_t)s_tramp_ae0358;
    memcpy(site_ae0358, jmp_ae0358, 8);
    memcpy(site_ae0358 + 8, &val_tramp_ae, 8);
    __builtin___clear_cache((char*)site_ae0358, (char*)site_ae0358 + 16);
    LOGI("[HOOK] 0x40ae0358 Airtight NVN RingBuffer Guard installed successfully!");

    // [HOOK] 0x40cd36b4 Null-Safe Graphics Subcontext & +0x3030 / +0x30 Guard (Run 584)
    {
        static uint64_t s_fb584_obj[2048] __attribute__((aligned(64))) = {0};
        static uint64_t s_fb584_sub[256] __attribute__((aligned(64))) = {0};
        static uint64_t s_fb584_dev[2048] __attribute__((aligned(64))) = {0};
        static uint64_t s_fb584_s3030[16] __attribute__((aligned(64))) = {0};
        static uint64_t s_fb584_x30[512] __attribute__((aligned(64))) = {0};
        s_fb584_dev[0x3030 / 8] = (uintptr_t)s_fb584_s3030;
        s_fb584_sub[0x8 / 8] = (uintptr_t)s_fb584_dev;
        s_fb584_sub[0x30 / 8] = (uintptr_t)s_fb584_x30;
        s_fb584_obj[0x8 / 8] = (uintptr_t)s_fb584_sub;
        s_fb584_obj[0x3c0 / 8] = (uintptr_t)s_fb584_sub;

        uint8_t* site_cd36b4 = (uint8_t*)(g_main_base + 0xcd36b4ULL);
        uint8_t* tramp_cd36b4 = (uint8_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                                               MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        mprotect((void*)((uintptr_t)site_cd36b4 & ~4095ULL), 4096, PROT_READ | PROT_WRITE | PROT_EXEC);

        auto ldr_lit = [](uint32_t reg, uint32_t insn_off, uint32_t lit_off) -> uint32_t {
            uint32_t imm19 = ((lit_off - insn_off) >> 2) & 0x7ffff;
            return 0x58000000U | (imm19 << 5) | (reg & 0x1f);
        };

        uint32_t t_cd36[] = {
            0xf9000be8,                 // 0x00: str x8, [sp, #0x10]      (stolen 0xcd36b8)
            0xf9406ef4,                 // 0x04: ldr x20, [x23, #0xd8]    (stolen 0xcd36b4)
            0xb5000074,                 // 0x08: cbnz x20, +12 -> 0x14
            ldr_lit(20, 0x0c, 0x78),    // 0x0c: ldr x20, [pc, #lit_obj]
            0xf9006ef4,                 // 0x10: str x20, [x23, #0xd8]
            0xf9400688,                 // 0x14: ldr x8, [x20, #0x8]      (stolen 0xcd36bc)
            0xb5000068,                 // 0x18: cbnz x8, +12 -> 0x24
            ldr_lit(8, 0x1c, 0x80),     // 0x1c: ldr x8, [pc, #lit_sub]
            0xf9000688,                 // 0x20: str x8, [x20, #0x8]
            0xf9401909,                 // 0x24: ldr x9, [x8, #0x30]
            0xb5000069,                 // 0x28: cbnz x9, +12 -> 0x34
            ldr_lit(9, 0x2c, 0x88),     // 0x2c: ldr x9, [pc, #lit_x30]
            0xf9001909,                 // 0x30: str x9, [x8, #0x30]
            0xf9400509,                 // 0x34: ldr x9, [x8, #0x8]       (stolen 0xcd36c0)
            0xb50000e9,                 // 0x38: cbnz x9, +28 -> 0x54
            0xf941e28a,                 // 0x3c: ldr x10, [x20, #0x3c0]   (recover from [gfx+0x3c0])
            0xb400006a,                 // 0x40: cbz x10, +12 -> 0x4c
            0xf9400549,                 // 0x44: ldr x9, [x10, #0x8]
            0xb5000049,                 // 0x48: cbnz x9, +8 -> 0x50
            ldr_lit(9, 0x4c, 0x90),     // 0x4c: ldr x9, [pc, #lit_dev]
            0xf9000509,                 // 0x50: str x9, [x8, #0x8]
            0x91400d2a,                 // 0x54: add x10, x9, #0x3, lsl #12
            0x9100c14a,                 // 0x58: add x10, x10, #0x30
            0xf940014b,                 // 0x5c: ldr x11, [x10]
            0xb500006b,                 // 0x60: cbnz x11, +12 -> 0x6c
            ldr_lit(11, 0x64, 0x98),    // 0x64: ldr x11, [pc, #lit_s3030]
            0xf900014b,                 // 0x68: str x11, [x10]
            ldr_lit(16, 0x6c, 0xa0),    // 0x6c: ldr x16, [pc, #lit_ret]
            0xd61f0200,                 // 0x70: br x16
            0xd503201f                  // 0x74: nop (align 8)
        };
        memcpy(tramp_cd36b4, t_cd36, sizeof(t_cd36));
        uint64_t lits[6] = {
            (uint64_t)s_fb584_obj,
            (uint64_t)s_fb584_sub,
            (uint64_t)s_fb584_x30,
            (uint64_t)s_fb584_dev,
            (uint64_t)s_fb584_s3030,
            g_main_base + 0xcd36c4ULL
        };
        memcpy(tramp_cd36b4 + 0x78, lits, sizeof(lits));
        __builtin___clear_cache((char*)tramp_cd36b4, (char*)tramp_cd36b4 + 0xa8);

        uint32_t jmp_cd36[2] = { 0x58000050, 0xd61f0200 };
        uint64_t tramp_addr = (uint64_t)tramp_cd36b4;
        memcpy(site_cd36b4, jmp_cd36, 8);
        memcpy(site_cd36b4 + 8, &tramp_addr, 8);
        __builtin___clear_cache((char*)site_cd36b4, (char*)site_cd36b4 + 16);
        LOGI("[HOOK] 0x40cd36b4 Null-Safe Graphics Subcontext & +0x3030/+0x30 Guard installed!");
    }

    // [FIX-587] Removed GOT overwrite at 0x43537ab8 (was clobbering GOT pointer to nvnQueueGetError @ 0x4359cd50!)
    LOGI("[FIX-587] Preserved GOT entry 0x43537ab8 -> nvnQueueGetError (0x4359cd50)!");
    // [HOOK] 0x40a7e4e0 [RUN 530 DISABLED - let Asset Loader complete Forge unpacking]
    LOGI("[RUN 530] 0x40a7e4e0 left original (Asset Loader loop unblocked).");








    LOGI("=== Phase 3.2: calling nnMain @ 0x%lx ===", (unsigned long)addr_main);
        LOGI("===========================================");
        fflush(stdout);
        typedef void (*nn_main_fn_t)();
        g_nnmain_tid = pthread_self();
        nn_main_fn_t game_main = reinterpret_cast<nn_main_fn_t>(addr_main);
        game_main();
        LOGI("  <<< nnMain returned");
    }

    LOGI("");
    LOGI("===========================================");
    LOGI("  Phase 3 complete.");
    LOGI("===========================================");

    hle::shutdown();
    return 0;
}
