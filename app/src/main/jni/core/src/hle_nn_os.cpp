#include <pthread.h>
#include <time.h>
#include <unordered_map>
#include <mutex>
#include "hle_nn_os.h"
#include "log.h"
#include "elf_loader.h"
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <sys/mman.h>
#include <unistd.h>
#include <errno.h>
#include <semaphore.h>

namespace hle {
namespace nn_os {

static uint64_t g_heap_size             = 0;
static uint64_t g_last_alloc_size       = 0;
static void*    g_tls_malloc            = nullptr;
static void*    g_tls_free              = nullptr;

struct AllocEntry { uint64_t addr; uint64_t size; };
static const int MAX_ALLOCS = 128;
static AllocEntry g_allocs[MAX_ALLOCS];
static int g_alloc_count = 0;

void QueryMemoryInfo(void* out) {
    if (!out) return;
    const uint64_t TOTAL_MEMORY       = 0x100000000ULL;
    const uint64_t USED_MEMORY        = 0x080000000ULL;
    const uint64_t SYSTEM_MEMORY      = 0x040000000ULL;
    const uint64_t APPLICATION_MEMORY = 0x080000000ULL;

    struct MemoryInfo {
        uint64_t total;
        uint64_t used;
        uint64_t system;
        uint64_t application;
        uint32_t usage;
        uint32_t pad;
    } __attribute__((packed));

    MemoryInfo* mi = (MemoryInfo*)out;
    mi->total       = TOTAL_MEMORY;
    mi->used        = USED_MEMORY;
    mi->system      = SYSTEM_MEMORY;
    mi->application = APPLICATION_MEMORY;
    mi->usage       = 0;
    mi->pad         = 0;
}

void SetMemoryHeapSize(uint64_t size) {
    g_heap_size = size;
}

void AllocateMemoryBlock(uint64_t* out, uint64_t size) {
    if (!out) return;
    uint64_t page_size = 0x1000;
    uint64_t aligned   = (size + page_size - 1) & ~(page_size - 1);
    if (aligned == 0) aligned = page_size;
    if (aligned < 0x100000000ULL) aligned = 0x100000000ULL;

    void* p = mmap(nullptr, aligned, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (p == MAP_FAILED) {
        *out = 0;
        return;
    }
    *out = (uint64_t)p;
    g_last_alloc_size = aligned;
    if (g_alloc_count < MAX_ALLOCS) {
        g_allocs[g_alloc_count].addr = (uint64_t)p;
        g_allocs[g_alloc_count].size = aligned;
        g_alloc_count++;
    }
}

void FreeMemoryBlock(uint64_t addr, uint64_t size) {
    if (!addr) return;
    munmap((void*)addr, size);
    for (int i = 0; i < g_alloc_count; ++i) {
        if (g_allocs[i].addr == addr) {
            g_allocs[i] = g_allocs[g_alloc_count - 1];
            g_alloc_count--;
            break;
        }
    }
}

void SetMemoryAllocatorForThreadLocal(void* malloc_fn, void* free_fn) {
    g_tls_malloc = malloc_fn;
    g_tls_free   = free_fn;
}

uint64_t GetHeapSize()       { return g_heap_size; }
uint64_t GetLastAllocSize()  { return g_last_alloc_size; }

struct SystemEventType {
    uint64_t handle;
    uint64_t reserved[7];
};

struct MutexType {
    uint64_t state;
    uint64_t thread_handle;
    uint64_t reserved[2];
};

static uint64_t g_fake_mutex_counter = 0;

void CreateSystemEvent(void* event, uint32_t clear_mode, bool initially_signaled) {
    if (!event) return;
    SystemEventType* ev = (SystemEventType*)event;
    memset(ev, 0, sizeof(SystemEventType));
    ev->handle = 0xDEADBEEF00000001ULL + (g_fake_mutex_counter++);
}

static std::atomic<uint64_t> s_ac2_wait_sys_hits{0};
static std::atomic<uint64_t> s_ac2_wait_thread_hits{0};
extern "C" uint64_t ac2_get_wait_sys_hits() { return s_ac2_wait_sys_hits.load(std::memory_order_relaxed); }
extern "C" uint64_t ac2_get_wait_thread_hits() { return s_ac2_wait_thread_hits.load(std::memory_order_relaxed); }

bool TryWaitSystemEvent(void* event) {
    if (!event) return true;
    LOGI("[SYS-EVENT] TryWaitSystemEvent(%p) -> SUCCESS (1)", event);
    return true; // إرجاع true فوراً لتحرير الخيط الرئيسي من الانتظار
}

void WaitSystemEvent(void* event) { s_ac2_wait_sys_hits.fetch_add(1, std::memory_order_relaxed);
    usleep(100);
}

void SignalSystemEvent(void* event) {}
void ClearSystemEvent(void* event) {}

void WaitThread(void* thread) { s_ac2_wait_thread_hits.fetch_add(1, std::memory_order_relaxed);
    LOGI("[THREAD] WaitThread(%p) completed", thread);
}


static constexpr uint64_t HLE_MTX_MAGIC = 0x4D555458484C4531ULL;
struct MutexShard {
    std::mutex lk;
    std::unordered_map<void*, pthread_mutex_t*> map;
};
static MutexShard s_mutex_shards[64];

static pthread_mutex_t* alloc_recursive_pm() {
    pthread_mutex_t* pm = new pthread_mutex_t;
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(pm, &attr);
    pthread_mutexattr_destroy(&attr);
    return pm;
}

static inline pthread_mutex_t* get_real_mutex(void* mutex) {
    MutexType* m = (MutexType*)mutex;
    if (__atomic_load_n(&m->reserved[0], __ATOMIC_ACQUIRE) == HLE_MTX_MAGIC) {
        pthread_mutex_t* pm = (pthread_mutex_t*)(uintptr_t)m->reserved[1];
        if (pm) return pm;
    }
    MutexShard& sh = s_mutex_shards[((uintptr_t)mutex >> 5) & 63];
    std::lock_guard<std::mutex> lk(sh.lk);
    auto it = sh.map.find(mutex);
    if (it != sh.map.end()) return it->second;
    pthread_mutex_t* pm = alloc_recursive_pm();
    sh.map[mutex] = pm;
    m->reserved[1] = (uint64_t)(uintptr_t)pm;
    __atomic_store_n(&m->reserved[0], HLE_MTX_MAGIC, __ATOMIC_RELEASE);
    return pm;
}

void InitializeMutex(void* mutex, bool recursive, int) {
    if (!mutex) return;
    MutexType* m = (MutexType*)mutex;
    MutexShard& sh = s_mutex_shards[((uintptr_t)mutex >> 5) & 63];
    std::lock_guard<std::mutex> lk(sh.lk);
    pthread_mutex_t* pm = nullptr;
    if (__atomic_load_n(&m->reserved[0], __ATOMIC_ACQUIRE) == HLE_MTX_MAGIC) {
        pm = (pthread_mutex_t*)(uintptr_t)m->reserved[1];
    }
    if (!pm) {
        auto it = sh.map.find(mutex);
        if (it != sh.map.end()) pm = it->second;
    }
    if (!pm) pm = alloc_recursive_pm();
    sh.map[mutex] = pm;
    m->state = recursive ? 0x1ULL : 0x0ULL;
    m->thread_handle = 0xDEADBEEF00000010ULL + __atomic_add_fetch(&g_fake_mutex_counter, 1, __ATOMIC_RELAXED);
    m->reserved[1] = (uint64_t)(uintptr_t)pm;
    __atomic_store_n(&m->reserved[0], HLE_MTX_MAGIC, __ATOMIC_RELEASE);
}

void FinalizeMutex(void* mutex) {
    if (!mutex) return;
    MutexType* m = (MutexType*)mutex;
    MutexShard& sh = s_mutex_shards[((uintptr_t)mutex >> 5) & 63];
    std::lock_guard<std::mutex> lk(sh.lk);
    pthread_mutex_t* pm = nullptr;
    if (__atomic_load_n(&m->reserved[0], __ATOMIC_ACQUIRE) == HLE_MTX_MAGIC) {
        __atomic_store_n(&m->reserved[0], 0ULL, __ATOMIC_RELEASE);
        pm = (pthread_mutex_t*)(uintptr_t)m->reserved[1];
        m->reserved[1] = 0;
    }
    auto it = sh.map.find(mutex);
    if (it != sh.map.end()) {
        if (!pm) pm = it->second;
        sh.map.erase(it);
    }
    (void)pm; // Safe retire: avoid FORTIFY abort if worker thread still exits WaitConditionVariable
}

void LockMutex(void* mutex) {
    if (!mutex) return;
    pthread_mutex_lock(get_real_mutex(mutex));
}

void UnlockMutex(void* mutex) {
    if (!mutex) return;
    pthread_mutex_unlock(get_real_mutex(mutex));
}

extern "C" {
    void* g_ac2_stream_mutex = nullptr;
    uint64_t g_ac2_trylock_hits = 0;
    uint64_t g_ac2_twe_hits = 0;
}

bool TryLockMutex(void* mutex) {
    if (!mutex) return true;
    if (((uintptr_t)mutex & 0xfffULL) == 0x998ULL) {
        g_ac2_stream_mutex = mutex;
        g_ac2_trylock_hits++;
    }
    return (pthread_mutex_trylock(get_real_mutex(mutex)) == 0);
}

struct EventState {
    pthread_mutex_t mutex;
    pthread_cond_t  cond;
    bool            signaled;
    bool            auto_clear;
};

static std::unordered_map<void*, EventState*> s_real_events;
static std::mutex s_real_events_mutex;

void InitializeEvent(void* event, bool signaled, uint32_t clear_mode) {
    if (!event) return;
    EventState* es = new EventState();
    pthread_mutex_init(&es->mutex, nullptr);
    pthread_cond_init(&es->cond, nullptr);
    es->signaled = signaled;
    es->auto_clear = (clear_mode == 1);
    std::lock_guard<std::mutex> lk(s_real_events_mutex);
    s_real_events[event] = es;
}

void FinalizeEvent(void* event) {
    if (!event) return;
    EventState* es = nullptr;
    {
        std::lock_guard<std::mutex> lk(s_real_events_mutex);
        auto it = s_real_events.find(event);
        if (it != s_real_events.end()) {
            es = it->second;
            s_real_events.erase(it);
        }
    }
    if (es) {
        pthread_mutex_destroy(&es->mutex);
        pthread_cond_destroy(&es->cond);
        delete es;
    }
}

void SignalEvent(void* event) {
    if (!event) return;
    EventState* es = nullptr;
    {
        std::lock_guard<std::mutex> lk(s_real_events_mutex);
        auto it = s_real_events.find(event);
        if (it != s_real_events.end()) es = it->second;
    }
    if (es) {
        pthread_mutex_lock(&es->mutex);
        es->signaled = true;
        pthread_cond_broadcast(&es->cond);
        pthread_mutex_unlock(&es->mutex);
    } else {
        static int s_ue_sig = 0;
        if (s_ue_sig < 32) LOGW("[UNINIT-EVENT #%d] SignalEvent(%p) with NO EventState!", ++s_ue_sig, event);
    }
}

void WaitEvent(void* event) {
    if (!event) return;
    EventState* es = nullptr;
    {
        std::lock_guard<std::mutex> lk(s_real_events_mutex);
        auto it = s_real_events.find(event);
        if (it != s_real_events.end()) es = it->second;
    }
    if (es) {
        pthread_mutex_lock(&es->mutex);
        while (!es->signaled) {
            pthread_cond_wait(&es->cond, &es->mutex);
        }
        if (es->auto_clear) {
            es->signaled = false;
        }
        pthread_mutex_unlock(&es->mutex);
    } else {
        static int s_ue_wait = 0;
        if (s_ue_wait < 32) LOGW("[UNINIT-EVENT #%d] WaitEvent(%p) with NO EventState!", ++s_ue_wait, event);
        usleep(100);
    }
}

void ClearEvent(void* event) {
    if (!event) return;
    EventState* es = nullptr;
    {
        std::lock_guard<std::mutex> lk(s_real_events_mutex);
        auto it = s_real_events.find(event);
        if (it != s_real_events.end()) es = it->second;
    }
    if (es) {
        pthread_mutex_lock(&es->mutex);
        es->signaled = false;
        pthread_mutex_unlock(&es->mutex);
    }
}

bool TimedWaitEvent(void* event, int64_t timeout_ns) {
    if (!event) return false;
    EventState* es = nullptr;
    {
        std::lock_guard<std::mutex> lk(s_real_events_mutex);
        auto it = s_real_events.find(event);
        if (it != s_real_events.end()) es = it->second;
    }
    if (es) {
        g_ac2_twe_hits++;
        if (g_ac2_twe_hits == 15) {
            uintptr_t fp = (uintptr_t)__builtin_frame_address(0);
            uintptr_t bt[8] = {0};
            for (int i = 0; i < 8; i++) {
                if (fp < 0x10000000ULL || fp > 0x7fffffffffffULL || (fp & 7)) break;
                uintptr_t* fptr = (uintptr_t*)fp;
                uintptr_t ra = fptr[1];
                bt[i] = (ra >= g_main_base && ra < g_main_end) ? (ra - g_main_base) : ra;
                fp = fptr[0];
            }
            LOGI("[TWE-BT #15] 0x%lx <- 0x%lx <- 0x%lx <- 0x%lx <- 0x%lx <- 0x%lx <- 0x%lx <- 0x%lx",
                 (unsigned long)bt[0], (unsigned long)bt[1], (unsigned long)bt[2], (unsigned long)bt[3],
                 (unsigned long)bt[4], (unsigned long)bt[5], (unsigned long)bt[6], (unsigned long)bt[7]);
        }
        static int s_twe_log = 0;
        if (s_twe_log < 8) {
            s_twe_log++;
            LOGI("[TWE-532 #%d] event=%p signaled=%d auto_clear=%d timeout_ns=%lld",
                 s_twe_log, event, (int)es->signaled, (int)es->auto_clear, (long long)timeout_ns);
        }
        pthread_mutex_lock(&es->mutex);
        if (es->signaled) {
            if (es->auto_clear) es->signaled = false;
            bool need_yield = (!es->auto_clear && timeout_ns > 0);
            pthread_mutex_unlock(&es->mutex);
            if (need_yield) {
                static thread_local int s_spin = 0;
                if (++s_spin > 16) usleep(1000);
            }
            return true;
        }
        if (timeout_ns <= 0) {
            pthread_mutex_unlock(&es->mutex);
            return false;
        }
        struct ::timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec  += timeout_ns / 1000000000LL;
        ts.tv_nsec += timeout_ns % 1000000000LL;
        if (ts.tv_nsec >= 1000000000LL) {
            ts.tv_sec += 1;
            ts.tv_nsec -= 1000000000LL;
        }
        while (!es->signaled) {
            int rc = pthread_cond_timedwait(&es->cond, &es->mutex, &ts);
            if (rc != 0) break;
        }
        bool ret = es->signaled;
        if (es->signaled && es->auto_clear) {
            es->signaled = false;
        }
        pthread_mutex_unlock(&es->mutex);
        return ret;
    } else {
        if (timeout_ns > 0) {
            useconds_t us = (useconds_t)(timeout_ns / 1000LL);
            if (us > 50000) us = 50000;
            usleep(us);
        }
        return false;
    }
}

static uint32_t g_tls_slot_next = 1;

void SdkAllocateTlsSlot(void* out_slot, void*) {
    if (out_slot) {
        *(uint32_t*)out_slot = g_tls_slot_next++;
    }
}
void AllocateTlsSlot(void* out_slot, void* destructor) { SdkAllocateTlsSlot(out_slot, destructor); }
void FreeTlsSlot(uint32_t slot) {}

static thread_local uint64_t tl_posix_tls_slots[64] = {0};

uint64_t GetTlsValue(uint32_t slot) {
    return (slot < 64) ? tl_posix_tls_slots[slot] : 0;
}
void SetTlsValue(uint32_t slot, uint64_t val) {
    if (slot < 64) tl_posix_tls_slots[slot] = val;
}

struct SemState {
    sem_t sem;
    int max_val;
};
static std::unordered_map<void*, SemState*> s_real_sems;
static std::mutex s_sems_mutex;

void InitializeSemaphore(void* sem_obj, int initial_count, int max_count) {
    if (!sem_obj) return;
    SemState* ss = new SemState();
    sem_init(&ss->sem, 0, initial_count);
    ss->max_val = max_count;
    std::lock_guard<std::mutex> lk(s_sems_mutex);
    s_real_sems[sem_obj] = ss;
}

void FinalizeSemaphore(void* sem_obj) {
    if (!sem_obj) return;
    SemState* ss = nullptr;
    {
        std::lock_guard<std::mutex> lk(s_sems_mutex);
        auto it = s_real_sems.find(sem_obj);
        if (it != s_real_sems.end()) {
            ss = it->second;
            s_real_sems.erase(it);
        }
    }
    if (ss) {
        sem_destroy(&ss->sem);
        delete ss;
    }
}

void AcquireSemaphore(void* sem_obj) {
    if (!sem_obj) return;
    SemState* ss = nullptr;
    {
        std::lock_guard<std::mutex> lk(s_sems_mutex);
        auto it = s_real_sems.find(sem_obj);
        if (it != s_real_sems.end()) ss = it->second;
    }
    if (ss) sem_wait(&ss->sem);
}

bool TryAcquireSemaphore(void* sem_obj) {
    if (!sem_obj) return true;
    SemState* ss = nullptr;
    {
        std::lock_guard<std::mutex> lk(s_sems_mutex);
        auto it = s_real_sems.find(sem_obj);
        if (it != s_real_sems.end()) ss = it->second;
    }
    if (ss) return (sem_trywait(&ss->sem) == 0);
    return true;
}

void ReleaseSemaphore(void* sem_obj) {
    if (!sem_obj) return;
    SemState* ss = nullptr;
    {
        std::lock_guard<std::mutex> lk(s_sems_mutex);
        auto it = s_real_sems.find(sem_obj);
        if (it != s_real_sems.end()) ss = it->second;
    }
    if (ss) sem_post(&ss->sem);
}

struct TimerEventState {
    pthread_mutex_t mutex;
    pthread_cond_t  cond;
    bool            signaled;
    bool            auto_clear;
    int64_t         period_ns;
};

static std::unordered_map<void*, TimerEventState*> s_timer_events;
static std::mutex s_timer_events_mutex;

void InitializeTimerEvent(void* timer, uint32_t clear_mode) {
    if (!timer) return;
    TimerEventState* ts = new TimerEventState();
    pthread_mutex_init(&ts->mutex, nullptr);
    pthread_cond_init(&ts->cond, nullptr);
    ts->signaled = false;
    ts->auto_clear = (clear_mode == 1);
    ts->period_ns = 16666666LL;

    std::lock_guard<std::mutex> lk(s_timer_events_mutex);
    s_timer_events[timer] = ts;
    LOGI("[TIMER-EVENT] InitializeTimerEvent(%p, clear_mode=%u)", timer, clear_mode);
}

void FinalizeTimerEvent(void* timer) {
    if (!timer) return;
    TimerEventState* ts = nullptr;
    {
        std::lock_guard<std::mutex> lk(s_timer_events_mutex);
        auto it = s_timer_events.find(timer);
        if (it != s_timer_events.end()) {
            ts = it->second;
            s_timer_events.erase(it);
        }
    }
    if (ts) {
        pthread_mutex_destroy(&ts->mutex);
        pthread_cond_destroy(&ts->cond);
        delete ts;
    }
}

void StartPeriodicTimerEvent(void* timer, int64_t fire_time_ns, int64_t period_ns) {
    if (!timer) return;
    std::lock_guard<std::mutex> lk(s_timer_events_mutex);
    auto it = s_timer_events.find(timer);
    if (it != s_timer_events.end()) {
        it->second->period_ns = (period_ns > 0) ? period_ns : 16666666LL;
        it->second->signaled = true;
        pthread_cond_broadcast(&it->second->cond);
    }
    LOGI("[TIMER-EVENT] StartPeriodicTimerEvent(%p, period=%ld ns)", timer, (long)period_ns);
}

void StopTimerEvent(void* timer) {}

void SignalTimerEvent(void* timer) {
    if (!timer) return;
    TimerEventState* ts = nullptr;
    {
        std::lock_guard<std::mutex> lk(s_timer_events_mutex);
        auto it = s_timer_events.find(timer);
        if (it != s_timer_events.end()) ts = it->second;
    }
    if (ts) {
        pthread_mutex_lock(&ts->mutex);
        ts->signaled = true;
        pthread_cond_broadcast(&ts->cond);
        pthread_mutex_unlock(&ts->mutex);
    }
}

void WaitTimerEvent(void* timer) {
    if (!timer) return;
    TimerEventState* ts = nullptr;
    {
        std::lock_guard<std::mutex> lk(s_timer_events_mutex);
        auto it = s_timer_events.find(timer);
        if (it != s_timer_events.end()) ts = it->second;
    }
    if (ts) {
        pthread_mutex_lock(&ts->mutex);
        while (!ts->signaled) {
            struct ::timespec tp;
            clock_gettime(CLOCK_REALTIME, &tp);
            tp.tv_nsec += 16666666L;
            if (tp.tv_nsec >= 1000000000L) {
                tp.tv_sec += 1;
                tp.tv_nsec -= 1000000000L;
            }
            int rc = pthread_cond_timedwait(&ts->cond, &ts->mutex, &tp);
            if (rc != 0) break;
        }
        if (ts->auto_clear) {
            ts->signaled = false;
        }
        pthread_mutex_unlock(&ts->mutex);
    } else {
        usleep(1000);
    }
}

struct CondShard {
    std::mutex lk;
    std::unordered_map<void*, pthread_cond_t*> map;
};
static CondShard s_cond_shards[64];

static pthread_cond_t* get_real_cond(void* cv) {
    CondShard& sh = s_cond_shards[((uintptr_t)cv >> 3) & 63];
    std::lock_guard<std::mutex> lk(sh.lk);
    auto it = sh.map.find(cv);
    if (it != sh.map.end()) return it->second;
    pthread_cond_t* pc = new pthread_cond_t;
    pthread_cond_init(pc, nullptr);
    sh.map[cv] = pc;
    return pc;
}

void InitializeConditionVariable(void* cv) {
    if (!cv) return;
    (void)get_real_cond(cv);
}

void FinalizeConditionVariable(void* cv) {
    if (!cv) return;
    pthread_cond_t* pc = nullptr;
    {
        CondShard& sh = s_cond_shards[((uintptr_t)cv >> 3) & 63];
        std::lock_guard<std::mutex> lk(sh.lk);
        auto it = sh.map.find(cv);
        if (it != sh.map.end()) {
            pc = it->second;
            sh.map.erase(it);
        }
    }
    (void)pc; // Safe retire
}

void WaitConditionVariable(void* cv, void* mutex) {
    if (!cv || !mutex) { usleep(100); return; }
    pthread_cond_wait(get_real_cond(cv), get_real_mutex(mutex));
}

bool TimedWaitConditionVariable(void* cv, void* mutex, int64_t timeout_ns) {
    if (!cv || !mutex) return false;
    if (timeout_ns <= 0) return false;
    struct ::timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    int64_t sec_add = timeout_ns / 1000000000LL;
    int64_t nsec_add = timeout_ns % 1000000000LL;
    if (sec_add > 3600) sec_add = 3600;
    ts.tv_sec += sec_add;
    ts.tv_nsec += nsec_add;
    if (ts.tv_nsec >= 1000000000LL) {
        ts.tv_sec += 1;
        ts.tv_nsec -= 1000000000LL;
    }
    int rc = pthread_cond_timedwait(get_real_cond(cv), get_real_mutex(mutex), &ts);
    return (rc == 0);
}

void SignalConditionVariable(void* cv) {
    if (!cv) return;
    pthread_cond_signal(get_real_cond(cv));
}

void BroadcastConditionVariable(void* cv) {
    if (!cv) return;
    pthread_cond_broadcast(get_real_cond(cv));
}

} // namespace nn_os
} // namespace hle
