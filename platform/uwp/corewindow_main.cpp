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
#include <cstring>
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
// The data root's native.toml wins over environment cvars. A copy made for the laptop
// (AF off, ROV) is replaced once with Xbox defaults; a file carrying the marker line, or
// saved from the quick menu / F4 settings, is left alone.
// Vlad's request (0.2.64): always start on the "Xbox 360 original" world preset, even
// when a saved native.toml says otherwise. Drops those keys from the file and writes the
// 360 values at the top (flat TOML, no duplicate keys allowed).
void ForceXbox360Preset(const std::wstring& path) {
  static const char* const kKeys[][2] = {
      {"gta4_draw_distance_scale", "1.0"},     {"gta4_shadow_distance_scale", "1.0"},
      {"gta4_shadow_map_base_size", "256"},    {"gta4_reflection_resolution", "\"original\""},
      {"gta4_force_highest_lod", "false"},     {"gta4_traffic_density_scale", "1.0"},
      {"gta4_parked_car_density_scale", "1.0"}, {"gta4_ped_density_scale", "1.0"},
      {"gta4_scenario_ped_density_scale", "1.0"}};
  std::string text;
  if (FILE* in = _wfopen(path.c_str(), L"rb")) {
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), in)) > 0) text.append(buf, n);
    std::fclose(in);
  }
  std::string kept, head;
  size_t pos = 0;
  while (pos < text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(pos, end - pos);
    pos = end + 1;
    bool drop = false;
    for (const auto& kv : kKeys) {
      const size_t len = std::strlen(kv[0]);
      if (line.compare(0, len, kv[0]) == 0 &&
          (line.size() == len || line[len] == ' ' || line[len] == '=')) {
        drop = true;
        break;
      }
    }
    if (!drop) kept += line + "\n";
  }
  // Keep a leading marker comment first so the boot code still recognises the file.
  size_t first_end = kept.find('\n');
  if (kept.compare(0, 2, "# ") == 0 && first_end != std::string::npos) {
    head = kept.substr(0, first_end + 1);
    kept = kept.substr(first_end + 1);
  }
  std::string preset = "# Xbox 360 world preset, forced at every start (Liberty Series S).\n";
  for (const auto& kv : kKeys) preset += std::string(kv[0]) + " = " + kv[1] + "\n";
  if (FILE* out = _wfopen(path.c_str(), L"wb")) {
    const std::string all = head + preset + kept;
    std::fwrite(all.data(), 1, all.size(), out);
    std::fclose(out);
  }
}

void WriteXboxConfigFile(const std::wstring& root) {
  const std::wstring path = root + L"\\native.toml";
  if (FILE* in = _wfopen(path.c_str(), L"rb")) {
    char buffer[4096] = {};
    std::fread(buffer, 1, sizeof(buffer) - 1, in);
    std::fclose(in);
    // Also keep files saved from the menus: RexGlue's SaveConfig writes its own header and
    // drops ours, and replacing them here threw away every saved setting on the next boot
    // (why a resolution change never stuck).
    if (std::strstr(buffer, "# lss-xbox2") || std::strstr(buffer, "# Auto-generated cvar")) return;
  }
  if (FILE* out = _wfopen(path.c_str(), L"wb")) {
    std::fputs(
        "# lss-xbox2: Liberty Series S settings for the Series S (keys are RexGlue cvars).\n"
        "# Delete this file to get these defaults back.\n"
        "anisotropic_override = 4          # 8x texture filtering\n"
        "gta4_anisotropic_filtering = \"16x\"\n"
        "present_effect = \"fsr\"            # FSR 1 upscale 720p -> TV (sharper)\n",
        out);
    std::fclose(out);
  }
}

void WriteXboxConfig(const std::wstring& root) {
  WriteXboxConfigFile(root);
  ForceXbox360Preset(root + L"\\native.toml");
}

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
      WriteXboxConfig(root);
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
      // Stack (module+offset per frame) by unwinding the exception context; symbolize
      // on the PC against the build's PDBs.
      CONTEXT context = *info->ContextRecord;
      for (int frame = 0; frame < 40 && context.Rip; ++frame) {
        HMODULE frame_module = nullptr;
        wchar_t frame_name[MAX_PATH] = L"?";
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCWSTR>(context.Rip), &frame_module)) {
          GetModuleFileNameW(frame_module, frame_name, MAX_PATH);
        }
        const wchar_t* base_name = wcsrchr(frame_name, L'\\');
        std::fprintf(file, "  #%02d %ls+0x%llx\n", frame, base_name ? base_name + 1 : frame_name,
                     static_cast<unsigned long long>(context.Rip -
                                                     reinterpret_cast<uintptr_t>(frame_module)));
        DWORD64 image_base = 0;
        PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(context.Rip, &image_base, nullptr);
        if (!function) {
          // Leaf function: return address is at [rsp].
          context.Rip = *reinterpret_cast<DWORD64*>(context.Rsp);
          context.Rsp += 8;
          continue;
        }
        void* handler_data = nullptr;
        DWORD64 establisher = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, context.Rip, function, &context,
                         &handler_data, &establisher, nullptr);
      }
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
    // Play build: no diagnostic tracing, warnings and errors only (the info-level
    // frame pacer / trace spam rotated 5 MB logs every few minutes).
    _wputenv_s(L"REX_DIAGNOSTICS", L"true");  // false also stopped the log file (0.2.23-0.2.29)
    // Only the "logging" category: the others (native trace/profilers, presenter,
    // guest hooks) cost CPU every frame and flood the log.
    _wputenv_s(L"REX_DIAGNOSTICS_CATEGORIES", L"logging");
    _wputenv_s(L"LSS_FPS_LOG", L"1");
    // 0.2.63: occlusion queries back on, answered from the previous frame (lss_async_occlusion).
    // 0.2.55 test: drop render target transfers the next draw fully overwrites.
    _wputenv_s(L"REX_LSS_SKIP_DEAD_TRANSFERS", L"true");


    // 2x internal resolution got the app killed at boot on the Series S (0.2.35.0): the
    // driver breaks on the tiled scaled-resolve buffer. Since 0.2.39.0 (patch 0025) that
    // memory is committed instead (~300 MB at 2x on the PC); integer scales only.
    // LSS_PSO_LIBRARY (D3D12 pipeline library) is unsupported on Xbox and removes the device.
    _wputenv_s(L"REX_LOG_LEVEL", L"info");  // debugging crashes; "warning" is not accepted
    _wputenv_s(L"LSS_LOCAL_STATE", g_local_state.c_str());
    _wputenv_s(L"REX_LOG_FILE", (g_local_state + L"\\gta4.log").c_str());
    _wputenv_s(L"REX_LOG_FLUSH_INTERVAL", L"1");
  }
  // Xbox: the GPU driver debug-breaks on the tiled (reserved) shared-memory buffer when
  // tiles get mapped on demand; use one committed 512 MB buffer instead.
  _wputenv_s(L"REX_D3D12_TILED_SHARED_MEMORY", L"false");
  // Xbox: shaders translated with DXBC switch statements hang the GPU on the first
  // loading screen; use the if-chain form (what the working Intel PC path uses).
  _wputenv_s(L"REX_DXBC_SWITCH", L"false");
  // Xbox "App" mode gives the GPU ~768 MB total and the shared-memory buffer takes
  // 512 MB of it: keep the texture cache small (defaults 384 / 768 MB).
  _wputenv_s(L"REX_TEXTURE_CACHE_MEMORY_LIMIT_SOFT", L"96");
  _wputenv_s(L"REX_TEXTURE_CACHE_MEMORY_LIMIT_HARD", L"160");
  _wputenv_s(L"REX_D3D12_PIPELINE_CREATION_THREADS", L"4");
  // The shader cache on the USB drive holds pipelines from the laptop / earlier
  // builds; preloading all of them at startup crashes the Xbox driver.
  _wputenv_s(L"REX_STORE_SHADERS", L"true");  // pipeline cache (crashed in 0.2.24.0 before the jump fix)
  _wputenv_s(L"LSS_PIPELINE_TRACE", L"1");
  // The Xbox driver dies (DRIVER_INTERNAL_ERROR) compiling big (40-68 KB) shaders,
  // even one at a time: skip those pipelines until the shaders get smaller.
  _wputenv_s(L"LSS_MAX_SHADER_BYTES", L"40000");
  // Only big shaders with jump dispatch (DXBC continue) crash the driver.
  _wputenv_s(L"LSS_SKIP_ONLY_JUMPS", L"1");
  // Forward jumps without `continue` (translator), so those shaders compile on Xbox.
  _wputenv_s(L"LSS_NO_CONTINUE", L"1");
  if (!g_local_state.empty()) {
    const std::wstring dump_dir = g_local_state + L"\\shaders";
    CreateDirectoryW(dump_dir.c_str(), nullptr);
    _wputenv_s(L"LSS_DUMP_DIR", dump_dir.c_str());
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
  void SetWindow(const wuc::CoreWindow& window) {
    window_ = window;
    // Xbox: B is also the system "back" button. Left unhandled, the shell treats it as
    // "leave the app" (Dev Home comes up and the title gets suspended/killed: the
    // "B in the pause menu crashes" bug, no dump). The game reads B through XInput,
    // so just mark the system request handled.
    wuc::SystemNavigationManager::GetForCurrentView().BackRequested(
        [](const winrt::Windows::Foundation::IInspectable&,
           const wuc::BackRequestedEventArgs& args) { args.Handled(true); });
  }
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
