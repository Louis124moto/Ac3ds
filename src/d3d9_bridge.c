#include "d3d9_bridge.h"
#include "pica_tex.h"

#include <string.h>

void ac3ds_d3d9_init(ac3ds_d3d9_device_t *dev, uint64_t vram_budget) {
    if (dev == NULL) {
        return;
    }
    memset(dev, 0, sizeof(*dev));
    dev->vp_w = 400u;
    dev->vp_h = 240u;
    dev->depth_test = true;
    dev->vram_budget = vram_budget;
}

void ac3ds_d3d9_begin_frame(ac3ds_d3d9_device_t *dev) {
    if (dev == NULL) {
        return;
    }
    dev->stats.draw_calls = 0;
    dev->stats.triangles = 0;
    dev->stats.state_changes = 0;
    dev->stats.occlusion_queries = 0;
}

void ac3ds_d3d9_set_viewport(ac3ds_d3d9_device_t *dev, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    if (dev == NULL) {
        return;
    }
    if (dev->vp_x != x || dev->vp_y != y || dev->vp_w != w || dev->vp_h != h) {
        dev->vp_x = x;
        dev->vp_y = y;
        dev->vp_w = w;
        dev->vp_h = h;
        dev->stats.state_changes++;
    }
}

void ac3ds_d3d9_set_render_state(ac3ds_d3d9_device_t *dev, bool depth_test, bool alpha_blend, uint32_t cull_mode) {
    if (dev == NULL) {
        return;
    }
    if (dev->depth_test != depth_test || dev->alpha_blend != alpha_blend || dev->cull_mode != cull_mode) {
        dev->depth_test = depth_test;
        dev->alpha_blend = alpha_blend;
        dev->cull_mode = cull_mode;
        dev->stats.state_changes++;
    }
}

uint32_t ac3ds_d3d9_create_texture(ac3ds_d3d9_device_t *dev, uint32_t width, uint32_t height, ac3ds_tex_fmt_t fmt) {
    if (dev == NULL || !ac3ds_pica_is_valid_dim(width) || !ac3ds_pica_is_valid_dim(height)) {
        return 0u;
    }

    /* All three formats currently decode to PICA200 tiled ABGR8888 (4 B/px). */
    (void)fmt;
    uint64_t bytes = (uint64_t)width * (uint64_t)height * 4ULL;
    if (dev->stats.vram_used > dev->vram_budget ||
        bytes > (dev->vram_budget - dev->stats.vram_used)) {
        return 0u;
    }

    for (uint32_t i = 0; i < AC3DS_D3D9_MAX_TEXTURES; i++) {
        if (!dev->textures[i].in_use) {
            dev->textures[i].in_use = true;
            dev->textures[i].width = width;
            dev->textures[i].height = height;
            dev->textures[i].fmt = fmt;
            dev->textures[i].vram_bytes = bytes;
            dev->stats.vram_used += bytes;
            if (dev->stats.vram_used > dev->stats.vram_peak) {
                dev->stats.vram_peak = dev->stats.vram_used;
            }
            return i + 1u;
        }
    }
    return 0u;
}

bool ac3ds_d3d9_destroy_texture(ac3ds_d3d9_device_t *dev, uint32_t handle) {
    if (dev == NULL || handle == 0u || handle > AC3DS_D3D9_MAX_TEXTURES) {
        return false;
    }
    ac3ds_d3d9_tex_t *t = &dev->textures[handle - 1u];
    if (!t->in_use) {
        return false;
    }
    for (uint32_t s = 0; s < AC3DS_D3D9_MAX_SAMPLERS; s++) {
        if (dev->bound_tex[s] == handle) {
            dev->bound_tex[s] = 0u;
        }
    }
    if (dev->stats.vram_used >= t->vram_bytes) {
        dev->stats.vram_used -= t->vram_bytes;
    } else {
        dev->stats.vram_used = 0u;
    }
    memset(t, 0, sizeof(*t));
    return true;
}

bool ac3ds_d3d9_bind_texture(ac3ds_d3d9_device_t *dev, uint32_t stage, uint32_t handle) {
    if (dev == NULL || stage >= AC3DS_D3D9_MAX_SAMPLERS) {
        return false;
    }
    if (handle != 0u) {
        if (handle > AC3DS_D3D9_MAX_TEXTURES || !dev->textures[handle - 1u].in_use) {
            return false;
        }
    }
    if (dev->bound_tex[stage] != handle) {
        dev->bound_tex[stage] = handle;
        dev->stats.state_changes++;
    }
    return true;
}

void ac3ds_d3d9_record_draw(ac3ds_d3d9_device_t *dev, uint32_t tri_count) {
    if (dev == NULL) {
        return;
    }
    dev->stats.draw_calls++;
    dev->stats.triangles += tri_count;
}

uint32_t ac3ds_d3d9_query_occlusion_sync(ac3ds_d3d9_device_t *dev, bool visible) {
    if (dev != NULL) {
        dev->stats.occlusion_queries++;
    }
    /* Return conservative visible pixel count immediately so AC1 never spins/flickers. */
    return visible ? 1u : 0u;
}
