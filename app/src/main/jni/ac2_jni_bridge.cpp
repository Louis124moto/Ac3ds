#include <jni.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <pthread.h>
#include <unistd.h>
#include <atomic>
#include "log.h"
#include "ac2_paths.h"
#include "hle.h"
#include "nvn_vk.h"

extern "C" int ac2_engine_main(int argc, char** argv);

static JavaVM* g_jvm = nullptr;
static jobject g_activity = nullptr;
static std::atomic<bool> g_engine_started{false};

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*) {
    g_jvm = vm;
    return JNI_VERSION_1_6;
}

static void* engine_thread_entry(void*) {
    LOGI("[APK-BOOT] Engine thread started. Log file: %s", ac2_log_current_path());
    const char* argv[] = { "ac2native", ac2_paths::main_elf(), "apk" };
    int rc = ac2_engine_main(3, (char**)argv);
    LOGI("[APK-BOOT] ac2_engine_main exited with rc=%d", rc);
    ac2_log_close();
    return nullptr;
}

extern "C" void ac2_request_android_relaunch() {
    ac2_log_close();
    if (!g_jvm || !g_activity) _exit(0);
    JNIEnv* env = nullptr;
    bool attached = false;
    if (g_jvm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) {
        if (g_jvm->AttachCurrentThread(&env, nullptr) == JNI_OK) attached = true;
    }
    if (env) {
        jclass cls = env->GetObjectClass(g_activity);
        jmethodID mid = env->GetMethodID(cls, "relaunchSelf", "()V");
        if (mid) env->CallVoidMethod(g_activity, mid);
    }
    if (attached) g_jvm->DetachCurrentThread();
}

extern "C" JNIEXPORT void JNICALL
Java_com_ubisoft_ac2native_MainActivity_nativeOnSurfaceCreated(JNIEnv* env, jobject thiz, jobject surface) {
    if (!g_activity) g_activity = env->NewGlobalRef(thiz);
    ANativeWindow* win = surface ? ANativeWindow_fromSurface(env, surface) : nullptr;
    nvn_vk::set_native_window(win);
    if (win) ANativeWindow_release(win);
}

extern "C" JNIEXPORT void JNICALL
Java_com_ubisoft_ac2native_MainActivity_nativeOnSurfaceDestroyed(JNIEnv*, jobject) {
    nvn_vk::set_native_window(nullptr);
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_ubisoft_ac2native_MainActivity_nativeStartEngine(JNIEnv* env, jobject thiz) {
    if (!g_activity) g_activity = env->NewGlobalRef(thiz);
    ac2_log_init();
    if (access(ac2_paths::main_elf(), R_OK) != 0 || access(ac2_paths::sdk_elf(), R_OK) != 0) {
        LOGE("[APK-BOOT] Missing %s or %s!", ac2_paths::main_elf(), ac2_paths::sdk_elf());
        return JNI_FALSE;
    }
    bool expected = false;
    if (!g_engine_started.compare_exchange_strong(expected, true)) {
        return JNI_TRUE;
    }
    pthread_t tid{};
    pthread_attr_t attr{};
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 8 * 1024 * 1024);
    int rc = pthread_create(&tid, &attr, engine_thread_entry, nullptr);
    pthread_attr_destroy(&attr);
    if (rc == 0) pthread_detach(tid);
    return (rc == 0) ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_ubisoft_ac2native_MainActivity_nativeSetTouchButtons(JNIEnv*, jobject, jlong mask) {
    hle::set_touch_buttons((uint64_t)mask);
}

extern "C" JNIEXPORT void JNICALL
Java_com_ubisoft_ac2native_MainActivity_nativeSetTouchAxes(JNIEnv*, jobject, jfloat lx, jfloat ly, jfloat rx, jfloat ry) {
    hle::set_touch_axes(lx, ly, rx, ry);
}

extern "C" JNIEXPORT void JNICALL
Java_com_ubisoft_ac2native_MainActivity_nativeSetGamepadButtons(JNIEnv*, jobject, jlong mask) {
    hle::set_gamepad_buttons((uint64_t)mask);
}

extern "C" JNIEXPORT void JNICALL
Java_com_ubisoft_ac2native_MainActivity_nativeSetGamepadAxes(JNIEnv*, jobject, jfloat lx, jfloat ly, jfloat rx, jfloat ry) {
    hle::set_gamepad_axes(lx, ly, rx, ry);
}
