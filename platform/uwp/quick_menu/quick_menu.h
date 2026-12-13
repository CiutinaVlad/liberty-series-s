// Series S quick menu: controller-first settings overlay for the GTA IV recomp.
//
// Replaces the stock cvar list (keyboard/mouse oriented) on Xbox. One column,
// big text, D-pad driven, a short curated list of settings.
//
// Controls: Up/Down select, Left/Right change value, A toggles/cycles,
//           X saves, Y resets selected to default, B closes.
//
// The rex ImGui drawer does not feed gamepad input to ImGui, so the caller
// passes the pad state each frame (from the same hook that already opens the
// dev menu on View+Menu).
#pragma once
#include <chrono>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include <rex/ui/imgui_dialog.h>

namespace liberty::series_s {

struct QuickMenuPad {
  bool up = false, down = false, left = false, right = false;
  bool a = false, b = false, x = false, y = false;
};

class QuickMenu : public rex::ui::ImGuiDialog {
 public:
  // save_path must be writable on Xbox: LocalState or the USB drive, never
  // the package install folder (read-only, saves there are silently lost).
  // on_close runs when B is pressed; the owner must destroy the menu later (deferred),
  // never from inside the callback (it runs during Draw).
  QuickMenu(rex::ui::ImGuiDrawer* drawer, std::filesystem::path save_path,
            std::function<void()> on_close);

  // Call once per frame before Draw() with the current (held) pad state.
  void SetPad(const QuickMenuPad& pad) { pad_ = pad; }

 protected:
  void OnDraw(ImGuiIO& io) override;

 private:
  struct Item {
    const char* label;
    const char* cvar;  // hidden if this build has no such cvar
    std::vector<std::string> values;
    std::vector<const char*> names;  // display text for each value
    const char* hint;
  };

  bool Pressed(bool now, bool& prev);
  int CurrentIndex(const Item& item) const;
  void Step(const Item& item, int delta);
  bool Save();

  std::filesystem::path save_path_;
  std::function<void()> on_close_;
  bool close_sent_ = false;
  std::vector<Item> items_;
  int selected_ = 0;
  QuickMenuPad pad_, prev_;
  int repeat_frames_ = 0;
  std::chrono::steady_clock::time_point repeat_next_{};
  std::string status_;
  bool restart_needed_ = false;
};

}  // namespace liberty::series_s
