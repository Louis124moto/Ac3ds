#include "log.h"
#include "ac2_paths.h"
#include <fcntl.h>
#include <unistd.h>
#include <cstring>
#include <ctime>
#include <atomic>

static std::atomic<int> g_log_fd{-1};
static std::atomic<int> g_latest_fd{-1};
static char g_log_path[256] = {0};

void ac2_log_init() {
    if (g_log_fd.load(std::memory_order_relaxed) >= 0) return;
    ac2_paths::ensure_dirs();

    int run_num = 760;
    const char* cnt_path = "/sdcard/Download/ac2_apk_logs/.run_counter";
    if (FILE* cf = fopen(cnt_path, "r")) {
        int val = 0;
        if (fscanf(cf, "%d", &val) == 1 && val >= 760) run_num = val;
        fclose(cf);
    }
    if (FILE* cf = fopen(cnt_path, "w")) {
        fprintf(cf, "%d\n", run_num + 1);
        fclose(cf);
    }
    snprintf(g_log_path, sizeof(g_log_path),
             "/sdcard/Download/ac2_apk_logs/run_%d.txt", run_num);

    int fd = open(g_log_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd >= 0) g_log_fd.store(fd, std::memory_order_release);

    int lfd = open("/sdcard/Download/ac2_apk_run_latest.txt",
                   O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (lfd >= 0) g_latest_fd.store(lfd, std::memory_order_release);
}

const char* ac2_log_current_path() {
    return g_log_path[0] ? g_log_path : "/sdcard/Download/ac2_apk_run_latest.txt";
}

void ac2_log_write(int prio, const char* level, const char* fmt, ...) {
    char msg[1920];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n >= (int)sizeof(msg)) n = (int)sizeof(msg) - 1;

    __android_log_print(prio, LOG_TAG, "%s", msg);

    char line[2048];
    int ln = snprintf(line, sizeof(line), "[%s] %s\n", level, msg);
    if (ln <= 0) return;
    if (ln >= (int)sizeof(line)) ln = (int)sizeof(line) - 1;

    int fd = g_log_fd.load(std::memory_order_acquire);
    if (fd >= 0) (void)write(fd, line, (size_t)ln);

    int lfd = g_latest_fd.load(std::memory_order_acquire);
    if (lfd >= 0) (void)write(lfd, line, (size_t)ln);
}

void ac2_log_close() {
    int fd = g_log_fd.exchange(-1, std::memory_order_acq_rel);
    if (fd >= 0) close(fd);
    int lfd = g_latest_fd.exchange(-1, std::memory_order_acq_rel);
    if (lfd >= 0) close(lfd);
}
