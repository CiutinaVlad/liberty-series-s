// Milestone 4a: a blank D3D12 UWP "game" for Xbox Series X|S Dev Mode.
//
// What it proves on the console, before any game code is involved:
//   * the package deploys and runs as a Game (expandedResources), not an App
//   * D3D12 at feature level 11.0 + a CoreWindow swap chain work
//   * the guest-memory strategy (reserve 4 GB, commit on demand) works under UWP
//   * Windows.Gaming.Input gamepads are readable
//
// Screen colour tells you the result without a debugger:
//   dark blue  = everything OK (press A to cycle colours)
//   red        = guest memory reserve/commit failed
#include <Unknwn.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.ApplicationModel.Core.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Gaming.Input.h>
#include <winrt/Windows.UI.Core.h>

#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <gamingdeviceinformation.h>
#include <wrl/client.h>

#include <cstdarg>
#include <cstdio>

#include "guest_memory.h"

using namespace winrt;
using namespace winrt::Windows::ApplicationModel::Core;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Gaming::Input;
using namespace winrt::Windows::UI::Core;
using Microsoft::WRL::ComPtr;

namespace
{
constexpr UINT kFrameCount = 2;

void Log(const char* fmt, ...)
{
    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    OutputDebugStringA(buf);
}

void ThrowIfFailed(HRESULT hr)
{
    if (FAILED(hr))
        throw hresult_error(hr);
}

// Series S: 1440p, Series X: 2160p, anything else (One, PC): 1080p.
void PickResolution(UINT& w, UINT& h)
{
    w = 1920; h = 1080;
    GAMING_DEVICE_MODEL_INFORMATION info{};
    if (SUCCEEDED(GetGamingDeviceModelInformation(&info)) && info.vendorId == GAMING_DEVICE_VENDOR_ID_MICROSOFT)
    {
        if (info.deviceId == GAMING_DEVICE_DEVICE_ID_XBOX_SERIES_S) { w = 2560; h = 1440; }
        else if (info.deviceId == GAMING_DEVICE_DEVICE_ID_XBOX_SERIES_X) { w = 3840; h = 2160; }
    }
}
} // namespace

struct App : implements<App, IFrameworkViewSource, IFrameworkView>
{
    IFrameworkView CreateView() { return *this; }

    void Initialize(CoreApplicationView const& view)
    {
        view.CoreWindow(); // touch so the window exists
        CoreApplication::Suspending([this](auto&&, auto&&) { WaitForGpu(); });
    }

    void Load(hstring const&) {}
    void Uninitialize() {}

    void SetWindow(CoreWindow const& window)
    {
        m_window = window;
        window.Closed([this](auto&&, auto&&) { m_running = false; });

        TestGuestMemory();
        CreateDevice();
    }

    void Run()
    {
        while (m_running)
        {
            m_window.Dispatcher().ProcessEvents(CoreProcessEventsOption::ProcessAllIfPresent);
            PollInput();
            Render();
        }
        WaitForGpu();
    }

private:
    void TestGuestMemory()
    {
        // Same shape as the real recomp: reserve the whole 4 GB guest space,
        // commit only what's touched. 360 games had 512 MB, so commit that much
        // eagerly here as a worst case.
        m_memoryOk = g_guestMemory.Reserve() &&
                     g_guestMemory.EnableCommitOnDemand() &&
                     g_guestMemory.Commit(0x10000, 512u * 1024 * 1024);

        if (m_memoryOk)
        {
            // Touch an uncommitted page to exercise commit-on-demand.
            volatile uint8_t* p = g_guestMemory.Base() + 0x80000000ull;
            *p = 0x42;
            m_memoryOk = (*p == 0x42);
        }

        Log("[lss] guest memory %s: base=%p reserved=%zu MB committed=%zu MB\n",
            m_memoryOk ? "OK" : "FAILED", g_guestMemory.Base(),
            g_guestMemory.ReservedBytes() >> 20, g_guestMemory.CommittedBytes() >> 20);
    }

    void CreateDevice()
    {
        UINT flags = 0;
#if defined(_DEBUG)
        ComPtr<ID3D12Debug> debug;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug))))
        {
            debug->EnableDebugLayer();
            flags |= DXGI_CREATE_FACTORY_DEBUG;
        }
#endif
        ComPtr<IDXGIFactory4> factory;
        ThrowIfFailed(CreateDXGIFactory2(flags, IID_PPV_ARGS(&factory)));

        // UWP games on Series X|S get D3D12 at feature level 11.0.
        ThrowIfFailed(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&m_device)));

        D3D12_FEATURE_DATA_SHADER_MODEL sm{D3D_SHADER_MODEL_6_4};
        m_device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof(sm));
        D3D12_FEATURE_DATA_D3D12_OPTIONS opts{};
        m_device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &opts, sizeof(opts));
        Log("[lss] D3D12 shader model 0x%x, binding tier %d, ROVs %d\n",
            sm.HighestShaderModel, opts.ResourceBindingTier, opts.ROVsSupported);

        D3D12_COMMAND_QUEUE_DESC qd{};
        qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        ThrowIfFailed(m_device->CreateCommandQueue(&qd, IID_PPV_ARGS(&m_queue)));

        PickResolution(m_width, m_height);
        Log("[lss] swap chain %ux%u\n", m_width, m_height);

        DXGI_SWAP_CHAIN_DESC1 sd{};
        sd.Width = m_width;
        sd.Height = m_height;
        sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount = kFrameCount;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        sd.Scaling = DXGI_SCALING_STRETCH;

        ComPtr<IDXGISwapChain1> sc1;
        ThrowIfFailed(factory->CreateSwapChainForCoreWindow(
            m_queue.Get(), static_cast<::IUnknown*>(get_abi(m_window)), &sd, nullptr, &sc1));
        ThrowIfFailed(sc1.As(&m_swapChain));

        D3D12_DESCRIPTOR_HEAP_DESC hd{};
        hd.NumDescriptors = kFrameCount;
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        ThrowIfFailed(m_device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&m_rtvHeap)));
        m_rtvSize = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

        auto rtv = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
        for (UINT i = 0; i < kFrameCount; ++i)
        {
            ThrowIfFailed(m_swapChain->GetBuffer(i, IID_PPV_ARGS(&m_targets[i])));
            m_device->CreateRenderTargetView(m_targets[i].Get(), nullptr, rtv);
            rtv.ptr += m_rtvSize;
            ThrowIfFailed(m_device->CreateCommandAllocator(
                D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&m_allocators[i])));
        }

        ThrowIfFailed(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT,
            m_allocators[0].Get(), nullptr, IID_PPV_ARGS(&m_list)));
        m_list->Close();

        ThrowIfFailed(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_fence)));
        m_fenceEvent = CreateEventExW(nullptr, nullptr, 0, EVENT_ALL_ACCESS);
        m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
    }

    void PollInput()
    {
        auto pads = Gamepad::Gamepads();
        bool a = false;
        for (auto const& pad : pads)
            a |= (pad.GetCurrentReading().Buttons & GamepadButtons::A) == GamepadButtons::A;
        if (a && !m_aWasDown)
            m_palette = (m_palette + 1) % 4;
        m_aWasDown = a;
    }

    void Render()
    {
        auto& alloc = m_allocators[m_frameIndex];
        ThrowIfFailed(alloc->Reset());
        ThrowIfFailed(m_list->Reset(alloc.Get(), nullptr));

        auto toRT = Barrier(m_targets[m_frameIndex].Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
        m_list->ResourceBarrier(1, &toRT);

        static const float kPalette[4][4] = {
            {0.05f, 0.10f, 0.30f, 1}, {0.05f, 0.30f, 0.10f, 1},
            {0.30f, 0.20f, 0.05f, 1}, {0.20f, 0.05f, 0.30f, 1}};
        static const float kFail[4] = {0.60f, 0.0f, 0.0f, 1};

        auto rtv = m_rtvHeap->GetCPUDescriptorHandleForHeapStart();
        rtv.ptr += SIZE_T(m_frameIndex) * m_rtvSize;
        m_list->ClearRenderTargetView(rtv, m_memoryOk ? kPalette[m_palette] : kFail, 0, nullptr);

        auto toPresent = Barrier(m_targets[m_frameIndex].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
        m_list->ResourceBarrier(1, &toPresent);
        ThrowIfFailed(m_list->Close());

        ID3D12CommandList* lists[] = {m_list.Get()};
        m_queue->ExecuteCommandLists(1, lists);
        ThrowIfFailed(m_swapChain->Present(1, 0));

        // Simple full sync each frame: fine for a clear-screen test.
        WaitForGpu();
        m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
    }

    void WaitForGpu()
    {
        if (!m_queue)
            return;
        const UINT64 value = ++m_fenceValue;
        m_queue->Signal(m_fence.Get(), value);
        if (m_fence->GetCompletedValue() < value)
        {
            m_fence->SetEventOnCompletion(value, m_fenceEvent);
            WaitForSingleObjectEx(m_fenceEvent, INFINITE, FALSE);
        }
    }

    static D3D12_RESOURCE_BARRIER Barrier(ID3D12Resource* r, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after)
    {
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = r;
        b.Transition.StateBefore = before;
        b.Transition.StateAfter = after;
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        return b;
    }

    CoreWindow m_window{nullptr};
    bool m_running = true;
    bool m_memoryOk = false;
    bool m_aWasDown = false;
    int m_palette = 0;

    UINT m_width = 0, m_height = 0;
    ComPtr<ID3D12Device> m_device;
    ComPtr<ID3D12CommandQueue> m_queue;
    ComPtr<IDXGISwapChain3> m_swapChain;
    ComPtr<ID3D12DescriptorHeap> m_rtvHeap;
    UINT m_rtvSize = 0;
    ComPtr<ID3D12Resource> m_targets[kFrameCount];
    ComPtr<ID3D12CommandAllocator> m_allocators[kFrameCount];
    ComPtr<ID3D12GraphicsCommandList> m_list;
    ComPtr<ID3D12Fence> m_fence;
    UINT64 m_fenceValue = 0;
    HANDLE m_fenceEvent = nullptr;
    UINT m_frameIndex = 0;
};

int __stdcall wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    init_apartment();
    CoreApplication::Run(make<App>());
    return 0;
}
