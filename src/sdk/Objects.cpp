// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.

#include "core/GameThread.hpp"
#include "core/Memory.hpp"
#include "EntityList.hpp"
#include "Offsets.hpp"
#include "Rtti.hpp"
#include "ScriptCatalog.hpp"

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
        const script::Value arg = script::Vec4{pos.x, pos.y, pos.z, 1.0f};
        return script::call_by_name("Pl0000.setPosResetHap", behavior, {&arg, 1}).error.empty();
    }
    const auto addr = behavior + offsets::cModel::position;
    const auto old = mem::safe_read<Vector4f>(addr);
    return old && mem::safe_write(addr, Vector4f{pos.x, pos.y, pos.z, old->w});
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
