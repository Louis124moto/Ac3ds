#include "bench_suite.h"
#include "diag_format.h"
#include "installer_plan.h"

#include <3ds.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>

#ifndef AC3DS_GIT_COMMIT
#define AC3DS_GIT_COMMIT "dev"
#endif

typedef struct bench_results {
    bool has_run;
    double int_ms;
    double f32_ms;
    double f64_ms;
    double sha_ms;
    double sha_mib_s;
    uint32_t checksum;
} bench_results_t;

static uint8_t s_sha_scratch[16u * 1024u];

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

static void run_bench_suite(bench_results_t *out) {
    volatile uint32_t sink_u32 = 0;
    volatile float sink_f32 = 0.0f;
    volatile double sink_f64 = 0.0;

    uint64_t t0 = svcGetSystemTick();
    sink_u32 = ac3ds_bench_int_alu(500000u);
    uint64_t t1 = svcGetSystemTick();

    sink_f32 = ac3ds_bench_scalar_f32(250000u);
    uint64_t t2 = svcGetSystemTick();

    sink_f64 = ac3ds_bench_scalar_f64(250000u);
    uint64_t t3 = svcGetSystemTick();

    /* 16 KiB * 64 passes = 1 MiB SHA-256 */
    uint32_t sha_ck = ac3ds_bench_sha256_128k(s_sha_scratch, sizeof(s_sha_scratch), 64u);
    uint64_t t4 = svcGetSystemTick();

    out->int_ms = (double)(t1 - t0) / (double)CPU_TICKS_PER_MSEC;
    out->f32_ms = (double)(t2 - t1) / (double)CPU_TICKS_PER_MSEC;
    out->f64_ms = (double)(t3 - t2) / (double)CPU_TICKS_PER_MSEC;
    out->sha_ms = (double)(t4 - t3) / (double)CPU_TICKS_PER_MSEC;
    out->sha_mib_s = (out->sha_ms > 0.0) ? (1000.0 / out->sha_ms) : 0.0;
    out->checksum = sink_u32 ^ sha_ck ^ (uint32_t)sink_f32 ^ (uint32_t)sink_f64;
    out->has_run = true;
}

static void draw_diagnostics(PrintConsole *top,
                             bool is_new3ds,
                             const ac3ds_frame_stats_t *stats,
                             const bench_results_t *bench) {
    consoleSelect(top);
    consoleClear();

    u32 firm = osGetFirmVersion();
    u32 kern = osGetKernelVersion();

    printf("Ac3ds Baseline [%s]\n", AC3DS_GIT_COMMIT);
    printf("----------------------------------\n");
    printf("Hardware:  %s | Target: GOG 1.02\n", is_new3ds ? "New 3DS" : "Old 3DS");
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
    printf("Linear fr: %s | VRAM: %s\n", lin_s, vram_s);
    print_storage_info();
    printf("\n");

    printf("Frames:    %" PRIu64 " | FPS: %.1f\n", stats->frames, ac3ds_frame_stats_fps(stats));
    printf("Frame ms:  last %.2f ema %.2f\n", stats->last_ms, stats->ema_ms);
    printf("           min  %.2f max %.2f\n", stats->min_ms, stats->max_ms);
    printf("\n");

    if (bench->has_run) {
        printf("ARMv6K Micro-Bench (ck %08lX)\n", (unsigned long)bench->checksum);
        printf("  INT 500k:  %6.2f ms\n", bench->int_ms);
        printf("  F32 250k:  %6.2f ms (VFP)\n", bench->f32_ms);
        printf("  F64 250k:  %6.2f ms (x87 ref)\n", bench->f64_ms);
        printf("  SHA256 1M: %6.2f ms (%.2f MiB/s)\n", bench->sha_ms, bench->sha_mib_s);
    } else {
        printf("ARMv6K Micro-Bench: press A to run\n");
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
    printf("A      - Run ARMv6K + SHA256 bench\n");
    printf("SELECT - Refresh diagnostics\n");
    printf("START  - Exit\n");
    printf("\n");
    printf("Canonical exe:\n");
    printf("%s\n", AC3DS_TARGET_EXE_NAME);
    printf("Size: %llu bytes\n", (unsigned long long)AC3DS_TARGET_EXE_SIZE);
    printf("Import: sdmc:/3ds/Ac3ds/import/\n");

    ac3ds_frame_stats_t stats;
    ac3ds_frame_stats_init(&stats);

    bench_results_t bench = {0};
    uint32_t frame_counter = 0;
    uint64_t prev_tick = svcGetSystemTick();

    while (aptMainLoop()) {
        hidScanInput();
        u32 kdown = hidKeysDown();

        if (kdown & KEY_START) {
            break;
        }
        if (kdown & KEY_A) {
            run_bench_suite(&bench);
            draw_diagnostics(&top_console, is_new3ds, &stats, &bench);
        } else if ((kdown & KEY_SELECT) || (frame_counter % 30u == 0u)) {
            draw_diagnostics(&top_console, is_new3ds, &stats, &bench);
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
