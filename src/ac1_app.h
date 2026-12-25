// ac1 - ReXGlue Recompiled Project
//
// Customize your app by overriding virtual hooks from rex::ReXApp.

#pragma once

#include <rex/rex_app.h>

#ifdef __SWITCH__
#include "gpu/ac1_graphics_system.h"
#endif

class Ac1App : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(
      rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<Ac1App>(new Ac1App(ctx, "ac1",
        PPCImageConfig));
  }

  // Override virtual hooks for customization:
  // void OnPostInitLogging() override {}
  void OnPreSetup(rex::RuntimeConfig& config) override {
#ifdef __SWITCH__
    config.graphics =
        std::make_unique<ac1::gpu::Ac1GraphicsSystem>();
#endif
  }
  // void OnLoadXexImage(std::string& xex_image) override {}
  // void OnPostLoadXexImage() override {}
  // void OnPostSetup() override {}
  // void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override {}
  // std::unique_ptr<rex::ui::ImGuiDialog> CreateAchievementsOverlay() override;
  // std::unique_ptr<rex::ui::AchievementNotificationDialog>
  // CreateAchievementNotificationDialog() override;
  // void OnShutdown() override {}
  void OnConfigurePaths(rex::PathConfig& paths) override {
#ifdef __SWITCH__
    paths.game_data_root = "/switch/ac1/assets";
    paths.user_data_root = "/switch/ac1/user";
    paths.cache_root = "/switch/ac1/cache";
    paths.config_path = "/switch/ac1/ac1.toml";
#endif
  }
};
