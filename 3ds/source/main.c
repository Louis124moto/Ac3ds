/* Ac3ds: on-console browser and viewer for the user's own Assassin's Creed `.forge` archives. */
#include "ac_log.h"
#include "ac_player.h"
#include "fsio.h"
#include "render.h"
#include <citro3d.h>
#include <dirent.h>
#include <malloc.h>
#include <stdarg.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define DATA_DIR "sdmc:/3ds/ac3ds"
#define DEMO_PATH "romfs:/demo.forge"
#define REPORT_PATH DATA_DIR "/report.txt"
#define ROWS 24
#define MAX_FILES 64

u32 __stacksize__ = 128 * 1024;

static char files[MAX_FILES][288];
static int nfiles;

static void scan_files(void) {
    nfiles = 0;
    DIR *d = opendir(DATA_DIR);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d)) && nfiles < MAX_FILES - 1) {
            size_t n = strlen(e->d_name);
            if (n > 6 && !strcasecmp(e->d_name + n - 6, ".forge"))
                snprintf(files[nfiles++], sizeof files[0], "%s/%s", DATA_DIR, e->d_name);
        }
        closedir(d);
    }
    snprintf(files[nfiles++], sizeof files[0], "%s", DEMO_PATH);
}

/* Returns the keys pressed this frame, or KEY_START when the system asks the app to close. */
static u32 wait_frame(void) {
    if (!aptMainLoop()) return KEY_START;
    gspWaitForVBlank();
    hidScanInput();
    return hidKeysDown();
}

static void message(const char *title, const char *text) {
    consoleClear();
    printf("%s\n\n%s\n\nB: back\n", title, text);
    while (!(wait_frame() & (KEY_B | KEY_START))) {}
}

static void list_nav(u32 keys, int *sel, int count) {
    if (keys & KEY_DOWN) ++*sel;
    if (keys & KEY_UP) --*sel;
    if (keys & (KEY_R | KEY_DRIGHT)) *sel += ROWS;
    if (keys & (KEY_L | KEY_DLEFT)) *sel -= ROWS;
    if (*sel >= count) *sel = count - 1;
    if (*sel < 0) *sel = 0;
}

static void load_progress(uint32_t done, uint32_t total) {
    printf("\x1b[5;1Hupload %3lu%%", (unsigned long)(total ? 100ull * done / total : 100));
    gfxFlushBuffers();
}

static void index_progress(uint32_t done, uint32_t total) {
    printf("\x1b[6;1Hindexing archive %3lu%%", (unsigned long)(total ? 100ull * done / total : 100));
    gfxFlushBuffers();
}

/* A text file the user can send back. Closed after every write, so it survives a crash. */
static void report(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void report(const char *fmt, ...) {
    FILE *f = fopen(REPORT_PATH, "a");
    if (!f) return;
    va_list a;
    va_start(a, fmt);
    vfprintf(f, fmt, a);
    va_end(a);
    fclose(f);
}

static void report_note(void *ctx, const char *text, uint32_t count) {
    fprintf((FILE *)ctx, "  %lu x %s\n", (unsigned long)count, text);
}

static void report_notes(void) {
    FILE *f = fopen(REPORT_PATH, "a");
    if (!f) return;
    uint32_t dropped = ac_note_each(report_note, f);
    if (dropped) fprintf(f, "  (+%lu other messages)\n", (unsigned long)dropped);
    fclose(f);
}

static void view_scene(const ac_forge *forge, ac_library *library, int entry) {
    ac_pack pack;
    ac_scene scene;
    consoleClear();
    printf("Loading %.40s\n\nreading resources...\n", ac_forge_name(forge, entry));
    gfxFlushBuffers();
    u64 t0 = osGetTime();
    ac_note_reset();
    report("\nentry %s (%lu bytes)\n", ac_forge_name(forge, entry), (unsigned long)forge->entries[entry].size);
    ac_err e = ac_pack_open(&pack, forge, entry);
    if (e) report("  open: %s\n", ac_strerror(e));
    if (e == AC_E_UNSUPPORTED) { message("Not a resource pack", "This entry holds no serialized objects."); return; }
    if (e) { message("Load failed", ac_strerror(e)); return; }
    pack.library = library;
    library->found = 0;
    if ((e = ac_scene_load(&scene, &pack))) {
        ac_pack_close(&pack);
        report("  scene: %s\n", ac_strerror(e));
        message("Load failed", ac_strerror(e));
        return;
    }
    report("  resources %lu, entities %lu, drawable %lu, unsupported %lu\n", (unsigned long)pack.count,
           (unsigned long)scene.entities, (unsigned long)scene.count, (unsigned long)scene.unsupported);
    if (!scene.count) {
        report_notes();
        message("Nothing to draw", "No entity with a static mesh in this entry.\nTry a *DataBlock entry.");
        goto out;
    }
    printf("%lu objects, uploading...\n", (unsigned long)scene.count);
    if ((e = render_load(&pack, &scene, load_progress))) {
        report("  upload: %s\n", ac_strerror(e));
        report_notes();
        message("Upload failed", ac_strerror(e));
        goto out;
    }
    u64 load_ms = osGetTime() - t0;
    camera cam;
    render_start_camera(&cam);
    ac_world world;
    ac_player player = {0};
    ac_edges edges = {0};
    bool walking = false;
    float cam_pitch = -0.25f, idle_look = 0;
    ac_err world_error = ac_world_load(&world, &pack);
    bool have_world = !world_error;
    if (have_world && ac_edges_load(&edges, &pack, &world)) have_world = false, ac_world_free(&world);
    const render_stats *loaded = render_get_stats();
    report("  meshes %lu (%lu failed), textures %lu (%lu failed)\n", (unsigned long)loaded->meshes,
           (unsigned long)loaded->mesh_failures, (unsigned long)loaded->textures, (unsigned long)loaded->texture_failures);
    if (have_world)
        report("  collision %lu triangles, %lu shapes missed\n", (unsigned long)world.count,
               (unsigned long)world.failed_shapes);
    else
        report("  collision: %s\n", ac_strerror(world_error));
    if (have_world)
        report("  grab edges %lu (%s)\n", (unsigned long)edges.count, edges.derived ? "derived from geometry" : "from archive");
    report("  load %llu ms, cross-entry reads %lu, linear free %lu KiB, heap free %lu KiB\n",
           osGetTime() - t0, (unsigned long)library->found, (unsigned long)(linearSpaceFree() >> 10),
           (unsigned long)((envGetHeapSize() - mallinfo().uordblks) >> 10));
    report_notes();
    float cpu_max = 0, gpu_max = 0;
    consoleClear();
    int frame = 0;
    u64 last = osGetTime();
    while (aptMainLoop()) {
        hidScanInput();
        irrstScanInput();
        u32 down = hidKeysDown(), held = hidKeysHeld();
        if ((down & KEY_B) && !walking) break;
        if (down & KEY_SELECT) {
            render_start_camera(&cam);
            walking = false;
            render_set_actor(0, 0, 0, 1, 0, 0);
        }
        if (down & KEY_START) {
            float pos[3];
            if (walking) {
                walking = false;
                render_set_actor(0, 0, 0, 1, 0, 0);
            } else if (have_world && ac_world_spawn(&world, cam.x, cam.y, pos)) {
                ac_player_init(&player, pos, cosf(cam.yaw), sinf(cam.yaw));
                walking = true;
                cam_pitch = -0.25f;
            }
            frame = 0;
            consoleClear();
        }
        u64 now = osGetTime();
        float dt = (float)(now - last) / 1000.0f;
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        circlePosition pad, cstick;
        hidCircleRead(&pad);
        irrstCstickRead(&cstick);
        float lx = abs(cstick.dx) > 15 ? cstick.dx / 140.0f : 0, ly = abs(cstick.dy) > 15 ? cstick.dy / 140.0f : 0;
        float fw = abs(pad.dy) > 20 ? pad.dy / 156.0f : 0, st = abs(pad.dx) > 20 ? pad.dx / 156.0f : 0;
        if (!walking) {
            lx += ((held & KEY_A) ? 1 : 0) - ((held & KEY_Y) ? 1 : 0);
            ly += ((held & KEY_X) ? 1 : 0);
        }
        cam.yaw -= lx * 2.0f * dt;
        float *pitch = walking ? &cam_pitch : &cam.pitch;
        *pitch += ly * 1.5f * dt;
        if (*pitch > 1.2f) *pitch = 1.2f;
        if (*pitch < -1.4f) *pitch = -1.4f;
        float cy = cosf(cam.yaw), sy = sinf(cam.yaw);
        if (walking) {
            /* R: high profile; R+B: free-run, up; R+A: down; L: discreet walk */
            ac_input in = {.sx = st, .sy = fw,
                           .high = (held & KEY_R) != 0,
                           .up = (held & KEY_B) != 0, .up_pressed = (down & KEY_B) != 0,
                           .down = (held & KEY_A) != 0, .down_pressed = (down & KEY_A) != 0,
                           .stealth = (held & KEY_L) != 0};
            float push = sqrtf(fw * fw + st * st);
            if (push > 0) {
                float k = push > 1 ? 1 / push : 1;
                in.dx = (fw * cy + st * sy) * k;
                in.dy = (fw * sy - st * cy) * k;
            }
            ac_player_update(&player, &world, &edges, &in, dt);
            const ac_walker *b = &player.body;
            /* follow from behind: drift after the character when the C-stick is left alone */
            idle_look = lx || ly ? 0 : idle_look + dt;
            if (idle_look > 1.0f && push > 0 && fw > -0.3f && player.state != AC_ST_HANG && player.state != AC_ST_MOVE) {
                float d = atan2f(player.fy, player.fx) - cam.yaw;
                while (d > 3.14159265f) d -= 6.2831853f;
                while (d < -3.14159265f) d += 6.2831853f;
                float step = 0.8f * dt;
                cam.yaw += d > step ? step : d < -step ? -step : d;
            }
            /* the eye stays in front of whatever is between it and the character */
            float look[3] = {b->x, b->y, b->z + 1.5f};
            float cp = cosf(cam_pitch), dist = 5.5f;
            float eye[3] = {look[0] - cosf(cam.yaw) * cp * dist, look[1] - sinf(cam.yaw) * cp * dist,
                            look[2] - sinf(cam_pitch) * dist};
            float t = ac_world_ray(&world, look, eye);
            if (t < 1.0f) t = fmaxf(t - 0.35f / dist, 0.1f);
            cam.x = look[0] + (eye[0] - look[0]) * t;
            cam.y = look[1] + (eye[1] - look[1]) * t;
            cam.z = look[2] + (eye[2] - look[2]) * t;
            cam.pitch = cam_pitch;
            render_set_actor(b->x, b->y, b->z, player.fx, player.fy, t > 0.15f);
        } else {
            float speed = ((held & KEY_R) ? 40.0f : (held & KEY_L) ? 3.0f : 12.0f) * dt;
            float cp = cosf(cam.pitch);
            cam.x += (fw * cp * cy + st * sy) * speed;
            cam.y += (fw * cp * sy - st * cy) * speed;
            cam.z += fw * sinf(cam.pitch) * speed;
            if (held & (KEY_ZR | KEY_DUP)) cam.z += speed;
            if (held & (KEY_ZL | KEY_DDOWN)) cam.z -= speed;
        }

        render_frame(&cam);
        if (C3D_GetProcessingTime() > cpu_max) cpu_max = C3D_GetProcessingTime();
        if (C3D_GetDrawingTime() > gpu_max) gpu_max = C3D_GetDrawingTime();
        if (!(frame++ % 20)) {
            const render_stats *s = render_get_stats();
            printf("\x1b[1;1H%-39.39s\n\n", ac_forge_name(forge, entry));
            printf("objects   %5lu / %-5lu   \n", (unsigned long)s->objects_drawn, (unsigned long)s->objects_total);
            printf("triangles %7lu       \n", (unsigned long)s->triangles);
            printf("meshes    %5lu (%lu failed)   \n", (unsigned long)s->meshes, (unsigned long)s->mesh_failures);
            printf("textures  %5lu (%lu failed)   \n", (unsigned long)s->textures, (unsigned long)s->texture_failures);
            printf("unsupported visuals %lu   \n", (unsigned long)scene.unsupported);
            printf("cross-entry reads %lu   \n\n", (unsigned long)library->found);
            printf("CPU %5.1f ms  GPU %5.1f ms    \n", C3D_GetProcessingTime(), C3D_GetDrawingTime());
            printf("linear free %5lu KiB    \n", (unsigned long)(linearSpaceFree() >> 10));
            printf("load time %llu ms    \n\n", load_ms);
            if (have_world)
                printf("collision %lu triangles, %lu missed  \n\n", (unsigned long)world.count, (unsigned long)world.failed_shapes);
            else
                printf("collision unavailable          \n\n");
            printf("Circle pad: move   C-stick/Y,A,X: look\n");
            if (walking) {
                printf("R: run  R+B: free-run / up\n");
                printf("R+A: down  L: discreet  B: jump     \n");
                printf("x %.1f y %.1f z %.1f           \n", player.body.x, player.body.y, player.body.z);
                printf("%-14s health %3d       \n", ac_player_status(&player), player.health);
                printf("START: free camera  SELECT: reset  \n");
            } else {
                printf("ZL/ZR: down/up     L/R: slow/fast  \n");
                printf("START: play  SELECT: reset  B: back \n");
            }
        }
    }
    report("  worst frame: CPU %.1f ms, GPU %.1f ms\n", cpu_max, gpu_max);
    render_clear();
    if (have_world) ac_edges_free(&edges), ac_world_free(&world);
out:
    render_unload();
    ac_scene_free(&scene);
    ac_pack_close(&pack);
}

/* Data validation on the console: every chunk of every stored file is checksummed and decoded. */
static void verify(const ac_forge *forge) {
    uint32_t bad = 0, i = 0;
    int first_bad = -1;
    consoleClear();
    printf("Verifying %lu entries\nB: cancel\n", (unsigned long)forge->count);
    for (; i < forge->count && aptMainLoop(); i++) {
        hidScanInput();
        if (hidKeysDown() & KEY_B) break;
        if (ac_forge_verify_entry(forge, i)) {
            bad++;
            if (first_bad < 0) first_bad = (int)i;
        }
        if (!(i & 15) || i + 1 == forge->count)
            printf("\x1b[4;1H%lu / %lu   damaged: %lu   ", (unsigned long)(i + 1), (unsigned long)forge->count, (unsigned long)bad);
    }
    char text[256];
    snprintf(text, sizeof text, "%s\n%lu checked, %lu damaged%s%.60s", i == forge->count ? "Finished." : "Cancelled.",
             (unsigned long)i, (unsigned long)bad, first_bad >= 0 ? "\nfirst: " : "",
             first_bad >= 0 ? ac_forge_name(forge, first_bad) : "");
    report("\nverification: %s\n", text);
    message("Verification", text);
}

static void browse(const char *path) {
    ac_io io;
    ac_forge forge;
    consoleClear();
    printf("Reading index...\n%s\n", path);
    gfxFlushBuffers();
    if (fsio_open(&io, path)) { message("Cannot open file", path); return; }
    ac_err e = ac_forge_open(&forge, io);
    report("\narchive %s: %s, %lu entries\n", path, e ? ac_strerror(e) : "ok", e ? 0ul : (unsigned long)forge.count);
    if (e) {
        fsio_close(&io);
        message("Cannot read archive", ac_strerror(e));
        return;
    }
    int *shown = malloc((forge.count ? forge.count : 1) * sizeof *shown);
    static ac_library library; /* kept while the archive is open: indexing happens once */
    ac_library_init(&library, &forge);
    library.progress = index_progress;
    int sel = 0, n = 0;
    bool blocks_only = false, rebuild = true, dirty = true;
    while (shown) {
        if (rebuild) {
            n = 0;
            for (uint32_t i = 0; i < forge.count; i++)
                if (!blocks_only || strstr(ac_forge_name(&forge, i), "DataBlock")) shown[n++] = (int)i;
            sel = 0;
            rebuild = false;
            dirty = true;
        }
        if (dirty) {
            consoleClear();
            printf("%d/%d entries%s\nA:view  X:DataBlocks  Y:verify  B:back\n\n", n ? sel + 1 : 0, n,
                   blocks_only ? " (DataBlocks)" : "");
            for (int i = sel - sel % ROWS; i < n && i < sel - sel % ROWS + ROWS; i++)
                printf("%c %.37s\n", i == sel ? '>' : ' ', ac_forge_name(&forge, shown[i]));
            dirty = false;
        }
        u32 k = wait_frame();
        if (k & (KEY_B | KEY_START)) break;
        if (k) dirty = true;
        list_nav(k, &sel, n);
        if (k & KEY_X) blocks_only = !blocks_only, rebuild = true;
        if (k & KEY_Y) verify(&forge);
        if ((k & KEY_A) && n) view_scene(&forge, &library, shown[sel]);
    }
    free(shown);
    ac_library_close(&library);
    ac_forge_close(&forge);
    fsio_close(&io);
}

int main(void) {
    bool is_new = false;
    gfxInitDefault();
    consoleInit(GFX_BOTTOM, NULL);
    APT_CheckNew3DS(&is_new);
    osSetSpeedupEnable(true); /* 804 MHz and L2 cache on New 3DS */
    irrstInit();
    Result romfs = romfsInit();
    if (render_init()) {
        message("Fatal", "citro3d initialisation failed.");
    } else {
        scan_files();
        mkdir("sdmc:/3ds", 0777);
        mkdir(DATA_DIR, 0777);
        remove(REPORT_PATH); /* one report per run */
        report("Ac3ds report, %s\n", is_new ? "New 3DS" : "Old 3DS");
        int sel = 0;
        bool dirty = true;
        while (aptMainLoop()) {
            if (dirty) {
                consoleClear();
                printf("Ac3ds - archive viewer (not the game)\n%s\n\n", is_new ? "New 3DS" : "Old 3DS: untested, low memory");
                if (nfiles == 1) printf("No .forge found. Copy your own game\nfiles to " DATA_DIR "/\n\n");
                for (int i = 0; i < nfiles; i++) {
                    const char *slash = strrchr(files[i], '/');
                    printf("%c %s\n", i == sel ? '>' : ' ',
                           !strcmp(files[i], DEMO_PATH) ? "[synthetic test scene]" : slash + 1);
                }
                printf("\nA: open  SELECT: rescan  START: quit\n");
                if (R_FAILED(romfs)) printf("RomFS unavailable\n");
                dirty = false;
            }
            u32 k = wait_frame();
            if (k & KEY_START) break;
            if (k) dirty = true;
            list_nav(k, &sel, nfiles);
            if (k & KEY_SELECT) scan_files(), sel = 0;
            if (k & KEY_A) browse(files[sel]);
        }
        render_exit();
    }
    if (R_SUCCEEDED(romfs)) romfsExit();
    irrstExit();
    gfxExit();
    return 0;
}
