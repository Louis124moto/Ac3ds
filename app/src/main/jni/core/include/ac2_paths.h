#pragma once
#include <string>
#include <sys/stat.h>

namespace ac2_paths {
inline const char* data_root()    { return "/sdcard/ac2"; }
inline const char* romfs_dir()    { return "/sdcard/ac2/romfs"; }
inline const char* save_dir()     { return "/sdcard/ac2/save"; }
inline const char* main_elf()     { return "/sdcard/ac2/main.elf"; }
inline const char* sdk_elf()      { return "/sdcard/ac2/sdk.elf"; }
inline const char* pipe_cache()   { return "/sdcard/ac2/vk_pipe_cache.bin"; }
inline const char* launch_param() { return "/sdcard/ac2/save/launch_param.bin"; }
inline const char* logs_dir()     { return "/sdcard/Download/ac2_apk_logs"; }
inline const char* kmod_txt()     { return "/sdcard/ac2/kernel_modules.txt"; }

inline void ensure_dirs() {
    mkdir("/sdcard/ac2", 0755);
    mkdir("/sdcard/ac2/save", 0755);
    mkdir("/sdcard/Download/ac2_apk_logs", 0755);
}
} // namespace ac2_paths
