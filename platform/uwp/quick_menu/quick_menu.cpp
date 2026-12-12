#include "quick_menu.h"

#include <algorithm>
#include <fstream>

#include <imgui.h>
#include <rex/cvar.h>

namespace liberty::series_s {

using rex::cvar::Lifecycle;

QuickMenu::QuickMenu(rex::ui::ImGuiDrawer* drawer, std::filesystem::path save_path)
    : ImGuiDialog(drawer), save_path_(std::move(save_path)) {
  // Curated list. Values are what gets written to the cvar.
  items_ = {
      {"Render resolution", "resolution_scale", {"1", "2"},
       {"720p (1x)", "1440p (2x)"},
       "Internal render size. 2x needs the scaled-resolve memory fix first."},
      {"Upscaler", "present_effect", {"bilinear", "cas", "fsr"},
       {"Off", "CAS sharpen", "FSR 1"}, "Upscale to the TV output."},
      {"Texture filtering", "anisotropic_override", {"-1", "0", "2", "3", "4", "5"},
       {"Game default", "Off", "2x", "4x", "8x", "16x"}, "Anisotropic filtering."},
      {"V-Sync", "vsync", {"true", "false"}, {"On", "Off"},
       "Off stalled the game in 0.2.37; leave on for now."},
      {"Anti-aliasing", "swap_post_effect", {"none", "fxaa", "fxaa_extreme"},
       {"Off", "FXAA", "FXAA extreme"}, "Cheap post AA."},
      {"Background shader compile", "async_shader_compilation", {"true", "false"},
       {"On", "Off"}, "On = fewer hitches, objects may pop in for a frame."},
      {"Occlusion queries", "occlusion_query_enable", {"true", "false"},
       {"On", "Off"}, "Off can save GPU time; may cause lens flare glitches."},
  };
  // Drop settings this build doesn't have.
  std::erase_if(items_, [](const Item& i) { return !rex::cvar::GetFlagInfo(i.cvar); });
}

bool QuickMenu::Pressed(bool now, bool& prev) {
  bool fired = now && !prev;
  prev = now;
  return fired;
}

int QuickMenu::CurrentIndex(const Item& item) const {
  std::string v = rex::cvar::GetFlagByName(item.cvar);
  for (size_t i = 0; i < item.values.size(); ++i)
    if (item.values[i] == v) return int(i);
  return -1;  // custom value from the toml
}

void QuickMenu::Step(const Item& item, int delta) {
  int n = int(item.values.size());
  int cur = CurrentIndex(item);
  int next = cur < 0 ? 0 : ((cur + delta) % n + n) % n;
  if (rex::cvar::SetFlagByName(item.cvar, item.values[next])) {
    const auto* info = rex::cvar::GetFlagInfo(item.cvar);
    if (info && info->lifecycle != Lifecycle::kHotReload) restart_needed_ = true;
    status_.clear();
  }
}

bool QuickMenu::Save() {
  std::error_code ec;
  std::filesystem::create_directories(save_path_.parent_path(), ec);
  std::ofstream f(save_path_, std::ios::trunc);
  if (!f) return false;
  f << rex::cvar::SerializeToTOML();
  return bool(f);
}

void QuickMenu::OnDraw(ImGuiIO& io) {
  if (items_.empty()) return;

  // Edge-triggered buttons; Up/Down/Left/Right auto-repeat when held.
  bool held_dir = pad_.up || pad_.down || pad_.left || pad_.right;
  bool repeat = held_dir && ++repeat_frames_ > 20 && (repeat_frames_ % 6 == 0);
  if (!held_dir) repeat_frames_ = 0;
  bool up = Pressed(pad_.up, prev_.up) || (pad_.up && repeat);
  bool down = Pressed(pad_.down, prev_.down) || (pad_.down && repeat);
  bool left = Pressed(pad_.left, prev_.left) || (pad_.left && repeat);
  bool right = Pressed(pad_.right, prev_.right) || (pad_.right && repeat);
  bool a = Pressed(pad_.a, prev_.a), b = Pressed(pad_.b, prev_.b);
  bool x = Pressed(pad_.x, prev_.x), y = Pressed(pad_.y, prev_.y);

  int n = int(items_.size());
  if (up) selected_ = (selected_ + n - 1) % n;
  if (down) selected_ = (selected_ + 1) % n;
  if (left) Step(items_[selected_], -1);
  if (right || a) Step(items_[selected_], +1);
  if (y) {
    rex::cvar::ResetToDefault(items_[selected_].cvar);
    restart_needed_ = true;
  }
  if (x) status_ = Save() ? "Saved to " + save_path_.string() : "SAVE FAILED: " + save_path_.string();
  if (b) {
    Close();
    return;
  }

  // Centered panel sized for a TV at 10 feet.
  ImVec2 size(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.7f);
  ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
                          ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(size, ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.88f);
  ImGui::Begin("Liberty quick menu", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
  ImGui::SetWindowFontScale(std::max(1.0f, io.DisplaySize.y / 720.0f) * 1.4f);

  ImGui::TextUnformatted("Quick settings");
  ImGui::Separator();
  for (int i = 0; i < n; ++i) {
    const Item& it = items_[i];
    int cur = CurrentIndex(it);
    const char* value = cur >= 0 ? it.names[cur] : "(custom)";
    bool sel = i == selected_;
    if (sel) {
      ImVec2 p = ImGui::GetCursorScreenPos();
      ImGui::GetWindowDrawList()->AddRectFilled(
          p, ImVec2(p.x + ImGui::GetContentRegionAvail().x, p.y + ImGui::GetTextLineHeightWithSpacing()),
          IM_COL32(60, 110, 200, 200), 4.0f);
    }
    ImGui::Text("%s %s", sel ? ">" : " ", it.label);
    ImGui::SameLine(size.x * 0.55f);
    ImGui::Text("< %s >", value);
  }
  ImGui::Separator();
  ImGui::TextWrapped("%s", items_[selected_].hint);
  if (restart_needed_)
    ImGui::TextColored(ImVec4(1, 0.8f, 0.2f, 1), "Some changes apply after save + restart.");
  if (!status_.empty()) ImGui::TextWrapped("%s", status_.c_str());
  ImGui::TextDisabled("D-pad: move/change   A: change   X: save   Y: default   B: close");
  ImGui::End();
}

}  // namespace liberty::series_s
