// Liberty Series S: RexGlue UI backend for UWP / Xbox (replaces the SDL window,
// SDL app context and windowed_app_main_sdl.cpp in UWP builds).
//
//   * CoreWindowAppContext: the UI thread is the CoreWindow's dispatcher thread;
//     cross-thread calls and paint requests are posted with CoreDispatcher::RunAsync.
//   * CoreWindowWindow: one full-screen window bound to CoreWindow (size, focus,
//     visibility, close) presenting through CoreWindowSurface (D3D12 swap chain).
//   * Entry point: CoreApplication::Run with an IFrameworkView whose Run() mirrors
//     RunWindowedApp from windowed_app_main_sdl.cpp.
//
// Keyboard/mouse are not forwarded (controller-only on Xbox); controllers come
// from the input system's own driver.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <unknwn.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Display.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.ViewManagement.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>

#include <rex/cvar.h>
#include <rex/diagnostics/policy.h>
#include <rex/logging.h>
#include <rex/ui/surface_win.h>
#include <rex/ui/window.h>
#include <rex/ui/windowed_app.h>
#include <rex/ui/windowed_app_context.h>

#include "rex_corewindow.h"


// Liberty Series S: exceptions escaping a CoreDispatcher callback fail-fast the
// process with no crash record; catch them, record them, keep running.
template <typename F>
static void LssGuarded(const char* where, F&& f) {
  const char* what = nullptr;
  std::string message;
  try {
    f();
    return;
  } catch (const std::exception& e) {
    message = e.what();
    what = message.c_str();
  } catch (const winrt::hresult_error& e) {
    message = winrt::to_string(e.message());
    what = message.c_str();
  } catch (...) {
    what = "unknown exception";
  }
  REXLOG_ERROR("LSS: exception in {}: {}", where, what);
  if (const char* dir = std::getenv("LSS_LOCAL_STATE")) {
    if (FILE* file = std::fopen((std::string(dir) + "\\crash.txt").c_str(), "a")) {
      std::fprintf(file, "exception in %s: %s\n", where, what);
      std::fclose(file);
    }
  }
}

namespace wac = winrt::Windows::ApplicationModel::Core;
namespace wuc = winrt::Windows::UI::Core;
namespace wgd = winrt::Windows::Graphics::Display;
namespace wf = winrt::Windows::Foundation;

namespace rex::ui {
namespace {

class CoreWindowAppContext final : public WindowedAppContext {
 public:
  explicit CoreWindowAppContext(wuc::CoreWindow core_window)
      : core_window_(std::move(core_window)), dispatcher_(core_window_.Dispatcher()) {}
  ~CoreWindowAppContext() override { ExecutePendingFunctionsFromUIThread(); }

  const wuc::CoreWindow& core_window() const { return core_window_; }
  const wuc::CoreDispatcher& dispatcher() const { return dispatcher_; }

  // Runs the dispatcher until the app quits (QuitFromUIThread or window closed).
  int RunMainMessageLoop() {
    while (!HasQuitFromUIThread() && !window_closed_) {
      dispatcher_.ProcessEvents(wuc::CoreProcessEventsOption::ProcessOneAndAllPending);
    }
    return EXIT_SUCCESS;
  }

  void OnCoreWindowClosed() { window_closed_ = true; }

 protected:
  void NotifyUILoopOfPendingFunctions() override {
    // Thread-safe; wakes ProcessOneAndAllPending on the UI thread.
    dispatcher_.RunAsync(wuc::CoreDispatcherPriority::Normal,
                         [this]() { LssGuarded("ui functions", [this] { ExecutePendingFunctionsFromUIThread(); }); });
  }
  void PlatformQuitFromUIThread() override {
    REXLOG_INFO("app-quit-trace: source=quit-from-ui-thread (corewindow)");
    NotifyUILoopOfPendingFunctions();
  }

 private:
  wuc::CoreWindow core_window_;
  wuc::CoreDispatcher dispatcher_;
  bool window_closed_ = false;
};

class CoreWindowWindow final : public Window {
 public:
  CoreWindowWindow(CoreWindowAppContext& context, std::string_view title, uint32_t width,
                   uint32_t height)
      : Window(context, title, width, height), context_(context) {}

  ~CoreWindowWindow() override { DetachEvents(); }

 protected:
  bool OpenImpl() override {
    const auto& core_window = context_.core_window();
    UpdatePixelSize();
    size_changed_ = core_window.SizeChanged([this](auto&&, auto&&) {
      UpdatePixelSize();
      WindowDestructionReceiver destruction_receiver(this);
      OnActualSizeUpdate(width_px_, height_px_, destruction_receiver);
    });
    activated_ = core_window.Activated([this](auto&&, const wuc::WindowActivatedEventArgs& args) {
      WindowDestructionReceiver destruction_receiver(this);
      OnFocusUpdate(args.WindowActivationState() != wuc::CoreWindowActivationState::Deactivated,
                    destruction_receiver);
    });
    visibility_ =
        core_window.VisibilityChanged([this](auto&&, const wuc::VisibilityChangedEventArgs& args) {
          if (args.Visible()) {
            LssGuarded("paint", [this] { OnPaint(true); });
          }
        });
    closed_ = core_window.Closed([this](auto&&, auto&&) {
      REXLOG_INFO("app-quit-trace: source=corewindow-closed");
      context_.OnCoreWindowClosed();
      WindowDestructionReceiver destruction_receiver(this);
      OnBeforeClose(destruction_receiver);
      if (!destruction_receiver.IsWindowDestroyed()) {
        OnAfterClose();
      }
    });
    core_window.Activate();
    WindowDestructionReceiver destruction_receiver(this);
    OnActualSizeUpdate(width_px_, height_px_, destruction_receiver);
    if (!destruction_receiver.IsWindowDestroyed()) {
      OnFocusUpdate(true, destruction_receiver);
    }
    return true;
  }

  void RequestCloseImpl() override {
    // UWP apps don't close their own window; leave the dispatcher loop instead.
    WindowDestructionReceiver destruction_receiver(this);
    OnBeforeClose(destruction_receiver);
    if (!destruction_receiver.IsWindowDestroyed()) {
      OnAfterClose();
    }
    context_.OnCoreWindowClosed();
  }

  std::unique_ptr<Surface> CreateSurfaceImpl(Surface::TypeFlags allowed_types) override {
    if (!(allowed_types & Surface::kTypeFlag_CoreWindow)) {
      return nullptr;
    }
    auto* abi = static_cast<::IUnknown*>(winrt::get_abi(context_.core_window()));
    return std::make_unique<CoreWindowSurface>(abi, &width_px_, &height_px_);
  }

  void RequestPaintImpl() override {
    if (paint_pending_.exchange(true)) {
      return;
    }
    context_.dispatcher().RunAsync(wuc::CoreDispatcherPriority::Normal, [this]() {
      paint_pending_ = false;
      LssGuarded("paint", [this] { OnPaint(); });
    });
  }

 private:
  void UpdatePixelSize() {
    const wf::Rect bounds = context_.core_window().Bounds();
    double scale = 1.0;
    try {
      scale = wgd::DisplayInformation::GetForCurrentView().RawPixelsPerViewPixel();
    } catch (...) {
    }
    width_px_ = uint32_t(std::lround(bounds.Width * scale));
    height_px_ = uint32_t(std::lround(bounds.Height * scale));
  }

  void DetachEvents() {
    const auto& core_window = context_.core_window();
    if (size_changed_) core_window.SizeChanged(size_changed_);
    if (activated_) core_window.Activated(activated_);
    if (visibility_) core_window.VisibilityChanged(visibility_);
    if (closed_) core_window.Closed(closed_);
  }

  CoreWindowAppContext& context_;
  uint32_t width_px_ = 0;
  uint32_t height_px_ = 0;
  std::atomic<bool> paint_pending_{false};
  winrt::event_token size_changed_{}, activated_{}, visibility_{}, closed_{};
};

}  // namespace

std::unique_ptr<Window> Window::Create(WindowedAppContext& app_context,
                                       const std::string_view title,
                                       uint32_t desired_logical_width,
                                       uint32_t desired_logical_height) {
  return std::make_unique<CoreWindowWindow>(static_cast<CoreWindowAppContext&>(app_context),
                                            title, desired_logical_width,
                                            desired_logical_height);
}

std::unique_ptr<WindowedAppContext> CreateCoreWindowAppContext(::IUnknown* core_window) {
  wuc::CoreWindow window{nullptr};
  winrt::copy_from_abi(window, core_window);
  return std::make_unique<CoreWindowAppContext>(std::move(window));
}

int RunCoreWindowMessageLoop(WindowedAppContext& context) {
  return static_cast<CoreWindowAppContext&>(context).RunMainMessageLoop();
}

}  // namespace rex::ui

