#pragma once

namespace nierfw::core::input {
// While blocked, input reads made BY THE GAME (caller inside NieRAutomata.exe) see "nothing pressed":
// DirectInput GetDeviceState/GetDeviceData, XInputGetState, GetAsyncKeyState, GetKeyState.
// Reads from our own code (ImGui backend, menu hotkey) are never affected.
void set_blocked(bool blocked);
bool blocked();

// user32 + XInput hooks. Call early (before the game starts reading input).
void install_hooks();

// Called by the dinput8 proxy after the real DirectInput8Create succeeded: hooks CreateDevice, and
// through it GetDeviceState/GetDeviceData of the devices the game creates.
void on_dinput_created(void* dinput);

// Unblocked key state (bypasses our GetAsyncKeyState hook), for the menu hotkey.
bool raw_key_down(int vk);
} // namespace nierfw::core::input
