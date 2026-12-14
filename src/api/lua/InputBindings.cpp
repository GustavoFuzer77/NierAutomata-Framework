#include <format>
#include <string>
#include <vector>

#include <Windows.h>

#include "core/Gamepad.hpp"
#include "core/InputHooks.hpp"
#include "core/Keys.hpp"
#include "ui/Renderer.hpp"

#include "InputBindings.hpp"

namespace nierfw::lua {
namespace {
namespace gp = core::gamepad;
namespace kb = core::keys;

bool is_pad_button(std::string_view name) {
    if (name == "lt" || name == "rt") {
        return true;
    }
    for (const auto& b : gp::buttons) {
        if (b.name == name) {
            return true;
        }
    }
    return false;
}

std::string check_pad_button(const std::string& name, const char* fn) {
    if (!is_pad_button(name)) {
        throw sol::error{std::format("{}: unknown gamepad button '{}' (use nier.gamepad.A, nier.gamepad.L3, ...)", fn, name)};
    }
    return name;
}

// Key argument: a number (nier.keys.X) or a key name ("F9").
int32_t key_arg(const sol::object& key, const char* fn) {
    if (key.is<int32_t>()) {
        return key.as<int32_t>();
    }
    if (key.is<std::string>()) {
        if (const auto vk = kb::value_of(key.as<std::string>())) {
            return *vk;
        }
        throw sol::error{std::format("{}: unknown key '{}' (use nier.keys.F9, nier.keys.SPACE, ...)", fn, key.as<std::string>())};
    }
    throw sol::error{std::format("{}: expected a key (nier.keys.X) or a key name", fn)};
}

// Keys only count while the game window is in front (GetAsyncKeyState sees the whole desktop).
bool game_in_foreground() {
    DWORD pid{};
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

sol::table pad_table(sol::state_view lua, int index, const gp::Raw& raw) {
    const auto l = gp::stick(raw.lx, raw.ly, gp::left_deadzone);
    const auto r = gp::stick(raw.rx, raw.ry, gp::right_deadzone);
    auto buttons = lua.create_table();
    for (const auto& b : gp::buttons) {
        buttons[std::string{b.name}] = (raw.buttons & b.bit) != 0;
    }
    buttons["lt"] = gp::held(raw, "lt");
    buttons["rt"] = gp::held(raw, "rt");
    auto t = lua.create_table();
    t["index"] = index;
    t["left"] = lua.create_table_with("x", l.x, "y", l.y);
    t["right"] = lua.create_table_with("x", r.x, "y", r.y);
    t["lt"] = gp::trigger(raw.lt);
    t["rt"] = gp::trigger(raw.rt);
    t["buttons"] = buttons;
    t["raw"] = raw.buttons;
    return t;
}

// index nil = first connected. false = no controller.
bool read_pad(sol::optional<int> index, int& out_index, gp::Raw& raw) {
    out_index = index ? *index : core::input::first_connected_gamepad();
    return out_index >= 0 && core::input::read_gamepad(out_index, raw);
}
} // namespace

void bind_input(sol::state& lua, sol::table nier) {
    // ---- nier.keys: nier.keys.F9, nier.keys.SPACE, nier.keys["1"] ... + nier.keys.name(key)
    auto keys = lua.create_table();
    for (const auto& k : kb::keys) {
        keys[std::string{k.name}] = k.value;
    }
    // "F9" for nier.keys.F9 (UIs, logs); nil for keys without a name.
    keys["name"] = [](int32_t vk) -> sol::optional<std::string> {
        const auto n = kb::name_of(vk);
        return n ? sol::optional<std::string>{std::string{*n}} : sol::nullopt;
    };
    nier["keys"] = keys;

    // ---- nier.input: keyboard state + window message names
    auto input = lua.create_table();
    auto msg = lua.create_table();
    for (const auto& m : kb::messages) {
        msg[std::string{m.name}] = m.value;
    }
    input["msg"] = msg; // nier.on_input(function(msg, key) if msg == nier.input.msg.KEY_DOWN and key == nier.keys.F9 ...)

    // nier.input.key_down(nier.keys.W) -> held now (game window in front). Any thread, also while the menu is open.
    input["key_down"] = [](const sol::object& key) {
        const int32_t vk = key_arg(key, "nier.input.key_down");
        return game_in_foreground() && core::input::raw_key_down(vk);
    };
    nier["input"] = input;

    // ---- nier.gamepad: controller (XInput) + button constants
    auto gamepad = lua.create_table();
    for (const auto& a : gp::aliases) {
        gamepad[std::string{a.alias}] = std::string{a.button};
    }

    // nier.gamepad.get([index]) -> table or nil (no controller). index 0..3; nil = the first connected one.
    // { index, left = {x, y}, right = {x, y} (-1..1, y up, deadzone applied), lt, rt (0..1),
    //   buttons = { [nier.gamepad.A] = bool, ... }, raw = XInput button bits }
    gamepad["get"] = [](sol::optional<int> index, sol::this_state ts) -> sol::object {
        sol::state_view lua{ts};
        int i{};
        gp::Raw raw{};
        if (!read_pad(index, i, raw)) {
            return sol::make_object(lua, sol::lua_nil);
        }
        return pad_table(lua, i, raw);
    };

    // nier.gamepad.down(nier.gamepad.L3) or down({nier.gamepad.L3, nier.gamepad.R3}) (all held = a combo) [, index]
    gamepad["down"] = [](const sol::object& which, sol::optional<int> index) {
        std::vector<std::string> names{};
        if (which.is<std::string>()) {
            names.push_back(check_pad_button(which.as<std::string>(), "nier.gamepad.down"));
        } else if (which.is<sol::table>()) {
            for (const auto& [_, v] : which.as<sol::table>()) {
                if (!v.is<std::string>()) {
                    throw sol::error{"nier.gamepad.down: the table must hold buttons (nier.gamepad.A, ...)"};
                }
                names.push_back(check_pad_button(v.as<std::string>(), "nier.gamepad.down"));
            }
        } else {
            throw sol::error{"nier.gamepad.down: expected a button (nier.gamepad.A) or a table of buttons"};
        }
        int i{};
        gp::Raw raw{};
        if (names.empty() || !read_pad(index, i, raw)) {
            return false;
        }
        for (const auto& n : names) {
            if (!gp::held(raw, n)) {
                return false;
            }
        }
        return true;
    };

    // Every button in a fixed order (for "press a button" binding UIs).
    gamepad["buttons"] = [](sol::this_state ts) {
        sol::state_view lua{ts};
        auto t = lua.create_table();
        int n = 0;
        for (const auto& b : gp::buttons) {
            t[++n] = std::string{b.name};
        }
        t[++n] = "lt";
        t[++n] = "rt";
        return t;
    };

    // Label for UIs: nier.gamepad.name(nier.gamepad.L3) -> "L3".
    gamepad["name"] = [](const std::string& button) { return std::string{gp::label(button)}; };
    nier["gamepad"] = gamepad;

    // Whether the NierFramework menu (Insert) is open; the game sees no input meanwhile.
    nier["is_menu_open"] = [] { return ui::is_menu_open(); };
}
} // namespace nierfw::lua
