#pragma once

#include <rex/graphics/graphics_system.h>

namespace ac1::gpu {

class Ac1GraphicsSystem final
    : public rex::graphics::GraphicsSystem {
public:
    Ac1GraphicsSystem() = default;

    std::string name() const override {
        return "AC1 Deko3D";
    }

protected:
    void CreateProvider(bool with_presentation) override;

    std::unique_ptr<rex::graphics::CommandProcessor>
    CreateCommandProcessor() override;
};

}
