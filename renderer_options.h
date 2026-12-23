// Metal renderer options Assassin's Creed Revelations uses on every host.
#pragma once

#include <cstdlib>
#include <string>

namespace acr {

// Prebuild recorded pipelines in both modes. For unseen effects the default
// waits for an accurate draw. Background compilation may use a stand-in.
// Explicit developer options follow the saved preference.
inline constexpr bool kBackgroundByDefault = false;

inline void ConfigureShaders(bool background = kBackgroundByDefault) {
  // On Animus Island, cached visibility results make the beach flash even
  // with a stationary camera. Wait for the GPU result on both platforms.
  std::string options = "--async_shader_compilation=";
  options += background ? "true" : "false";
  options += " --metal_prebuild_stored_pipelines=true "
      "--occlusion_query=strict";
  if (const char* given = std::getenv("REX_METAL_OPTIONS"); given && *given) {
    options += std::string(" ") + given;
  }
  setenv("REX_METAL_OPTIONS", options.c_str(), 1);
}

}  // namespace acr
