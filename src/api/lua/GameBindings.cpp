#include <algorithm>
#include <format>

#include "core/GameThread.hpp"
#include "sdk/GameState.hpp"
#include "sdk/GameText.hpp"
#include "sdk/ScriptCatalog.hpp"

#include "GameBindings.hpp"
#include "LuaUtil.hpp"

namespace nierfw::lua {
namespace {
sdk::game::FlagGroup group_or_throw(const std::string& name) {
    const auto g = sdk::game::parse_group(name);
    if (!g) {
        throw sol::error{std::format("unknown flag group '{}' (use \"STA\", \"STP\", \"GAME\" or \"DISP\")", name)};
    }
    return *g;
}

const char* type_name(sdk::script::Type t) {
    using sdk::script::Type;
    switch (t) {
    case Type::Void: return "void";
    case Type::Bool: return "boolean";
    case Type::Int32:
    case Type::UInt32:
    case Type::Int64:
    case Type::UInt64:
    case Type::Enum: return "integer";
    case Type::Float:
    case Type::Double: return "number";
    case Type::Vec4Ref: return "vector";
    default: return "unsupported";
    }
}

sol::table describe(const sdk::script::Function& f, sol::state_view lua) {
    auto t = lua.create_table();
    t["name"] = f.name;
    t["signature"] = f.display();
    t["owner"] = f.parsed ? f.sig.owner : "";
    t["on_entity"] = f.on_entity;
    t["callable"] = f.callable() && f.on_entity;
    auto args = lua.create_table();
    for (size_t i = 0; i < f.sig.args.size(); ++i) {
        args[i + 1] = type_name(f.sig.args[i].type);
    }
    t["args"] = args;
    t["returns"] = type_name(f.sig.ret.type);
    return t;
}
} // namespace

void bind_game(sol::state& lua, sol::table nier) {
    auto game = lua.create_table();

    // true while a level/area is loading; nil if unavailable.
    game["is_loading"] = []() -> sol::optional<bool> {
        const auto v = sdk::game::is_loading();
        return v ? sol::optional<bool>{*v} : sol::nullopt;
    };

    // Place the player is in: id, name (as the loading screen shows it, game language; nil if none). nil if unavailable.
    // Any thread.
    game["location"] = [](sol::this_state ts) -> std::tuple<sol::object, sol::object> {
        sol::state_view lua{ts};
        const auto id = sdk::game::location();
        if (!id) {
            return {sol::make_object(lua, sol::lua_nil), sol::make_object(lua, sol::lua_nil)};
        }
        const auto name = sdk::text::location_name(*id);
        return {sol::make_object(lua, *id), name ? sol::make_object(lua, *name) : sol::make_object(lua, sol::lua_nil)};
    };
    // Name of any location id (0..210), or nil.
    game["location_name"] = [](int32_t id, sol::this_state ts) -> sol::object {
        const auto name = sdk::text::location_name(id);
        return name ? sol::make_object(ts, *name) : sol::make_object(ts, sol::lua_nil);
    };

    // true while the pause menu is open (incl. auto-pause on focus loss); nil if unavailable.
    game["is_paused"] = []() -> sol::optional<bool> {
        const auto v = sdk::game::is_paused();
        return v ? sol::optional<bool>{*v} : sol::nullopt;
    };

    // Character speed = speed category 0 (1.0 = normal): player and enemies; camera/world unaffected. nil if unavailable.
    game["get_speed"] = []() -> sol::optional<float> {
        const auto v = sdk::game::speed();
        return v ? sol::optional<float>{*v} : sol::nullopt;
    };
    // nier.game.set_speed(0.5) -- game thread only (nier.on_update); range [0.05, 4.0]. Stays until changed.
    game["set_speed"] = [](float value) {
        require_game_thread("nier.game.set_speed");
        if (!(value >= sdk::game::MIN_SPEED && value <= sdk::game::MAX_SPEED)) {
            throw sol::error{std::format("nier.game.set_speed: value must be between {} and {}", sdk::game::MIN_SPEED, sdk::game::MAX_SPEED)};
        }
        if (!sdk::game::set_speed(value)) {
            throw sol::error{"nier.game.set_speed: speed manager unavailable (SpeedManager anchor)"};
        }
    };

    // Clearer names for the same thing (get_speed / set_speed stay as aliases).
    game["get_character_speed"] = game["get_speed"];
    game["set_character_speed"] = game["set_speed"];

    // nier.game.flag("STP", 176) -> boolean (nil if unavailable / out of range)
    game["flag"] = [](const std::string& group, uint32_t bit) -> sol::optional<bool> {
        const auto v = sdk::game::flag(group_or_throw(group), bit);
        return v ? sol::optional<bool>{*v} : sol::nullopt;
    };

    // nier.game.flags("GAME") -> array of set bit indices
    game["flags"] = [](const std::string& group, sol::this_state ts) {
        sol::state_view lua{ts};
        auto t = lua.create_table();
        int i = 1;
        for (const auto b : sdk::game::set_flags(group_or_throw(group))) {
            t[i++] = b;
        }
        return t;
    };

    // nier.game.set_flag("DISP", n, true) -- game thread only; same as the game's MiscState.<GROUP>_ON/OFF.
    game["set_flag"] = [](const std::string& group, uint32_t bit, bool on) {
        const auto g = group_or_throw(group);
        if (bit >= sdk::game::group_bits(g)) {
            throw sol::error{std::format("set_flag: bit {} out of range for {} (0..{})", bit, group, sdk::game::group_bits(g) - 1)};
        }
        if (!sdk::game::set_flag(g, bit, on)) {
            throw sol::error{"set_flag: must be called on the game thread (on_update) with the GameFlags anchor resolved"};
        }
    };

    // Bit numbers observed live (see sdk/GameState.hpp).
    auto known = lua.create_table();
    known["STP_LOADING"] = sdk::game::known::STP_LOADING;
    known["GAME_TALKING"] = sdk::game::known::GAME_TALKING;
    game["known"] = known;

    nier["game"] = game;

    auto script = lua.create_table();

    // nier.script.list([filter]) -> array of { name, signature, owner, on_entity, callable, args, returns }
    // filter: case-insensitive substring of the name.
    script["list"] = [](sol::optional<std::string> filter, sol::this_state ts) {
        sol::state_view lua{ts};
        auto out = lua.create_table();
        const auto cat = sdk::script::catalog();
        if (!cat) {
            return out;
        }
        auto lower = [](std::string s) {
            std::ranges::transform(s, s.begin(), [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
            return s;
        };
        const auto f = filter ? lower(*filter) : std::string{};
        int i = 1;
        for (const auto& fn : *cat) {
            if (f.empty() || lower(fn.name).find(f) != std::string::npos) {
                out[i++] = describe(fn, lua);
            }
        }
        return out;
    };

    // nier.script.get(name) -> description table or nil
    script["get"] = [](const std::string& name, sol::this_state ts) -> sol::object {
        sol::state_view lua{ts};
        const auto cat = sdk::script::catalog();
        const auto* fn = cat ? sdk::script::find_function(*cat, name) : nullptr;
        return fn ? sol::make_object(lua, describe(*fn, lua)) : sol::make_object(lua, sol::lua_nil);
    };

    nier["script"] = script;
}
} // namespace nierfw::lua
