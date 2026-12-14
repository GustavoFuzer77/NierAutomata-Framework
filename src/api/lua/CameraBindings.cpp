#include <algorithm>
#include <cmath>
#include <map>
#include <string>

#include "core/Addresses.hpp"
#include "core/CameraHook.hpp"
#include "core/Memory.hpp"
#include "sdk/EntityList.hpp"
#include "sdk/Math.hpp"
#include "sdk/Offsets.hpp"

#include "Bindings.hpp"
#include "CameraBindings.hpp"
#include "EntityBindings.hpp"
#include "LuaUtil.hpp"

namespace nierfw::lua {
namespace {
namespace off = sdk::offsets::cCameraGame;

float clamp_finite(float v, float lo, float hi, float fallback) {
    return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
}

// Each script owns its own offset; the camera gets them combined, so two mods don't undo each other every frame:
// distance scales multiply, shoulder / height add up, the target is shifted only if every script asks for it.
// All Lua runs under one mutex, and a reload builds a new state (bind_camera clears these), so no locking here.
std::map<std::string, core::camera::Offset> g_offsets{};
std::string g_focus_owner{}; // script that set the focus; another script's clear_focus does not remove it
std::string g_subject_owner{}; // same rule for the subject

void apply_offsets() {
    if (g_offsets.empty()) {
        core::camera::clear_script_offset();
        return;
    }
    core::camera::Offset sum{};
    for (const auto& [script, o] : g_offsets) {
        sum.distance_scale *= o.distance_scale;
        sum.shoulder += o.shoulder;
        sum.height += o.height;
        sum.pitch += o.pitch;
        sum.yaw += o.yaw;
        sum.shift_target = sum.shift_target && o.shift_target;
    }
    sum.distance_scale = std::clamp(sum.distance_scale, 0.05f, 3.0f);
    sum.shoulder = std::clamp(sum.shoulder, -5.0f, 5.0f);
    sum.height = std::clamp(sum.height, -5.0f, 5.0f);
    sum.pitch = std::clamp(sum.pitch, -170.0f, 170.0f);
    sum.yaw = std::remainder(sum.yaw, 360.0f);
    core::camera::set_script_offset(sum);
}
} // namespace

void bind_camera(sol::state& lua, sol::table nier) {
    g_offsets.clear();
    g_focus_owner.clear();
    g_subject_owner.clear();
    auto camera = lua.create_table();
    nier["camera"] = camera;

    // Snapshot of the game camera (what the game computed this frame), or nil if unavailable.
    // { position = {x,y,z}, target = {x,y,z}, distance, desired_distance, pitch, yaw, mode }
    camera["get"] = [](sol::this_state ts) -> sol::object {
        sol::state_view lua{ts};
        if (addresses::camera_game == nullptr || !addresses::camera_game->ok()) {
            return sol::make_object(lua, sol::lua_nil);
        }
        const auto cam = *addresses::camera_game->get();

        const auto pos = mem::safe_read<sdk::Vector3f>(cam + off::position);
        const auto tgt = mem::safe_read<sdk::Vector3f>(cam + off::target);
        const auto distance = mem::safe_read<float>(cam + off::distance);
        const auto desired = mem::safe_read<float>(cam + off::desired_distance);
        const auto pitch = mem::safe_read<float>(cam + off::pitch);
        const auto yaw = mem::safe_read<float>(cam + off::yaw);
        const auto mode = mem::safe_read<int32_t>(cam + off::mode);
        if (!pos || !tgt || !distance || !desired || !pitch || !yaw || !mode) {
            return sol::make_object(lua, sol::lua_nil);
        }

        auto t = lua.create_table();
        t["position"] = vec3_table(lua, *pos);
        t["target"] = vec3_table(lua, *tgt);
        t["distance"] = *distance;
        t["desired_distance"] = *desired;
        t["pitch"] = *pitch;
        t["yaw"] = *yaw;
        t["mode"] = *mode;
        return t;
    };

    // nier.camera.set_offset(distance_scale, shoulder, height[, shift_target = true])
    // nier.camera.set_offset{ distance = 1, shoulder = 0, height = 0, pitch = 0, yaw = 0, shift_target = true } (any key optional)
    // Applied after every camera update while in gameplay; values are clamped to sane ranges. pitch = degrees added to the
    // camera's vertical angle around its target (+ = higher, looking down), yaw = degrees the camera orbits around it
    // horizontally (+ = to the right). Per script: offsets of several scripts are
    // combined (see apply_offsets), clear_offset removes only the calling script's.
    camera["set_offset"] = [](sol::object first, sol::optional<float> shoulder, sol::optional<float> height,
                              sol::optional<bool> shift_target) {
        core::camera::Offset o{};
        if (first.is<sol::table>()) {
            const sol::table t = first.as<sol::table>();
            o.distance_scale = clamp_finite(t.get_or("distance", 1.0f), 0.05f, 3.0f, 1.0f);
            o.shoulder = clamp_finite(t.get_or("shoulder", 0.0f), -5.0f, 5.0f, 0.0f);
            o.height = clamp_finite(t.get_or("height", 0.0f), -5.0f, 5.0f, 0.0f);
            o.pitch = clamp_finite(t.get_or("pitch", 0.0f), -170.0f, 170.0f, 0.0f);
            o.yaw = clamp_finite(t.get_or("yaw", 0.0f), -360.0f, 360.0f, 0.0f);
            o.shift_target = t.get_or("shift_target", true);
        } else if (first.is<float>() && shoulder && height) {
            o.distance_scale = clamp_finite(first.as<float>(), 0.05f, 3.0f, 1.0f);
            o.shoulder = clamp_finite(*shoulder, -5.0f, 5.0f, 0.0f);
            o.height = clamp_finite(*height, -5.0f, 5.0f, 0.0f);
            o.shift_target = shift_target.value_or(true);
        } else {
            throw sol::error{"nier.camera.set_offset: expected (distance_scale, shoulder, height[, shift_target]) or a table "
                             "{ distance, shoulder, height, pitch, yaw, shift_target }"};
        }
        g_offsets[current_script_name()] = o;
        apply_offsets();
    };

    camera["clear_offset"] = [] {
        g_offsets.erase(current_script_name());
        apply_offsets();
    };

    // nier.camera.set_focus(x, y, z): the camera orbits this world point instead of the character (the game's rotation
    // and distance are kept; set_offset still applies on top). Same gameplay-only rules as the offset. One focus at a
    // time: the last script to call set_focus owns it, and only that script's clear_focus removes it.
    camera["set_focus"] = [](float x, float y, float z) {
        require_finite("nier.camera.set_focus", x, y, z);
        core::camera::set_script_focus(x, y, z);
        g_focus_owner = current_script_name();
    };
    camera["clear_focus"] = [] {
        if (g_focus_owner.empty() || g_focus_owner == current_script_name()) {
            core::camera::clear_script_focus();
            g_focus_owner.clear();
        }
    };

    // nier.camera.set_subject(entity | handle | nil): the game's camera follows this entity instead of the player (enemy,
    // NPC, Pod...). It is the field the game itself switches when Pascal becomes playable; the game's rotation, distance
    // and set_offset keep working. Only the view changes: the player still controls their character. Applied before
    // every camera update; while loading, and when the entity is destroyed (the request is then dropped), the camera
    // follows the game's subject again. One subject at a time: the last script to set it owns it, and only that
    // script's clear_subject (or set_subject(nil)) removes it.
    camera["set_subject"] = [](sol::object target) {
        uint32_t handle = 0;
        if (target.is<LuaEntity>()) {
            handle = target.as<LuaEntity>().handle;
        } else if (target.get_type() == sol::type::number) {
            handle = static_cast<uint32_t>(target.as<double>());
        } else if (target.valid() && target.get_type() != sol::type::lua_nil) {
            throw sol::error{"nier.camera.set_subject: expected an Entity, an entity handle or nil"};
        }
        if (handle == 0) {
            if (g_subject_owner.empty() || g_subject_owner == current_script_name()) {
                core::camera::clear_script_subject();
                g_subject_owner.clear();
            }
            return;
        }
        if (!sdk::EntityList::get_by_handle(handle)) {
            throw sol::error{"nier.camera.set_subject: no entity with that handle"};
        }
        core::camera::set_script_subject(handle);
        g_subject_owner = current_script_name();
    };
    camera["clear_subject"] = [] {
        if (g_subject_owner.empty() || g_subject_owner == current_script_name()) {
            core::camera::clear_script_subject();
            g_subject_owner.clear();
        }
    };
    // The entity set by set_subject (any script), or nil (the camera follows what the game chose).
    camera["get_subject"] = []() -> sol::optional<LuaEntity> {
        const uint32_t h = core::camera::script_subject();
        if (h == 0) {
            return sol::nullopt;
        }
        return LuaEntity{h};
    };

    // "active", "paused: <reason>", "overridden by the Camera tab", "idle" (no offset) or "unavailable"
    camera["status"] = []() -> std::string {
        const auto s = core::camera::stats();
        if (!s.installed) {
            return "unavailable";
        }
        switch (s.source) {
        case core::camera::Source::None:
            return "idle";
        case core::camera::Source::Experiment:
            return "overridden by the Camera tab";
        case core::camera::Source::Script:
            return s.skip_reason != nullptr ? std::string{"paused: "} + s.skip_reason : std::string{"active"};
        }
        return "idle";
    };
}
} // namespace nierfw::lua
