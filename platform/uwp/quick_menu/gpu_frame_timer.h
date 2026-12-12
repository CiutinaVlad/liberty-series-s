// Series S GPU frame timer: D3D12 timestamp queries around each guest frame.
//
// Compiled into rexgpu-xenos.dll (the D3D12 command processor owns one):
//   Init(device, queue) once,
//   Begin(cmd) on the command list of the submission that opens a guest frame,
//   End(cmd, fence_value) on the command list of the submission that closes it,
//     where fence_value is what the processor Signals for that submission,
//   Poll(completed_fence_value) once per frame (cheap, never waits).
// The latest result is exported as LssGpuFrameMs() so the perf HUD in the exe can
// read it without linking against the DLL's internals.
#pragma once
#include <array>
#include <atomic>
#include <cstdint>

#include <d3d12.h>

extern "C" __declspec(dllexport) double LssGpuFrameMs();

namespace liberty::series_s {

class GpuFrameTimer {
 public:
  bool Init(ID3D12Device* device, ID3D12CommandQueue* queue);
  void Shutdown();
  void Begin(ID3D12GraphicsCommandList* cmd);
  void End(ID3D12GraphicsCommandList* cmd, uint64_t fence_value);
  void Poll(uint64_t completed_fence_value);

 private:
  static constexpr uint32_t kSlots = 4;
  ID3D12QueryHeap* heap_ = nullptr;
  ID3D12Resource* readback_ = nullptr;
  double ticks_to_ms_ = 0.0;
  std::array<uint64_t, kSlots> slot_fence_{};
  std::array<bool, kSlots> slot_pending_{};
  uint32_t current_ = 0;
  bool open_ = false;
};

}  // namespace liberty::series_s
