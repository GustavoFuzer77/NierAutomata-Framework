// Dummy-swapchain vtable technique adapted from AutomataMP's D3D11Hook.cpp (MIT, (c) 2022 praydog).

#include <d3d11.h>
#include <wrl/client.h>

#include <spdlog/spdlog.h>

#include "core/HookManager.hpp"

#include "D3D11Hook.hpp"

using Microsoft::WRL::ComPtr;

namespace nierfw::loader {
namespace {
// IDXGISwapChain vtable layout (public COM interface: IUnknown 0-2, IDXGIObject 3-6,
// IDXGIDeviceSubObject 7, IDXGISwapChain 8+).
constexpr size_t PRESENT_INDEX = 8;
constexpr size_t RESIZE_BUFFERS_INDEX = 13;

D3D11Callbacks g_callbacks{};
safetyhook::InlineHook* g_present{};
safetyhook::InlineHook* g_resize_buffers{};
thread_local bool g_in_present{};

HRESULT WINAPI present_hook(IDXGISwapChain* swapchain, UINT sync_interval, UINT flags) {
    // Guard against re-entrancy (other overlays calling Present from inside Present).
    if (!g_in_present && g_callbacks.on_present != nullptr) {
        g_in_present = true;
        try {
            g_callbacks.on_present(swapchain);
        } catch (...) {
            spdlog::error("[D3D11] Exception in on_present callback");
        }
        g_in_present = false;
    }

    return g_present->original<decltype(&present_hook)>()(swapchain, sync_interval, flags);
}

HRESULT WINAPI resize_buffers_hook(IDXGISwapChain* swapchain, UINT count, UINT width, UINT height, DXGI_FORMAT format, UINT flags) {
    spdlog::info("[D3D11] ResizeBuffers {}x{}", width, height);

    if (g_callbacks.on_pre_resize != nullptr) {
        g_callbacks.on_pre_resize(swapchain);
    }

    const auto result = g_resize_buffers->original<decltype(&resize_buffers_hook)>()(swapchain, count, width, height, format, flags);

    if (g_callbacks.on_post_resize != nullptr) {
        g_callbacks.on_post_resize(swapchain);
    }

    return result;
}

LRESULT CALLBACK dummy_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// Creates a throwaway device + swapchain on a hidden window and returns its vtable entries.
bool get_swapchain_vtable(void*& present, void*& resize_buffers) {
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = dummy_wndproc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"NierFrameworkDummyWindow";
    RegisterClassExW(&wc);

    const auto hwnd = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);

    if (hwnd == nullptr) {
        spdlog::error("[D3D11] Failed to create dummy window ({})", GetLastError());
        return false;
    }

    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 1;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = hwnd;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    ComPtr<IDXGISwapChain> swapchain{};
    ComPtr<ID3D11Device> device{};
    ComPtr<ID3D11DeviceContext> context{};
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;

    // NULL driver first (no GPU work), fall back to hardware / WARP.
    HRESULT hr = E_FAIL;
    for (const auto driver : {D3D_DRIVER_TYPE_NULL, D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
        hr = D3D11CreateDeviceAndSwapChain(nullptr, driver, nullptr, 0, &level, 1, D3D11_SDK_VERSION, &desc, &swapchain, &device, nullptr, &context);

        if (SUCCEEDED(hr)) {
            spdlog::info("[D3D11] Dummy swapchain created (driver type {})", static_cast<int>(driver));
            break;
        }
    }

    if (SUCCEEDED(hr)) {
        const auto vtable = *reinterpret_cast<void***>(swapchain.Get());
        present = vtable[PRESENT_INDEX];
        resize_buffers = vtable[RESIZE_BUFFERS_INDEX];
    } else {
        spdlog::error("[D3D11] D3D11CreateDeviceAndSwapChain failed (0x{:08X})", static_cast<unsigned>(hr));
    }

    swapchain.Reset();
    context.Reset();
    device.Reset();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);

    return SUCCEEDED(hr);
}
} // namespace

bool install_d3d11_hook(const D3D11Callbacks& callbacks) {
    g_callbacks = callbacks;

    void* present{};
    void* resize_buffers{};

    if (!get_swapchain_vtable(present, resize_buffers)) {
        return false;
    }

    auto& hooks = core::HookManager::get();
    g_resize_buffers = hooks.create_inline("IDXGISwapChain::ResizeBuffers", resize_buffers, reinterpret_cast<void*>(&resize_buffers_hook));
    g_present = hooks.create_inline("IDXGISwapChain::Present", present, reinterpret_cast<void*>(&present_hook));

    return g_present != nullptr && g_resize_buffers != nullptr;
}
} // namespace nierfw::loader
