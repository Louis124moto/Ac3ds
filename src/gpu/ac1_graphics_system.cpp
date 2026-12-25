#include "ac1_graphics_system.h"
#include "ac1_command_processor.h"

#include <rex/graphics/command_processor.h>
#include <rex/ui/deko3d/presentador.h>

namespace ac1::gpu {

void Ac1GraphicsSystem::CreateProvider(bool with_presentation) {
    provider_ = rex::deko3d::ProveedorDeko3d::Crear();

    provider_supports_presentation_ =
        provider_ != nullptr && with_presentation;
}

std::unique_ptr<rex::graphics::CommandProcessor>
Ac1GraphicsSystem::CreateCommandProcessor() {
    return std::make_unique<Ac1CommandProcessor>(this, kernel_state_);
}

}
