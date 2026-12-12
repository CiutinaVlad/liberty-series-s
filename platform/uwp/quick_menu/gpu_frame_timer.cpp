#include "gpu_frame_timer.h"

namespace liberty::series_s {
namespace {
std::atomic<double> g_last_gpu_ms{-1.0};
}  // namespace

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
      if (t[1] > t[0]) g_last_gpu_ms.store(double(t[1] - t[0]) * ticks_to_ms_);
      D3D12_RANGE none = {0, 0};
      readback_->Unmap(0, &none);
    }
    slot_pending_[i] = false;
  }
}
}  // namespace liberty::series_s

extern "C" double LssGpuFrameMs() {
  return liberty::series_s::g_last_gpu_ms.load(std::memory_order_relaxed);
}
