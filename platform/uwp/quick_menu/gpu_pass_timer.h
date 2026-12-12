// Series S per-pass GPU timing (diagnostics): a D3D12 timestamp at every render-target
// switch and resolve inside a guest frame, attributed to the pass that ended there.
// Every ~300 frames the passes taking the most GPU time are logged (LSS_PASS lines).
//
// Header-only, used by the D3D12 command processor (patch 0024); the list type is a
// template parameter so this file needs no rex headers.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

#include <d3d12.h>

namespace liberty::series_s {

class GpuPassTimer {
 public:
  static constexpr uint32_t kMaxMarks = 8192;  // per frame
  static constexpr uint32_t kSlots = 3;

  bool Init(ID3D12Device* device, ID3D12CommandQueue* queue) {
    UINT64 freq = 0;
    if (FAILED(queue->GetTimestampFrequency(&freq)) || !freq) return false;
    ticks_to_ms_ = 1000.0 / double(freq);
    D3D12_QUERY_HEAP_DESC qd = {};
    qd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    qd.Count = kMaxMarks * kSlots;
    if (FAILED(device->CreateQueryHeap(&qd, IID_PPV_ARGS(&heap_)))) return false;
    D3D12_HEAP_PROPERTIES hp = {};
    hp.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC rd = {};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    rd.Width = sizeof(uint64_t) * kMaxMarks * kSlots;
    rd.Height = rd.DepthOrArraySize = rd.MipLevels = 1;
    rd.SampleDesc.Count = 1;
    rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd,
                                               D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                               IID_PPV_ARGS(&readback_)))) {
      Shutdown();
      return false;
    }
    return true;
  }
  void Shutdown() {
    if (readback_) readback_->Release(), readback_ = nullptr;
    if (heap_) heap_->Release(), heap_ = nullptr;
  }

  // At the start of a guest frame (before any draw of it). isolate: drain the GPU
  // before every timestamp so each interval is timed alone (profiler mode: slow,
  // but the time lands on the step that did the work, not on whoever waits).
  void BeginFrame(bool isolate = false) {
    open_ = heap_ && !slots_[current_].pending;  // ring full: skip this frame
    if (open_) slots_[current_].labels.clear();
    last_label_ = ~uint64_t(0);
    last_shader_ = ~uint64_t(0);
    isolate_ = isolate;
  }
  // Pass boundary: everything since the previous mark is attributed to `label`'s
  // predecessor; consecutive marks with the same label are merged.
  template <typename List>
  void Mark(List& list, uint64_t label, uint64_t shader = 0) {
    if (!open_) return;
    Slot& slot = slots_[current_];
    if (label == last_label_ && shader == last_shader_) return;
    // Keep the last slot for the end-of-frame mark.
    if (slot.labels.size() + (label == kEndLabel ? 1 : 2) > kMaxMarks) return;
    if (isolate_) {
      D3D12_RESOURCE_BARRIER barriers[2] = {};
      barriers[0].Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
      barriers[0].UAV.pResource = nullptr;
      barriers[1].Type = D3D12_RESOURCE_BARRIER_TYPE_ALIASING;
      barriers[1].Aliasing.pResourceBefore = nullptr;
      barriers[1].Aliasing.pResourceAfter = nullptr;
      list.D3DResourceBarrier(2, barriers);
    }
    list.D3DEndQuery(heap_, D3D12_QUERY_TYPE_TIMESTAMP,
                     UINT(current_ * kMaxMarks + slot.labels.size()));
    slot.labels.push_back({label, shader, 0});
    last_label_ = label;
    last_shader_ = shader;
  }
  bool IsNewLabel(uint64_t label) const { return open_ && label != last_label_; }
  void CountDraw() {
    if (open_ && !slots_[current_].labels.empty()) ++slots_[current_].labels.back().draws;
  }
  bool isolating() const { return isolate_; }
  // At the end of a guest frame, in its last submission; fence_value is what the
  // processor Signals for that submission.
  template <typename List>
  void EndFrame(List& list, uint64_t fence_value) {
    if (!open_) return;
    Slot& slot = slots_[current_];
    Mark(list, kEndLabel);
    const UINT count = UINT(slot.labels.size());
    if (count >= 2) {
      list.D3DResolveQueryData(heap_, D3D12_QUERY_TYPE_TIMESTAMP, current_ * kMaxMarks, count,
                               readback_, sizeof(uint64_t) * current_ * kMaxMarks);
      slot.fence = fence_value;
      slot.pending = true;
      current_ = (current_ + 1) % kSlots;
    }
    open_ = false;
  }
  // Once per frame. Returns a report line block every kReportFrames frames, else "".
  std::string Poll(uint64_t completed_fence_value) {
    for (uint32_t i = 0; i < kSlots; ++i) {
      Slot& slot = slots_[i];
      if (!slot.pending || slot.fence > completed_fence_value) continue;
      const size_t n = slot.labels.size();
      D3D12_RANGE r = {sizeof(uint64_t) * i * kMaxMarks, sizeof(uint64_t) * (i * kMaxMarks + n)};
      void* p = nullptr;
      if (SUCCEEDED(readback_->Map(0, &r, &p))) {
        const uint64_t* t = static_cast<const uint64_t*>(p) + i * kMaxMarks;
        for (size_t k = 0; k + 1 < n; ++k) {
          if (t[k + 1] < t[k]) continue;
          const double ms = double(t[k + 1] - t[k]) * ticks_to_ms_;
          Total& total = totals_[slot.labels[k].label];
          total.ms += ms;
          total.draws += slot.labels[k].draws;
          ++total.count;
          if (slot.labels[k].shader) {
            Total& st = shader_totals_[slot.labels[k].shader];
            st.ms += ms;
            st.draws += slot.labels[k].draws;
            st.pass = slot.labels[k].label;
          }
        }
        if (n >= 2 && t[n - 1] > t[0]) frame_ms_ += double(t[n - 1] - t[0]) * ticks_to_ms_;
        D3D12_RANGE none = {0, 0};
        readback_->Unmap(0, &none);
        ++frames_;
      }
      slot.pending = false;
    }
    if (frames_ < kReportFrames) return {};
    std::vector<std::pair<uint64_t, Total>> sorted(totals_.begin(), totals_.end());
    std::sort(sorted.begin(), sorted.end(),
              [](const auto& a, const auto& b) { return a.second.ms > b.second.ms; });
    std::string out;
    char line[200];
    std::snprintf(line, sizeof(line), "LSS_PASS frame GPU %.2f ms avg over %u frames, %zu passes",
                  frame_ms_ / frames_, frames_, sorted.size());
    out += line;
    for (size_t k = 0; k < sorted.size() && k < 14; ++k) {
      const uint64_t key = sorted[k].first;
      const Total& v = sorted[k].second;
      std::snprintf(line, sizeof(line),
                    "\nLSS_PASS %5.2f ms/frame %4.1f%% x%.1f/frame draws=%.0f/frame %s",
                    v.ms / frames_, 100.0 * v.ms / std::max(frame_ms_, 1e-6),
                    double(v.count) / frames_, double(v.draws) / frames_, Describe(key).c_str());
      out += line;
    }
    std::vector<std::pair<uint64_t, Total>> shaders(shader_totals_.begin(), shader_totals_.end());
    std::sort(shaders.begin(), shaders.end(),
              [](const auto& a, const auto& b) { return a.second.ms > b.second.ms; });
    std::snprintf(line, sizeof(line), "\nLSS_SHADER %zu pixel shaders (isolated=%d)",
                  shaders.size(), int(isolate_));
    out += line;
    for (size_t k = 0; k < shaders.size() && k < 15; ++k) {
      const Total& v = shaders[k].second;
      std::snprintf(line, sizeof(line),
                    "\nLSS_SHADER %5.2f ms/frame %4.1f%% draws=%.1f/frame ps=%016llX in %s",
                    v.ms / frames_, 100.0 * v.ms / std::max(frame_ms_, 1e-6),
                    double(v.draws) / frames_, (unsigned long long)shaders[k].first,
                    Describe(v.pass).c_str());
      out += line;
    }
    shader_totals_.clear();
    totals_.clear();
    frames_ = 0;
    frame_ms_ = 0;
    return out;
  }

  // Label helpers (draw passes are keyed by their render target registers).
  static uint64_t DrawLabel(uint32_t surface_info, uint32_t color_info, uint32_t depth_info) {
    return (uint64_t(1) << 63) | (uint64_t(color_info & 0xFFFFF) << 40) |
           (uint64_t(depth_info & 0xFFFF) << 24) | (uint64_t(surface_info & 0x3FFF) << 8);
  }
  static constexpr uint64_t kResolveLabel = 2;
  static constexpr uint64_t kOtherLabel = 3;
  static constexpr uint64_t kEndLabel = 4;
  // Render-target cache Update() when the render targets change: EDRAM ownership
  // transfers, loads and stores between render targets.
  static constexpr uint64_t kTransferLabel = 5;
  // Inside a render target switch (render_target_cache.cpp, profiler hook).
  static constexpr uint64_t kXferBarrierLabel = 6;
  static constexpr uint64_t kXferDrawLabel = 7;
  static constexpr uint64_t kXferStencilBitsLabel = 8;
  static constexpr uint64_t kXferStencilClearLabel = 9;

 private:
  static std::string Describe(uint64_t key) {
    char s[120];
    if (key == kResolveLabel) return "resolve/copy";
    if (key == kOtherLabel) return "frame start/other";
    if (key == kTransferLabel) return "render target switch (EDRAM transfers)";
    if (key == kXferBarrierLabel) return "  switch: barriers/state transitions";
    if (key == kXferDrawLabel) return "  switch: transfer copy draws";
    if (key == kXferStencilBitsLabel) return "  switch: stencil bit draws";
    if (key == kXferStencilClearLabel) return "  switch: stencil clears";
    if (!(key >> 63)) return "?";
    const uint32_t color_info = uint32_t(key >> 40) & 0xFFFFF;
    const uint32_t depth_info = uint32_t(key >> 24) & 0xFFFF;
    const uint32_t surface_info = uint32_t(key >> 8) & 0x3FFF;
    std::snprintf(s, sizeof(s), "rt0 base=%u fmt=%u | depth base=%u | pitch=%u",
                  color_info & 0xFFF, (color_info >> 16) & 0xF, depth_info & 0xFFF,
                  surface_info & 0x3FFF);
    return s;
  }
  struct Label {
    uint64_t label;
    uint64_t shader;
    uint32_t draws;
  };
  struct Slot {
    std::vector<Label> labels;
    uint64_t fence = 0;
    bool pending = false;
  };
  struct Total {
    double ms = 0;
    uint64_t draws = 0;
    uint64_t count = 0;
    uint64_t pass = 0;
  };
  static constexpr uint32_t kReportFrames = 120;
  ID3D12QueryHeap* heap_ = nullptr;
  ID3D12Resource* readback_ = nullptr;
  double ticks_to_ms_ = 0;
  std::array<Slot, kSlots> slots_;
  uint32_t current_ = 0;
  bool open_ = false;
  uint64_t last_label_ = ~uint64_t(0);
  std::unordered_map<uint64_t, Total> totals_;
  std::unordered_map<uint64_t, Total> shader_totals_;
  uint64_t last_shader_ = ~uint64_t(0);
  bool isolate_ = false;
  uint32_t frames_ = 0;
  double frame_ms_ = 0;
};

}  // namespace liberty::series_s
