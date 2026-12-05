#include <cmath>
#include <limits>
#include <string>
#include <format>

#include "core/GameThread.hpp"
#include "core/Memory.hpp"
#include "core/MeshOverrides.hpp"
#include "sdk/EntityList.hpp"
#include "sdk/Math.hpp"
#include "sdk/FlightUnit.hpp"
#include "sdk/Mesh.hpp"
#include "sdk/Spawn.hpp"
#include "sdk/Motion.hpp"
#include "sdk/Objects.hpp"
#include "sdk/Offsets.hpp"
#include "sdk/Player.hpp"
#include "sdk/Rtti.hpp"
#include "sdk/ScriptCatalog.hpp"
#include "sdk/Skeleton.hpp"

#include "EntityBindings.hpp"
#include "LuaUtil.hpp"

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

// cModel address of the entity's behavior (bones live there), nullopt if gone / not a model.
std::optional<uintptr_t> model_of(const LuaEntity& e) {
    const auto model = sdk::behavior_as<sdk::Model>(e.handle);
    return model ? std::optional<uintptr_t>{model->address()} : std::nullopt;
}

sol::table motion_table(sol::state_view lua, const sdk::motion::Playing& m) {
    return lua.create_table_with("name", m.name, "time", m.time, "length", m.length, "speed", m.speed, "frame", m.frame,
                                 "frames", m.frames, "loops", m.loops);
}

uint32_t bone_id_arg(std::string_view what, int64_t id) {
    if (id < 0 || id > sdk::skeleton::MAX_ID) {
        throw sol::error{std::format("{}: bone id must be 0..0xFFF (see entity:get_bones())", what)};
    }
    return static_cast<uint32_t>(id);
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

    const auto r = resolve(e);
    if (!r || !r->behavior) {
        return sol::make_object(lua, sol::lua_nil);
    }

    const auto res = sdk::script::call_by_name(name, *r->behavior, args);
    if (!res.value) {
        throw sol::error{"entity:call: " + res.error + " (see nier.script.list())"};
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
            const auto model = sdk::behavior_as<sdk::Model>(e.handle);
            const auto p = model ? model->position() : std::nullopt;
            if (!p) {
                return {sol::nullopt, sol::nullopt, sol::nullopt};
            }
            return {p->x, p->y, p->z};
        },

        "get_facing", [](const LuaEntity& e) -> sol::optional<float> {
            const auto model = sdk::behavior_as<sdk::Model>(e.handle);
            const auto f = model ? model->facing() : std::nullopt;
            return f ? sol::optional<float>{*f} : sol::nullopt;
        },

        // Moves the entity (sdk::set_model_position): the game's own teleport for player characters, an EXPERIMENTAL
        // direct write for anything else. Game thread only. Returns true if done.
        "set_position", [](const LuaEntity& e, float x, float y, float z) {
            require_game_thread("entity:set_position");
            require_finite("entity:set_position", x, y, z);
            const auto r = resolve(e);
            return r && r->behavior && sdk::set_model_position(*r->behavior, sdk::Vector3f{x, y, z});
        },

        // Bone ids of the entity's skeleton, sorted (empty table if it has none). Any thread.
        "get_bones", [](const LuaEntity& e, sol::this_state ts) {
            sol::state_view lua{ts};
            const auto model = model_of(e);
            const auto ids = model ? sdk::skeleton::bone_ids(*model) : std::vector<uint32_t>{};
            auto t = lua.create_table(static_cast<int>(ids.size()), 0);
            for (size_t i = 0; i < ids.size(); ++i) {
                t[i + 1] = ids[i];
            }
            return t;
        },

        // World position of a bone: x, y, z (or nil if the entity/bone does not exist). Any thread; cheap enough
        // for every frame.
        "get_bone_position", [](const LuaEntity& e, int64_t id) -> std::tuple<sol::optional<float>, sol::optional<float>, sol::optional<float>> {
            const auto bone = bone_id_arg("entity:get_bone_position", id);
            const auto model = model_of(e);
            const auto p = model ? sdk::skeleton::bone_position(*model, bone) : std::nullopt;
            if (!p) {
                return {sol::nullopt, sol::nullopt, sol::nullopt};
            }
            return {p->x, p->y, p->z};
        },

        // Full bone info (or nil): {id, index, parent (id, nil = model root), position, axis_x/axis_y/axis_z (world
        // orientation; length = the bone's scale), local_position, rotation (local Euler angles, radians), scale}. Any thread.
        "get_bone", [](const LuaEntity& e, int64_t id, sol::this_state ts) -> sol::object {
            sol::state_view lua{ts};
            const auto bone_id = bone_id_arg("entity:get_bone", id);
            const auto model = model_of(e);
            const auto b = model ? sdk::skeleton::get_bone(*model, bone_id) : std::nullopt;
            if (!b) {
                return sol::make_object(lua, sol::lua_nil);
            }
            auto t = lua.create_table();
            t["id"] = b->id;
            t["index"] = b->index;
            if (b->parent_id) {
                t["parent"] = *b->parent_id;
            }
            t["position"] = vec3_table(lua, b->world[3]);
            t["axis_x"] = vec3_table(lua, b->world[0]);
            t["axis_y"] = vec3_table(lua, b->world[1]);
            t["axis_z"] = vec3_table(lua, b->world[2]);
            t["local_position"] = vec3_table(lua, b->local_position);
            t["rotation"] = vec3_table(lua, b->rotation);
            t["scale"] = vec3_table(lua, b->scale);
            return t;
        },

        // Animation playing now: {name ("pl0000_0009"), time, length (seconds), speed, frame, frames, loops} or nil.
        // Any thread; read-only.
        "get_motion", [](const LuaEntity& e, sol::this_state ts) -> sol::object {
            sol::state_view lua{ts};
            const auto r = resolve(e);
            const auto list = r ? sdk::motion::playing(r->entity.address()) : std::vector<sdk::motion::Playing>{};
            if (list.empty()) {
                return sol::make_object(lua, sol::lua_nil);
            }
            return motion_table(lua, list.back());
        },

        // Plays a motion through the game's own play-motion function. `motion` = the 4 hex digits after the model prefix,
        // as a string ("0100", as get_motion() shows it) or a number (0x100). `blend` = transition seconds (default 0.2,
        // the game's usual crossfade; 0 = cut). Game thread only. Returns true if called. The character's action logic
        // keeps running and may replace it right away (use set_action / block inputs for longer poses).
        "play_motion", [](const LuaEntity& e, sol::object motion, sol::optional<float> blend) {
            require_game_thread("entity:play_motion");
            uint32_t number{};
            if (motion.is<int64_t>()) {
                const auto n = motion.as<int64_t>();
                if (n < 0 || n > 0xFFFF) {
                    throw sol::error{"entity:play_motion: motion number must be 0..0xFFFF"};
                }
                number = static_cast<uint32_t>(n);
            } else if (motion.is<std::string>()) {
                const auto text = motion.as<std::string>();
                const auto ok = !text.empty() && text.size() <= 4 &&
                                text.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos;
                if (!ok) {
                    throw sol::error{"entity:play_motion: motion must be 1..4 hex digits, e.g. \"0100\""};
                }
                number = static_cast<uint32_t>(std::stoul(text, nullptr, 16));
            } else {
                throw sol::error{"entity:play_motion: motion must be a hex string (\"0100\") or a number"};
            }
            const float seconds = blend.value_or(0.2f);
            if (!std::isfinite(seconds) || seconds < 0.0f || seconds > 10.0f) {
                throw sol::error{"entity:play_motion: blend must be 0..10 seconds"};
            }
            const auto r = resolve(e);
            return r && sdk::motion::play(r->entity.address(), number, seconds);
        },

        // Flight unit (Pl0000 only): the ship it rides (Entity or nil, any thread); get on / off (game thread, the game's
        // start/endPhaseEventFlightUnit; off also resets the ship camera mode). While flying, set_position moves both.
        "get_flight_unit", [](const LuaEntity& e) -> sol::optional<LuaEntity> {
            const auto r = resolve(e);
            const auto h = r && r->behavior ? sdk::flight::ship_of(*r->behavior) : std::nullopt;
            return h ? sol::optional<LuaEntity>{LuaEntity{*h}} : sol::nullopt;
        },
        "set_flying", [](const LuaEntity& e, bool on) {
            require_game_thread("entity:set_flying");
            const auto r = resolve(e);
            return r && r->behavior && sdk::flight::set_flying(*r->behavior, on);
        },

        // Meshes of the model: { {name=, visible=}, ... } in the game's order. Any thread; read-only.
        "get_meshes", [](const LuaEntity& e, sol::this_state ts) {
            sol::state_view lua{ts};
            const auto model = model_of(e);
            const auto meshes = model ? sdk::mesh::list(*model) : std::vector<sdk::mesh::Mesh>{};
            auto t = lua.create_table(static_cast<int>(meshes.size()), 0);
            for (size_t i = 0; i < meshes.size(); ++i) {
                t[i + 1] = lua.create_table_with("name", meshes[i].name, "visible", meshes[i].visible);
            }
            return t;
        },

        // Show / hide one mesh by name (core/MeshOverrides: kept over the player's per-frame outfit update). Any thread.
        // Returns false if the entity is gone or has no such mesh.
        "set_mesh_visible", [](const LuaEntity& e, const std::string& mesh, bool visible) {
            return core::mesh_override::set(e.handle, mesh, visible);
        },
        // Drop the override of one mesh, or of every mesh without an argument: the game's outfit decides again.
        "clear_mesh_visible", [](const LuaEntity& e, sol::optional<std::string> mesh) {
            core::mesh_override::clear(e.handle, mesh.value_or(""));
        },
        // The override set for a mesh: true / false, or nil if the game decides.
        "mesh_override", [](const LuaEntity& e, const std::string& mesh) -> sol::optional<bool> {
            const int v = core::mesh_override::get(e.handle, mesh);
            return v < 0 ? sol::nullopt : sol::optional<bool>{v == 1};
        },

        // Every animation node playing (usually one; more while the game blends). Array of get_motion tables.
        "get_motions", [](const LuaEntity& e, sol::this_state ts) {
            sol::state_view lua{ts};
            const auto r = resolve(e);
            const auto list = r ? sdk::motion::playing(r->entity.address()) : std::vector<sdk::motion::Playing>{};
            auto t = lua.create_table(static_cast<int>(list.size()), 0);
            for (size_t i = 0; i < list.size(); ++i) {
                t[i + 1] = motion_table(lua, list[i]);
            }
            return t;
        },

        // The game's action state (Behavior::setAction): action, sub, a3, a4 (or nil). Any thread.
        "get_action", [](const LuaEntity& e) -> std::tuple<sol::optional<int32_t>, sol::optional<int32_t>, sol::optional<int32_t>, sol::optional<int32_t>> {
            const auto r = resolve(e);
            const auto a = r && r->behavior ? sdk::get_action(*r->behavior) : std::nullopt;
            if (!a) {
                return {sol::nullopt, sol::nullopt, sol::nullopt, sol::nullopt};
            }
            return {a->action, a->sub, a->a3, a->a4};
        },

        // Switches the action state machine through the game's own virtual setAction (the class's override runs).
        // Game thread only. Returns true if called. Unknown ids can crash the game: use ids seen with get_action().
        "set_action", [](const LuaEntity& e, int32_t action, sol::optional<int32_t> sub, sol::optional<int32_t> a3, sol::optional<int32_t> a4) {
            require_game_thread("entity:set_action");
            const auto r = resolve(e);
            return r && r->behavior && sdk::set_action(*r->behavior, {action, sub.value_or(0), a3.value_or(0), a4.value_or(0)});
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

        // Invincibility (player characters and enemies): seconds left of the game's own timer, nil for other classes.
        "invincible", [](const LuaEntity& e) -> sol::optional<float> {
            const auto r = resolve(e);
            const auto f = r && r->behavior ? sdk::character_invincible_frames(*r->behavior) : std::nullopt;
            return f ? sol::optional<float>{*f / 60.0f} : sol::nullopt;
        },
        // Hits are ignored for `seconds` (0 ends it). Game thread only. Pl0000: the timer nier.player.set_invincible
        // uses; EmBase: the game's EmBase.setMutekiTimer. Returns false for other classes.
        "set_invincible", [](const LuaEntity& e, float seconds) {
            require_game_thread("entity:set_invincible");
            const auto r = resolve(e);
            return r && r->behavior && sdk::set_character_invincible(*r->behavior, seconds * 60.0f);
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
    // EXPERIMENTAL: spawn an entity through the game's spawn function. nier.spawn(name, model, x, y, z[, model2]) ->
    // Entity or nil. Game thread only. model2 defaults to model (what AutomataMP always passed).
    nier["spawn"] = [](const std::string& name, int64_t model, float x, float y, float z, sol::optional<int64_t> model2)
        -> sol::optional<LuaEntity> {
        require_game_thread("nier.spawn");
        require_finite("nier.spawn", x, y, z);
        const auto h = sdk::spawn::spawn(name, static_cast<uint32_t>(model), static_cast<uint32_t>(model2.value_or(model)), {x, y, z});
        return h ? sol::optional<LuaEntity>{LuaEntity{*h}} : sol::nullopt;
    };
    // EXPERIMENTAL model swap: spawns whose behavior id is `behavior` load the visual model `visual` (0 = remove), with
    // `extra` = other model ids the visual needs loaded. Takes effect at the next spawn of that character (area / save
    // load). Any thread. Cleared on script reload (swapped entities keep their models until destroyed).
    nier["set_model_override"] = [](int64_t behavior, int64_t visual, sol::optional<sol::table> extra) {
        std::vector<uint32_t> ids;
        if (extra) {
            for (size_t i = 1; i <= extra->size(); ++i) {
                ids.push_back(static_cast<uint32_t>(extra->get<int64_t>(i)));
            }
        }
        sdk::spawn::set_visual_override(static_cast<uint32_t>(behavior), static_cast<uint32_t>(visual), std::move(ids));
    };
    nier["clear_model_overrides"] = [] { sdk::spawn::clear_visual_overrides(sdk::spawn::Owner::Lua); };
    // Are the model's files loaded (ModelIsLoaded anchor)? Any thread.
    nier["is_model_loaded"] = [](int64_t model) { return sdk::spawn::model_loaded(static_cast<uint32_t>(model)); };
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
