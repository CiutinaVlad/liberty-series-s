#include "perf_hud.h"

#include <algorithm>
#include <cstdio>

#include <imgui.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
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

#ifdef _WIN32
std::atomic<double> GpuFrameTimer::last_gpu_ms_{-1.0};

bool GpuFrameTimer::Init(ID3D12Device* device, ID3D12CommandQueue* queue) {
  UINT64 freq = 0;
  if (FAILED(queue->GetTimestampFrequency(&freq)) || !freq) return false;
  ticks_to_ms_ = 1000.0 / double(freq);

  D3D12_QUERY_HEAP_DESC qd = {};
  qd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
  qd.Count = kSlots * 2;
  if (FAILED(device->CreateQueryHeap(&qd, IID_PPV_ARGS(&heap_)))) return false;

  D3D12_HEAP_PROPERTIES hp = {};
  hp.Type = D3D12_HEAP_TYPE_READBACK;
  D3D12_RESOURCE_DESC rd = {};
  rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
  rd.Width = sizeof(uint64_t) * kSlots * 2;
  rd.Height = 1;
  rd.DepthOrArraySize = 1;
  rd.MipLevels = 1;
  rd.SampleDesc.Count = 1;
  rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  // Committed (not placed/reserved): plain memory the Xbox driver is happy with.
  if (FAILED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
                                             D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                             IID_PPV_ARGS(&readback_)))) {
    Shutdown();
    return false;
  }
  return true;
}

void GpuFrameTimer::Shutdown() {
  if (readback_) readback_->Release(), readback_ = nullptr;
  if (heap_) heap_->Release(), heap_ = nullptr;
}

void GpuFrameTimer::Begin(ID3D12GraphicsCommandList* cmd) {
  if (!heap_ || open_ || slot_pending_[current_]) return;  // ring full: skip a frame
  cmd->EndQuery(heap_, D3D12_QUERY_TYPE_TIMESTAMP, current_ * 2);
  open_ = true;
}

void GpuFrameTimer::End(ID3D12GraphicsCommandList* cmd, uint64_t fence_value) {
  if (!heap_ || !open_) return;
  cmd->EndQuery(heap_, D3D12_QUERY_TYPE_TIMESTAMP, current_ * 2 + 1);
  cmd->ResolveQueryData(heap_, D3D12_QUERY_TYPE_TIMESTAMP, current_ * 2, 2, readback_,
                        sizeof(uint64_t) * current_ * 2);
  slot_fence_[current_] = fence_value;
  slot_pending_[current_] = true;
  current_ = (current_ + 1) % kSlots;
  open_ = false;
}

void GpuFrameTimer::Poll(uint64_t completed_fence_value) {
  if (!readback_) return;
  for (uint32_t i = 0; i < kSlots; ++i) {
    if (!slot_pending_[i] || slot_fence_[i] > completed_fence_value) continue;
    D3D12_RANGE r = {sizeof(uint64_t) * i * 2, sizeof(uint64_t) * (i * 2 + 2)};
    void* p = nullptr;
    if (SUCCEEDED(readback_->Map(0, &r, &p))) {
      const uint64_t* t = static_cast<const uint64_t*>(p) + i * 2;
      if (t[1] > t[0]) last_gpu_ms_.store(double(t[1] - t[0]) * ticks_to_ms_);
      D3D12_RANGE none = {0, 0};
      readback_->Unmap(0, &none);
    }
    slot_pending_[i] = false;
  }
}
#endif  // _WIN32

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
  double gpu = GpuFrameTimer::LastGpuMs();
  if (gpu >= 0) accum_gpu_ms_ += gpu, ++accum_gpu_frames_;
#endif
  if (!last_sample_qpc_) last_sample_qpc_ = now;
  if (QpcToMs(now - last_sample_qpc_) >= 500.0 && accum_frames_) {
    shown_ms_ = accum_ms_ / accum_frames_;
    shown_fps_ = 1000.0 / shown_ms_;
    shown_worst_ms_ = worst_ms_;
    shown_gpu_ms_ = accum_gpu_frames_ ? accum_gpu_ms_ / accum_gpu_frames_ : -1;
    accum_ms_ = accum_gpu_ms_ = worst_ms_ = 0;
    accum_frames_ = accum_gpu_frames_ = 0;
    last_sample_qpc_ = now;
    SampleCpu();
  }
  if (mode <= 0) return;

  float scale = std::max(1.0f, io.DisplaySize.y / 720.0f);
  ImGui::SetNextWindowPos(ImVec2(16 * scale, 16 * scale), ImGuiCond_Always);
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
    if (shown_gpu_ms_ >= 0 && shown_ms_ > 0)
      ImGui::Text("  GPU %3.0f%%  (%.1f ms)", std::min(100.0, 100.0 * shown_gpu_ms_ / shown_ms_),
                  shown_gpu_ms_);
    else
      ImGui::TextDisabled("  GPU --");
    ImGui::PlotLines("##ft", frame_ms_.data(), kHistory, idx_, nullptr, 0.0f, 50.0f,
                     ImVec2(220 * scale, 40 * scale));
    ImGui::TextDisabled("graph 0-50 ms, 16.7 = 60 fps, 33.3 = 30 fps");
  }
  ImGui::End();
}

}  // namespace liberty::series_s
