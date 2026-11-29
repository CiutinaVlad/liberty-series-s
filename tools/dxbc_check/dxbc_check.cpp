// Liberty Series S: convert DXBC files to DXIL with Windows' dxilconv.dll (the same
// converter D3D12 uses for DXBC on DXIL-only drivers such as Xbox) and report
// result, time, sizes. Optionally writes the D3D disassembly next to each file.
// Usage: dxbc_check.exe [-disasm] file.dxbc...
#include <windows.h>
#include <d3dcompiler.h>
#include <unknwn.h>

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "dxcapi.h"
#include "DxbcConverter.h"

int wmain(int argc, wchar_t** argv) {
  HMODULE conv = LoadLibraryW(L"dxilconv.dll");
  if (!conv) {
    std::printf("no dxilconv.dll\n");
    return 1;
  }
  auto create = reinterpret_cast<DxcCreateInstanceProc>(GetProcAddress(conv, "DxcCreateInstance"));
  HMODULE d3dc = LoadLibraryW(L"d3dcompiler_47.dll");
  auto disasm = d3dc ? reinterpret_cast<pD3DDisassemble>(GetProcAddress(d3dc, "D3DDisassemble"))
                     : nullptr;
  bool want_disasm = false;
  for (int i = 1; i < argc; ++i) {
    if (std::wstring(argv[i]) == L"-disasm") {
      want_disasm = true;
      continue;
    }
    FILE* f = _wfopen(argv[i], L"rb");
    if (!f) continue;
    std::vector<char> data;
    fseek(f, 0, SEEK_END);
    data.resize(ftell(f));
    fseek(f, 0, SEEK_SET);
    fread(data.data(), 1, data.size(), f);
    fclose(f);
    IDxbcConverter* c = nullptr;
    if (FAILED(create(CLSID_DxbcConverter, __uuidof(IDxbcConverter), (void**)&c))) {
      std::printf("create failed\n");
      return 1;
    }
    void* dxil = nullptr;
    UINT32 dxil_size = 0;
    LPWSTR diag = nullptr;
    auto t0 = std::chrono::steady_clock::now();
    HRESULT hr = c->Convert(data.data(), UINT32(data.size()), nullptr, &dxil, &dxil_size, &diag);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                  std::chrono::steady_clock::now() - t0)
                  .count();
    std::printf("%ls dxbc=%zu hr=%08lX dxil=%u ms=%lld %ls\n", argv[i], data.size(),
                (unsigned long)hr, dxil_size, (long long)ms, diag ? diag : L"");
    if (dxil) CoTaskMemFree(dxil);
    if (diag) CoTaskMemFree(diag);
    c->Release();
    if (want_disasm && disasm) {
      ID3DBlob* text = nullptr;
      if (SUCCEEDED(disasm(data.data(), data.size(), 0, nullptr, &text))) {
        std::wstring out = std::wstring(argv[i]) + L".txt";
        if (FILE* o = _wfopen(out.c_str(), L"wb")) {
          fwrite(text->GetBufferPointer(), 1, text->GetBufferSize() - 1, o);
          fclose(o);
        }
        text->Release();
      }
    }
  }
  return 0;
}
