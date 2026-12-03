#include <cmath>
#include <string>

#include "core/GameThread.hpp"
#include "core/PodHooks.hpp"
#include "sdk/Pod.hpp"

#include "EntityBindings.hpp"
#include "PodBindings.hpp"

namespace nierfw::lua {
namespace {
constexpr const char* POD_NAMES[] = {"A", "B", "C"};

int pod_index(const sol::optional<std::string>& name) {
    if (!name) {
        return -1; // active
    }
    for (int i = 0; i < 3; ++i) {
        if (*name == POD_NAMES[i]) {
            return i;
        }
    }
    throw sol::error{"pod must be \"A\", \"B\" or \"C\" (or nil for the active Pod)"};
}

std::optional<sdk::PodInfo> find_pod(const sol::optional<std::string>& name) {
    const int i = pod_index(name);
    return i < 0 ? sdk::active_pod() : sdk::pod(i);
}
} // namespace

void bind_pod(sol::state& lua, sol::table nier) {
    auto pod = lua.create_table();
    nier["pod"] = pod;

    // Snapshot of a Pod ("A"/"B"/"C", nil = the active one), or nil:
    // { pod = "A", active = bool, entity = Entity, position = {x,y,z}, firing = bool }
    pod["get"] = [](sol::this_state ts, sol::optional<std::string> name) -> sol::object {
        sol::state_view lua{ts};
        const auto p = find_pod(name);
        if (!p) {
            return sol::make_object(lua, sol::lua_nil);
        }
        const auto active = sdk::active_pod();
        auto t = lua.create_table();
        t["pod"] = POD_NAMES[p->index];
        t["active"] = active && active->index == p->index;
        t["entity"] = LuaEntity{p->handle};
        t["position"] = lua.create_table_with("x", p->position.x, "y", p->position.y, "z", p->position.z);
        t["firing"] = p->firing;
        return t;
    };
    // The Pod's Entity ("A"/"B"/"C", nil = active), or nil.
    pod["get_entity"] = [](sol::this_state ts, sol::optional<std::string> name) -> sol::object {
        const auto p = find_pod(name);
        return p ? sol::make_object(ts, LuaEntity{p->handle}) : sol::make_object(ts, sol::lua_nil);
    };
    // The game's Pod move mode: the player steers the active Pod and the character is hidden; off shows it again.
    // Game thread only (nier.on_update). Returns false if there is no player or the game call failed.
    pod["set_control"] = [](bool on) -> bool {
        if (!core::game_thread::is_game_thread()) {
            throw sol::error{"nier.pod.set_control must be called on the game thread (inside nier.on_update)"};
        }
        return sdk::set_pod_control(on);
    };
    // true/false (nil without a player). Any thread.
    pod["control"] = [](sol::this_state ts) -> sol::object {
        const auto v = sdk::pod_control();
        return v ? sol::make_object(ts, *v) : sol::make_object(ts, sol::lua_nil);
    };
    // Hold / release the Pod fire button: the game sees it held on top of the real pad until released.
    pod["fire"] = [](bool on) { core::pod::hold(core::pod::BUTTON_POD_FIRE, on); };
    // Keeps the active Pod at a world position (applied right after the game moves it, every frame) until cleared.
    pod["set_position"] = [](float x, float y, float z) {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
            throw sol::error{"nier.pod.set_position: coordinates must be finite numbers"};
        }
        core::pod::set_position(x, y, z);
    };
    pod["clear_position"] = [] { core::pod::clear_position(); };
    pod["firing"] = [] { return (core::pod::held() & core::pod::BUTTON_POD_FIRE) != 0; };
    pod["position_overridden"] = [] { return core::pod::position_overridden(); };
    // Hook status: { controller_hook, pod_hook, pod_moves, pod_overrides }
    pod["status"] = [](sol::this_state ts) {
        sol::state_view lua{ts};
        const auto s = core::pod::stats();
        return lua.create_table_with("controller_hook", s.controller_hook, "pod_hook", s.pod_hook, "pod_moves", s.pod_moves,
            "pod_overrides", s.pod_overrides);
    };

}
} // namespace nierfw::lua
