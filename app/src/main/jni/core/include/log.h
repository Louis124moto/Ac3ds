#pragma once
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <android/log.h>

#define LOG_TAG "ac2port"

void ac2_log_init();
void ac2_log_write(int prio, const char* level, const char* fmt, ...) __attribute__((format(printf, 3, 4)));
void ac2_log_close();
const char* ac2_log_current_path();

#define LOGI(...) ac2_log_write(ANDROID_LOG_INFO,  "I", __VA_ARGS__)
#define LOGW(...) ac2_log_write(ANDROID_LOG_WARN,  "W", __VA_ARGS__)
#define LOGE(...) ac2_log_write(ANDROID_LOG_ERROR, "E", __VA_ARGS__)
