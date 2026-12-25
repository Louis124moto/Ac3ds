// Adapted from nx-mod/xbox360-nx Halo 3 translator.

#define NFSMW_RECOMP 1
#define HALO3_RECOMP 1
#define XENOS_GLSL 1

#include "pch_min.h"
#include "XenosRecomp/shader_recompiler.cpp"

#include "ac1_translator.h"
#include "ac1_prelude_glsl.h"
#include "halo3_traductor_nucleo.h"

#include <rex/ui/deko3d/glsl.h>

#include <exception>
#include <utility>

namespace ac1::gpu {

bool TranslateShader(
    bool vertex,
    std::span<const uint32_t> microcode,
    uint32_t interpolators,
    uint32_t pixel_position,
    rex::x360::EntradaShader& entry,
    std::string& error
) {
    error.clear();

    if (microcode.empty() || microcode.size() > 0x10000) {
        error = "Invalid microcode size";
        return false;
    }

    uint32_t outputs = 0;
    std::string glsl;

    try {
        glsl = halo3::nucleo::Traducir(
            vertex,
            microcode,
            kAc1PreludeGlsl,
            outputs,
            interpolators,
            false,
            pixel_position
        );
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }

    const auto body = halo3::nucleo::Cuerpo(glsl);

    if (body.empty()) {
        error = "Translated shader has no main";
        return false;
    }

    const auto info =
        rex::deko3d::GlslDeTraductor(glsl, vertex, 0);

    if (!info.error.empty()) {
        error = info.error;
        return false;
    }

    entry = rex::x360::EntradaShader{};

    entry.vertices = vertex;

    entry.microcodigo.assign(
        microcode.begin(),
        microcode.end()
    );

    entry.huella = XXH3_64bits(
        microcode.data(),
        microcode.size_bytes()
    );

    for (uint32_t b = 0;
         b < rex::deko3d::kMaxTexturas; ++b) {

        if (!((info.texturas >> b) & 1))
            continue;

        rex::x360::SamplerShader sampler;

        sampler.registro = uint16_t(b);

        sampler.tipo =
            ((info.texturas_3d >> b) & 1) ? 13 :
            ((info.texturas_cubo >> b) & 1) ? 14 : 12;

        entry.samplers.push_back(sampler);
    }

    entry.salidas = outputs;

    entry.descarta =
        body.find("discard") != std::string_view::npos;

    for (size_t p = body.find("clip(");
         p != std::string_view::npos && !entry.descarta;
         p = body.find("clip(", p + 1)) {

        const auto rest = body.substr(p + 5);

        entry.descarta =
            !rest.starts_with("alphaTestValue(") &&
            !rest.starts_with("oC0.w - g_AlphaThreshold");
    }

    entry.constantes_bytes = 256 * 16;
    entry.ubicaciones_por_orden = true;
    entry.glsl = std::move(glsl);

    return true;
}

}
