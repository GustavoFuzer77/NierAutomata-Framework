#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

// Names for keyboard / mouse keys (Win32 virtual-key codes, public Windows values) and window input messages, so
// scripts write nier.keys.F9 / nier.input.msg.KEY_DOWN instead of numbers. nierfw-tests checks them against <Windows.h>.
namespace nierfw::core::keys {
struct Named {
    std::string_view name;
    int32_t value;
};

// First name of a value = the one keys::name_of returns (aliases come after it).
inline constexpr Named keys[] = {
    // mouse buttons
    {"MOUSE_LEFT", 0x01}, {"MOUSE_RIGHT", 0x02}, {"MOUSE_MIDDLE", 0x04}, {"MOUSE_X1", 0x05}, {"MOUSE_X2", 0x06},
    // editing / control
    {"BACKSPACE", 0x08}, {"TAB", 0x09}, {"ENTER", 0x0D}, {"SHIFT", 0x10}, {"CTRL", 0x11}, {"ALT", 0x12},
    {"PAUSE", 0x13}, {"CAPS_LOCK", 0x14}, {"ESC", 0x1B}, {"SPACE", 0x20}, {"PAGE_UP", 0x21}, {"PAGE_DOWN", 0x22},
    {"END", 0x23}, {"HOME", 0x24}, {"LEFT", 0x25}, {"UP", 0x26}, {"RIGHT", 0x27}, {"DOWN", 0x28},
    {"PRINT_SCREEN", 0x2C}, {"INSERT", 0x2D}, {"DELETE", 0x2E},
    // digits (nier.keys["1"] or nier.keys.D1)
    {"0", 0x30}, {"1", 0x31}, {"2", 0x32}, {"3", 0x33}, {"4", 0x34}, {"5", 0x35}, {"6", 0x36}, {"7", 0x37}, {"8", 0x38},
    {"9", 0x39},
    // letters
    {"A", 0x41}, {"B", 0x42}, {"C", 0x43}, {"D", 0x44}, {"E", 0x45}, {"F", 0x46}, {"G", 0x47}, {"H", 0x48}, {"I", 0x49},
    {"J", 0x4A}, {"K", 0x4B}, {"L", 0x4C}, {"M", 0x4D}, {"N", 0x4E}, {"O", 0x4F}, {"P", 0x50}, {"Q", 0x51}, {"R", 0x52},
    {"S", 0x53}, {"T", 0x54}, {"U", 0x55}, {"V", 0x56}, {"W", 0x57}, {"X", 0x58}, {"Y", 0x59}, {"Z", 0x5A},
    {"LWIN", 0x5B}, {"RWIN", 0x5C}, {"MENU", 0x5D},
    // numpad
    {"NUM_0", 0x60}, {"NUM_1", 0x61}, {"NUM_2", 0x62}, {"NUM_3", 0x63}, {"NUM_4", 0x64}, {"NUM_5", 0x65}, {"NUM_6", 0x66},
    {"NUM_7", 0x67}, {"NUM_8", 0x68}, {"NUM_9", 0x69}, {"NUM_MULTIPLY", 0x6A}, {"NUM_PLUS", 0x6B}, {"NUM_MINUS", 0x6D},
    {"NUM_PERIOD", 0x6E}, {"NUM_DIVIDE", 0x6F},
    // function keys
    {"F1", 0x70}, {"F2", 0x71}, {"F3", 0x72}, {"F4", 0x73}, {"F5", 0x74}, {"F6", 0x75}, {"F7", 0x76}, {"F8", 0x77},
    {"F9", 0x78}, {"F10", 0x79}, {"F11", 0x7A}, {"F12", 0x7B}, {"F13", 0x7C}, {"F14", 0x7D}, {"F15", 0x7E},
    {"F16", 0x7F}, {"F17", 0x80}, {"F18", 0x81}, {"F19", 0x82}, {"F20", 0x83}, {"F21", 0x84}, {"F22", 0x85},
    {"F23", 0x86}, {"F24", 0x87},
    {"NUM_LOCK", 0x90}, {"SCROLL_LOCK", 0x91},
    // left / right modifiers (GetAsyncKeyState only: window messages report SHIFT / CTRL / ALT)
    {"LSHIFT", 0xA0}, {"RSHIFT", 0xA1}, {"LCTRL", 0xA2}, {"RCTRL", 0xA3}, {"LALT", 0xA4}, {"RALT", 0xA5},
    // punctuation (US layout positions)
    {"SEMICOLON", 0xBA}, {"EQUALS", 0xBB}, {"COMMA", 0xBC}, {"MINUS", 0xBD}, {"PERIOD", 0xBE}, {"SLASH", 0xBF},
    {"GRAVE", 0xC0}, {"LBRACKET", 0xDB}, {"BACKSLASH", 0xDC}, {"RBRACKET", 0xDD}, {"APOSTROPHE", 0xDE},
    // aliases
    {"ESCAPE", 0x1B}, {"RETURN", 0x0D}, {"CONTROL", 0x11}, {"PAGEUP", 0x21}, {"PAGEDOWN", 0x22}, {"DEL", 0x2E},
    {"INS", 0x2D}, {"D0", 0x30}, {"D1", 0x31}, {"D2", 0x32}, {"D3", 0x33}, {"D4", 0x34}, {"D5", 0x35}, {"D6", 0x36},
    {"D7", 0x37}, {"D8", 0x38}, {"D9", 0x39},
};

// Window messages nier.on_input receives (WM_*).
inline constexpr Named messages[] = {
    {"KEY_DOWN", 0x0100}, {"KEY_UP", 0x0101}, {"CHAR", 0x0102}, {"SYS_KEY_DOWN", 0x0104}, {"SYS_KEY_UP", 0x0105},
    {"MOUSE_MOVE", 0x0200}, {"LBUTTON_DOWN", 0x0201}, {"LBUTTON_UP", 0x0202}, {"RBUTTON_DOWN", 0x0204},
    {"RBUTTON_UP", 0x0205}, {"MBUTTON_DOWN", 0x0207}, {"MBUTTON_UP", 0x0208}, {"MOUSE_WHEEL", 0x020A},
    {"XBUTTON_DOWN", 0x020B}, {"XBUTTON_UP", 0x020C},
};

inline std::optional<std::string_view> name_of(int32_t vk) {
    for (const auto& k : keys) {
        if (k.value == vk) {
            return k.name;
        }
    }
    return std::nullopt;
}

inline std::optional<int32_t> value_of(std::string_view name) {
    for (const auto& k : keys) {
        if (k.name == name) {
            return k.value;
        }
    }
    return std::nullopt;
}
} // namespace nierfw::core::keys
