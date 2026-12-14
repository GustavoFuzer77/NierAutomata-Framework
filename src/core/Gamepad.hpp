#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

// Gamepad (XInput) state for mods. Reading: core::input::read_gamepad (InputHooks). Normalization here is pure (no
// Windows calls) so nierfw-tests can check it. Deadzones = the XInput SDK's recommended values (XINPUT_GAMEPAD_*).
namespace nierfw::core::gamepad {
inline constexpr int left_deadzone = 7849;  // XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE
inline constexpr int right_deadzone = 8689; // XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE
inline constexpr int trigger_threshold = 30; // XINPUT_GAMEPAD_TRIGGER_THRESHOLD

// Raw XINPUT_GAMEPAD fields.
struct Raw {
    uint16_t buttons{};
    uint8_t lt{}, rt{};
    int16_t lx{}, ly{}, rx{}, ry{};
};

struct Stick {
    float x{}, y{}; // -1..1, y up; inside the deadzone = 0, the rest rescaled so the edge of the deadzone is 0
};

// Radial deadzone: the stick's length below `deadzone` is 0, above it is rescaled to 0..1 keeping the direction.
inline Stick stick(int16_t x, int16_t y, int deadzone) {
    const float fx = x, fy = y;
    const float len = std::sqrt(fx * fx + fy * fy);
    if (len <= static_cast<float>(deadzone)) {
        return {};
    }
    const float mag = std::min((len - deadzone) / (32767.0f - deadzone), 1.0f);
    return {fx / len * mag, fy / len * mag};
}

// 0..1, 0 below the threshold.
inline float trigger(uint8_t v) {
    if (v <= trigger_threshold) {
        return 0.0f;
    }
    return static_cast<float>(v - trigger_threshold) / (255.0f - trigger_threshold);
}

// Button names (Xbox layout; XINPUT_GAMEPAD_* bits, public SDK values). "lt"/"rt" are the triggers past half.
struct Button {
    std::string_view name;
    uint16_t bit;
};
inline constexpr Button buttons[] = {
    {"up", 0x0001}, {"down", 0x0002}, {"left", 0x0004}, {"right", 0x0008}, {"start", 0x0010}, {"back", 0x0020},
    {"ls", 0x0040}, {"rs", 0x0080},   {"lb", 0x0100},   {"rb", 0x0200},    {"a", 0x1000},     {"b", 0x2000},
    {"x", 0x4000},  {"y", 0x8000},
};
inline constexpr float trigger_pressed = 0.5f; // "lt"/"rt" count as pressed buttons past this

// Constants scripts use (nier.gamepad.L3 ...): Xbox and PlayStation names for the same button. Value = button name.
struct Alias {
    std::string_view alias;
    std::string_view button;
};
inline constexpr Alias aliases[] = {
    {"A", "a"},          {"CROSS", "a"},       {"B", "b"},          {"CIRCLE", "b"},     {"X", "x"},
    {"SQUARE", "x"},     {"Y", "y"},           {"TRIANGLE", "y"},   {"LB", "lb"},        {"L1", "lb"},
    {"RB", "rb"},        {"R1", "rb"},         {"LT", "lt"},        {"L2", "lt"},        {"RT", "rt"},
    {"R2", "rt"},        {"LS", "ls"},         {"L3", "ls"},        {"RS", "rs"},        {"R3", "rs"},
    {"BACK", "back"},    {"VIEW", "back"},     {"SELECT", "back"},  {"SHARE", "back"},   {"START", "start"},
    {"MENU", "start"},   {"OPTIONS", "start"}, {"DPAD_UP", "up"},   {"DPAD_DOWN", "down"}, {"DPAD_LEFT", "left"},
    {"DPAD_RIGHT", "right"},
};

// Label for UIs ("ls" -> "L3"); the name itself for unknown ones.
inline std::string_view label(std::string_view button) {
    constexpr Alias labels[] = {
        {"a", "A"}, {"b", "B"}, {"x", "X"}, {"y", "Y"}, {"lb", "LB"}, {"rb", "RB"}, {"lt", "LT"}, {"rt", "RT"},
        {"ls", "L3"}, {"rs", "R3"}, {"back", "Back"}, {"start", "Start"}, {"up", "D-pad up"}, {"down", "D-pad down"},
        {"left", "D-pad left"}, {"right", "D-pad right"},
    };
    for (const auto& l : labels) {
        if (l.alias == button) {
            return l.button;
        }
    }
    return button;
}

// Whether `name` (a button name, "lt" or "rt") is held in `raw`. Unknown names are never held.
inline bool held(const Raw& raw, std::string_view name) {
    if (name == "lt") {
        return trigger(raw.lt) >= trigger_pressed;
    }
    if (name == "rt") {
        return trigger(raw.rt) >= trigger_pressed;
    }
    for (const auto& b : buttons) {
        if (b.name == name) {
            return (raw.buttons & b.bit) != 0;
        }
    }
    return false;
}
} // namespace nierfw::core::gamepad
