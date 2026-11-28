// Liberty Series S: open RexGlue's settings overlay with a controller and drive its
// ImGui navigation from the gamepad (Xbox has no keyboard; F4 still works on PC).
#pragma once

#include <functional>

struct ImGuiContext;

namespace rex::ui {
class WindowedAppContext;
}

namespace lss {

// Starts a background poller (XInput, ~60 Hz). Holding View + Menu for 0.6 s calls
// `toggle` on the UI thread. While `is_open()` is true, the D-pad / sticks / A / B
// are forwarded to `imgui` as ImGui gamepad keys (A = activate, B = back/close).
void StartGamepadOverlayToggle(rex::ui::WindowedAppContext& app_context,
                               std::function<ImGuiContext*()> imgui,
                               std::function<void()> toggle, std::function<bool()> is_open);
void StopGamepadOverlayToggle();

}  // namespace lss
