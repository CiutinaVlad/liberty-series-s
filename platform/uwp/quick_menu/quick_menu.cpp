#include <chrono>
#include "quick_menu.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <utility>

#include <imgui.h>
#include <rex/cvar.h>

namespace liberty::series_s {

using rex::cvar::Lifecycle;

namespace {
// Pseudo-cvars handled here, not in the registry.
constexpr const char* kDensityCvar = "@density";
constexpr const char* kWorldCvar = "@world";
constexpr const char* kDensityCvars[] = {"gta4_traffic_density_scale", "gta4_parked_car_density_scale",
                                         "gta4_ped_density_scale",
                                         "gta4_scenario_ped_density_scale"};
using Values = std::vector<std::pair<const char*, const char*>>;

// World detail levels (what the game simulates and draws).
const Values kWorld360 = {
    {"gta4_draw_distance_scale", "1.0"},      {"gta4_shadow_distance_scale", "1.0"},
    {"gta4_shadow_map_base_size", "256"},     {"gta4_reflection_resolution", "original"},
    {"gta4_force_highest_lod", "false"},      {"gta4_traffic_density_scale", "1.0"},
    {"gta4_parked_car_density_scale", "1.0"}, {"gta4_ped_density_scale", "1.0"},
    {"gta4_scenario_ped_density_scale", "1.0"}};
const Values kWorldBalanced = {
    {"gta4_draw_distance_scale", "1.5"},      {"gta4_shadow_distance_scale", "1.0"},
    {"gta4_shadow_map_base_size", "512"},     {"gta4_reflection_resolution", "original"},
    {"gta4_force_highest_lod", "false"},      {"gta4_traffic_density_scale", "1.0"},
    {"gta4_parked_car_density_scale", "1.0"}, {"gta4_ped_density_scale", "1.0"},
    {"gta4_scenario_ped_density_scale", "1.0"}};
const Values kWorldEnhanced = {
    {"gta4_draw_distance_scale", "3.0"},       {"gta4_shadow_distance_scale", "2.0"},
    {"gta4_shadow_map_base_size", "512"},      {"gta4_reflection_resolution", "1080p"},
    {"gta4_force_highest_lod", "false"},       {"gta4_traffic_density_scale", "1.25"},
    {"gta4_parked_car_density_scale", "1.25"}, {"gta4_ped_density_scale", "1.25"},
    {"gta4_scenario_ped_density_scale", "1.25"}};

bool SameNumber(const std::string& a, const std::string& b) {
  try {
    return std::stod(a) == std::stod(b);
  } catch (...) {
    return a == b;
  }
}
}  // namespace

QuickMenu::QuickMenu(rex::ui::ImGuiDrawer* drawer, std::filesystem::path save_path,
                     std::function<void()> on_close)
    : ImGuiDialog(drawer), save_path_(std::move(save_path)), on_close_(std::move(on_close)) {
  // Curated list. Values are what gets written to the cvar.
  items_ = {
      {"Performance overlay", "liberty_perf_hud", {"0", "1", "2"},
       {"Off", "FPS", "FPS + CPU/GPU"}, "Top-right corner. Also logged every 5 s (LSS_PERF)."},
      {"Render resolution", "resolution_scale", {"1", "2"},
       {"720p (1x)", "1440p (2x)"},
       "Image sharpness only, independent of World detail. Restart to apply. 2x is new in 0.2.39: try it."},
      {"Upscaler", "present_effect", {"bilinear", "cas", "fsr"},
       {"Off", "CAS sharpen", "FSR 1"}, "Upscale to the TV output."},
      {"World detail", kWorldCvar, {"360", "balanced", "enhanced"},
       {"Xbox 360 original", "Balanced", "Enhanced (PC)"},
       "How much of the city is simulated and drawn, independent of resolution. Restart to apply."},
      {"FPS cap", "gta4_frame_limit", {"30", "40", "60", "0"},
       {"30", "40", "60", "Unlocked"}, "30 or 40 is smoother than a 40-50 swing."},
      {"Draw distance", "gta4_draw_distance_scale", {"1.000000", "1.500000", "2.000000", "3.000000"},
       {"1x (360)", "1.5x", "2x", "3x"}, "Big GPU+CPU cost. Upstream default is 3x."},
      {"Shadow distance", "gta4_shadow_distance_scale", {"1.000000", "1.500000", "2.000000"},
       {"1x (360)", "1.5x", "2x"}, "Restart to apply."},
      {"Reflections", "gta4_reflection_resolution", {"original", "1080p", "full"},
       {"Original", "1080p", "Full"}, "Water/mirror/car reflections. Restart to apply."},
      {"Traffic + pedestrians", kDensityCvar, {"1.000000", "1.250000"},
       {"1x (360)", "1.25x"}, "CPU cost. Restart to apply."},
      {"Texture filtering", "anisotropic_override", {"-1", "0", "2", "3", "4", "5"},
       {"Game default", "Off", "2x", "4x", "8x", "16x"}, "Anisotropic filtering."},
      {"V-Sync", "vsync", {"true", "false"}, {"On", "Off"},
       "On: no tearing (waits for the TV refresh). Off: lower latency, may tear."},
      {"Anti-aliasing", "swap_post_effect", {"none", "fxaa", "fxaa_extreme"},
       {"Off", "FXAA", "FXAA extreme"}, "Cheap post AA."},
      {"Background shader compile", "async_shader_compilation", {"true", "false"},
       {"On", "Off"}, "On = fewer hitches, objects may pop in for a frame."},
      {"GPU step timing (debug)", "lss_gpu_pass_timing", {"false", "true"}, {"Off", "On"},
       "Logs which rendering steps cost the most. Small GPU cost. Save + restart to apply."},
      {"Stencil copy (test)", "lss_skip_stencil_transfer", {"false", "true"}, {"Exact", "Skip (faster)"},
       "Test: skips 8 extra draws per depth buffer switch. Watch FPS and look for broken shadows/lights."},
      {"GPU profiler (slow!)", "lss_gpu_profile", {"false", "true"}, {"Off", "On"},
       "Measures every draw separately. The game gets very slow while On. Turn On ~30 s, then Off."},
      {"Multithreaded GPU submit (test)", "lss_threaded_submit", {"false", "true"}, {"Off", "On"},
       "Test: builds the D3D12 command list on a second thread. Compare FPS in the same spot."},
      {"Copy path (test)", "direct_host_resolve", {"true", "false"}, {"Direct", "EDRAM dump"},
       "Test: how the game's ~30 copies per frame are done. Compare FPS/GPU % in the same spot."},
      {"Occlusion queries", "occlusion_query_enable", {"true", "false"},
       {"On", "Off"}, "Off can save GPU time; may cause lens flare glitches."},
  };
  // Drop settings this build doesn't have.
  std::erase_if(items_, [](const Item& i) {
    if (i.cvar == kWorldCvar) return !rex::cvar::GetFlagInfo("gta4_draw_distance_scale");
    if (i.cvar == kDensityCvar) return !rex::cvar::GetFlagInfo("gta4_ped_density_scale");
    return !rex::cvar::GetFlagInfo(i.cvar);
  });
}

bool QuickMenu::Pressed(bool now, bool& prev) {
  bool fired = now && !prev;
  prev = now;
  return fired;
}

namespace {
bool Matches(const Values& values) {
  for (auto& [name, value] : values)
    if (rex::cvar::GetFlagInfo(name) && !SameNumber(rex::cvar::GetFlagByName(name), value))
      return false;
  return true;
}
const Values* WorldLevel(size_t i) {
  static const Values* levels[] = {&kWorld360, &kWorldBalanced, &kWorldEnhanced};
  return i < std::size(levels) ? levels[i] : nullptr;
}
}  // namespace

int QuickMenu::CurrentIndex(const Item& item) const {
  if (item.cvar == kWorldCvar) {
    for (size_t i = 0; WorldLevel(i); ++i)
      if (Matches(*WorldLevel(i))) return int(i);
    return -1;
  }
  const char* cvar = item.cvar == kDensityCvar ? "gta4_ped_density_scale" : item.cvar;
  std::string v = rex::cvar::GetFlagByName(cvar);
  for (size_t i = 0; i < item.values.size(); ++i)
    if (SameNumber(item.values[i], v)) return int(i);
  return -1;  // custom value from the toml
}

void QuickMenu::Step(const Item& item, int delta) {
  int n = int(item.values.size());
  int cur = CurrentIndex(item);
  int next = cur < 0 ? 0 : ((cur + delta) % n + n) % n;
  auto set = [&](const char* name, const std::string& value) {
    if (!rex::cvar::GetFlagInfo(name) || !rex::cvar::SetFlagByName(name, value)) return;
    const auto* info = rex::cvar::GetFlagInfo(name);
    if (info->lifecycle != Lifecycle::kHotReload) restart_needed_ = true;
  };
  if (item.cvar == kWorldCvar) {
    for (auto& [name, value] : *WorldLevel(next)) set(name, value);
  } else if (item.cvar == kDensityCvar) {
    for (const char* name : kDensityCvars) set(name, item.values[next]);
  } else {
    set(item.cvar, item.values[next]);
  }
  status_.clear();
}

bool QuickMenu::Save() {
  std::error_code ec;
  std::filesystem::create_directories(save_path_.parent_path(), ec);
  std::ofstream f(save_path_, std::ios::trunc);
  if (!f) return false;
  // The marker stops the UWP boot code (corewindow_main.cpp) from replacing this file
  // with its defaults on the next start.
  f << "# lss-xbox2: saved from the Liberty quick menu (keys are RexGlue cvars).\n";
  f << rex::cvar::SerializeToTOML();
  return bool(f);
}

void QuickMenu::OnDraw(ImGuiIO& io) {
  if (items_.empty()) return;

  // Edge-triggered buttons; Up/Down/Left/Right auto-repeat when held.
  // Time-based repeat (0.2.64): 0.45 s delay, then every 0.15 s, whatever the frame rate.
  bool held_dir = pad_.up || pad_.down || pad_.left || pad_.right;
  const auto now_tp = std::chrono::steady_clock::now();
  bool repeat = false;
  if (!held_dir) {
    repeat_frames_ = 0;
  } else if (repeat_frames_ == 0) {
    repeat_frames_ = 1;
    repeat_next_ = now_tp + std::chrono::milliseconds(450);
  } else if (now_tp >= repeat_next_) {
    repeat = true;
    repeat_next_ = now_tp + std::chrono::milliseconds(150);
  }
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
  if (y && rex::cvar::GetFlagInfo(items_[selected_].cvar)) {
    rex::cvar::ResetToDefault(items_[selected_].cvar);
    restart_needed_ = true;
  }
  if (x) status_ = Save() ? "Saved to " + save_path_.string() : "SAVE FAILED: " + save_path_.string();
  if (b && !close_sent_) {
    close_sent_ = true;
    if (on_close_) on_close_();
  }

  // Centered panel sized for a TV at 10 feet.
  ImVec2 size(io.DisplaySize.x * 0.55f, io.DisplaySize.y * 0.85f);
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
    const char* value = cur >= 0 ? it.names[cur] : "Custom";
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
