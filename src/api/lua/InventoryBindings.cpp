#include "sdk/GameText.hpp"
#include "sdk/Inventory.hpp"

#include "InventoryBindings.hpp"
#include "LuaUtil.hpp"

namespace nierfw::lua {
namespace {
sol::object optional_string(sol::state_view lua, const std::optional<std::string>& s) {
    return s ? sol::make_object(lua, *s) : sol::make_object(lua, sol::lua_nil);
}
} // namespace

void bind_inventory(sol::state& lua, sol::table nier) {
    auto inv = lua.create_table();
    nier["inventory"] = inv;

    // Every used slot: array of { slot, id, count, name } (name nil if the game has no text for it).
    inv["list"] = [](sol::this_state ts) {
        sol::state_view lua{ts};
        auto out = lua.create_table();
        int i = 1;
        for (const auto& s : sdk::inventory::list()) {
            auto t = lua.create_table();
            t["slot"] = s.index;
            t["id"] = s.id;
            t["count"] = s.count;
            if (const auto name = sdk::text::item_name(s.id)) {
                t["name"] = *name;
            }
            out[i++] = t;
        }
        return out;
    };
    // How many of an item the player has (0 if none); nil if unavailable.
    inv["count"] = [](int32_t id) -> sol::optional<int32_t> {
        const auto c = sdk::inventory::count(id);
        return c ? sol::optional<int32_t>{*c} : sol::nullopt;
    };
    // Gives (amount > 0) or takes (amount < 0) items with the game's own MiscState.addItem (clamped to the item's
    // maximum). Game thread only. Returns false if unavailable.
    inv["add"] = [](int32_t id, int32_t amount) {
        require_game_thread("nier.inventory.add");
        if (id < 0) {
            throw sol::error{"nier.inventory.add: item id must be >= 0"};
        }
        return sdk::inventory::add(id, amount);
    };
    // Weapons owned: array of { id, level, name }. Any thread.
    inv["weapons"] = [](sol::this_state ts) {
        sol::state_view lua{ts};
        auto out = lua.create_table();
        int i = 1;
        for (const auto& w : sdk::inventory::weapons()) {
            auto t = lua.create_table_with("id", w.id, "level", w.level);
            if (const auto name = sdk::text::item_name(w.id)) {
                t["name"] = *name;
            }
            out[i++] = t;
        }
        return out;
    };
    // Pod programs owned: array of { id, name }. Any thread.
    inv["pod_programs"] = [](sol::this_state ts) {
        sol::state_view lua{ts};
        auto out = lua.create_table();
        int i = 1;
        for (const auto id : sdk::inventory::pod_programs()) {
            auto t = lua.create_table_with("id", id);
            if (const auto name = sdk::text::item_name(id)) {
                t["name"] = *name;
            }
            out[i++] = t;
        }
        return out;
    };
    // Plug-in chips owned: array of { id, type, level, size, equipped, name }. Any thread.
    inv["chips"] = [](sol::this_state ts) {
        sol::state_view lua{ts};
        auto out = lua.create_table();
        int i = 1;
        for (const auto& c : sdk::inventory::chips()) {
            auto t = lua.create_table_with("id", c.id, "type", c.type, "level", c.level, "size", c.size, "equipped",
                                           c.equipped);
            if (const auto name = sdk::text::item_name(c.id)) {
                t["name"] = *name;
            }
            out[i++] = t;
        }
        return out;
    };
    // Name of any item id (items, weapons, chips...) in the game's language, or nil.
    inv["name"] = [](int32_t id, sol::this_state ts) { return optional_string(ts, sdk::text::item_name(id)); };

    // nier.text("CORE_POD_NAME_03") -> "Pod C": any of the game's UI texts by key, or nil.
    nier["text"] = [](const std::string& key, sol::this_state ts) { return optional_string(ts, sdk::text::get(key)); };
}
} // namespace nierfw::lua
