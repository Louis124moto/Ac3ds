#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>

namespace maxwell_spv {

enum class Stage {
    Vertex = 0,
    Fragment = 4,
};

struct CompileResult {
    bool ok = false;
    Stage stage = Stage::Vertex;
    std::vector<uint32_t> spirv;
    uint32_t used_ubo_mask = 0;   // bit b => NVN UBO slot b (Maxwell bank b+3)
    uint32_t used_tex_mask = 0;   // bit s => texture slot s (0..15)
    uint32_t input_attr_mask = 0; // VS: bit loc => Input location loc used
    uint32_t int_attr_mask = 0;   // VS: bit loc => Input location loc is ivec4
    uint32_t output_rt_mask = 0;  // FS: bit rt => Output RT location rt used
};

CompileResult compile_nvn_shader(const void* data_ptr, const void* ctrl_ptr, Stage expected_stage);

} // namespace maxwell_spv
