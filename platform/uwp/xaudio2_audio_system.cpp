// Liberty Series S: XAudio2 audio backend for RexGlue (UWP / Xbox).
//
// The guest submits 256-sample frames of 6-channel (5.1) big-endian float audio at
// 48 kHz. Each frame is converted to interleaved little-endian and queued on one
// XAudio2 source voice; when XAudio2 finishes a buffer the driver returns one credit
// to the guest through the semaphore (same contract as the SDL driver). If XAudio2
// cannot start, frames are paced in silence so the game keeps its timing.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmreg.h>
#include <xaudio2.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstring>

#include <rex/audio/audio_driver.h>
#include <rex/audio/conversion.h>
#include <rex/logging.h>
#include <rex/thread.h>

#include "xaudio2_audio_system.h"

namespace rex::audio::xaudio2 {
namespace {

constexpr uint32_t kFrequency = 48000;
constexpr uint32_t kChannels = 6;
constexpr uint32_t kChannelSamples = 256;
constexpr uint32_t kFrameSamples = kChannels * kChannelSamples;
constexpr uint32_t kBufferCount = 64;  // must exceed the guest's credit count
constexpr auto kSilentFrame = std::chrono::microseconds(5333);

class XAudio2Driver final : public AudioDriver, public IXAudio2VoiceCallback {
 public:
  XAudio2Driver(memory::Memory* memory, rex::thread::Semaphore* semaphore)
      : AudioDriver(memory), semaphore_(semaphore) {}
  ~XAudio2Driver() override { Shutdown(); }

  bool Initialize() {
    if (FAILED(XAudio2Create(&xaudio2_, 0, XAUDIO2_DEFAULT_PROCESSOR)) ||
        FAILED(xaudio2_->CreateMasteringVoice(&master_))) {
      REXLOG_WARN("XAudio2 unavailable; audio will be silent");
      silent_ = true;
      return true;
    }
    WAVEFORMATEXTENSIBLE format{};
    format.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
    format.Format.nChannels = kChannels;
    format.Format.nSamplesPerSec = kFrequency;
    format.Format.wBitsPerSample = 32;
    format.Format.nBlockAlign = kChannels * sizeof(float);
    format.Format.nAvgBytesPerSec = kFrequency * format.Format.nBlockAlign;
    format.Format.cbSize = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
    format.Samples.wValidBitsPerSample = 32;
    format.dwChannelMask = SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT | SPEAKER_FRONT_CENTER |
                           SPEAKER_LOW_FREQUENCY | SPEAKER_BACK_LEFT | SPEAKER_BACK_RIGHT;
    format.SubFormat = KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
    if (FAILED(xaudio2_->CreateSourceVoice(&voice_, &format.Format, 0, XAUDIO2_MAX_FREQ_RATIO,
                                           this)) ||
        FAILED(voice_->Start())) {
      REXLOG_WARN("XAudio2 source voice failed; audio will be silent");
      silent_ = true;
      return true;
    }
    REXLOG_INFO("XAudio2 audio started (48 kHz, 5.1 float)");
    return true;
  }

  void Shutdown() {
    if (voice_) {
      voice_->Stop();
      voice_->FlushSourceBuffers();
      voice_->DestroyVoice();
      voice_ = nullptr;
    }
    if (master_) {
      master_->DestroyVoice();
      master_ = nullptr;
    }
    if (xaudio2_) {
      xaudio2_->Release();
      xaudio2_ = nullptr;
    }
  }

  void SubmitFrame(uint32_t frame_ptr) override {
    if (silent_) {
      rex::thread::Sleep(kSilentFrame);
      semaphore_->Release(1, nullptr);
      return;
    }
    const auto* input = memory_->TranslateVirtual<const float*>(frame_ptr);
    float* output = buffers_[next_buffer_].data();
    conversion::sequential_6_BE_to_interleaved_6_LE(output, input, kChannelSamples);
    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes = kFrameSamples * sizeof(float);
    buffer.pAudioData = reinterpret_cast<const BYTE*>(output);
    if (FAILED(voice_->SubmitSourceBuffer(&buffer))) {
      semaphore_->Release(1, nullptr);
      return;
    }
    next_buffer_ = (next_buffer_ + 1) % kBufferCount;
  }

  void Pause() override {
    if (voice_) voice_->Stop();
  }
  void Resume() override {
    if (voice_) voice_->Start();
  }
  void Flush() override {
    if (voice_) voice_->FlushSourceBuffers();
  }

  // IXAudio2VoiceCallback
  void STDMETHODCALLTYPE OnBufferEnd(void*) override { semaphore_->Release(1, nullptr); }
  void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32) override {}
  void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
  void STDMETHODCALLTYPE OnStreamEnd() override {}
  void STDMETHODCALLTYPE OnBufferStart(void*) override {}
  void STDMETHODCALLTYPE OnLoopEnd(void*) override {}
  void STDMETHODCALLTYPE OnVoiceError(void*, HRESULT) override {}

 private:
  rex::thread::Semaphore* semaphore_;
  IXAudio2* xaudio2_ = nullptr;
  IXAudio2MasteringVoice* master_ = nullptr;
  IXAudio2SourceVoice* voice_ = nullptr;
  bool silent_ = false;
  uint32_t next_buffer_ = 0;
  std::array<std::array<float, kFrameSamples>, kBufferCount> buffers_{};
};

}  // namespace

XAudio2AudioSystem::XAudio2AudioSystem(runtime::FunctionDispatcher* function_dispatcher)
    : AudioSystem(function_dispatcher) {}
XAudio2AudioSystem::~XAudio2AudioSystem() = default;

std::unique_ptr<AudioSystem> XAudio2AudioSystem::Create(
    runtime::FunctionDispatcher* function_dispatcher) {
  return std::make_unique<XAudio2AudioSystem>(function_dispatcher);
}

X_STATUS XAudio2AudioSystem::CreateDriver(size_t, rex::thread::Semaphore* semaphore,
                                          AudioDriver** out_driver) {
  auto* driver = new XAudio2Driver(memory_, semaphore);
  driver->Initialize();
  *out_driver = driver;
  return X_STATUS_SUCCESS;
}

void XAudio2AudioSystem::DestroyDriver(AudioDriver* driver) { delete driver; }

}  // namespace rex::audio::xaudio2
