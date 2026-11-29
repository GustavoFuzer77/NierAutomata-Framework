// dinput8.dll proxy: every export forwards to the real System32 DLL.
// Pattern adapted from AutomataMP's DllMain.cpp (MIT, (c) 2022 praydog).

#include <mutex>
#include <string>

#include <Windows.h>
#include <Unknwn.h>

#include "Dinput8Proxy.hpp"
#include "core/InputHooks.hpp"

namespace nierfw::loader {
namespace {
std::once_flag g_load_once{};
HMODULE g_original{};

[[noreturn]] void fail(const wchar_t* why) {
    MessageBoxW(nullptr, why, L"NierFramework", MB_ICONERROR | MB_OK);
    ExitProcess(1);
}

FARPROC get_original(const char* name) {
    const auto mod = load_original_dinput8();
    const auto fn = mod != nullptr ? GetProcAddress(mod, name) : nullptr;

    if (fn == nullptr) {
        fail(L"Unable to resolve an export of the original dinput8.dll.");
    }

    return fn;
}
} // namespace

HMODULE load_original_dinput8() {
    std::call_once(g_load_once, [] {
        wchar_t sysdir[MAX_PATH]{};

        if (GetSystemDirectoryW(sysdir, MAX_PATH) == 0) {
            return;
        }

        // Absolute path, so we never load ourselves back.
        g_original = LoadLibraryW((std::wstring{sysdir} + L"\\dinput8.dll").c_str());
    });

    return g_original;
}
} // namespace nierfw::loader

using nierfw::loader::get_original;

// Signatures use plain types so we don't need <dinput.h> (which would clash with these names).
extern "C" {
HRESULT WINAPI nierfw_DirectInput8Create(HINSTANCE inst, DWORD version, const IID& riid, LPVOID* out, IUnknown* outer) {
    using Fn = HRESULT(WINAPI*)(HINSTANCE, DWORD, const IID&, LPVOID*, IUnknown*);
    const auto hr = reinterpret_cast<Fn>(get_original("DirectInput8Create"))(inst, version, riid, out, outer);

    // Hook the devices the game creates so input can be blocked while the menu is open.
    if (SUCCEEDED(hr) && out != nullptr && *out != nullptr) {
        nierfw::core::input::on_dinput_created(*out);
    }
    return hr;
}

HRESULT WINAPI nierfw_DllCanUnloadNow() {
    using Fn = HRESULT(WINAPI*)();
    return reinterpret_cast<Fn>(get_original("DllCanUnloadNow"))();
}

HRESULT WINAPI nierfw_DllGetClassObject(const CLSID& clsid, const IID& riid, LPVOID* out) {
    using Fn = HRESULT(WINAPI*)(const CLSID&, const IID&, LPVOID*);
    return reinterpret_cast<Fn>(get_original("DllGetClassObject"))(clsid, riid, out);
}

HRESULT WINAPI nierfw_DllRegisterServer() {
    using Fn = HRESULT(WINAPI*)();
    return reinterpret_cast<Fn>(get_original("DllRegisterServer"))();
}

HRESULT WINAPI nierfw_DllUnregisterServer() {
    using Fn = HRESULT(WINAPI*)();
    return reinterpret_cast<Fn>(get_original("DllUnregisterServer"))();
}

// Returns a pointer to the c_dfDIJoystick data format.
const void* WINAPI nierfw_GetdfDIJoystick() {
    using Fn = const void*(WINAPI*)();
    return reinterpret_cast<Fn>(get_original("GetdfDIJoystick"))();
}
}
