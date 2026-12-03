#include <limits>
#include <format>

#include "core/GameThread.hpp"
#include "core/Memory.hpp"
#include "sdk/EntityList.hpp"
#include "sdk/Math.hpp"
#include "sdk/Offsets.hpp"
#include "sdk/Player.hpp"
#include "sdk/Rtti.hpp"
#include "sdk/ScriptCatalog.hpp"

#include "EntityBindings.hpp"

namespace nierfw::lua {
namespace {
struct Resolved {
    sdk::Entity entity;
    std::optional<uintptr_t> behavior;
    std::shared_ptr<const sdk::rtti::ClassInfo> info;
};

std::optional<Resolved> resolve(const LuaEntity& e) {
    const auto ent = sdk::EntityList::get_by_handle(e.handle);
    if (!ent) {
        return std::nullopt;
    }
    const auto behavior = ent->behavior();
    return Resolved{*ent, behavior, behavior ? sdk::rtti::from_object(*behavior) : nullptr};
}

bool is_a(const Resolved& r, std::string_view cls) {
    return r.info != nullptr && sdk::rtti::derives_from(*r.info, cls);
}

void require_game_thread(const char* what) {
    if (!core::game_thread::is_game_thread()) {
        throw sol::error{std::format("{} must be called on the game thread (inside nier.on_update / entity events)", what)};
    }
}

// Lua value -> script argument (numbers keep integer-ness so int parameters reject 1.5).
sdk::script::Value to_value(const sol::object& o) {
    switch (o.get_type()) {
    case sol::type::boolean: return o.as<bool>();
    case sol::type::number:
        if (o.is<int64_t>()) {
            return o.as<int64_t>();
        }
        return o.as<double>();
    case sol::type::table: {
        // {x, y, z[, w]} or {x = .., y = .., z = ..[, w = ..]} -> const Hw::cVec4& (w defaults to 1)
        const auto t = o.as<sol::table>();
        const auto get = [&](const char* key, int index, float fallback) {
            const sol::object v = t[key];
            const sol::object v2 = t[index];
            if (v.get_type() == sol::type::number) {
                return v.as<float>();
            }
            return v2.get_type() == sol::type::number ? v2.as<float>() : fallback;
        };
        const float nan = std::numeric_limits<float>::quiet_NaN(); // missing x/y/z -> rejected by the call
        return sdk::script::Vec4{get("x", 1, nan), get("y", 2, nan), get("z", 3, nan), get("w", 4, 1.0f)};
    }
    default: return std::monostate{};
    }
}

sol::object from_value(const sdk::script::Value& v, sol::state_view lua) {
    if (const auto* b = std::get_if<bool>(&v)) {
        return sol::make_object(lua, *b);
    }
    if (const auto* i = std::get_if<int64_t>(&v)) {
        return sol::make_object(lua, *i);
    }
    if (const auto* d = std::get_if<double>(&v)) {
        return sol::make_object(lua, *d);
    }
    return sol::make_object(lua, true); // void: true = called
}

// Calls a game script function on the entity's behavior: e:call("Pl0000.setCamReset"),
// e:call("BehaviorAppBase.requestAnimSpdRate", 1.5). Returns the result (true for void), or nil if
// the entity is gone. Errors: unknown function, wrong arguments, wrong class, wrong thread.
sol::object call_script(const LuaEntity& e, const std::string& name, const std::vector<sdk::script::Value>& args, sol::this_state ts) {
    sol::state_view lua{ts};
    require_game_thread("entity:call");

    const auto cat = sdk::script::catalog();
    const auto* fn = cat ? sdk::script::find_function(*cat, name) : nullptr;
    if (fn == nullptr) {
        throw sol::error{std::format("entity:call: unknown script function '{}' (see nier.script.list())", name)};
    }

    const auto r = resolve(e);
    if (!r || !r->behavior) {
        return sol::make_object(lua, sol::lua_nil);
    }

    const auto res = sdk::script::call(*fn, *r->behavior, args);
    if (!res.value) {
        throw sol::error{"entity:call: " + res.error};
    }
    return from_value(*res.value, lua);
}
} // namespace

void bind_entities(sol::state& lua, sol::table nier) {
    lua.new_usertype<LuaEntity>("Entity", sol::no_constructor,
        "handle", sol::readonly(&LuaEntity::handle),

        "is_valid", [](const LuaEntity& e) { return sdk::EntityList::get_by_handle(e.handle).has_value(); },

        "get_name", [](const LuaEntity& e) -> sol::optional<std::string> {
            const auto r = resolve(e);
            const auto name = r ? r->entity.name() : std::nullopt;
            return name ? sol::optional<std::string>{*name} : sol::nullopt;
        },

        // RTTI class of the behavior (e.g. "Pl0000"), nil without behavior.
        "get_class", [](const LuaEntity& e) -> sol::optional<std::string> {
            const auto r = resolve(e);
            return r && r->info ? sol::optional<std::string>{r->info->name} : sol::nullopt;
        },

        "is_a", [](const LuaEntity& e, const std::string& cls) {
            const auto r = resolve(e);
            return r.has_value() && is_a(*r, cls);
        },

        // x, y, z (or nil)
        "get_position", [](const LuaEntity& e) -> std::tuple<sol::optional<float>, sol::optional<float>, sol::optional<float>> {
            const auto r = resolve(e);
            if (!r || !r->behavior || !is_a(*r, "cModel")) {
                return {sol::nullopt, sol::nullopt, sol::nullopt};
            }
            const auto p = mem::safe_read<sdk::Vector4f>(*r->behavior + sdk::offsets::cModel::position);
            if (!p) {
                return {sol::nullopt, sol::nullopt, sol::nullopt};
            }
            return {p->x, p->y, p->z};
        },

        "get_facing", [](const LuaEntity& e) -> sol::optional<float> {
            const auto r = resolve(e);
            if (!r || !r->behavior || !is_a(*r, "cModel")) {
                return sol::nullopt;
            }
            const auto f = mem::safe_read<float>(*r->behavior + sdk::offsets::cModel::facing);
            return f ? sol::optional<float>{*f} : sol::nullopt;
        },

        // EXPERIMENTAL: writes cModel::position (offset FROM AutomataMP; the game may overwrite it on the
        // next physics update). Game thread only. Returns true if written.
        "set_position", [](const LuaEntity& e, float x, float y, float z) {
            require_game_thread("entity:set_position");
            const auto r = resolve(e);
            if (!r || !r->behavior || !is_a(*r, "cModel")) {
                return false;
            }
            const auto addr = *r->behavior + sdk::offsets::cModel::position;
            const auto w = mem::safe_read<sdk::Vector4f>(addr);
            if (!w) {
                return false;
            }
            const sdk::Vector4f value{x, y, z, w->w};
            return mem::safe_copy(reinterpret_cast<void*>(addr), &value, sizeof(value));
        },

        // Raw BehaviorAppBase::health field read (any thread).
        "get_health_field", [](const LuaEntity& e) -> sol::optional<uint32_t> {
            const auto r = resolve(e);
            if (!r || !r->behavior || !is_a(*r, "BehaviorAppBase")) {
                return sol::nullopt;
            }
            const auto h = mem::safe_read<uint32_t>(*r->behavior + sdk::offsets::BehaviorAppBase::health);
            return h ? sol::optional<uint32_t>{*h} : sol::nullopt;
        },

        // Sets the hp (clamped to 0..hp_max) of a character (BehaviorAppBase: enemies, NPCs, the player). Game thread only.
        // For the player it writes the real value too (Pl0000::health_real), like nier.player.set_hp. 0 does not run
        // the game's death logic by itself: the game notices on its next check.
        "set_hp", [](const LuaEntity& e, int32_t hp) {
            require_game_thread("entity:set_hp");
            const auto r = resolve(e);
            return r && r->behavior && sdk::set_character_hp(*r->behavior, hp);
        },

        // Game's own getHp / getHpMax (game thread only).
        "get_hp", [](const LuaEntity& e, sol::this_state ts) { return call_script(e, "BehaviorAppBase.getHp", {}, ts); },
        "get_hp_max", [](const LuaEntity& e, sol::this_state ts) { return call_script(e, "BehaviorAppBase.getHpMax", {}, ts); },

        // Any game script function owned by the entity's class: e:call("Behavior.setSuspend", 1)
        "call", [](const LuaEntity& e, const std::string& name, sol::variadic_args va, sol::this_state ts) {
            std::vector<sdk::script::Value> args{};
            for (const auto& a : va) {
                args.push_back(to_value(a));
            }
            return call_script(e, name, args, ts);
        },

        sol::meta_function::to_string, [](const LuaEntity& e) {
            const auto r = resolve(e);
            if (!r) {
                return std::format("Entity({:08X}, destroyed)", e.handle);
            }
            return std::format("Entity({:08X}, {}, {})", e.handle, r->entity.name().value_or("?"), r->info ? r->info->name : "-");
        },

        sol::meta_function::equal_to, [](const LuaEntity& a, const LuaEntity& b) { return a.handle == b.handle; });

    // nier.get_entities([class]) -> array of Entity (optionally only those whose behavior derives from class)
    nier["get_entities"] = [](sol::optional<std::string> cls, sol::this_state ts) {
        sol::state_view lua{ts};
        auto out = lua.create_table();
        int i = 1;
        sdk::EntityList::for_each([&](const sdk::EntityList::Entry& entry) {
            if (cls) {
                const auto behavior = sdk::Entity{entry.entity}.behavior();
                const auto info = behavior ? sdk::rtti::from_object(*behavior) : nullptr;
                if (info == nullptr || !sdk::rtti::derives_from(*info, *cls)) {
                    return true;
                }
            }
            out[i++] = LuaEntity{entry.handle};
            return true;
        });
        return out;
    };

    nier["get_entity"] = [](uint32_t handle) -> sol::optional<LuaEntity> {
        if (!sdk::EntityList::get_by_handle(handle)) {
            return sol::nullopt;
        }
        return LuaEntity{handle};
    };

    nier["get_player_entity"] = []() -> sol::optional<LuaEntity> {
        const auto p = sdk::Player::get();
        const auto h = p ? p->entity().handle() : std::nullopt;
        return h ? sol::optional<LuaEntity>{LuaEntity{*h}} : sol::nullopt;
    };

    nier["is_game_thread"] = [] { return core::game_thread::is_game_thread(); };
}
} // namespace nierfw::lua
