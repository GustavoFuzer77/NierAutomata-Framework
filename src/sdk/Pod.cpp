#include "Pod.hpp"

#include "core/Memory.hpp"
#include "EntityList.hpp"
#include "Offsets.hpp"
#include "Player.hpp"
#include "Rtti.hpp"
#include "ScriptCatalog.hpp"

namespace nierfw::sdk {
std::optional<PodInfo> pod(int index) {
    if (index < 0 || index > 2) {
        return std::nullopt;
    }
    const auto player = Player::get();
    if (!player) {
        return std::nullopt;
    }
    const auto handle = mem::safe_read<uint32_t>(player->behavior() + offsets::Pl0000::pod_handles + index * 4);
    if (!handle || *handle == 0 || *handle == 0xFFFFFFFF) {
        return std::nullopt;
    }
    const auto entity = EntityList::get_by_handle(*handle);
    const auto behavior = entity ? entity->behavior() : std::nullopt;
    if (!behavior) {
        return std::nullopt;
    }
    const auto info = rtti::from_object(*behavior);
    if (info == nullptr || !rtti::derives_from(*info, "BehaviorFunnel")) {
        return std::nullopt;
    }
    PodInfo out{};
    out.index = index;
    out.handle = *handle;
    out.behavior = *behavior;
    out.position = mem::safe_read<Vector4f>(*behavior + offsets::cModel::position).value_or(Vector4f{});
    out.firing = mem::safe_read<int32_t>(*behavior + offsets::BehaviorFunnel::fire_state).value_or(0) == 4;
    return out;
}

std::optional<PodInfo> active_pod() {
    const auto player = Player::get();
    if (!player) {
        return std::nullopt;
    }
    const auto index = player->pod();
    return index ? pod(*index) : std::nullopt;
}
namespace {
// Calls a void() script function on the player's behavior (checks game thread + class, SEH-guarded).
bool call_on_player(const Player& player, const char* name) {
    const auto cat = script::catalog();
    const auto* fn = cat ? script::find_function(*cat, name) : nullptr;
    return fn != nullptr && script::call(*fn, player.behavior(), {}).error.empty();
}
} // namespace

bool set_pod_control(bool on) {
    const auto player = Player::get();
    if (!player) {
        return false;
    }
    if (on) {
        return call_on_player(*player, "Pl0000.startPodMoveMode");
    }
    const bool ended = call_on_player(*player, "Pl0000.endPodMoveMode");
    return call_on_player(*player, "Behavior.onTrans") && ended;
}

std::optional<bool> pod_control() {
    const auto player = Player::get();
    const auto v = player ? mem::safe_read<int32_t>(player->behavior() + offsets::Pl0000::pod_move_mode) : std::nullopt;
    return v ? std::optional<bool>{*v != 0} : std::nullopt;
}
} // namespace nierfw::sdk
