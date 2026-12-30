#ifndef AC3DS_D3D9_BRIDGE_H
#define AC3DS_D3D9_BRIDGE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Minimal hardware-agnostic D3D9 device state & GPU workload tracker.
 * Decoupled from citro3d/PICA200 so draw-call accounting, occlusion-query
 * semantics (synchronous per docs/REUSE_ANALYSIS.md §3.3), and VRAM budget
 * guards can be unit-tested on host before binding PICA200 commands. */

#define AC3DS_D3D9_MAX_TEXTURES 64
#define AC3DS_D3D9_MAX_SAMPLERS 4
#define AC3DS_DEFAULT_VRAM_BUDGET (4ULL * 1024ULL * 1024ULL) /* conservative share of 6 MiB */

typedef enum ac3ds_tex_fmt {
    AC3DS_TEX_RGBA8 = 0,
    AC3DS_TEX_DXT1 = 1,
    AC3DS_TEX_DXT5 = 2
} ac3ds_tex_fmt_t;

typedef struct ac3ds_d3d9_tex {
    bool in_use;
    uint32_t width;
    uint32_t height;
    ac3ds_tex_fmt_t fmt;
    uint64_t vram_bytes;
} ac3ds_d3d9_tex_t;

typedef struct ac3ds_d3d9_stats {
    uint32_t draw_calls;
    uint32_t triangles;
    uint32_t state_changes;
    uint32_t occlusion_queries;
    uint64_t vram_used;
    uint64_t vram_peak;
} ac3ds_d3d9_stats_t;

typedef struct ac3ds_d3d9_device {
    uint32_t vp_x, vp_y, vp_w, vp_h;
    uint32_t clear_argb;
    bool depth_test;
    bool alpha_blend;
    uint32_t cull_mode;
    uint32_t bound_tex[AC3DS_D3D9_MAX_SAMPLERS]; /* 0 = unbound, else slot+1 */
    uint64_t vram_budget;
    ac3ds_d3d9_tex_t textures[AC3DS_D3D9_MAX_TEXTURES];
    ac3ds_d3d9_stats_t stats;
} ac3ds_d3d9_device_t;

void ac3ds_d3d9_init(ac3ds_d3d9_device_t *dev, uint64_t vram_budget);
void ac3ds_d3d9_begin_frame(ac3ds_d3d9_device_t *dev);
void ac3ds_d3d9_set_viewport(ac3ds_d3d9_device_t *dev, uint32_t x, uint32_t y, uint32_t w, uint32_t h);
void ac3ds_d3d9_set_render_state(ac3ds_d3d9_device_t *dev, bool depth_test, bool alpha_blend, uint32_t cull_mode);

/* Registers a texture accounting for its decoded PICA200 ABGR8888 VRAM footprint.
 * Returns texture handle (>0) or 0 if out of slots or over vram_budget. */
uint32_t ac3ds_d3d9_create_texture(ac3ds_d3d9_device_t *dev, uint32_t width, uint32_t height, ac3ds_tex_fmt_t fmt);
bool ac3ds_d3d9_destroy_texture(ac3ds_d3d9_device_t *dev, uint32_t handle);
bool ac3ds_d3d9_bind_texture(ac3ds_d3d9_device_t *dev, uint32_t stage, uint32_t handle);
void ac3ds_d3d9_record_draw(ac3ds_d3d9_device_t *dev, uint32_t tri_count);

/* Conservative synchronous occlusion-query fallback (avoids AC1 spin/flicker bug). */
uint32_t ac3ds_d3d9_query_occlusion_sync(ac3ds_d3d9_device_t *dev, bool visible);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_D3D9_BRIDGE_H */
