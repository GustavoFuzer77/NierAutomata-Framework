#include <format>

#include "core/GameThread.hpp"
#include "core/Memory.hpp"
#include "sdk/EntityList.hpp"
#include "sdk/Math.hpp"
#include "sdk/Offsets.hpp"
#include "sdk/Player.hpp"
#include "sdk/Rtti.hpp"
#include "sdk/ScriptFunctions.hpp"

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

// Calls a known script function on the entity's behavior. Returns the value (or true for void) / nil.
sol::object call_script(const LuaEntity& e, const std::string& name, sol::optional<int32_t> arg, sol::this_state ts) {
    sol::state_view lua{ts};
    require_game_thread("entity:call");

    const auto r = resolve(e);
    if (!r || !r->behavior) {
        return sol::make_object(lua, sol::lua_nil);
    }

    const auto* k = sdk::script::find_known(name);
    if (k == nullptr) {
        throw sol::error{std::format("entity:call: unknown script function '{}'", name)};
    }

    switch (k->shape) {
    case sdk::script::Shape::I32: {
        const auto res = sdk::script::call_i32(name, *r->behavior);
        if (!res.value) {
            throw sol::error{res.error};
        }
        return sol::make_object(lua, *res.value);
    }
    case sdk::script::Shape::F32: {
        const auto res = sdk::script::call_f32(name, *r->behavior);
        if (!res.value) {
            throw sol::error{res.error};
        }
        return sol::make_object(lua, *res.value);
    }
    case sdk::script::Shape::Void: {
        const auto res = sdk::script::call_void(name, *r->behavior);
        if (!res.value) {
            throw sol::error{res.error};
        }
        return sol::make_object(lua, true);
    }
    case sdk::script::Shape::VoidI32: {
        if (!arg) {
            throw sol::error{std::format("entity:call: '{}' needs an integer argument", name)};
        }
        const auto res = sdk::script::call_void_i32(name, *r->behavior, *arg);
        if (!res.value) {
            throw sol::error{res.error};
        }
        return sol::make_object(lua, true);
    }
    }
    return sol::make_object(lua, sol::lua_nil);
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

        // Game's own getHp / getHpMax (game thread only).
        "get_hp", [](const LuaEntity& e, sol::this_state ts) { return call_script(e, "BehaviorAppBase.getHp", sol::nullopt, ts); },
        "get_hp_max", [](const LuaEntity& e, sol::this_state ts) { return call_script(e, "BehaviorAppBase.getHpMax", sol::nullopt, ts); },

        // Any known script function: entity:call("Behavior.setSuspend", 1)
        "call", [](const LuaEntity& e, const std::string& name, sol::optional<int32_t> arg, sol::this_state ts) {
            return call_script(e, name, arg, ts);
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
