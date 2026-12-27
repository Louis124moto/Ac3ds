#include <jni.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <android/log.h>
#include <sys/mman.h>
#include <unistd.h>
#include <errno.h>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <string>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "ac2probe", __VA_ARGS__)

static std::string probe_mmap(uintptr_t addr, size_t sz, const char* label) {
    char buf[256];
    void* p = mmap((void*)addr, sz, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (p == MAP_FAILED) {
        snprintf(buf, sizeof(buf), "[FAIL] %s (0x%lx, %zuMB): %s",
                 label, (unsigned long)addr, sz / (1024*1024), strerror(errno));
        return buf;
    }
    int mp = mprotect(p, sz, PROT_READ | PROT_EXEC);
    int mp_err = errno;
    munmap(p, sz);
    if (mp != 0) {
        snprintf(buf, sizeof(buf), "[FAIL] %s mprotect(RX): %s", label, strerror(mp_err));
        return buf;
    }
    snprintf(buf, sizeof(buf), "[OK] %s (0x%lx, %zuMB) + RX",
             label, (unsigned long)addr, sz / (1024*1024));
    return buf;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_ubisoft_ac2native_MainActivity_nativeRunProbe(JNIEnv* env, jobject, jobject surface) {
    ANativeWindow* win = ANativeWindow_fromSurface(env, surface);

    std::string rep = "=== AC2 PHASE 1 VA & MAPS PROBE ===\n";
    rep += probe_mmap(0x40000000ULL, 0x03b60000ULL, "main@0x40000000") + "\n";
    rep += probe_mmap(0x50000000ULL, 0x01000000ULL, "sdk@0x50000000") + "\n";
    rep += probe_mmap(0x60000000ULL, 0x04000000ULL, "cand@0x60000000") + "\n";
    rep += probe_mmap(0x80000000ULL, 0x04000000ULL, "cand@0x80000000") + "\n";
    rep += probe_mmap(0x100000000ULL, 0x04000000ULL, "cand@0x100000000") + "\n";
    rep += probe_mmap(0x200000000ULL, 0x04000000ULL, "cand@0x200000000") + "\n";

    FILE* fm = fopen("/proc/self/maps", "r");
    FILE* fo = fopen("/sdcard/Download/ac2_phase1_maps.txt", "w");
    if (fm && fo) {
        fprintf(fo, "%s\n=== /proc/self/maps (start < 0x1000000000) ===\n", rep.c_str());
        char line[512];
        while (fgets(line, sizeof(line), fm)) {
            unsigned long long start = strtoull(line, nullptr, 16);
            if (start < 0x1000000000ULL) {
                fputs(line, fo);
            }
        }
    }
    if (fm) fclose(fm);
    if (fo) fclose(fo);
    if (win) ANativeWindow_release(win);

    LOGI("%s", rep.c_str());
    return env->NewStringUTF(rep.c_str());
}
