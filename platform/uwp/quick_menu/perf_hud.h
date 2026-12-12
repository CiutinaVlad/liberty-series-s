// Series S performance HUD: game FPS, host frame time graph, CPU %, GPU time / busy %.
//
// Mode comes from cvar `liberty_perf_hud` (0 off, 1 FPS only, 2 full), which
// the quick menu exposes as "Performance overlay". Hot reload, no restart.
//
// CPU % = process CPU time / (wall time * logical cores), sampled every
// 0.5 s with GetProcessTimes (allowed in UWP).
// GPU = D3D12 timestamp queries around each guest frame on the command
// processor's queue (gpu_frame_timer.h, inside rexgpu-xenos.dll). GPU busy % = GPU ms / frame ms.
#pragma once
#include <array>
#include <atomic>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/ui/imgui_dialog.h>


REXCVAR_DECLARE(int32_t, liberty_perf_hud);

namespace liberty::series_s {


// Draws the HUD. Create once and Draw() every host frame; it hides itself
// when liberty_perf_hud == 0.
class PerfHud : public rex::ui::ImGuiDialog {
 public:
  explicit PerfHud(rex::ui::ImGuiDrawer* drawer);

 protected:
  void OnDraw(ImGuiIO& io) override;

 private:
  void SampleCpu();

  static constexpr int kHistory = 120;
  std::array<float, kHistory> frame_ms_{};
  int idx_ = 0;
  uint64_t last_frame_qpc_ = 0;
  // Smoothed display values (updated every 0.5 s so the numbers are readable).
  double accum_ms_ = 0, accum_gpu_ms_ = 0, worst_ms_ = 0, shown_worst_ms_ = 0;
  int accum_frames_ = 0, accum_gpu_frames_ = 0;
  double shown_fps_ = 0, shown_ms_ = 0, shown_gpu_ms_ = -1, shown_cpu_pct_ = -1;
  uint64_t last_cpu_wall_ = 0, last_cpu_time_ = 0;
  uint64_t last_sample_qpc_ = 0;
  uint64_t last_guest_frames_ = 0;
  uint32_t log_counter_ = 0;
};

}  // namespace liberty::series_s
