// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.

#include <Windows.h>

#include "core/Addresses.hpp"
#include "core/GameThread.hpp"
#include "core/Memory.hpp"
#include "EntityList.hpp"
#include "Offsets.hpp"
#include "Rtti.hpp"
#include "ScriptCatalog.hpp"
#include "FlightUnit.hpp"
#include "SehCall.hpp"

#include "Objects.hpp"

namespace nierfw::sdk {
bool Model::is_a(uintptr_t object, std::string_view class_name) {
    const auto info = rtti::from_object(object);
    return info != nullptr && rtti::derives_from(*info, class_name);
}

std::optional<Vector4f> Model::position() const {
    return mem::safe_read<Vector4f>(m_address + offsets::cModel::position);
}

std::optional<float> Model::facing() const {
    return mem::safe_read<float>(m_address + offsets::cModel::facing);
}

std::optional<uintptr_t> Obj::entity() const {
    return mem::safe_read<uintptr_t>(m_address + offsets::cObj::entity);
}

std::optional<uint32_t> Obj::model_index() const {
    return mem::safe_read<uint32_t>(m_address + offsets::cObj::model_index);
}

std::optional<uint32_t> BehaviorAppBase::health_field() const {
    return mem::safe_read<uint32_t>(m_address + offsets::BehaviorAppBase::health);
}

std::optional<float> Pl0000::speed() const {
    return mem::safe_read<float>(m_address + offsets::Pl0000::speed);
}

std::optional<uint32_t> Pl0000::buddy_handle() const {
    return mem::safe_read<uint32_t>(m_address + offsets::Pl0000::buddy_handle);
}

bool set_model_position(uintptr_t behavior, const Vector3f& pos) {
    const auto info = behavior != 0 ? rtti::from_object(behavior) : nullptr;
    if (!core::game_thread::is_game_thread() || info == nullptr || !rtti::derives_from(*info, Model::CLASS) || !is_finite(pos)) {
        return false;
    }
    if (rtti::derives_from(*info, Pl0000::CLASS)) {
        if (flight::ship_of(behavior)) {
            return flight::set_position(behavior, pos); // teleporting the pilot alone is undone by its ship
        }
        const script::Value arg = script::Vec4{pos.x, pos.y, pos.z, 1.0f};
        return script::call_by_name("Pl0000.setPosResetHap", behavior, {&arg, 1}).error.empty();
    }
    const auto addr = behavior + offsets::cModel::position;
    const auto old = mem::safe_read<Vector4f>(addr);
    return old && mem::safe_write(addr, Vector4f{pos.x, pos.y, pos.z, old->w});
}

std::optional<Action> get_action(uintptr_t behavior) {
    const auto info = behavior != 0 ? rtti::from_object(behavior) : nullptr;
    if (info == nullptr || !rtti::derives_from(*info, "Behavior")) {
        return std::nullopt;
    }
    return mem::safe_read<Action>(behavior + offsets::Behavior::action);
}

bool set_action(uintptr_t behavior, const Action& action) {
    const auto info = behavior != 0 ? rtti::from_object(behavior) : nullptr;
    if (!core::game_thread::is_game_thread() || info == nullptr || !rtti::derives_from(*info, "Behavior") ||
        addresses::behavior_set_action == nullptr || !addresses::behavior_set_action->ok()) {
        return false;
    }
    // Virtual call through the object's own vtable (subclass overrides matter); the slot must point into game code.
    const auto vtable = mem::safe_read<uintptr_t>(behavior);
    const auto fn = vtable ? mem::safe_read<uintptr_t>(*vtable + offsets::Behavior::set_action_slot) : std::nullopt;
    const auto exe = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const auto section = fn ? mem::section_of(exe, *fn) : std::nullopt;
    if (!section || !section->executable) {
        return false;
    }
    const uint64_t args[4] = {static_cast<uint32_t>(action.action), static_cast<uint32_t>(action.sub),
                              static_cast<uint32_t>(action.a3), static_cast<uint32_t>(action.a4)};
    uint64_t out{};
    return seh::call_generic(*fn, behavior, args, 0, false, &out);
}

template <typename T> std::optional<T> behavior_as(uint32_t handle) {
    const auto entity = EntityList::get_by_handle(handle);
    return entity ? Model::cast_behavior<T>(*entity) : std::nullopt;
}
template std::optional<Model> behavior_as<Model>(uint32_t);
template std::optional<Obj> behavior_as<Obj>(uint32_t);
template std::optional<BehaviorAppBase> behavior_as<BehaviorAppBase>(uint32_t);
template std::optional<Pl0000> behavior_as<Pl0000>(uint32_t);
template std::optional<EmBase> behavior_as<EmBase>(uint32_t);
} // namespace nierfw::sdk
