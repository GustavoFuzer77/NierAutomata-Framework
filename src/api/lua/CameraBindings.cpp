#include <algorithm>
#include <cmath>

#include "core/Addresses.hpp"
#include "core/CameraHook.hpp"
#include "core/Memory.hpp"
#include "sdk/Math.hpp"
#include "sdk/Offsets.hpp"

#include "CameraBindings.hpp"

namespace nierfw::lua {
namespace {
namespace off = sdk::offsets::cCameraGame;

float clamp_finite(float v, float lo, float hi, float fallback) {
    return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
}
} // namespace

void bind_camera(sol::state& lua, sol::table nier) {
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
        t["position"] = lua.create_table_with("x", pos->x, "y", pos->y, "z", pos->z);
        t["target"] = lua.create_table_with("x", tgt->x, "y", tgt->y, "z", tgt->z);
        t["distance"] = *distance;
        t["desired_distance"] = *desired;
        t["pitch"] = *pitch;
        t["yaw"] = *yaw;
        t["mode"] = *mode;
        return t;
    };

    // nier.camera.set_offset(distance_scale, shoulder, height[, shift_target = true])
    // Applied after every camera update while in gameplay; values are clamped to sane ranges.
    camera["set_offset"] = [](float distance_scale, float shoulder, float height, sol::optional<bool> shift_target) {
        core::camera::Offset o{};
        o.distance_scale = clamp_finite(distance_scale, 0.05f, 3.0f, 1.0f);
        o.shoulder = clamp_finite(shoulder, -5.0f, 5.0f, 0.0f);
        o.height = clamp_finite(height, -5.0f, 5.0f, 0.0f);
        o.shift_target = shift_target.value_or(true);
        core::camera::set_script_offset(o);
    };

    camera["clear_offset"] = [] { core::camera::clear_script_offset(); };

    // nier.camera.set_focus(x, y, z): the camera orbits this world point instead of the character (the game's rotation
    // and distance are kept; set_offset still applies on top). Same gameplay-only rules as the offset.
    camera["set_focus"] = [](float x, float y, float z) {
        if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
            throw sol::error{"nier.camera.set_focus: coordinates must be finite numbers"};
        }
        core::camera::set_script_focus(x, y, z);
    };
    camera["clear_focus"] = [] { core::camera::clear_script_focus(); };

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
