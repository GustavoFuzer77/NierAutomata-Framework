#include <atomic>
#include <string>

#include <d3d11.h>
#include <wrl/client.h>

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <spdlog/spdlog.h>

#include "Menu.hpp"
#include "core/Config.hpp"
#include "core/EventBus.hpp"
#include "core/HookManager.hpp"
#include "core/InputHooks.hpp"
#include "core/Paths.hpp"

#include "Renderer.hpp"

// Declared under #if 0 in imgui_impl_win32.h, so we declare it ourselves.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

using Microsoft::WRL::ComPtr;

namespace nierfw::ui {
namespace {
struct State {
    bool initialized{};
    bool failed{}; // permanent failure: stop trying, keep the game running
    IDXGISwapChain* swapchain{}; // not AddRef'd, only used for identity
    HWND hwnd{};
    WNDPROC original_wndproc{};
    ComPtr<ID3D11Device> device{};
    ComPtr<ID3D11DeviceContext> context{};
    ComPtr<ID3D11RenderTargetView> rtv{};
    std::string ini_path{};
    bool insert_was_down{};
} g{};

std::atomic_bool g_menu_open{false};
void (*g_on_frame)(){};

safetyhook::InlineHook* g_set_cursor_pos{};
safetyhook::InlineHook* g_clip_cursor{};

bool is_input_message(UINT msg) {
    return (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || (msg >= WM_KEYFIRST && msg <= WM_KEYLAST) || msg == WM_INPUT;
}

LRESULT CALLBACK wndproc_hook(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (g.initialized) {
        // on_input subscribers see every keyboard/mouse message, menu open or not.
        if ((msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || (msg >= WM_KEYFIRST && msg <= WM_KEYLAST)) {
            core::EventBus::get().dispatch_input(core::InputEvent{msg, static_cast<uint64_t>(wparam), static_cast<int64_t>(lparam)});
        }

        {
            core::input::AllowOwnReads allow{}; // ImGui reads modifier keys (GetKeyState) while handling messages
            ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam);
        }

        // While the menu is open, keep window input away from the game. DirectInput / XInput /
        // GetAsyncKeyState reads are blocked separately (core/InputHooks).
        if (g_menu_open && is_input_message(msg)) {
            return DefWindowProcW(hwnd, msg, wparam, lparam);
        }
    }

    return CallWindowProcW(g.original_wndproc, hwnd, msg, wparam, lparam);
}

BOOL WINAPI set_cursor_pos_hook(int x, int y) {
    if (g_menu_open) {
        return TRUE; // the game recenters the cursor every frame; don't let it while the menu is open
    }
    return g_set_cursor_pos->original<decltype(&set_cursor_pos_hook)>()(x, y);
}

BOOL WINAPI clip_cursor_hook(const RECT* rect) {
    if (g_menu_open) {
        rect = nullptr;
    }
    return g_clip_cursor->original<decltype(&clip_cursor_hook)>()(rect);
}

DXGI_FORMAT typeless_to_unorm(DXGI_FORMAT format) {
    switch (format) {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS:
        return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS:
        return DXGI_FORMAT_B8G8R8A8_UNORM;
    case DXGI_FORMAT_R10G10B10A2_TYPELESS:
        return DXGI_FORMAT_R10G10B10A2_UNORM;
    case DXGI_FORMAT_R16G16B16A16_TYPELESS:
        return DXGI_FORMAT_R16G16B16A16_FLOAT;
    default:
        return format;
    }
}

bool create_rtv(IDXGISwapChain* swapchain) {
    ComPtr<ID3D11Texture2D> backbuffer{};

    if (FAILED(swapchain->GetBuffer(0, IID_PPV_ARGS(&backbuffer)))) {
        return false;
    }

    if (SUCCEEDED(g.device->CreateRenderTargetView(backbuffer.Get(), nullptr, &g.rtv))) {
        return true;
    }

    // Typeless backbuffers need an explicit view format.
    D3D11_TEXTURE2D_DESC tex_desc{};
    backbuffer->GetDesc(&tex_desc);

    D3D11_RENDER_TARGET_VIEW_DESC rtv_desc{};
    rtv_desc.Format = typeless_to_unorm(tex_desc.Format);
    rtv_desc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;

    if (FAILED(g.device->CreateRenderTargetView(backbuffer.Get(), &rtv_desc, &g.rtv))) {
        spdlog::error("[UI] CreateRenderTargetView failed (backbuffer format {})", static_cast<int>(tex_desc.Format));
        return false;
    }

    return true;
}

bool initialize(IDXGISwapChain* swapchain) {
    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(swapchain->GetDesc(&desc)) || desc.OutputWindow == nullptr) {
        return false; // try again next frame
    }

    if (FAILED(swapchain->GetDevice(IID_PPV_ARGS(&g.device)))) {
        spdlog::warn("[UI] Swapchain is not a D3D11 swapchain, ignoring");
        return false;
    }

    g.device->GetImmediateContext(&g.context);
    g.swapchain = swapchain;
    g.hwnd = desc.OutputWindow;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    auto& io = ImGui::GetIO();
    g.ini_path = paths::to_utf8(paths::framework_dir() / L"imgui.ini");
    io.IniFilename = g.ini_path.c_str();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    ImGui::StyleColorsDark();

    if (!ImGui_ImplWin32_Init(g.hwnd) || !ImGui_ImplDX11_Init(g.device.Get(), g.context.Get())) {
        spdlog::error("[UI] ImGui backend init failed, UI disabled");
        g.failed = true;
        return false;
    }

    g.original_wndproc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(g.hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&wndproc_hook)));

    spdlog::info("[UI] ImGui initialized (hwnd={:p}, {}x{}, format {})", static_cast<void*>(g.hwnd), desc.BufferDesc.Width,
        desc.BufferDesc.Height, static_cast<int>(desc.BufferDesc.Format));

    g.initialized = true;

    if (config::get().menu_open_on_start) {
        g_menu_open = true;
        core::input::set_blocked(true);
    }
    return true;
}

// The game may recreate its swapchain (e.g. fullscreen/resolution changes).
void adopt_swapchain(IDXGISwapChain* swapchain) {
    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(swapchain->GetDesc(&desc)) || desc.OutputWindow != g.hwnd) {
        return; // a different window (or a third-party swapchain): ignore
    }

    ComPtr<ID3D11Device> device{};
    if (FAILED(swapchain->GetDevice(IID_PPV_ARGS(&device)))) {
        return;
    }

    spdlog::info("[UI] Game swapchain changed ({:p} -> {:p})", static_cast<void*>(g.swapchain), static_cast<void*>(swapchain));

    g.rtv.Reset();
    g.swapchain = swapchain;

    if (device.Get() != g.device.Get()) {
        spdlog::info("[UI] D3D11 device changed, reinitializing DX11 backend");
        ImGui_ImplDX11_Shutdown();
        g.context.Reset();
        g.device = device;
        g.device->GetImmediateContext(&g.context);
        ImGui_ImplDX11_Init(g.device.Get(), g.context.Get());
    }
}

void poll_menu_key() {
    // Polled instead of WM_KEYDOWN so it works no matter how the game reads the keyboard.
    // raw_key_down bypasses our own GetAsyncKeyState hook (which hides keys from the game while the menu is open).
    const bool down = core::input::raw_key_down(VK_INSERT) && GetForegroundWindow() == g.hwnd;

    if (down && !g.insert_was_down) {
        g_menu_open = !g_menu_open;
        core::input::set_blocked(g_menu_open);
        if (g_menu_open) {
            ClipCursor(nullptr);
        }
    }

    g.insert_was_down = down;
}
} // namespace

void on_present(IDXGISwapChain* swapchain) {
    if (g.failed) {
        return;
    }

    if (!g.initialized) {
        if (!initialize(swapchain)) {
            return;
        }
    } else if (swapchain != g.swapchain) {
        adopt_swapchain(swapchain);
        if (swapchain != g.swapchain) {
            return;
        }
    }

    if (g.rtv == nullptr && !create_rtv(swapchain)) {
        return;
    }

    poll_menu_key();

    if (g_on_frame != nullptr) {
        g_on_frame();
    }

    ImGui_ImplDX11_NewFrame();
    {
        core::input::AllowOwnReads allow{};
        ImGui_ImplWin32_NewFrame();
    }
    ImGui::NewFrame();

    ImGui::GetIO().MouseDrawCursor = g_menu_open;

    draw(g_menu_open);

    ImGui::Render();

    // Our RTV on top of the backbuffer; restore whatever the game had bound afterwards.
    ID3D11RenderTargetView* old_rtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ID3D11DepthStencilView* old_dsv{};
    g.context->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, old_rtvs, &old_dsv);

    ID3D11RenderTargetView* rtv = g.rtv.Get();
    g.context->OMSetRenderTargets(1, &rtv, nullptr);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    g.context->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, old_rtvs, old_dsv);
    for (auto* v : old_rtvs) {
        if (v != nullptr) {
            v->Release();
        }
    }
    if (old_dsv != nullptr) {
        old_dsv->Release();
    }
}

void on_pre_resize(IDXGISwapChain* swapchain) {
    // ResizeBuffers fails if any reference to the backbuffer is alive.
    if (g.initialized && swapchain == g.swapchain) {
        g.rtv.Reset();
    }
}

void on_post_resize(IDXGISwapChain*) {
    // RTV is recreated lazily on the next Present.
}

void set_on_frame(void (*fn)()) {
    g_on_frame = fn;
}

bool is_menu_open() {
    return g_menu_open;
}

void install_cursor_hooks() {
    const auto user32 = GetModuleHandleW(L"user32.dll");
    if (user32 == nullptr) {
        spdlog::warn("[UI] user32.dll not loaded, cursor hooks skipped");
        return;
    }

    auto& hooks = core::HookManager::get();
    g_set_cursor_pos = hooks.create_inline("user32!SetCursorPos", reinterpret_cast<void*>(GetProcAddress(user32, "SetCursorPos")),
        reinterpret_cast<void*>(&set_cursor_pos_hook));
    g_clip_cursor = hooks.create_inline("user32!ClipCursor", reinterpret_cast<void*>(GetProcAddress(user32, "ClipCursor")),
        reinterpret_cast<void*>(&clip_cursor_hook));
}
} // namespace nierfw::ui
