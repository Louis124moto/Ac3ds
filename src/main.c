#include "diag_format.h"

#include <3ds.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>

static void print_mem_line(const char *label, uint64_t used, uint64_t total) {
    char used_s[32];
    char total_s[32];
    ac3ds_format_bytes(used, used_s, sizeof(used_s));
    ac3ds_format_bytes(total, total_s, sizeof(total_s));
    printf("%-10s %s / %s (%u%%)\n", label, used_s, total_s, ac3ds_percent_used(used, total));
}

static void print_storage_info(void) {
    FS_ArchiveResource res;
    if (R_FAILED(FSUSER_GetArchiveResource(&res, SYSTEM_MEDIATYPE_SD))) {
        printf("SD card:   unavailable\n");
        return;
    }
    uint64_t total = (uint64_t)res.totalClusters * (uint64_t)res.clusterSize;
    uint64_t avail = (uint64_t)res.freeClusters * (uint64_t)res.clusterSize;
    uint64_t used = (total >= avail) ? (total - avail) : 0;
    char avail_s[32];
    ac3ds_format_bytes(avail, avail_s, sizeof(avail_s));
    print_mem_line("SD used:", used, total);
    printf("SD free:   %s\n", avail_s);
}

static double run_cpu_microbench(void) {
    const uint64_t start = svcGetSystemTick();
    volatile float acc = 1.0f;
    for (uint32_t i = 1; i <= 200000u; i++) {
        acc += (float)(i & 0xFFu) * 0.001953125f;
        acc *= 0.99999f;
    }
    (void)acc;
    const uint64_t end = svcGetSystemTick();
    return (double)(end - start) / (double)CPU_TICKS_PER_MSEC;
}

static void draw_diagnostics(PrintConsole *top,
                             bool is_new3ds,
                             const ac3ds_frame_stats_t *stats,
                             double last_bench_ms) {
    consoleSelect(top);
    consoleClear();

    u32 firm = osGetFirmVersion();
    u32 kern = osGetKernelVersion();

    printf("Ac3ds - New 3DS Technical Baseline\n");
    printf("----------------------------------\n");
    printf("Hardware:  %s (N3DS speedup req.)\n", is_new3ds ? "New 3DS" : "Old 3DS");
    printf("FIRM/KERN: %lu.%lu.%lu / %lu.%lu.%lu\n",
           (unsigned long)GET_VERSION_MAJOR(firm),
           (unsigned long)GET_VERSION_MINOR(firm),
           (unsigned long)GET_VERSION_REVISION(firm),
           (unsigned long)GET_VERSION_MAJOR(kern),
           (unsigned long)GET_VERSION_MINOR(kern),
           (unsigned long)GET_VERSION_REVISION(kern));
    printf("\n");

    uint64_t app_total = osGetMemRegionSize(MEMREGION_APPLICATION);
    uint64_t app_free = osGetMemRegionFree(MEMREGION_APPLICATION);
    uint64_t app_used = (app_total >= app_free) ? (app_total - app_free) : 0;
    uint64_t sys_total = osGetMemRegionSize(MEMREGION_SYSTEM);
    uint64_t sys_free = osGetMemRegionFree(MEMREGION_SYSTEM);
    uint64_t sys_used = (sys_total >= sys_free) ? (sys_total - sys_free) : 0;

    print_mem_line("APP RAM:", app_used, app_total);
    print_mem_line("SYS RAM:", sys_used, sys_total);

    char lin_s[32];
    char vram_s[32];
    ac3ds_format_bytes((uint64_t)linearSpaceFree(), lin_s, sizeof(lin_s));
    ac3ds_format_bytes((uint64_t)vramSpaceFree(), vram_s, sizeof(vram_s));
    printf("Linear fr: %s\n", lin_s);
    printf("VRAM free: %s\n", vram_s);
    printf("\n");

    print_storage_info();
    printf("\n");

    printf("Frames:    %" PRIu64 "\n", stats->frames);
    printf("Frame ms:  last %.2f | ema %.2f\n", stats->last_ms, stats->ema_ms);
    printf("           min %.2f | max %.2f\n", stats->min_ms, stats->max_ms);
    printf("Approx FPS: %.1f\n", ac3ds_frame_stats_fps(stats));
    if (last_bench_ms >= 0.0) {
        printf("CPU bench: %.2f ms (200k FP ops)\n", last_bench_ms);
    } else {
        printf("CPU bench: press A to run\n");
    }
}

int main(void) {
    gfxInitDefault();

    PrintConsole top_console;
    PrintConsole bottom_console;
    consoleInit(GFX_TOP, &top_console);
    consoleInit(GFX_BOTTOM, &bottom_console);

    bool is_new3ds = false;
    APT_CheckNew3DS(&is_new3ds);
    if (is_new3ds) {
        osSetSpeedupEnable(true);
    }

    consoleSelect(&bottom_console);
    printf("Ac3ds Baseline Controls\n");
    printf("-----------------------\n");
    printf("A      - Run 200k FP CPU bench\n");
    printf("SELECT - Refresh diagnostics\n");
    printf("START  - Exit\n");

    ac3ds_frame_stats_t stats;
    ac3ds_frame_stats_init(&stats);

    double last_bench_ms = -1.0;
    uint32_t frame_counter = 0;
    uint64_t prev_tick = svcGetSystemTick();

    while (aptMainLoop()) {
        hidScanInput();
        u32 kdown = hidKeysDown();

        if (kdown & KEY_START) {
            break;
        }
        if (kdown & KEY_A) {
            last_bench_ms = run_cpu_microbench();
            draw_diagnostics(&top_console, is_new3ds, &stats, last_bench_ms);
        } else if ((kdown & KEY_SELECT) || (frame_counter % 30u == 0u)) {
            draw_diagnostics(&top_console, is_new3ds, &stats, last_bench_ms);
        }

        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();

        uint64_t now_tick = svcGetSystemTick();
        double frame_ms = (double)(now_tick - prev_tick) / (double)CPU_TICKS_PER_MSEC;
        prev_tick = now_tick;
        ac3ds_frame_stats_record(&stats, frame_ms);
        frame_counter++;
    }

    if (is_new3ds) {
        osSetSpeedupEnable(false);
    }
    gfxExit();
    return 0;
}
