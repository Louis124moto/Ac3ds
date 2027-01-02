/* Minimal headless libretro frontend: runs the .3dsx in the Azahar core with the software
 * renderer, replays scripted input and saves screenshots (PPM).
 *   harness core.so app.3dsx script.txt workdir
 * Script lines: wait N | tap BUTTON | hold BUTTON N | press BUTTON | release BUTTON | pad LX LY RX RY N | shot NAME */
#include <dlfcn.h>
#include <libretro.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char workdir[1024];
static uint32_t *frame;
static unsigned fw, fh;
static int buttons[16];
static int16_t sticks[2][2];

static void logger(enum retro_log_level level, const char *fmt, ...) {
    if (level < RETRO_LOG_ERROR) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

static bool env(unsigned cmd, void *data) {
    switch (cmd) {
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
        *(const char **)data = workdir;
        return true;
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
        ((struct retro_log_callback *)data)->log = logger;
        return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        return *(enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_XRGB8888;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        struct retro_variable *v = data;
        v->value = NULL;
        if (!strcmp(v->key, "citra_graphics_api")) v->value = "Software";
        if (!strcmp(v->key, "citra_is_new_3ds")) v->value = "New 3DS";
        return v->value != NULL;
    }
    default:
        return false;
    }
}

static void video(const void *data, unsigned w, unsigned h, size_t pitch) {
    if (!data || data == RETRO_HW_FRAME_BUFFER_VALID) return;
    if (w != fw || h != fh) {
        frame = realloc(frame, (size_t)w * h * 4);
        fw = w;
        fh = h;
    }
    for (unsigned y = 0; y < h; y++) memcpy(frame + (size_t)y * w, (const char *)data + y * pitch, w * 4);
}

static void audio_sample(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t audio_batch(const int16_t *d, size_t n) { (void)d; return n; }
static void input_poll(void) {}
static int16_t input_state(unsigned port, unsigned device, unsigned index, unsigned id) {
    if (port) return 0;
    if (device == RETRO_DEVICE_JOYPAD) {
        if (id == RETRO_DEVICE_ID_JOYPAD_MASK) {
            int16_t m = 0;
            for (int i = 0; i < 16; i++) m |= (int16_t)(buttons[i] << i);
            return m;
        }
        return id < 16 ? (int16_t)buttons[id] : 0;
    }
    if (device == RETRO_DEVICE_ANALOG && index < 2 && id < 2) return sticks[index][id];
    return 0;
}

static int button(const char *name) {
    static const struct { const char *n; int id; } map[] = {
        {"A", RETRO_DEVICE_ID_JOYPAD_A},       {"B", RETRO_DEVICE_ID_JOYPAD_B},
        {"X", RETRO_DEVICE_ID_JOYPAD_X},       {"Y", RETRO_DEVICE_ID_JOYPAD_Y},
        {"L", RETRO_DEVICE_ID_JOYPAD_L},       {"R", RETRO_DEVICE_ID_JOYPAD_R},
        {"ZL", RETRO_DEVICE_ID_JOYPAD_L2},     {"ZR", RETRO_DEVICE_ID_JOYPAD_R2},
        {"UP", RETRO_DEVICE_ID_JOYPAD_UP},     {"DOWN", RETRO_DEVICE_ID_JOYPAD_DOWN},
        {"SELECT", RETRO_DEVICE_ID_JOYPAD_SELECT}, {"START", RETRO_DEVICE_ID_JOYPAD_START}};
    for (unsigned i = 0; i < sizeof map / sizeof *map; i++)
        if (!strcmp(name, map[i].n)) return map[i].id;
    fprintf(stderr, "unknown button %s\n", name);
    exit(2);
}

int main(int argc, char **argv) {
    if (argc != 5) return fprintf(stderr, "usage: %s core.so app.3dsx script workdir\n", argv[0]), 2;
    snprintf(workdir, sizeof workdir, "%s", argv[4]);
    void *core = dlopen(argv[1], RTLD_NOW);
    if (!core) return fprintf(stderr, "%s\n", dlerror()), 1;
#define SYM(name) __typeof__(name) *p_##name = (__typeof__(name) *)dlsym(core, #name); \
    if (!p_##name) return fprintf(stderr, "missing %s\n", #name), 1
    SYM(retro_set_environment); SYM(retro_set_video_refresh); SYM(retro_set_audio_sample);
    SYM(retro_set_audio_sample_batch); SYM(retro_set_input_poll); SYM(retro_set_input_state);
    SYM(retro_init); SYM(retro_load_game); SYM(retro_run); SYM(retro_unload_game); SYM(retro_deinit);
    p_retro_set_environment(env);
    p_retro_set_video_refresh(video);
    p_retro_set_audio_sample(audio_sample);
    p_retro_set_audio_sample_batch(audio_batch);
    p_retro_set_input_poll(input_poll);
    p_retro_set_input_state(input_state);
    p_retro_init();
    struct retro_game_info game = {argv[2], NULL, 0, NULL};
    if (!p_retro_load_game(&game)) return fprintf(stderr, "load failed\n"), 1;

    FILE *script = fopen(argv[3], "r");
    if (!script) return perror(argv[3]), 1;
    char line[256], cmd[32], arg[128];
    while (fgets(line, sizeof line, script)) {
        int n = 1, lx, ly, rx, ry;
        if (sscanf(line, "%31s", cmd) != 1 || cmd[0] == '#') continue;
        if (!strcmp(cmd, "wait")) {
            sscanf(line, "%*s %d", &n);
            while (n--) p_retro_run();
        } else if (!strcmp(cmd, "tap") || !strcmp(cmd, "hold")) {
            n = 6;
            sscanf(line, "%*s %127s %d", arg, &n);
            int b = button(arg);
            buttons[b] = 1;
            while (n--) p_retro_run();
            buttons[b] = 0;
            for (int i = 0; i < 20; i++) p_retro_run();
        } else if (!strcmp(cmd, "press") || !strcmp(cmd, "release")) {
            sscanf(line, "%*s %127s", arg);
            buttons[button(arg)] = !strcmp(cmd, "press");
        } else if (!strcmp(cmd, "pad")) {
            if (sscanf(line, "%*s %d %d %d %d %d", &lx, &ly, &rx, &ry, &n) != 5) return 2;
            sticks[0][0] = (int16_t)lx, sticks[0][1] = (int16_t)ly;
            sticks[1][0] = (int16_t)rx, sticks[1][1] = (int16_t)ry;
            while (n--) p_retro_run();
            memset(sticks, 0, sizeof sticks);
        } else if (!strcmp(cmd, "shot")) {
            sscanf(line, "%*s %127s", arg);
            char path[1200];
            snprintf(path, sizeof path, "%s/%s.ppm", workdir, arg);
            FILE *f = fopen(path, "wb");
            if (!f || !frame) return fprintf(stderr, "no frame for %s\n", arg), 1;
            fprintf(f, "P6\n%u %u\n255\n", fw, fh);
            for (size_t i = 0; i < (size_t)fw * fh; i++) {
                uint8_t rgb[3] = {(uint8_t)(frame[i] >> 16), (uint8_t)(frame[i] >> 8), (uint8_t)frame[i]};
                fwrite(rgb, 1, 3, f);
            }
            fclose(f);
            printf("shot %s %ux%u\n", arg, fw, fh);
        }
    }
    fclose(script);
    p_retro_unload_game();
    p_retro_deinit();
    return 0;
}
