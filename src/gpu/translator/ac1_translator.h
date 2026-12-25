#pragma once

#include <cstdint>
#include <span>
#include <string>

#include <rex/x360/shader_entry.h>

namespace ac1::gpu {

bool TranslateShader(
    bool vertex,
    std::span<const uint32_t> microcode,
    uint32_t interpolators,
    uint32_t pixel_position,
    rex::x360::EntradaShader& entry,
    std::string& error
);

}
