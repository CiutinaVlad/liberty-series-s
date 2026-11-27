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

struct Install {
  Install() { _set_invalid_parameter_handler(InvalidParameter); }
} install;

}  // namespace
#endif
