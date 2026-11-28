// Liberty Series S: controller shortcut + ImGui gamepad navigation for the settings
// overlay. See lss_gamepad_overlay.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <xinput.h>

#include <atomic>
#include <chrono>
#include <thread>

#include <imgui.h>
#include <rex/ui/windowed_app_context.h>

#include "lss_gamepad_overlay.h"

namespace lss {
namespace {

struct Poller {
  std::atomic<bool> stop{false};
  std::thread thread;
};
Poller* g_poller = nullptr;

struct PadState {
  WORD buttons = 0;
  SHORT lx = 0, ly = 0;
};

bool ReadPad(PadState& out) {
  for (DWORD user = 0; user < XUSER_MAX_COUNT; ++user) {
    XINPUT_STATE state{};
    if (XInputGetState(user, &state) == ERROR_SUCCESS) {
      out.buttons = state.Gamepad.wButtons;
      out.lx = state.Gamepad.sThumbLX;
      out.ly = state.Gamepad.sThumbLY;
      return true;
    }
  }
  return false;
}

void Feed(ImGuiContext* context, const PadState& pad, const PadState& prev) {
  if (!context) return;
  ImGuiContext* saved = ImGui::GetCurrentContext();
  ImGui::SetCurrentContext(context);
  ImGuiIO& io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
  io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
  struct Map {
    WORD mask;
    ImGuiKey key;
  };
  static const Map kMap[] = {
      {XINPUT_GAMEPAD_DPAD_UP, ImGuiKey_GamepadDpadUp},
      {XINPUT_GAMEPAD_DPAD_DOWN, ImGuiKey_GamepadDpadDown},
      {XINPUT_GAMEPAD_DPAD_LEFT, ImGuiKey_GamepadDpadLeft},
      {XINPUT_GAMEPAD_DPAD_RIGHT, ImGuiKey_GamepadDpadRight},
      {XINPUT_GAMEPAD_A, ImGuiKey_GamepadFaceDown},
      {XINPUT_GAMEPAD_B, ImGuiKey_GamepadFaceRight},
      {XINPUT_GAMEPAD_X, ImGuiKey_GamepadFaceLeft},
      {XINPUT_GAMEPAD_Y, ImGuiKey_GamepadFaceUp},
      {XINPUT_GAMEPAD_LEFT_SHOULDER, ImGuiKey_GamepadL1},
      {XINPUT_GAMEPAD_RIGHT_SHOULDER, ImGuiKey_GamepadR1},
  };
  for (const auto& m : kMap) {
    const bool down = (pad.buttons & m.mask) != 0;
    if (down != ((prev.buttons & m.mask) != 0)) io.AddKeyEvent(m.key, down);
  }
  auto axis = [&](ImGuiKey neg, ImGuiKey pos, SHORT v) {
    const float f = float(v) / 32767.0f;
    io.AddKeyAnalogEvent(neg, f < -0.35f, f < -0.35f ? -f : 0.0f);
    io.AddKeyAnalogEvent(pos, f > 0.35f, f > 0.35f ? f : 0.0f);
  };
  axis(ImGuiKey_GamepadLStickLeft, ImGuiKey_GamepadLStickRight, pad.lx);
  axis(ImGuiKey_GamepadLStickDown, ImGuiKey_GamepadLStickUp, pad.ly);
  ImGui::SetCurrentContext(saved);
}

}  // namespace

void StartGamepadOverlayToggle(rex::ui::WindowedAppContext& app_context,
                               std::function<ImGuiContext*()> imgui, std::function<void()> toggle,
                               std::function<bool()> is_open) {
  if (g_poller) return;
  g_poller = new Poller;
  Poller* poller = g_poller;
  poller->thread = std::thread([poller, &app_context, imgui, toggle, is_open] {
    using clock = std::chrono::steady_clock;
    PadState prev{};
    clock::time_point combo_start{};
    bool combo_fired = false;
    while (!poller->stop.load()) {
      PadState pad{};
      const bool connected = ReadPad(pad);
      const bool combo = connected && (pad.buttons & XINPUT_GAMEPAD_BACK) &&
                         (pad.buttons & XINPUT_GAMEPAD_START);
      if (combo) {
        if (combo_start == clock::time_point{}) combo_start = clock::now();
        if (!combo_fired && clock::now() - combo_start > std::chrono::milliseconds(600)) {
          combo_fired = true;
          app_context.CallInUIThread(toggle);
        }
      } else {
        combo_start = {};
        combo_fired = false;
      }
      if (connected && (pad.buttons != prev.buttons || pad.lx != prev.lx || pad.ly != prev.ly)) {
        const PadState now = pad, before = prev;
        app_context.CallInUIThread([imgui, is_open, toggle, now, before] {
          if (!is_open()) return;
          // B closes the overlay when nothing inside it is active.
          Feed(imgui(), now, before);
        });
      }
      prev = pad;
      std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
  });
}

void StopGamepadOverlayToggle() {
  if (!g_poller) return;
  g_poller->stop = true;
  if (g_poller->thread.joinable()) g_poller->thread.join();
  delete g_poller;
  g_poller = nullptr;
}

}  // namespace lss
