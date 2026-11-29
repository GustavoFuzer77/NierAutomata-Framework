#include <atomic>
#include <cstring>
#include <intrin.h>
#include <mutex>

#include <Windows.h>
#include <Unknwn.h>
#include <Xinput.h>

#include <spdlog/spdlog.h>

#include "HookManager.hpp"

#include "InputHooks.hpp"

#pragma intrinsic(_ReturnAddress)

namespace nierfw::core::input {
namespace {
// COM vtable slots (public interfaces, not game data):
// IDirectInput8:        0 QI, 1 AddRef, 2 Release, 3 CreateDevice
// IDirectInputDevice8:  ... 9 GetDeviceState, 10 GetDeviceData
constexpr size_t DINPUT_CREATE_DEVICE = 3;
constexpr size_t DEVICE_GET_DEVICE_STATE = 9;
constexpr size_t DEVICE_GET_DEVICE_DATA = 10;

std::atomic_bool g_blocked{false};
uintptr_t g_game_begin{}, g_game_end{};

safetyhook::InlineHook* g_get_async_key_state{};
safetyhook::InlineHook* g_get_key_state{};
safetyhook::InlineHook* g_xinput_get_state{};
safetyhook::InlineHook* g_create_device{};
safetyhook::InlineHook* g_get_device_state{};
safetyhook::InlineHook* g_get_device_data{};
std::mutex g_dinput_mutex{};

// Logs the first time each API is actually blocked (also what the smoke test checks for).
void note_blocked(std::atomic_bool& once, const char* api) {
    if (!once.exchange(true)) {
        spdlog::info("[Input] menu open: blocking game reads of {}", api);
    }
}

bool from_game(void* return_address) {
    const auto ra = reinterpret_cast<uintptr_t>(return_address);
    return ra >= g_game_begin && ra < g_game_end;
}

bool should_block(void* return_address) {
    return g_blocked.load(std::memory_order_relaxed) && from_game(return_address);
}

SHORT WINAPI get_async_key_state_hook(int vk) {
    static std::atomic_bool once{false};
    if (should_block(_ReturnAddress())) {
        note_blocked(once, "GetAsyncKeyState");
        return 0;
    }
    return g_get_async_key_state->original<decltype(&get_async_key_state_hook)>()(vk);
}

SHORT WINAPI get_key_state_hook(int vk) {
    static std::atomic_bool once{false};
    if (should_block(_ReturnAddress())) {
        note_blocked(once, "GetKeyState");
        return 0;
    }
    return g_get_key_state->original<decltype(&get_key_state_hook)>()(vk);
}

DWORD WINAPI xinput_get_state_hook(DWORD index, XINPUT_STATE* state) {
    static std::atomic_bool once{false};
    const bool block = should_block(_ReturnAddress());
    const auto result = g_xinput_get_state->original<decltype(&xinput_get_state_hook)>()(index, state);

    if (block && result == ERROR_SUCCESS && state != nullptr) {
        note_blocked(once, "XInputGetState");
        // Keep the packet number (connection stays "alive"), report no buttons / centered sticks.
        std::memset(&state->Gamepad, 0, sizeof(state->Gamepad));
    }
    return result;
}

HRESULT WINAPI get_device_state_hook(void* device, DWORD size, void* data) {
    static std::atomic_bool once{false};
    const bool block = should_block(_ReturnAddress());
    const auto hr = g_get_device_state->original<decltype(&get_device_state_hook)>()(device, size, data);

    if (block && SUCCEEDED(hr) && data != nullptr) {
        note_blocked(once, "IDirectInputDevice8::GetDeviceState");
        std::memset(data, 0, size); // no keys / buttons, zero mouse deltas
    }
    return hr;
}

HRESULT WINAPI get_device_data_hook(void* device, DWORD object_size, void* data, DWORD* in_out, DWORD flags) {
    static std::atomic_bool once{false};
    const bool block = should_block(_ReturnAddress());
    const auto hr = g_get_device_data->original<decltype(&get_device_data_hook)>()(device, object_size, data, in_out, flags);

    // data == nullptr is a flush/peek of the buffer count: leave those alone.
    if (block && SUCCEEDED(hr) && data != nullptr && in_out != nullptr) {
        note_blocked(once, "IDirectInputDevice8::GetDeviceData");
        *in_out = 0; // buffered events are consumed but not reported
    }
    return hr;
}

void hook_device(void* device) {
    std::scoped_lock _{g_dinput_mutex};
    if (g_get_device_state != nullptr && g_get_device_data != nullptr) {
        return; // device methods are shared by every device of the dinput8 implementation
    }

    const auto vtable = *reinterpret_cast<void***>(device);
    auto& hooks = HookManager::get();
    if (g_get_device_state == nullptr) {
        g_get_device_state = hooks.create_inline("IDirectInputDevice8::GetDeviceState", vtable[DEVICE_GET_DEVICE_STATE],
            reinterpret_cast<void*>(&get_device_state_hook));
    }
    if (g_get_device_data == nullptr) {
        g_get_device_data = hooks.create_inline("IDirectInputDevice8::GetDeviceData", vtable[DEVICE_GET_DEVICE_DATA],
            reinterpret_cast<void*>(&get_device_data_hook));
    }
}

HRESULT WINAPI create_device_hook(void* self, const GUID& guid, void** device, IUnknown* outer) {
    const auto hr = g_create_device->original<decltype(&create_device_hook)>()(self, guid, device, outer);
    if (SUCCEEDED(hr) && device != nullptr && *device != nullptr) {
        hook_device(*device);
    }
    return hr;
}
} // namespace

void set_blocked(bool blocked) {
    g_blocked = blocked;
}

bool blocked() {
    return g_blocked;
}

bool raw_key_down(int vk) {
    const auto fn = g_get_async_key_state != nullptr ? g_get_async_key_state->original<decltype(&GetAsyncKeyState)>() : &GetAsyncKeyState;
    return (fn(vk) & 0x8000) != 0;
}

void install_hooks() {
    const auto exe = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(exe + reinterpret_cast<const IMAGE_DOS_HEADER*>(exe)->e_lfanew);
    g_game_begin = exe;
    g_game_end = exe + nt->OptionalHeader.SizeOfImage;

    auto& hooks = HookManager::get();

    if (const auto user32 = GetModuleHandleW(L"user32.dll"); user32 != nullptr) {
        g_get_async_key_state = hooks.create_inline("user32!GetAsyncKeyState",
            reinterpret_cast<void*>(GetProcAddress(user32, "GetAsyncKeyState")), reinterpret_cast<void*>(&get_async_key_state_hook));
        g_get_key_state = hooks.create_inline(
            "user32!GetKeyState", reinterpret_cast<void*>(GetProcAddress(user32, "GetKeyState")), reinterpret_cast<void*>(&get_key_state_hook));
    }

    // The game imports XINPUT1_4 (ordinal 2 = XInputGetState); loading it ourselves is harmless.
    if (const auto xinput = LoadLibraryW(L"xinput1_4.dll"); xinput != nullptr) {
        g_xinput_get_state = hooks.create_inline("xinput1_4!XInputGetState", reinterpret_cast<void*>(GetProcAddress(xinput, "XInputGetState")),
            reinterpret_cast<void*>(&xinput_get_state_hook));
    } else {
        spdlog::warn("[Input] xinput1_4.dll not available: gamepad input won't be blocked");
    }
}

void on_dinput_created(void* dinput) {
    std::scoped_lock _{g_dinput_mutex};
    if (g_create_device != nullptr || dinput == nullptr) {
        return;
    }

    const auto vtable = *reinterpret_cast<void***>(dinput);
    g_create_device = HookManager::get().create_inline("IDirectInput8::CreateDevice", vtable[DINPUT_CREATE_DEVICE],
        reinterpret_cast<void*>(&create_device_hook));
}
} // namespace nierfw::core::input
