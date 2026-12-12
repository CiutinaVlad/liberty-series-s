#include "perf_hud.h"

#include <algorithm>
#include <cstdio>

#include <imgui.h>
#include <rex/cvar.h>
#include <rex/logging.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

REXCVAR_DEFINE_INT32(liberty_perf_hud, 0, "Liberty/Debug",
                     "Performance overlay: 0 off, 1 FPS only, 2 FPS + CPU/GPU + graph")
    .range(0, 2)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace liberty::series_s {

namespace {
uint64_t Qpc() {
#ifdef _WIN32
  LARGE_INTEGER v;
  QueryPerformanceCounter(&v);
  return uint64_t(v.QuadPart);
#else
  return 0;
#endif
}
double QpcToMs(uint64_t d) {
#ifdef _WIN32
  static const double freq = [] {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return double(f.QuadPart);
  }();
  return double(d) * 1000.0 / freq;
#else
  (void)d;
  return 0;
#endif
}
ImVec4 FpsColor(double fps) {
  if (fps >= 55) return ImVec4(0.4f, 1.0f, 0.4f, 1);
  if (fps >= 29) return ImVec4(1.0f, 0.85f, 0.3f, 1);
  return ImVec4(1.0f, 0.4f, 0.4f, 1);
}
}  // namespace


PerfHud::PerfHud(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

void PerfHud::SampleCpu() {
#ifdef _WIN32
  FILETIME create, exit, kernel, user, now;
  if (!GetProcessTimes(GetCurrentProcess(), &create, &exit, &kernel, &user)) return;
  GetSystemTimeAsFileTime(&now);
  auto u64 = [](FILETIME f) { return (uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
  uint64_t cpu = u64(kernel) + u64(user), wall = u64(now);
  if (last_cpu_wall_ && wall > last_cpu_wall_) {
    SYSTEM_INFO si;
    GetNativeSystemInfo(&si);
    double cores = std::max<DWORD>(1, si.dwNumberOfProcessors);
    shown_cpu_pct_ =
        std::clamp(100.0 * double(cpu - last_cpu_time_) / (double(wall - last_cpu_wall_) * cores),
                   0.0, 100.0);
  }
  last_cpu_wall_ = wall;
  last_cpu_time_ = cpu;
#endif
}

void PerfHud::OnDraw(ImGuiIO& io) {
  int mode = REXCVAR_GET(liberty_perf_hud);

  // Measure host frame time every frame, even when hidden, so it's warm.
  uint64_t now = Qpc();
  double ms = last_frame_qpc_ ? QpcToMs(now - last_frame_qpc_) : 0.0;
  last_frame_qpc_ = now;
  if (ms > 0 && ms < 1000) {
    frame_ms_[idx_] = float(ms);
    idx_ = (idx_ + 1) % kHistory;
    accum_ms_ += ms;
    worst_ms_ = std::max(worst_ms_, ms);
    ++accum_frames_;
  }
#ifdef _WIN32
  // Exported by rexgpu-xenos.dll when it was built with the GPU frame timer.
  static auto gpu_ms = [] {
    HMODULE gpu_dll = GetModuleHandleW(L"rexgpu-xenos.dll");
    return gpu_dll ? reinterpret_cast<double (*)()>(GetProcAddress(gpu_dll, "LssGpuFrameMs"))
                   : nullptr;
  }();
  double gpu = gpu_ms ? gpu_ms() : -1.0;
  if (gpu >= 0) accum_gpu_ms_ += gpu, ++accum_gpu_frames_;
#endif
  if (!last_sample_qpc_) last_sample_qpc_ = now;
  if (QpcToMs(now - last_sample_qpc_) >= 500.0 && accum_frames_) {
    shown_ms_ = accum_ms_ / accum_frames_;
    shown_fps_ = 1000.0 / shown_ms_;
#ifdef _WIN32
    // Real game frames (guest presents) from the presenter; the host loop above runs
    // at the display refresh and repeats frames when the game is slower.
    static auto guest_frames = [] {
      using Fn = uint64_t (*)();
      Fn fn = reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(nullptr), "LssGuestFrameCount"));
      if (!fn) {
        if (HMODULE m = GetModuleHandleW(L"rexruntime.dll")) {
          fn = reinterpret_cast<Fn>(GetProcAddress(m, "LssGuestFrameCount"));
        }
      }
      return fn;
    }();
    if (guest_frames) {
      const uint64_t count = guest_frames();
      const double elapsed_ms = QpcToMs(now - last_sample_qpc_);
      if (last_guest_frames_ && count >= last_guest_frames_ && elapsed_ms > 0) {
        shown_fps_ = double(count - last_guest_frames_) * 1000.0 / elapsed_ms;
        shown_ms_ = shown_fps_ > 0 ? 1000.0 / shown_fps_ : 0;
      }
      last_guest_frames_ = count;
    }
#endif
    shown_worst_ms_ = worst_ms_;
    shown_gpu_ms_ = accum_gpu_frames_ ? accum_gpu_ms_ / accum_gpu_frames_ : -1;
    accum_ms_ = accum_gpu_ms_ = worst_ms_ = 0;
    accum_frames_ = accum_gpu_frames_ = 0;
    last_sample_qpc_ = now;
    SampleCpu();
    // Every ~5 s: numbers + world settings in the log, to compare presets on the console.
    if (++log_counter_ % 10 == 0) {
      REXLOG_INFO("LSS_PERF fps={:.1f} gpu_ms={:.1f} cpu={:.0f}% draw_dist={} shadow_dist={} "
                  "density={} reflections={} res_scale={}",
                  shown_fps_, shown_gpu_ms_, shown_cpu_pct_,
                  rex::cvar::GetFlagByName("gta4_draw_distance_scale"),
                  rex::cvar::GetFlagByName("gta4_shadow_distance_scale"),
                  rex::cvar::GetFlagByName("gta4_ped_density_scale"),
                  rex::cvar::GetFlagByName("gta4_reflection_resolution"),
                  rex::cvar::GetFlagByName("resolution_scale"));
    }
  }
  if (mode <= 0) return;

  float scale = std::max(1.0f, io.DisplaySize.y / 720.0f);
  // Top-right: GTA IV's help text sits top-left.
  ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 16 * scale, 16 * scale), ImGuiCond_Always,
                          ImVec2(1.0f, 0.0f));
  ImGui::SetNextWindowBgAlpha(0.55f);
  ImGui::Begin("##liberty_perf_hud", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                   ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing);
  ImGui::SetWindowFontScale(scale * 1.2f);
  ImGui::TextColored(FpsColor(shown_fps_), "%.0f FPS", shown_fps_);
  ImGui::SameLine();
  ImGui::TextDisabled("%.1f ms (worst %.0f)", shown_ms_, shown_worst_ms_);
  if (mode >= 2) {
    if (shown_cpu_pct_ >= 0)
      ImGui::Text("CPU %3.0f%%", shown_cpu_pct_);
    else
      ImGui::TextDisabled("CPU --");
    ImGui::SameLine();
    // GPU busy = GPU time per game frame / game frame time (both from real game frames).
    if (shown_gpu_ms_ >= 0 && shown_ms_ > 0)
      ImGui::Text("  GPU %3.0f%%", std::min(100.0, 100.0 * shown_gpu_ms_ / shown_ms_));
    else
      ImGui::TextDisabled("  GPU --");
    ImGui::PlotLines("##ft", frame_ms_.data(), kHistory, idx_, nullptr, 0.0f, 50.0f,
                     ImVec2(220 * scale, 40 * scale));
  }
  ImGui::End();
}

}  // namespace liberty::series_s
