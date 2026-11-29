// Loader smoke test: exercises dinput8.dll outside the game.
// Creates a real window + D3D11 swapchain, loads the framework DLL, presents frames
// (with a ResizeBuffers in the middle) and calls DirectInput8Create through the proxy.
// Usage: nierfw-smoketest.exe <path to dinput8.dll>
// Output: exit code 0 on success; framework log goes to <this exe dir>/nierframework/log.txt.

#include <cstdio>

#include <Windows.h>
#include <d3d11.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    return DefWindowProcW(h, m, w, l);
}

static void pump() {
    MSG msg{};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) {
        std::printf("usage: nierfw-smoketest <dinput8.dll>\n");
        return 2;
    }

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = wndproc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"nierfw_smoketest";
    RegisterClassExW(&wc);
    const HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"NierFramework smoketest", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 800, 600,
        nullptr, nullptr, wc.hInstance, nullptr);

    // Load the framework first (like the game does at startup), then let the init thread hook DXGI.
    const HMODULE fw = LoadLibraryW(argv[1]);
    if (fw == nullptr) {
        std::printf("FAIL: LoadLibrary (%lu)\n", GetLastError());
        return 1;
    }
    Sleep(1500);

    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 2;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = hwnd;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

    ComPtr<IDXGISwapChain> sc{};
    ComPtr<ID3D11Device> dev{};
    ComPtr<ID3D11DeviceContext> ctx{};
    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &desc, &sc, &dev, nullptr, &ctx);
    if (FAILED(hr)) {
        std::printf("FAIL: D3D11CreateDeviceAndSwapChain 0x%08lX\n", static_cast<unsigned long>(hr));
        return 1;
    }

    for (int i = 0; i < 240; ++i) {
        pump();

        if (i == 120) {
            hr = sc->ResizeBuffers(0, 1024, 768, DXGI_FORMAT_UNKNOWN, 0);
            if (FAILED(hr)) {
                std::printf("FAIL: ResizeBuffers 0x%08lX (a backbuffer reference leaked?)\n", static_cast<unsigned long>(hr));
                return 1;
            }
        }

        hr = sc->Present(1, 0);
        if (FAILED(hr)) {
            std::printf("FAIL: Present 0x%08lX at frame %d\n", static_cast<unsigned long>(hr), i);
            return 1;
        }
    }

    // Proxy export: forwards to System32\dinput8.dll.
    using DI8Create = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, LPVOID*, IUnknown*);
    const auto di8 = reinterpret_cast<DI8Create>(GetProcAddress(fw, "DirectInput8Create"));
    // IID_IDirectInput8W {BF798031-483A-4DA2-AA99-5D64ED369700}
    const GUID iid_di8w{0xBF798031, 0x483A, 0x4DA2, {0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00}};
    IUnknown* di{};
    hr = di8 != nullptr ? di8(GetModuleHandleW(nullptr), 0x0800, iid_di8w, reinterpret_cast<void**>(&di), nullptr) : E_FAIL;
    if (FAILED(hr) || di == nullptr) {
        std::printf("FAIL: DirectInput8Create via proxy 0x%08lX\n", static_cast<unsigned long>(hr));
        return 1;
    }
    di->Release();

    std::printf("OK: 240 presents + 1 resize + DirectInput8Create\n");
    std::fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 0); // skip DLL teardown; the framework is not designed to unload
    return 0;
}
