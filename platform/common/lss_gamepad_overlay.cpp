// Liberty Series S: controller quick menu, perf HUD and ImGui gamepad navigation.
// See lss_gamepad_overlay.h.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <xinput.h>

#include <atomic>
#include <cstring>
#include <chrono>
#include <memory>
#include <thread>

#include <imgui.h>
#include <rex/cvar.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/windowed_app_context.h>

#include "lss_gamepad_overlay.h"
#include "quick_menu/perf_hud.h"
#include "quick_menu/quick_menu.h"

namespace lss {
namespace {

using liberty::series_s::PerfHud;
using liberty::series_s::QuickMenu;
using liberty::series_s::QuickMenuPad;

struct State {
  rex::ui::WindowedAppContext* app_context = nullptr;
  GamepadOverlayHooks hooks;
  std::atomic<bool> stop{false};
  std::atomic<bool> menu_open{false};
  std::thread thread;
  // UI thread only.
  std::unique_ptr<QuickMenu> menu;
  std::unique_ptr<PerfHud> hud;
};
State* g_state = nullptr;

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

#if !defined(LSS_UWP)
// PC testing without a controller: arrows, Enter (A), Backspace (B), S (X, save),
// R (Y, default). Only read while the quick menu is open.
void MergeKeyboard(PadState& pad) {
  auto down = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
  if (down(VK_UP)) pad.buttons |= XINPUT_GAMEPAD_DPAD_UP;
  if (down(VK_DOWN)) pad.buttons |= XINPUT_GAMEPAD_DPAD_DOWN;
  if (down(VK_LEFT)) pad.buttons |= XINPUT_GAMEPAD_DPAD_LEFT;
  if (down(VK_RIGHT)) pad.buttons |= XINPUT_GAMEPAD_DPAD_RIGHT;
  if (down(VK_RETURN)) pad.buttons |= XINPUT_GAMEPAD_A;
  if (down(VK_BACK)) pad.buttons |= XINPUT_GAMEPAD_B;
  if (down('S')) pad.buttons |= XINPUT_GAMEPAD_X;
  if (down('R')) pad.buttons |= XINPUT_GAMEPAD_Y;
}
#endif

QuickMenuPad ToMenuPad(const PadState& pad) {
  QuickMenuPad m;
  const float lx = float(pad.lx) / 32767.0f, ly = float(pad.ly) / 32767.0f;
  m.up = (pad.buttons & XINPUT_GAMEPAD_DPAD_UP) || ly > 0.5f;
  m.down = (pad.buttons & XINPUT_GAMEPAD_DPAD_DOWN) || ly < -0.5f;
  m.left = (pad.buttons & XINPUT_GAMEPAD_DPAD_LEFT) || lx < -0.5f;
  m.right = (pad.buttons & XINPUT_GAMEPAD_DPAD_RIGHT) || lx > 0.5f;
  m.a = pad.buttons & XINPUT_GAMEPAD_A;
  m.b = pad.buttons & XINPUT_GAMEPAD_B;
  m.x = pad.buttons & XINPUT_GAMEPAD_X;
  m.y = pad.buttons & XINPUT_GAMEPAD_Y;
  return m;
}

// UI thread: the HUD exists only while enabled, so a hidden HUD costs nothing.
void SyncHud(State& s) {
  const bool want = REXCVAR_GET(liberty_perf_hud) != 0;
  if (want && !s.hud) {
    if (auto* drawer = s.hooks.drawer ? s.hooks.drawer() : nullptr) {
      s.hud = std::make_unique<PerfHud>(drawer);
    }
  } else if (!want && s.hud) {
    s.hud.reset();
  }
}

void CloseMenu(State& s) {
  if (!s.menu) return;
  s.menu.reset();
  s.menu_open.store(false, std::memory_order_release);
  SyncHud(s);
  if (s.hooks.state_changed) s.hooks.state_changed();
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

void ToggleQuickMenu() {
  State* s = g_state;
  if (!s) return;
  if (s->menu) {
    CloseMenu(*s);
    return;
  }
  auto* drawer = s->hooks.drawer ? s->hooks.drawer() : nullptr;
  if (!drawer) return;
  s->menu = std::make_unique<QuickMenu>(drawer, s->hooks.config_path, [s] {
    // Runs inside the menu's Draw: destroy it afterwards.
    s->app_context->CallInUIThreadDeferred([s] {
      if (g_state == s) CloseMenu(*s);
    });
  });
  s->menu_open.store(true, std::memory_order_release);
  if (s->hooks.state_changed) s->hooks.state_changed();
}

bool QuickMenuOpen() {
  State* s = g_state;
  return s && s->menu_open.load(std::memory_order_acquire);
}

void StartGamepadOverlayToggle(rex::ui::WindowedAppContext& app_context, GamepadOverlayHooks hooks) {
  if (g_state) return;
  g_state = new State;
  State* s = g_state;
  s->app_context = &app_context;
  s->hooks = std::move(hooks);
  SyncHud(*s);
  s->thread = std::thread([s] {
    using clock = std::chrono::steady_clock;
    PadState prev{};
    clock::time_point combo_start{};
    bool combo_fired = false;
    while (!s->stop.load()) {
      PadState pad{};
      const bool connected = ReadPad(pad);
#if !defined(LSS_UWP)
      if (s->menu_open.load(std::memory_order_acquire)) MergeKeyboard(pad);
#endif
      const bool combo = connected && (pad.buttons & XINPUT_GAMEPAD_BACK) &&
                         (pad.buttons & XINPUT_GAMEPAD_START);
      if (combo) {
        if (combo_start == clock::time_point{}) combo_start = clock::now();
        if (!combo_fired && clock::now() - combo_start > std::chrono::milliseconds(600)) {
          combo_fired = true;
          s->app_context->CallInUIThread([] { ToggleQuickMenu(); });
        }
      } else {
        combo_start = {};
        combo_fired = false;
      }
      static QuickMenuPad last_menu_pad{};
      static bool last_menu_pad_valid = false;
      if (!s->menu_open.load(std::memory_order_acquire)) last_menu_pad_valid = false;
      const QuickMenuPad menu_pad_now = combo ? QuickMenuPad{} : ToMenuPad(pad);
      const bool menu_pad_changed =
          !last_menu_pad_valid || std::memcmp(&menu_pad_now, &last_menu_pad, sizeof(menu_pad_now)) != 0;
      if (s->menu_open.load(std::memory_order_acquire) && menu_pad_changed) {
        // Only on change (0.2.64): posting every 16 ms queued up behind slow frames and
        // replayed late ("D-pad goes haywire"). Held directions repeat in the menu itself.
        last_menu_pad = menu_pad_now;
        last_menu_pad_valid = true;
        const QuickMenuPad menu_pad = menu_pad_now;
        s->app_context->CallInUIThread([s, menu_pad] {
          if (g_state != s || !s->menu) return;
          s->menu->SetPad(menu_pad);
          SyncHud(*s);  // "Performance overlay" changes apply live
        });
      } else if (!s->menu_open.load(std::memory_order_acquire) && connected &&
                 (pad.buttons != prev.buttons || pad.lx != prev.lx || pad.ly != prev.ly)) {
        const PadState now = pad, before = prev;
        s->app_context->CallInUIThread([s, now, before] {
          if (g_state != s || !s->hooks.settings_open || !s->hooks.settings_open()) return;
          if (auto* drawer = s->hooks.drawer ? s->hooks.drawer() : nullptr) {
            Feed(drawer->imgui_context(), now, before);
          }
        });
      }
      prev = pad;
      std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
  });
}

void StopGamepadOverlayToggle() {
  State* s = g_state;
  if (!s) return;
  s->stop = true;
  if (s->thread.joinable()) s->thread.join();
  s->menu.reset();
  s->hud.reset();
  g_state = nullptr;
  delete s;
}

}  // namespace lss
