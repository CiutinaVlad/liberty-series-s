// Series S performance HUD: FPS, frame time graph, CPU %, GPU time / busy %.
//
// Mode comes from cvar `liberty_perf_hud` (0 off, 1 FPS only, 2 full), which
// the quick menu exposes as "Performance overlay". Hot reload, no restart.
//
// CPU % = process CPU time / (wall time * logical cores), sampled every
// 0.5 s with GetProcessTimes (allowed in UWP).
// GPU = D3D12 timestamp queries around each guest frame on the command
// processor's queue (see GpuFrameTimer). GPU busy % = GPU ms / frame ms.
#pragma once
#include <array>
#include <atomic>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/ui/imgui_dialog.h>

#ifdef _WIN32
#include <d3d12.h>
#endif

REXCVAR_DECLARE(int32_t, liberty_perf_hud);

namespace liberty::series_s {

#ifdef _WIN32
// Timestamps around a guest frame. Owned by the D3D12 command processor:
//   Init(device, queue) once,
//   Begin(cmd) when it opens the first command list of a guest frame,
//   End(cmd, fence_value) right before the frame's final ExecuteCommandLists,
//     where fence_value is what the processor will Signal for that submission,
//   Poll(completed_fence_value) once per frame (cheap, never waits).
class GpuFrameTimer {
 public:
  bool Init(ID3D12Device* device, ID3D12CommandQueue* queue);
  void Shutdown();
  void Begin(ID3D12GraphicsCommandList* cmd);
  void End(ID3D12GraphicsCommandList* cmd, uint64_t fence_value);
  void Poll(uint64_t completed_fence_value);

  // Latest finished frame's GPU time, or <0 if none yet.
  static double LastGpuMs() { return last_gpu_ms_.load(std::memory_order_relaxed); }

 private:
  static constexpr uint32_t kSlots = 4;
  ID3D12QueryHeap* heap_ = nullptr;
  ID3D12Resource* readback_ = nullptr;
  double ticks_to_ms_ = 0.0;
  std::array<uint64_t, kSlots> slot_fence_{};
  std::array<bool, kSlots> slot_pending_{};
  uint32_t current_ = 0;
  bool open_ = false;
  static std::atomic<double> last_gpu_ms_;
};
#endif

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
};

}  // namespace liberty::series_s
