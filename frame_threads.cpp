// Campaign 52F94282. Give the threads producing the current frame interactive QoS.
#include "acr_pch.h"
#include <pthread.h>
#include <pthread/qos.h>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace {
void MarkFrameThread() {
  static thread_local bool marked = false;
  if (marked) return;
  char name[64] = {};
  if (pthread_getname_np(pthread_self(), name, sizeof(name))) return;
  const std::string_view thread(name);
  if (!thread.starts_with("TaskThread") && !thread.starts_with("GPU Commands"))
    return;
  marked = true;
  if (std::getenv("ACR_DISABLE_FRAME_QOS")) return;
  int result = pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
  std::fprintf(stderr, "ACR frame thread %.15s QoS result %d\n", name, result);
}
}  // namespace

#define FRAME_HOOK(fn)                 \
  REX_EXTERN(__imp__##fn);             \
  REX_HOOK_RAW(fn) {                   \
    MarkFrameThread();                 \
    __imp__##fn(ctx, base);            \
  }

FRAME_HOOK(sub_823EDF50)  // Signal a task event.
FRAME_HOOK(sub_822EF018)  // Submit a frame.
FRAME_HOOK(sub_82405D50)  // Graphics interrupt callback.
