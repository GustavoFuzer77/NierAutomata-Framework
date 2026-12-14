#include <atomic>
#include <cstring>
#include <intrin.h>
#include <mutex>
#include <string>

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
uintptr_t g_self_begin{}, g_self_end{}; // this framework's own module (dinput8.dll)
thread_local int t_allow_depth = 0;     // > 0 inside an AllowOwnReads scope

safetyhook::InlineHook* g_get_async_key_state{};
safetyhook::InlineHook* g_get_key_state{};
safetyhook::InlineHook* g_xinput_get_state{};
safetyhook::InlineHook* g_create_device{};
safetyhook::InlineHook* g_get_device_state{};
safetyhook::InlineHook* g_get_device_data{};
std::mutex g_dinput_mutex{};

std::string module_name_of(uintptr_t address) {
    HMODULE module{};
    wchar_t path[MAX_PATH]{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(address), &module) ||
        GetModuleFileNameW(module, path, MAX_PATH) == 0) {
        return "<unknown>";
    }
    const std::wstring w{path};
    const auto name = w.substr(w.find_last_of(L"\\/") + 1);
    std::string out{};
    for (const auto c : name) {
        out.push_back(c < 0x80 ? static_cast<char>(c) : '?'); // module names are ASCII in practice
    }
    return out;
}

// Logs the first time each API is actually blocked (also what the smoke test checks for), with the caller's module:
// hooks of other software (e.g. the Steam overlay) sit between the game and ours, so the caller isn't always the exe.
void note_blocked(std::atomic_bool& once, const char* api, void* return_address) {
    if (!once.exchange(true)) {
        const auto ra = reinterpret_cast<uintptr_t>(return_address);
        const bool exe = ra >= g_game_begin && ra < g_game_end;
        spdlog::info("[Input] menu open: blocking game reads of {} (caller: {})", api, exe ? "game exe" : module_name_of(ra));
    }
}

bool from_self(void* return_address) {
    const auto ra = reinterpret_cast<uintptr_t>(return_address);
    return ra >= g_self_begin && ra < g_self_end;
}

// While the menu is open every read is hidden except our own (ImGui, the Insert hotkey). Checking for "called from the
// exe" is not enough: the Steam overlay hooks the same functions and calls ours from its own module.
bool should_block(void* return_address) {
    return g_blocked.load(std::memory_order_relaxed) && t_allow_depth == 0 && !from_self(return_address);
}

SHORT WINAPI get_async_key_state_hook(int vk) {
    static std::atomic_bool once{false};
    if (should_block(_ReturnAddress())) {
        note_blocked(once, "GetAsyncKeyState", _ReturnAddress());
        return 0;
    }
    return g_get_async_key_state->original<decltype(&get_async_key_state_hook)>()(vk);
}

SHORT WINAPI get_key_state_hook(int vk) {
    static std::atomic_bool once{false};
    if (should_block(_ReturnAddress())) {
        note_blocked(once, "GetKeyState", _ReturnAddress());
        return 0;
    }
    return g_get_key_state->original<decltype(&get_key_state_hook)>()(vk);
}

DWORD WINAPI xinput_get_state_hook(DWORD index, XINPUT_STATE* state) {
    static std::atomic_bool once{false};
    void* const caller = _ReturnAddress();
    const bool block = should_block(caller);
    const auto result = g_xinput_get_state->original<decltype(&xinput_get_state_hook)>()(index, state);

    if (block && result == ERROR_SUCCESS && state != nullptr) {
        note_blocked(once, "XInputGetState", caller);
        // Keep the packet number (connection stays "alive"), report no buttons / centered sticks.
        std::memset(&state->Gamepad, 0, sizeof(state->Gamepad));
    }
    return result;
}

HRESULT WINAPI get_device_state_hook(void* device, DWORD size, void* data) {
    static std::atomic_bool once{false};
    void* const caller = _ReturnAddress();
    const bool block = should_block(caller);
    const auto hr = g_get_device_state->original<decltype(&get_device_state_hook)>()(device, size, data);

    if (block && SUCCEEDED(hr) && data != nullptr) {
        note_blocked(once, "IDirectInputDevice8::GetDeviceState", caller);
        std::memset(data, 0, size); // no keys / buttons, zero mouse deltas
    }
    return hr;
}

HRESULT WINAPI get_device_data_hook(void* device, DWORD object_size, void* data, DWORD* in_out, DWORD flags) {
    static std::atomic_bool once{false};
    void* const caller = _ReturnAddress();
    const bool block = should_block(caller);
    const auto hr = g_get_device_data->original<decltype(&get_device_data_hook)>()(device, object_size, data, in_out, flags);

    // data == nullptr is a flush/peek of the buffer count: leave those alone.
    if (block && SUCCEEDED(hr) && data != nullptr && in_out != nullptr) {
        note_blocked(once, "IDirectInputDevice8::GetDeviceData", caller);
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
    if (g_blocked.exchange(blocked) != blocked) {
        spdlog::debug("[Input] game input {}", blocked ? "blocked (menu open)" : "unblocked");
    }
}

AllowOwnReads::AllowOwnReads() {
    ++t_allow_depth;
}

AllowOwnReads::~AllowOwnReads() {
    --t_allow_depth;
}

bool blocked() {
    return g_blocked;
}

bool raw_key_down(int vk) {
    const auto fn = g_get_async_key_state != nullptr ? g_get_async_key_state->original<decltype(&GetAsyncKeyState)>() : &GetAsyncKeyState;
    return (fn(vk) & 0x8000) != 0;
}

namespace {
using XInputGetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
std::atomic<uint64_t> g_next_probe[XUSER_MAX_COUNT]{}; // GetTickCount64 before which an empty slot isn't probed again

XInputGetStateFn xinput_get_state() {
    if (g_xinput_get_state != nullptr) {
        return g_xinput_get_state->original<XInputGetStateFn>();
    }
    static const auto fn = [] {
        const auto xinput = LoadLibraryW(L"xinput1_4.dll");
        return xinput != nullptr ? reinterpret_cast<XInputGetStateFn>(GetProcAddress(xinput, "XInputGetState")) : nullptr;
    }();
    return fn;
}
} // namespace

bool read_gamepad(int index, gamepad::Raw& out) {
    out = {};
    if (index < 0 || index >= static_cast<int>(XUSER_MAX_COUNT)) {
        return false;
    }
    const auto now = GetTickCount64();
    if (now < g_next_probe[index].load(std::memory_order_relaxed)) {
        return false;
    }
    const auto fn = xinput_get_state();
    if (fn == nullptr) {
        return false;
    }
    XINPUT_STATE state{};
    if (fn(static_cast<DWORD>(index), &state) != ERROR_SUCCESS) {
        g_next_probe[index].store(now + 1000, std::memory_order_relaxed);
        return false;
    }
    const auto& g = state.Gamepad;
    out = gamepad::Raw{g.wButtons, g.bLeftTrigger, g.bRightTrigger, g.sThumbLX, g.sThumbLY, g.sThumbRX, g.sThumbRY};
    return true;
}

int first_connected_gamepad() {
    gamepad::Raw raw{};
    for (int i = 0; i < static_cast<int>(XUSER_MAX_COUNT); ++i) {
        if (read_gamepad(i, raw)) {
            return i;
        }
    }
    return -1;
}

void install_hooks() {
    const auto exe = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(exe + reinterpret_cast<const IMAGE_DOS_HEADER*>(exe)->e_lfanew);
    g_game_begin = exe;
    g_game_end = exe + nt->OptionalHeader.SizeOfImage;

    HMODULE self{};
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&install_hooks), &self)) {
        const auto base = reinterpret_cast<uintptr_t>(self);
        const auto self_nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
        g_self_begin = base;
        g_self_end = base + self_nt->OptionalHeader.SizeOfImage;
    }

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
