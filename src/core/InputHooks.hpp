#pragma once

namespace nierfw::core::input {
// While blocked, input reads see "nothing pressed": DirectInput GetDeviceState/GetDeviceData, XInputGetState,
// GetAsyncKeyState, GetKeyState. Every caller is blocked except this module and code inside an AllowOwnReads scope
// (the game's reads can reach our hooks through other hooks, e.g. the Steam overlay, so "caller is the exe" is not
// a reliable test).
void set_blocked(bool blocked);
bool blocked();

// user32 + XInput hooks. Call early (before the game starts reading input).
void install_hooks();

// Called by the dinput8 proxy after the real DirectInput8Create succeeded: hooks CreateDevice, and
// through it GetDeviceState/GetDeviceData of the devices the game creates.
void on_dinput_created(void* dinput);

// RAII: input reads made on this thread while it lives are never blocked (wrap the ImGui Win32 backend calls).
class AllowOwnReads {
public:
    AllowOwnReads();
    ~AllowOwnReads();
    AllowOwnReads(const AllowOwnReads&) = delete;
    AllowOwnReads& operator=(const AllowOwnReads&) = delete;
};

// Unblocked key state (bypasses our GetAsyncKeyState hook), for the menu hotkey.
bool raw_key_down(int vk);
} // namespace nierfw::core::input
