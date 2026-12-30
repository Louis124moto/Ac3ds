#include "bench_suite.h"
#include "diag_format.h"
#include "input_map.h"
#include "installer_plan.h"
#include "pe32_parser.h"
#include "sha256.h"

#include <3ds.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#ifndef AC3DS_GIT_COMMIT
#define AC3DS_GIT_COMMIT "dev"
#endif

#define IMPORT_EXE_PATH "sdmc:/3ds/Ac3ds/import/" AC3DS_TARGET_EXE_NAME

typedef enum ui_tab {
    TAB_DIAG = 0,
    TAB_INSTALLER = 1,
    TAB_INPUT = 2,
    TAB_COUNT = 3
} ui_tab_t;

typedef struct bench_results {
    bool has_run;
    double int_ms;
    double f32_ms;
    double f64_ms;
    double sha_ms;
    double sha_mib_s;
    uint32_t checksum;
} bench_results_t;

typedef struct installer_check_state {
    bool has_checked;
    bool file_found;
    bool exe_match;
    bool pe_ok;
    uint64_t file_size;
    char sha256_hex[AC3DS_SHA256_HEX_SIZE];
    ac3ds_pe32_info_t pe_info;
    ac3ds_install_mode_t mode;
    ac3ds_space_plan_t space;
} installer_check_state_t;

static uint8_t s_io_scratch[32u * 1024u];

static bool get_sd_bytes(uint64_t *out_total, uint64_t *out_avail) {
    FS_ArchiveResource res;
    if (R_FAILED(FSUSER_GetArchiveResource(&res, SYSTEM_MEDIATYPE_SD))) {
        return false;
    }
    *out_total = (uint64_t)res.totalClusters * (uint64_t)res.clusterSize;
    *out_avail = (uint64_t)res.freeClusters * (uint64_t)res.clusterSize;
    return true;
}

static void print_mem_line(const char *label, uint64_t used, uint64_t total) {
    char used_s[32];
    char total_s[32];
    ac3ds_format_bytes(used, used_s, sizeof(used_s));
    ac3ds_format_bytes(total, total_s, sizeof(total_s));
    printf("%-10s %s / %s (%u%%)\n", label, used_s, total_s, ac3ds_percent_used(used, total));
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
    uint32_t sha_ck = ac3ds_bench_sha256_128k(s_io_scratch, 16u * 1024u, 64u);
    uint64_t t4 = svcGetSystemTick();

    out->int_ms = (double)(t1 - t0) / (double)CPU_TICKS_PER_MSEC;
    out->f32_ms = (double)(t2 - t1) / (double)CPU_TICKS_PER_MSEC;
    out->f64_ms = (double)(t3 - t2) / (double)CPU_TICKS_PER_MSEC;
    out->sha_ms = (double)(t4 - t3) / (double)CPU_TICKS_PER_MSEC;
    out->sha_mib_s = (out->sha_ms > 0.0) ? (1000.0 / out->sha_ms) : 0.0;
    out->checksum = sink_u32 ^ sha_ck ^ (uint32_t)sink_f32 ^ (uint32_t)sink_f64;
    out->has_run = true;
}

static void run_installer_check(installer_check_state_t *st) {
    ac3ds_install_mode_t mode = st->mode;
    memset(st, 0, sizeof(*st));
    st->mode = mode;
    st->has_checked = true;

    uint64_t sd_total = 0;
    uint64_t sd_avail = 0;
    if (get_sd_bytes(&sd_total, &sd_avail)) {
        /* Placeholder estimate (~7 GiB AC1 data, 1 GiB largest archive) until full manifest exists */
        st->space = ac3ds_estimate_space(mode,
                                         sd_avail,
                                         7ULL * 1024ULL * 1024ULL * 1024ULL,
                                         1ULL * 1024ULL * 1024ULL * 1024ULL,
                                         AC3DS_INSTALL_MARGIN_BYTES);
    }

    FILE *fp = fopen(IMPORT_EXE_PATH, "rb");
    if (fp == NULL) {
        return;
    }
    st->file_found = true;

    size_t hdr_read = fread(s_io_scratch, 1, 4096u, fp);
    if (hdr_read > 0 && ac3ds_pe32_parse(s_io_scratch, hdr_read, &st->pe_info) == AC3DS_PE32_OK) {
        st->pe_ok = true;
    }

    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    st->file_size = (sz > 0) ? (uint64_t)sz : 0;
    fclose(fp);

    if (ac3ds_sha256_file(IMPORT_EXE_PATH, s_io_scratch, sizeof(s_io_scratch), st->sha256_hex) == 0) {
        st->exe_match = ac3ds_verify_exe_metadata(st->file_size, st->sha256_hex);
    }
}

static void draw_header(ui_tab_t tab) {
    printf("Ac3ds [%s]  %s  %s  %s\n",
           AC3DS_GIT_COMMIT,
           (tab == TAB_DIAG) ? "[DIAG]" : " diag ",
           (tab == TAB_INSTALLER) ? "[INST]" : " inst ",
           (tab == TAB_INPUT) ? "[INPT]" : " inpt ");
    printf("------------------------------------------------\n");
}

static void draw_diag_tab(bool is_new3ds,
                          const ac3ds_frame_stats_t *stats,
                          const bench_results_t *bench) {
    u32 firm = osGetFirmVersion();
    u32 kern = osGetKernelVersion();

    printf("Hardware:  %s | Target: GOG 1.02 DX9\n", is_new3ds ? "New 3DS" : "Old 3DS");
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

    uint64_t sd_total = 0;
    uint64_t sd_avail = 0;
    if (get_sd_bytes(&sd_total, &sd_avail)) {
        char avail_s[32];
        ac3ds_format_bytes(sd_avail, avail_s, sizeof(avail_s));
        print_mem_line("SD used:", (sd_total >= sd_avail) ? (sd_total - sd_avail) : 0, sd_total);
        printf("SD free:   %s\n", avail_s);
    } else {
        printf("SD card:   unavailable\n");
    }
    printf("\n");

    printf("Frames:    %" PRIu64 " | FPS: %.1f\n", stats->frames, ac3ds_frame_stats_fps(stats));
    printf("Frame ms:  last %.2f ema %.2f min %.2f max %.2f\n",
           stats->last_ms, stats->ema_ms, stats->min_ms, stats->max_ms);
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

static void draw_installer_tab(const installer_check_state_t *st) {
    printf("Mode: %s  (press X to toggle)\n",
           (st->mode == AC3DS_INSTALL_MOVE) ? "IN-PLACE MOVE" : "SAFE COPY");
    printf("Import path:\n  %s\n\n", IMPORT_EXE_PATH);

    if (!st->has_checked) {
        printf("Press A to scan & SHA-256 verify exe.\n");
        printf("Manifest check uses GOG 1.02 DX9 ref hash.\n");
        return;
    }

    char avail_s[32];
    char req_s[32];
    ac3ds_format_bytes(st->space.available_bytes, avail_s, sizeof(avail_s));
    ac3ds_format_bytes(st->space.required_bytes, req_s, sizeof(req_s));
    printf("SD Space: %s free / %s req -> %s\n\n",
           avail_s, req_s, st->space.fits ? "OK" : "INSUFFICIENT");

    if (!st->file_found) {
        printf("Status: exe NOT FOUND in import folder.\n");
        printf("Copy your own legal GOG 1.02 folder there.\n");
        return;
    }

    printf("Size: %llu bytes (exp %llu)\n",
           (unsigned long long)st->file_size,
           (unsigned long long)AC3DS_TARGET_EXE_SIZE);
    printf("SHA-256: %.32s...\n", st->sha256_hex);
    printf("Match:   %s\n", st->exe_match ? "CANONICAL GOG 1.02 DX9" : "MISMATCH");

    if (st->pe_ok) {
        printf("PE32: base 0x%08lX entry RVA 0x%08lX\n",
               (unsigned long)st->pe_info.image_base,
               (unsigned long)st->pe_info.entry_rva);
        printf("      sections: %lu\n", (unsigned long)st->pe_info.num_sections);
    } else {
        printf("PE32: header parse failed\n");
    }
}

static void draw_input_tab(const ac3ds_xpad_state_t *xp) {
    printf("Virtual XInput (Xbox 360) Live State\n\n");
    printf("Buttons bitmask: 0x%04X\n", (unsigned)xp->buttons);
    printf("  Face:  %c %c %c %c\n",
           (xp->buttons & AC3DS_XPAD_A) ? 'A' : '.',
           (xp->buttons & AC3DS_XPAD_B) ? 'B' : '.',
           (xp->buttons & AC3DS_XPAD_X) ? 'X' : '.',
           (xp->buttons & AC3DS_XPAD_Y) ? 'Y' : '.');
    printf("  DPad:  %c %c %c %c\n",
           (xp->buttons & AC3DS_XPAD_DPAD_UP) ? 'U' : '.',
           (xp->buttons & AC3DS_XPAD_DPAD_DOWN) ? 'D' : '.',
           (xp->buttons & AC3DS_XPAD_DPAD_LEFT) ? 'L' : '.',
           (xp->buttons & AC3DS_XPAD_DPAD_RIGHT) ? 'R' : '.');
    printf("  Shldr: LB=%d RB=%d  ST=%d BK=%d\n",
           (xp->buttons & AC3DS_XPAD_LEFT_SHOULDER) ? 1 : 0,
           (xp->buttons & AC3DS_XPAD_RIGHT_SHOULDER) ? 1 : 0,
           (xp->buttons & AC3DS_XPAD_START) ? 1 : 0,
           (xp->buttons & AC3DS_XPAD_BACK) ? 1 : 0);
    printf("  Trig:  LT=%3u  RT=%3u\n",
           (unsigned)xp->left_trigger, (unsigned)xp->right_trigger);
    printf("  LStick: (%6d, %6d)\n", (int)xp->thumb_lx, (int)xp->thumb_ly);
    printf("  RStick: (%6d, %6d)\n", (int)xp->thumb_rx, (int)xp->thumb_ry);
    printf("\nPositional mapping: 3DS B->A A->B Y->X X->Y\n");
}

static void draw_bottom_help(PrintConsole *bottom) {
    consoleSelect(bottom);
    consoleClear();
    /* Bottom console is 40 columns wide; keep every line <= 39 chars. */
    printf("Ac3ds Controls\n");
    printf("--------------\n");
    printf("L / R   Switch tab (DIAG/INST/INPT)\n");
    printf("A       Bench (DIAG) / Verify (INST)\n");
    printf("X       Toggle COPY / MOVE (INST)\n");
    printf("SELECT  Refresh screen\n");
    printf("START   Exit\n");
    printf("\n");
    printf("Target: AC1 GOG 1.02 DX9\n");
    printf("Data:   sdmc:/3ds/Ac3ds/data/\n");
    printf("Saves:  sdmc:/3ds/Ac3ds/saves/\n");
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

    draw_bottom_help(&bottom_console);

    ui_tab_t tab = TAB_DIAG;
    ac3ds_frame_stats_t stats;
    ac3ds_frame_stats_init(&stats);

    bench_results_t bench = {0};
    installer_check_state_t inst = {0};
    inst.mode = AC3DS_INSTALL_COPY;

    uint32_t frame_counter = 0;
    uint64_t prev_tick = svcGetSystemTick();

    while (aptMainLoop()) {
        hidScanInput();
        u32 kdown = hidKeysDown();
        u32 kheld = hidKeysHeld();

        if (kdown & KEY_START) {
            break;
        }

        bool dirty = false;
        if (kdown & KEY_R) {
            tab = (ui_tab_t)((tab + 1) % TAB_COUNT);
            dirty = true;
        } else if (kdown & KEY_L) {
            tab = (ui_tab_t)((tab + TAB_COUNT - 1) % TAB_COUNT);
            dirty = true;
        }

        if (tab == TAB_DIAG && (kdown & KEY_A)) {
            run_bench_suite(&bench);
            dirty = true;
        } else if (tab == TAB_INSTALLER) {
            if (kdown & KEY_X) {
                inst.mode = (inst.mode == AC3DS_INSTALL_COPY)
                                ? AC3DS_INSTALL_MOVE
                                : AC3DS_INSTALL_COPY;
                dirty = true;
            }
            if (kdown & KEY_A) {
                consoleSelect(&top_console);
                printf("\nScanning & hashing (please wait)...\n");
                gfxFlushBuffers();
                gfxSwapBuffers();
                run_installer_check(&inst);
                dirty = true;
            }
        }

        if (dirty || (kdown & KEY_SELECT) ||
            (tab == TAB_INPUT && (frame_counter % 2u == 0u)) ||
            (tab == TAB_DIAG && (frame_counter % 30u == 0u))) {
            consoleSelect(&top_console);
            consoleClear();
            draw_header(tab);

            if (tab == TAB_DIAG) {
                draw_diag_tab(is_new3ds, &stats, &bench);
            } else if (tab == TAB_INSTALLER) {
                draw_installer_tab(&inst);
            } else {
                circlePosition cpad = {0, 0};
                circlePosition cstick = {0, 0};
                hidCircleRead(&cpad);
                hidCstickRead(&cstick);

                ac3ds_n3ds_input_t nin;
                nin.keys_held = kheld;
                nin.cpad_x = cpad.dx;
                nin.cpad_y = cpad.dy;
                nin.cstick_x = cstick.dx;
                nin.cstick_y = cstick.dy;

                ac3ds_xpad_state_t xp;
                ac3ds_input_map_to_xpad(&nin, &xp);
                draw_input_tab(&xp);
            }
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
