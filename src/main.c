#include "bench_suite.h"
#include "d3d9_bridge.h"
#include "diag_format.h"
#include "dxt_decode.h"
#include "forge_v25.h"
#include "input_map.h"
#include "installer_plan.h"
#include "pica_tex.h"
#include "sha256.h"

#include "pica_tex_shbin.h"

#include <3ds.h>
#include <citro3d.h>
#include <dirent.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#ifndef AC3DS_GIT_COMMIT
#define AC3DS_GIT_COMMIT "dev"
#endif

#define IMPORT_DIR      "sdmc:/3ds/Ac3ds/import"
#define IMPORT_EXE_PATH IMPORT_DIR "/" AC3DS_TARGET_EXE_NAME

#define DISPLAY_TRANSFER_FLAGS \
    (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | \
     GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | \
     GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

typedef enum ui_tab {
    TAB_DIAG = 0,
    TAB_INSTALLER = 1,
    TAB_INPUT = 2,
    TAB_COUNT = 3
} ui_tab_t;

typedef struct pica_vertex {
    float x, y, z;
    float u, v;
} pica_vertex_t;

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
    uint64_t file_size;
    char sha256_hex[AC3DS_SHA256_HEX_SIZE];
    uint32_t forge_files_found;
    uint32_t forge_entries_seen;
    ac3ds_install_mode_t mode;
    ac3ds_space_plan_t space;
} installer_check_state_t;

static uint8_t s_io_scratch[32u * 1024u];

static const pica_vertex_t s_cube_quad[6] = {
    {-0.85f, -0.85f, 0.0f, 0.0f, 0.0f},
    { 0.85f, -0.85f, 0.0f, 1.0f, 0.0f},
    { 0.85f,  0.85f, 0.0f, 1.0f, 1.0f},
    {-0.85f, -0.85f, 0.0f, 0.0f, 0.0f},
    { 0.85f,  0.85f, 0.0f, 1.0f, 1.0f},
    {-0.85f,  0.85f, 0.0f, 0.0f, 1.0f},
};

static bool get_sd_bytes(uint64_t *out_total, uint64_t *out_avail) {
    FS_ArchiveResource res;
    if (R_FAILED(FSUSER_GetArchiveResource(&res, SYSTEM_MEDIATYPE_SD))) {
        return false;
    }
    *out_total = (uint64_t)res.totalClusters * (uint64_t)res.clusterSize;
    *out_avail = (uint64_t)res.freeClusters * (uint64_t)res.clusterSize;
    return true;
}

static bool has_forge_ext(const char *name) {
    size_t n = strlen(name);
    return (n > 6u) && (strcmp(name + n - 6u, ".forge") == 0);
}

static bool count_forge_cb(const ac3ds_forge_entry_t *entry, void *ctx) {
    (void)entry;
    uint32_t *total = (uint32_t *)ctx;
    (*total)++;
    return (*total) < 100000u;
}

/* Generates a synthetic 64x64 DXT1 texture (no copyrighted data), decodes it
 * through ac3ds_dxt1_decode(), and swizzles it to PICA200 8x8 Morton ABGR8888. */
static bool build_pica_test_texture(C3D_Tex *tex, ac3ds_d3d9_device_t *dev) {
    const uint32_t W = 64u, H = 64u;
    const uint32_t blocks = (W / 4u) * (H / 4u);
    static uint8_t dxt1_src[16u * 16u * 8u];
    static uint8_t rgba_lin[64u * 64u * 4u];
    static uint8_t pica_buf[64u * 64u * 4u];

    for (uint32_t by = 0; by < H / 4u; by++) {
        for (uint32_t bx = 0; bx < W / 4u; bx++) {
            uint8_t *blk = &dxt1_src[(by * (W / 4u) + bx) * 8u];
            bool checker = ((bx + by) & 1u) != 0u;
            bool border = (bx == 0u || by == 0u || bx == 15u || by == 15u);
            uint16_t c0 = border ? 0xF800u : (checker ? 0xE71Cu : 0x2108u); /* red / light / slate */
            uint16_t c1 = border ? 0xFFFFu : (checker ? 0xB596u : 0x1084u);
            blk[0] = (uint8_t)(c0 & 0xFFu);
            blk[1] = (uint8_t)(c0 >> 8);
            blk[2] = (uint8_t)(c1 & 0xFFu);
            blk[3] = (uint8_t)(c1 >> 8);
            blk[4] = 0x1Eu;
            blk[5] = 0x87u;
            blk[6] = 0x78u;
            blk[7] = 0xE1u;
        }
    }

    if (!ac3ds_dxt1_decode(dxt1_src, blocks * 8u, W, H, rgba_lin, sizeof(rgba_lin))) {
        return false;
    }
    if (!ac3ds_pica_swizzle_rgba8(rgba_lin, sizeof(rgba_lin), W, H, true, pica_buf, sizeof(pica_buf))) {
        return false;
    }
    if (!C3D_TexInit(tex, (u16)W, (u16)H, GPU_RGBA8)) {
        return false;
    }
    C3D_TexUpload(tex, pica_buf);
    C3D_TexSetFilter(tex, GPU_NEAREST, GPU_NEAREST);
    (void)ac3ds_d3d9_create_texture(dev, W, H, AC3DS_TEX_DXT1);
    return true;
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
        st->space = ac3ds_estimate_space(mode,
                                         sd_avail,
                                         7ULL * 1024ULL * 1024ULL * 1024ULL,
                                         1ULL * 1024ULL * 1024ULL * 1024ULL,
                                         AC3DS_INSTALL_MARGIN_BYTES);
    }

    FILE *fp = fopen(IMPORT_EXE_PATH, "rb");
    if (fp != NULL) {
        st->file_found = true;
        fseek(fp, 0, SEEK_END);
        long sz = ftell(fp);
        st->file_size = (sz > 0) ? (uint64_t)sz : 0;
        fclose(fp);
        if (ac3ds_sha256_file(IMPORT_EXE_PATH, s_io_scratch, sizeof(s_io_scratch), st->sha256_hex) == 0) {
            st->exe_match = ac3ds_verify_exe_metadata(st->file_size, st->sha256_hex);
        }
    }

    /* Scan import directory for `.forge` v25 archives */
    DIR *dir = opendir(IMPORT_DIR);
    if (dir != NULL) {
        struct dirent *ent;
        while ((ent = readdir(dir)) != NULL) {
            if (!has_forge_ext(ent->d_name)) {
                continue;
            }
            char fpath[512];
            int wn = snprintf(fpath, sizeof(fpath), "%s/%s", IMPORT_DIR, ent->d_name);
            if (wn < 0 || (size_t)wn >= sizeof(fpath)) {
                continue;
            }
            FILE *ff = fopen(fpath, "rb");
            if (ff != NULL) {
                uint32_t cnt = 0;
                if (ac3ds_forge_v25_iterate(ff, count_forge_cb, &cnt, NULL) == AC3DS_FORGE_OK) {
                    st->forge_files_found++;
                    st->forge_entries_seen += cnt;
                }
                fclose(ff);
            }
        }
        closedir(dir);
    }
}

/* Bottom screen console is 40x30 chars; keep every line <= 39 chars. */
static void draw_bottom_ui(PrintConsole *bottom,
                           ui_tab_t tab,
                           bool is_new3ds,
                           const ac3ds_frame_stats_t *stats,
                           const ac3ds_d3d9_device_t *gpu,
                           const bench_results_t *bench,
                           const installer_check_state_t *inst,
                           const ac3ds_xpad_state_t *xp) {
    consoleSelect(bottom);
    consoleClear();
    printf("Ac3ds [%s] %s %s %s\n",
           AC3DS_GIT_COMMIT,
           (tab == TAB_DIAG) ? "[DIAG]" : " diag ",
           (tab == TAB_INSTALLER) ? "[INST]" : " inst ",
           (tab == TAB_INPUT) ? "[INPT]" : " inpt ");
    printf("---------------------------------------\n");

    if (tab == TAB_DIAG) {
        uint64_t app_tot = osGetMemRegionSize(MEMREGION_APPLICATION);
        uint64_t app_fre = osGetMemRegionFree(MEMREGION_APPLICATION);
        uint64_t app_use = (app_tot >= app_fre) ? (app_tot - app_fre) : 0;
        char lin_s[24], vram_s[24], app_s[24], sd_s[24];
        ac3ds_format_bytes(app_use, app_s, sizeof(app_s));
        ac3ds_format_bytes((uint64_t)linearSpaceFree(), lin_s, sizeof(lin_s));
        ac3ds_format_bytes((uint64_t)vramSpaceFree(), vram_s, sizeof(vram_s));
        uint64_t sd_t = 0, sd_a = 0;
        if (get_sd_bytes(&sd_t, &sd_a)) {
            ac3ds_format_bytes(sd_a, sd_s, sizeof(sd_s));
        } else {
            snprintf(sd_s, sizeof(sd_s), "N/A");
        }

        printf("%s | FPS %.1f (%.2f ms)\n",
               is_new3ds ? "New 3DS" : "Old 3DS",
               ac3ds_frame_stats_fps(stats), stats->ema_ms);
        printf("APP used: %s | Lin: %s\n", app_s, lin_s);
        printf("VRAM fr:  %s | SD: %s\n", vram_s, sd_s);
        printf("PICA draws:%lu tris:%lu tex:%llu B\n",
               (unsigned long)gpu->stats.draw_calls,
               (unsigned long)gpu->stats.triangles,
               (unsigned long long)gpu->stats.vram_used);
        printf("\n");
        if (bench->has_run) {
            printf("ARMv6K Bench (ck %08lX)\n", (unsigned long)bench->checksum);
            printf(" INT 500k: %6.2f ms\n", bench->int_ms);
            printf(" F32 250k: %6.2f ms (VFP)\n", bench->f32_ms);
            printf(" F64 250k: %6.2f ms (double)\n", bench->f64_ms);
            printf(" SHA256 1M:%6.2f ms (%.2f M/s)\n", bench->sha_ms, bench->sha_mib_s);
        } else {
            printf("Press A for ARMv6K + SHA256 bench\n");
        }
    } else if (tab == TAB_INSTALLER) {
        printf("Mode: %s (X toggle)\n",
               (inst->mode == AC3DS_INSTALL_MOVE) ? "IN-PLACE MOVE" : "SAFE COPY");
        printf("Import: sdmc:/3ds/Ac3ds/import/\n\n");
        if (!inst->has_checked) {
            printf("Press A to scan exe & .forge v25\n");
            printf("(Native engine, no x86 recomp)\n");
        } else {
            char avail_s[24], req_s[24];
            ac3ds_format_bytes(inst->space.available_bytes, avail_s, sizeof(avail_s));
            ac3ds_format_bytes(inst->space.required_bytes, req_s, sizeof(req_s));
            printf("SD: %s / %s -> %s\n",
                   avail_s, req_s, inst->space.fits ? "OK" : "LOW");
            printf("Exe: %s\n",
                   !inst->file_found ? "NOT FOUND"
                   : (inst->exe_match ? "GOG 1.02 OK" : "MISMATCH"));
            printf("Forge v25: %lu file(s), %lu entries\n",
                   (unsigned long)inst->forge_files_found,
                   (unsigned long)inst->forge_entries_seen);
        }
    } else {
        printf("Virtual XInput (controls rotate quad)\n");
        printf("Btns: 0x%04X  LT:%3u RT:%3u\n",
               (unsigned)xp->buttons, (unsigned)xp->left_trigger, (unsigned)xp->right_trigger);
        printf("LStick: (%6d, %6d)\n", (int)xp->thumb_lx, (int)xp->thumb_ly);
        printf("RStick: (%6d, %6d)\n", (int)xp->thumb_rx, (int)xp->thumb_ry);
    }

    printf("\n---------------------------------------\n");
    printf("L/R: Tab  A: Run/Scan  X: Mode\n");
    printf("Pad/C-Stk: Rotate PICA quad  START:Exit\n");
}

int main(void) {
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);

    bool is_new3ds = false;
    APT_CheckNew3DS(&is_new3ds);
    if (is_new3ds) {
        osSetSpeedupEnable(true);
    }

    PrintConsole bottom_console;
    consoleInit(GFX_BOTTOM, &bottom_console);

    C3D_RenderTarget *top_target = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    C3D_RenderTargetSetOutput(top_target, GFX_TOP, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);

    DVLB_s *vshader_dvlb = DVLB_ParseFile((u32 *)pica_tex_shbin, pica_tex_shbin_size);
    shaderProgram_s program;
    shaderProgramInit(&program);
    shaderProgramSetVsh(&program, &vshader_dvlb->DVLE[0]);
    C3D_BindProgram(&program);
    C3D_CullFace(GPU_CULL_NONE);

    int uLoc_proj = shaderInstanceGetUniformLocation(program.vertexShader, "projection");
    int uLoc_mv = shaderInstanceGetUniformLocation(program.vertexShader, "modelView");

    C3D_AttrInfo *attrInfo = C3D_GetAttrInfo();
    AttrInfo_Init(attrInfo);
    AttrInfo_AddLoader(attrInfo, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(attrInfo, 1, GPU_FLOAT, 2);

    pica_vertex_t *vbo = (pica_vertex_t *)linearAlloc(sizeof(s_cube_quad));
    memcpy(vbo, s_cube_quad, sizeof(s_cube_quad));

    C3D_BufInfo *bufInfo = C3D_GetBufInfo();
    BufInfo_Init(bufInfo);
    BufInfo_Add(bufInfo, vbo, sizeof(pica_vertex_t), 2, 0x10);

    ac3ds_d3d9_device_t gpu;
    ac3ds_d3d9_init(&gpu, AC3DS_DEFAULT_VRAM_BUDGET);

    C3D_Tex test_tex;
    bool has_tex = build_pica_test_texture(&test_tex, &gpu);
    if (has_tex) {
        C3D_TexBind(0, &test_tex);
        C3D_TexEnv *env = C3D_GetTexEnv(0);
        C3D_TexEnvInit(env);
        C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, 0, 0);
        C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
    }

    C3D_Mtx projection;
    Mtx_PerspTilt(&projection, C3D_AngleFromDegrees(40.0f), C3D_AspectRatioTop, 0.1f, 50.0f, false);

    ui_tab_t tab = TAB_DIAG;
    ac3ds_frame_stats_t stats;
    ac3ds_frame_stats_init(&stats);
    bench_results_t bench = {0};
    installer_check_state_t inst = {0};
    inst.mode = AC3DS_INSTALL_COPY;

    float angle_x = 0.0f;
    float angle_y = 0.0f;
    uint32_t frame_counter = 0;
    uint64_t prev_tick = svcGetSystemTick();

    while (aptMainLoop()) {
        hidScanInput();
        u32 kdown = hidKeysDown();
        u32 kheld = hidKeysHeld();

        if (kdown & KEY_START) {
            break;
        }
        if (kdown & KEY_R) {
            tab = (ui_tab_t)((tab + 1) % TAB_COUNT);
        } else if (kdown & KEY_L) {
            tab = (ui_tab_t)((tab + TAB_COUNT - 1) % TAB_COUNT);
        }

        if (tab == TAB_DIAG && (kdown & KEY_A)) {
            run_bench_suite(&bench);
        } else if (tab == TAB_INSTALLER) {
            if (kdown & KEY_X) {
                inst.mode = (inst.mode == AC3DS_INSTALL_COPY)
                                ? AC3DS_INSTALL_MOVE
                                : AC3DS_INSTALL_COPY;
            }
            if (kdown & KEY_A) {
                consoleSelect(&bottom_console);
                printf("\nScanning import folder...\n");
                run_installer_check(&inst);
            }
        }

        circlePosition cpad = {0, 0};
        circlePosition cstick = {0, 0};
        hidCircleRead(&cpad);
        hidCstickRead(&cstick);

        ac3ds_n3ds_input_t nin = {kheld, cpad.dx, cpad.dy, cstick.dx, cstick.dy};
        ac3ds_xpad_state_t xp;
        ac3ds_input_map_to_xpad(&nin, &xp);

        angle_y += 0.015f + ((float)xp.thumb_lx / 32767.0f) * 0.06f + ((float)xp.thumb_rx / 32767.0f) * 0.06f;
        angle_x += ((float)xp.thumb_ly / 32767.0f) * 0.05f + ((float)xp.thumb_ry / 32767.0f) * 0.05f;

        C3D_Mtx modelView;
        Mtx_Identity(&modelView);
        Mtx_Translate(&modelView, 0.0f, 0.0f, -3.4f, true);
        Mtx_RotateX(&modelView, angle_x, true);
        Mtx_RotateY(&modelView, angle_y, true);

        ac3ds_d3d9_begin_frame(&gpu);
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C3D_RenderTargetClear(top_target, C3D_CLEAR_ALL, 0x181E29FF, 0);
        C3D_FrameDrawOn(top_target);

        C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc_proj, &projection);
        C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc_mv, &modelView);
        C3D_DrawArrays(GPU_TRIANGLES, 0, 6);
        ac3ds_d3d9_record_draw(&gpu, 2u);
        C3D_FrameEnd(0);

        if ((frame_counter % 15u == 0u) || (kdown & (KEY_L | KEY_R | KEY_A | KEY_X | KEY_SELECT))) {
            draw_bottom_ui(&bottom_console, tab, is_new3ds, &stats, &gpu, &bench, &inst, &xp);
        }

        uint64_t now_tick = svcGetSystemTick();
        double frame_ms = (double)(now_tick - prev_tick) / (double)CPU_TICKS_PER_MSEC;
        prev_tick = now_tick;
        ac3ds_frame_stats_record(&stats, frame_ms);
        frame_counter++;
    }

    if (has_tex) {
        C3D_TexDelete(&test_tex);
    }
    linearFree(vbo);
    shaderProgramFree(&program);
    DVLB_Free(vshader_dvlb);
    C3D_Fini();
    if (is_new3ds) {
        osSetSpeedupEnable(false);
    }
    gfxExit();
    return 0;
}
