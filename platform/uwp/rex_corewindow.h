// Liberty Series S: RexGlue UWP UI backend interface (see rex_corewindow.cpp).
// Lives in rexruntime.dll; used by the UWP entry point in the host exe.
#pragma once

#include <memory>

struct IUnknown;

namespace rex::ui {
class WindowedAppContext;

// `core_window` is the ABI pointer of a Windows.UI.Core.CoreWindow.
std::unique_ptr<WindowedAppContext> CreateCoreWindowAppContext(::IUnknown* core_window);
// Pumps the CoreWindow dispatcher until the app quits or the window closes.
int RunCoreWindowMessageLoop(WindowedAppContext& context);
}  // namespace rex::ui
