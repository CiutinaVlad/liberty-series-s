// Diagnostics for rexruntime.dll on Windows (debug aid, compiled in only when
// LSS_CRT_DIAGNOSTICS is ON). Each /MT module has its own CRT, so a CRT
// "invalid parameter" inside the DLL ends the process with 0xC0000409 and no
// message. This installs the DLL's handler and writes a symbolized stack to
// stderr and to %LSS_CRASH_LOG% (if set) before failing fast as usual.
#if defined(_WIN32)
#include <windows.h>
#include <dbghelp.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>

namespace {

void WriteStack(FILE* out) {
  void* frames[48];
  const USHORT count = RtlCaptureStackBackTrace(0, 48, frames, nullptr);
  HANDLE process = GetCurrentProcess();
  SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
  SymInitialize(process, nullptr, TRUE);
  alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 512];
  auto* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
  for (USHORT i = 0; i < count; ++i) {
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 511;
    DWORD64 displacement = 0;
    const DWORD64 address = reinterpret_cast<DWORD64>(frames[i]);
    char module_name[MAX_PATH] = "?";
    HMODULE module = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(frames[i]), &module)) {
      GetModuleFileNameA(module, module_name, MAX_PATH);
    }
    const char* base = std::strrchr(module_name, '\\');
    if (SymFromAddr(process, address, &displacement, symbol)) {
      std::fprintf(out, "  #%02u %s!%s+0x%llx\n", i, base ? base + 1 : module_name, symbol->Name,
                   static_cast<unsigned long long>(displacement));
    } else {
      std::fprintf(out, "  #%02u %s+0x%llx\n", i, base ? base + 1 : module_name,
                   static_cast<unsigned long long>(address - reinterpret_cast<DWORD64>(module)));
    }
  }
}

void InvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t) {
  std::fprintf(stderr, "CRT invalid parameter. Stack:\n");
  WriteStack(stderr);
  if (const char* path = std::getenv("LSS_CRASH_LOG")) {
    if (FILE* file = std::fopen(path, "w")) {
      std::fprintf(file, "CRT invalid parameter. Stack:\n");
      WriteStack(file);
      std::fclose(file);
    }
  }
  std::fflush(stderr);
  __fastfail(FAST_FAIL_INVALID_ARG);
}

void WriteContextStack(FILE* out, EXCEPTION_POINTERS* info) {
  HANDLE process = GetCurrentProcess();
  HANDLE thread = GetCurrentThread();
  SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
  SymInitialize(process, nullptr, TRUE);
  CONTEXT context = *info->ContextRecord;
  STACKFRAME64 frame{};
  frame.AddrPC.Offset = context.Rip;
  frame.AddrPC.Mode = AddrModeFlat;
  frame.AddrFrame.Offset = context.Rbp;
  frame.AddrFrame.Mode = AddrModeFlat;
  frame.AddrStack.Offset = context.Rsp;
  frame.AddrStack.Mode = AddrModeFlat;
  alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 512];
  auto* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
  for (int i = 0; i < 40; ++i) {
    if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, thread, &frame, &context, nullptr,
                     SymFunctionTableAccess64, SymGetModuleBase64, nullptr) ||
        !frame.AddrPC.Offset) {
      break;
    }
    const DWORD64 address = frame.AddrPC.Offset;
    char module_name[MAX_PATH] = "?";
    HMODULE module = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(address), &module)) {
      GetModuleFileNameA(module, module_name, MAX_PATH);
    }
    const char* base = std::strrchr(module_name, '\\');
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 511;
    DWORD64 displacement = 0;
    if (SymFromAddr(process, address, &displacement, symbol)) {
      std::fprintf(out, "  #%02d %s!%s+0x%llx\n", i, base ? base + 1 : module_name, symbol->Name,
                   static_cast<unsigned long long>(displacement));
    } else {
      std::fprintf(out, "  #%02d %s+0x%llx\n", i, base ? base + 1 : module_name,
                   static_cast<unsigned long long>(address - reinterpret_cast<DWORD64>(module)));
    }
  }
}

LONG WINAPI Unhandled(EXCEPTION_POINTERS* info) {
  const auto* record = info->ExceptionRecord;
  auto report = [&](FILE* out) {
    std::fprintf(out, "Unhandled exception 0x%08lX at %p", record->ExceptionCode,
                 record->ExceptionAddress);
    if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2) {
      const auto target = static_cast<uintptr_t>(record->ExceptionInformation[1]);
      std::fprintf(out, " (%s 0x%llx)", record->ExceptionInformation[0] == 1 ? "write" : "read",
                   static_cast<unsigned long long>(target));
      MEMORY_BASIC_INFORMATION mbi{};
      if (VirtualQuery(reinterpret_cast<void*>(target), &mbi, sizeof(mbi))) {
        std::fprintf(out,
                     "\n  page: base=%p alloc_base=%p region=0x%llx state=0x%lx protect=0x%lx "
                     "alloc_protect=0x%lx type=0x%lx",
                     mbi.BaseAddress, mbi.AllocationBase,
                     static_cast<unsigned long long>(mbi.RegionSize), mbi.State, mbi.Protect,
                     mbi.AllocationProtect, mbi.Type);
      }
    }
    std::fprintf(out, ". Stack:\n");
    WriteContextStack(out, info);
  };
  report(stderr);
  if (const char* path = std::getenv("LSS_CRASH_LOG")) {
    if (FILE* file = std::fopen(path, "a")) {
      report(file);
      std::fclose(file);
    }
  }
  return EXCEPTION_CONTINUE_SEARCH;
}

struct Install {
  Install() {
    _set_invalid_parameter_handler(InvalidParameter);
    SetUnhandledExceptionFilter(Unhandled);
  }
} install;

}  // namespace
#endif
