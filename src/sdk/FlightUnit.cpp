#include <cmath>

#include "core/GameThread.hpp"
#include "core/Memory.hpp"
#include "EntityList.hpp"
#include "Objects.hpp"
#include "Offsets.hpp"
#include "Rtti.hpp"
#include "ScriptCatalog.hpp"

#include "FlightUnit.hpp"

namespace nierfw::sdk::flight {
namespace {
bool is_pl0000(uintptr_t object) {
    const auto info = object != 0 ? rtti::from_object(object) : nullptr;
    return info != nullptr && rtti::derives_from(*info, Pl0000::CLASS);
}

std::optional<uintptr_t> ship_object(uintptr_t pilot) {
    const auto h = ship_of(pilot);
    const auto ship = h ? behavior_as<Model>(*h) : std::nullopt;
    return ship ? std::optional<uintptr_t>{ship->address()} : std::nullopt;
}

bool move_by(uintptr_t object, const Vector3f& delta) {
    const auto addr = object + offsets::cModel::position;
    const auto old = mem::safe_read<Vector4f>(addr);
    return old && mem::safe_write(addr, Vector4f{old->x + delta.x, old->y + delta.y, old->z + delta.z, old->w});
}
} // namespace

std::optional<uint32_t> ship_of(uintptr_t pilot) {
    if (!is_pl0000(pilot)) {
        return std::nullopt;
    }
    const auto h = mem::safe_read<uint32_t>(pilot + offsets::Pl0000::flight_unit);
    if (!h || *h == 0 || !EntityList::get_by_handle(*h)) {
        return std::nullopt;
    }
    const auto ship = behavior_as<Model>(*h);
    const auto info = ship ? rtti::from_object(ship->address()) : nullptr;
    return info != nullptr && info->name == "BehaviorFlightUnit" ? h : std::nullopt;
}

bool set_flying(uintptr_t pilot, bool on) {
    if (!core::game_thread::is_game_thread() || !is_pl0000(pilot)) {
        return false;
    }
    const auto* fn = on ? "Pl0000.startPhaseEventFlightUnit" : "Pl0000.endPhaseEventFlightUnit";
    if (!script::call_by_name(fn, pilot).error.empty()) {
        return false;
    }
    if (!on) {
        mem::safe_write<int32_t>(pilot + offsets::Pl0000::shooting_camera_mode, 0);
    }
    return true;
}

bool set_position(uintptr_t pilot, const Vector3f& pos) {
    if (!core::game_thread::is_game_thread() || !std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z)) {
        return false;
    }
    const auto ship = ship_object(pilot);
    const auto cur = ship ? mem::safe_read<Vector4f>(pilot + offsets::cModel::position) : std::nullopt;
    if (!cur) {
        return false;
    }
    const Vector3f delta{pos.x - cur->x, pos.y - cur->y, pos.z - cur->z};
    return move_by(*ship, delta) && move_by(pilot, delta);
}
} // namespace nierfw::sdk::flight
