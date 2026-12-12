// Liberty Series S: controller quick menu + performance overlay.
// Xbox has no keyboard: holding View + Menu opens the quick menu (platform/uwp/quick_menu).
// F4 still opens RexGlue's full settings list on PC; while that one is open the pad drives
// its ImGui navigation.
#pragma once

#include <filesystem>
#include <functional>

struct ImGuiContext;

namespace rex::ui {
class ImGuiDrawer;
class WindowedAppContext;
}  // namespace rex::ui

namespace lss {

struct GamepadOverlayHooks {
  std::function<rex::ui::ImGuiDrawer*()> drawer;
  // Full settings overlay (F4): open state, for ImGui gamepad navigation.
  std::function<bool()> settings_open;
  // Called on the UI thread whenever the quick menu opens or closes.
  std::function<void()> state_changed;
  // Same native.toml that boot loads (ReXApp::config_path_).
  std::filesystem::path config_path;
};

// Starts a background poller (XInput, ~60 Hz) and creates the perf HUD if enabled.
void StartGamepadOverlayToggle(rex::ui::WindowedAppContext& app_context, GamepadOverlayHooks hooks);
// Destroys the quick menu and HUD: call while the ImGui drawer is still alive.
void StopGamepadOverlayToggle();
// UI thread: open / close the quick menu (View + Menu, or F6 on PC).
void ToggleQuickMenu();
// Any thread: true while the quick menu owns the controller (the game must not see it).
bool QuickMenuOpen();

}  // namespace lss
