#pragma once
#include <cstdint>

namespace hle {
namespace nn_os {

void QueryMemoryInfo(void* out);
void SetMemoryHeapSize(uint64_t size);
void AllocateMemoryBlock(uint64_t* out, uint64_t size);
void FreeMemoryBlock(uint64_t addr, uint64_t size);
void SetMemoryAllocatorForThreadLocal(void* malloc_fn, void* free_fn);

uint64_t GetHeapSize();
uint64_t GetLastAllocSize();

void CreateSystemEvent(void* event, uint32_t clear_mode, bool initially_signaled);

bool TryWaitSystemEvent(void* event);
void WaitSystemEvent(void* event);
void SignalSystemEvent(void* event);
void ClearSystemEvent(void* event);
void WaitThread(void* thread);

void InitializeMutex(void* mutex, bool recursive, int priority);
void FinalizeMutex(void* mutex);
void LockMutex(void* mutex);
void UnlockMutex(void* mutex);
bool TryLockMutex(void* mutex);

void InitializeEvent(void* event, bool signaled, uint32_t clear_mode);
void FinalizeEvent(void* event);
void SignalEvent(void* event);
void WaitEvent(void* event);
void ClearEvent(void* event);
bool TimedWaitEvent(void* event, int64_t timeout_ns);

void SdkAllocateTlsSlot(void* out_slot, void* destructor);
void AllocateTlsSlot(void* out_slot, void* destructor);
void FreeTlsSlot(uint32_t slot);
uint64_t GetTlsValue(uint32_t slot);
void SetTlsValue(uint32_t slot, uint64_t val);

void InitializeSemaphore(void* sem, int initial_count, int max_count);
void FinalizeSemaphore(void* sem);
void AcquireSemaphore(void* sem);
bool TryAcquireSemaphore(void* sem);
void ReleaseSemaphore(void* sem);

void InitializeTimerEvent(void* timer, uint32_t clear_mode);
void FinalizeTimerEvent(void* timer);
void StartPeriodicTimerEvent(void* timer, int64_t fire_time_ns, int64_t period_ns);
void StopTimerEvent(void* timer);
void WaitTimerEvent(void* timer);
void SignalTimerEvent(void* timer);

void InitializeConditionVariable(void* cv);
void FinalizeConditionVariable(void* cv);
void WaitConditionVariable(void* cv, void* mutex);
bool TimedWaitConditionVariable(void* cv, void* mutex, int64_t timeout_ns);
void SignalConditionVariable(void* cv);
void BroadcastConditionVariable(void* cv);

} // namespace nn_os
} // namespace hle
