#pragma once
#include <cstdint>
#include <cstddef>

struct ANativeWindow;

namespace nvn_vk {
void set_native_window(struct ANativeWindow* win);
bool init();
bool is_ready();
void* get_mapped_readback();
bool upload_and_present(const void* rgba_src, int src_w, int src_h, void* out_1280x720);
bool init_graphics_pipeline();
bool is_pipeline_ready();
bool render_clear_and_readback(float r, float g, float b, float a, void* out_1280x720);
struct UiVertex { float x, y, u, v, r, g, b, a; };
struct UiDrawBatch {
    int mode; // 4=TRIANGLES, 5=TRIANGLE_STRIP
    uint32_t first_vert;
    uint32_t vert_count;
    uint64_t tex_key;
    int tex_w;
    int tex_h;
    const uint8_t* rgba_pixels;
};
bool render_ui_frame(float clr_r, float clr_g, float clr_b, float clr_a,
                     const UiVertex* verts, size_t vert_count,
                     const UiDrawBatch* batches, size_t batch_count,
                     void* out_1280x720);
struct Scene3DVertex { float x, y, z, w, u, v, r, g, b, a; };
struct Scene3DBatch {
    uint32_t first_idx;
    uint32_t idx_count;
    int32_t vtx_offset;
    uint64_t tex_key;
    int tex_w;
    int tex_h;
    const uint8_t* rgba_pixels;
    uint8_t blend_mode;  // 0=opaque, 1=alpha, 2=additive, 3=premul
    uint8_t depth_write; // 0 or 1
    uint8_t depth_test;  // 0 or 1
    uint8_t cull_mode;   // 0=none, 1=front, 2=back
};
bool render_scene_3d_and_ui(float clr_r, float clr_g, float clr_b, float clr_a,
                              const Scene3DVertex* v3d, size_t v3d_count,
                              const uint16_t* i3d, size_t i3d_count,
                              const Scene3DBatch* b3d, size_t b3d_count,
                              const UiVertex* vui, size_t vui_count,
                              const UiDrawBatch* bui, size_t bui_count,
                              void* out_1280x720);

struct GpuTexRef {
    uint64_t key = 0;
    int w = 0, h = 0, fmt = 0;
    bool is_rt = false;
    const uint8_t* rgba = nullptr;
};
struct GpuCmd {
    enum Type : uint8_t { SET_RT = 0, CLEAR_COLOR = 1, CLEAR_DEPTH = 2, DRAW = 3, CLEAR_TEX = 4, COPY_TEX = 5, QUERY_RESET = 6, QUERY_REPORT = 7 } type = DRAW;
    int num_colors = 0;
    uint64_t rt_color_keys[4] = {};
    int rt_color_w[4] = {}, rt_color_h[4] = {}, rt_color_fmt[4] = {};
    uint64_t rt_depth_key = 0;
    uint64_t query_addr = 0;
    int rt_depth_w = 0, rt_depth_h = 0, rt_depth_fmt = 0;
    int clear_idx = 0;
    float clear_rgba[4] = {0, 0, 0, 1};
    float clear_depth = 0.0f;

    int prim_mode = 4;
    bool indexed = false;
    int idx_type = 1; // 0=u8, 1=u16, 2=u32
    uint32_t count = 0;
    uint32_t first_vtx = 0;
    int32_t base_vtx = 0;
    uint32_t inst_cnt = 1;
    const void* idx_ptr = nullptr;
    uint32_t min_vtx = 0, max_vtx = 0;

    const void* vs_data = nullptr;
    const void* vs_ctrl = nullptr;
    const void* fs_data = nullptr;
    const void* fs_ctrl = nullptr;

    uint32_t vattr[16] = {};
    uint32_t vstrm[8] = {};
    const void* vb_ptr[8] = {};
    uint32_t vb_size[8] = {};

    float vp[4] = {0, 0, 1920, 1080};
    float vp_depth[2] = {0.0f, 1.0f};
    bool has_scissor = false;
    int32_t scissor[4] = {0, 0, 1920, 1080};
    uint32_t color_state = 0;
    uint32_t chan_mask = 0xFFFFFFFFu;
    uint64_t blend_state = 0x0000010101020102ULL;
    float blend_color[4] = {0, 0, 0, 0};
    uint64_t ds_state = 0x73ULL;
    uint32_t poly_state = 0x210u;

    uint32_t ubo_arena_off[2][12];
    uint32_t ubo_arena_sz[2][12];
    GpuTexRef tex[16];
};
void invalidate_tex_cache(uint64_t key);
void retire_texture(uint64_t key);
void get_mem_stats(size_t* tex_cnt, size_t* rt_cnt, size_t* retired_freed);
bool execute_gpu_frame(const GpuCmd* cmds, size_t cmd_count,
                       const uint8_t* ubo_arena, size_t ubo_arena_bytes,
                       uint64_t present_rt_key, int present_w, int present_h,
                       void* out_1280x720);
}
