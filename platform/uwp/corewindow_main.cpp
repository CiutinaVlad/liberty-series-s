// Liberty Series S: UWP entry point for RexGlue apps (replaces windowed_app_main_sdl.cpp).
// Mirrors RunWindowedApp, driving the app from a CoreApplication IFrameworkView.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <unknwn.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.UI.Core.h>

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/diagnostics/policy.h>
#include <rex/logging.h>
#include <rex/ui/windowed_app.h>
#include <rex/ui/windowed_app_context.h>

#include "rex_corewindow.h"

REXCVAR_DEFINE_BOOL(diagnostics, false, "Diagnostics",
                    "Enable diagnostic logging and instrumentation");
REXCVAR_DEFINE_STRING(diagnostics_categories, "", "Diagnostics",
                      "Comma-separated diagnostic categories (empty = all)");

namespace wac = winrt::Windows::ApplicationModel::Core;
namespace wuc = winrt::Windows::UI::Core;

namespace {

// UWP apps get no environment, so pick the LibertyRecomp data root here and hand it
// to the app through LIBERTY_RECOMP_ROOT (see patch 0010). First folder containing
// game\default.xex wins: package LocalState, then a USB drive, then the laptop test
// folder. App-container processes can only open folders whose ACL allows "ALL
// APPLICATION PACKAGES" (LocalState and Xbox removable storage do).
void SelectDataRoot() {
  std::vector<std::wstring> candidates;
  try {
    candidates.push_back(std::wstring(
        winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path()) +
        L"\\LibertyRecomp");
  } catch (...) {
  }
  for (wchar_t drive = L'D'; drive <= L'Z'; ++drive) {
    candidates.push_back(std::wstring(1, drive) + L":\\LibertyRecomp");
  }
  candidates.push_back(L"D:\\liberty-data");
  for (const auto& root : candidates) {
    const std::wstring xex = root + L"\\game\\default.xex";
    if (GetFileAttributesW(xex.c_str()) != INVALID_FILE_ATTRIBUTES) {
      _wputenv_s(L"LIBERTY_RECOMP_ROOT", root.c_str());
      return;
    }
  }
  if (!candidates.empty()) {
    _wputenv_s(L"LIBERTY_RECOMP_ROOT", candidates.front().c_str());  // installer prompt there
  }
}

// Early-test diagnostics: everything goes to LocalState so it can be fetched with
// Device Portal's file explorer. startup.txt records each startup step (so the last
// line shows how far it got); crash.txt records an unhandled exception.
std::wstring g_local_state;

void Trace(const char* step) {
  if (g_local_state.empty()) return;
  if (FILE* file = _wfopen((g_local_state + L"\\startup.txt").c_str(), L"a")) {
    std::fprintf(file, "%llu %s\n", static_cast<unsigned long long>(GetTickCount64()), step);
    std::fclose(file);
  }
}

LONG WINAPI CrashFilter(EXCEPTION_POINTERS* info) {
  if (!g_local_state.empty()) {
    if (FILE* file = _wfopen((g_local_state + L"\\crash.txt").c_str(), L"a")) {
      const auto* record = info->ExceptionRecord;
      HMODULE module = nullptr;
      wchar_t module_name[MAX_PATH] = L"?";
      if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                 GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             static_cast<LPCWSTR>(record->ExceptionAddress), &module)) {
        GetModuleFileNameW(module, module_name, MAX_PATH);
      }
      std::fprintf(file, "exception 0x%08lX at %ls+0x%llx", record->ExceptionCode, module_name,
                   static_cast<unsigned long long>(
                       reinterpret_cast<uintptr_t>(record->ExceptionAddress) -
                       reinterpret_cast<uintptr_t>(module)));
      if (record->NumberParameters >= 2) {
        std::fprintf(file, " info=%llu addr=0x%llx",
                     static_cast<unsigned long long>(record->ExceptionInformation[0]),
                     static_cast<unsigned long long>(record->ExceptionInformation[1]));
      }
      std::fprintf(file, "\n");
      std::fclose(file);
    }
  }
  return EXCEPTION_CONTINUE_SEARCH;
}

void SetUpDiagnostics() {
  try {
    g_local_state =
        std::wstring(winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path());
  } catch (...) {
  }
  SetUnhandledExceptionFilter(CrashFilter);
  if (!g_local_state.empty()) {
    // RexGlue cvars also read REX_<NAME> environment variables.
    _wputenv_s(L"REX_DIAGNOSTICS", L"true");
    _wputenv_s(L"REX_LOG_FILE", (g_local_state + L"\\gta4.log").c_str());
    _wputenv_s(L"REX_LOG_FLUSH_INTERVAL", L"1");
  }
}

}  // namespace

namespace {

// Mirrors RunWindowedApp in windowed_app_main_sdl.cpp, minus SDL and argv.
int RunWindowedAppOnCoreWindow(const winrt::Windows::UI::Core::CoreWindow& core_window) {
  SetUpDiagnostics();
  Trace("start");
  SelectDataRoot();
  Trace(_wgetenv(L"LIBERTY_RECOMP_ROOT") ? "data root selected" : "no data root");
  char program[] = "gta4";
  char* argv[] = {program, nullptr};
  auto remaining = rex::cvar::Init(1, argv);
  rex::cvar::ApplyEnvironment();
  {
    std::string diagnostics_error;
    if (!rex::diagnostics::Configure(REXCVAR_GET(diagnostics), REXCVAR_GET(diagnostics_categories),
                                     &diagnostics_error)) {
      return EXIT_FAILURE;
    }
  }
  rex::InitLoggingEarly();
  Trace("logging up");

  int result;
  {
    auto context = rex::ui::CreateCoreWindowAppContext(static_cast<::IUnknown*>(winrt::get_abi(core_window)));
    auto& app_context = *context;
    std::unique_ptr<rex::ui::WindowedApp> app = rex::ui::GetWindowedAppCreator()(app_context);
    app->SetParsedArguments({});
    Trace("app created, initializing");
    const bool initialized = app->OnInitialize();
    Trace(initialized ? "initialized, running" : "OnInitialize failed");
    result = initialized ? rex::ui::RunCoreWindowMessageLoop(app_context) : EXIT_FAILURE;
    Trace("message loop ended");
    app->InvokeOnDestroy();
  }
  return result;
}

struct View : winrt::implements<View, wac::IFrameworkViewSource, wac::IFrameworkView> {
  wac::IFrameworkView CreateView() { return *this; }
  void Initialize(const wac::CoreApplicationView&) {}
  void Load(const winrt::hstring&) {}
  void Uninitialize() {}
  void SetWindow(const wuc::CoreWindow& window) { window_ = window; }
  void Run() {
    exit_code_ = RunWindowedAppOnCoreWindow(window_);
    wac::CoreApplication::Exit();
  }

  wuc::CoreWindow window_{nullptr};
  int exit_code_ = 0;
};

}  // namespace

int __stdcall wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  winrt::init_apartment();
  wac::CoreApplication::Run(winrt::make<View>());
  return 0;
}
