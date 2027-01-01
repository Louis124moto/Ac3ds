/* Host inspector for a user's own .forge archives, built on the same core as the console app. */
#define _FILE_OFFSET_BITS 64
#include "../core/ac_log.h"
#include "stdio_io.h"
#include "../core/ac_collide.h"
#include <stdlib.h>

static void print_note(void *ctx, const char *text, uint32_t count) {
    (void)ctx;
    printf("  %u x %s\n", (unsigned)count, text);
}

int main(int argc, char **argv) {
    ac_io io;
    ac_forge f;
    if (argc < 3) return fprintf(stderr, "usage: forgetool list|verify|scenes file.forge\n"), 2;
    if (stdio_open(&io, argv[2])) return perror(argv[2]), 1;
    ac_err e = ac_forge_open(&f, io);
    if (e) return fprintf(stderr, "%s: %s\n", argv[2], ac_strerror(e)), 1;
    unsigned bad = 0, scenes = 0, meshes_ok = 0, meshes_bad = 0, tex_ok = 0, tex_bad = 0;
    static ac_library library;
    ac_library_init(&library, &f);
    for (uint32_t i = 0; i < f.count; i++) {
        if (!strcmp(argv[1], "list"))
            printf("%6u %10u %s\n", i, f.entries[i].size, ac_forge_name(&f, i));
        else if (!strcmp(argv[1], "verify")) {
            if ((e = ac_forge_verify_entry(&f, i))) printf("BAD %s: %s\n", ac_forge_name(&f, i), ac_strerror(e)), bad++;
        } else {
            ac_pack p;
            ac_scene s;
            e = ac_pack_open(&p, &f, i);
            if (e == AC_E_UNSUPPORTED) continue;
            if (e) { printf("BAD %s: %s\n", ac_forge_name(&f, i), ac_strerror(e)); bad++; continue; }
            for (uint32_t k = 0; k < p.count; k++) {
                uint32_t h = p.res[k].class_hash;
                if (h != ac_crc32("Mesh") && h != ac_crc32("TextureMap")) continue;
                uint8_t *d = ac_pack_load(&p, &p.res[k], &e);
                if (!d) { bad++; continue; }
                if (h == ac_crc32("Mesh")) {
                    ac_mesh m;
                    if (ac_mesh_parse(d, p.res[k].payload_size, &m)) meshes_bad++; else meshes_ok++;
                } else {
                    ac_texture t;
                    if (ac_texture_parse(d, p.res[k].payload_size, &t)) tex_bad++; else tex_ok++;
                }
                free(d);
            }
            p.library = &library;
            if (!(e = ac_scene_load(&s, &p)) && s.count) {
                printf("%s: %u drawable objects (%u entities, %u unsupported visuals)\n", ac_forge_name(&f, i), s.count, s.entities, s.unsupported);
                scenes++;
            }
            if (!e) ac_scene_free(&s);
            ac_world w;
            if (!(e = ac_world_load(&w, &p))) {
                if (w.count) printf("  collision: %u triangles from %u rigid bodies (%u shapes not read)\n",
                                    w.count, w.bodies, w.failed_shapes);
                ac_world_free(&w);
            }
            ac_pack_close(&p);
        }
    }
    if (!strcmp(argv[1], "scenes"))
        printf("scenes=%u static meshes ok=%u skipped=%u textures ok=%u skipped=%u\n", scenes, meshes_ok, meshes_bad, tex_ok, tex_bad);
    printf("%u entries, %u bad\n", f.count, bad);
    uint32_t dropped = ac_note_each(print_note, NULL);
    if (dropped) printf("(+%u other messages)\n", (unsigned)dropped);
    ac_library_close(&library);
    ac_forge_close(&f);
    return bad != 0;
}
