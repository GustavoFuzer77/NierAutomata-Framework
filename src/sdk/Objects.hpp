// Typed, non-owning wrappers over engine objects (mirror of the RTTI hierarchy).
// Offsets: sdk/Offsets.hpp (ported from AutomataMP, MIT, (c) 2022 praydog).
//
// A wrapper can only be created through from()/cast(), which checks the object's RTTI derives from the
// class, so field reads are never done on an object of the wrong type. Every read is SEH-checked.
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "Entity.hpp"
#include "Math.hpp"

namespace nierfw::sdk {
class Model {
public:
    static constexpr std::string_view CLASS = "cModel";

    // Behavior object of the entity, if it derives from T::CLASS.
    template <typename T> static std::optional<T> cast_behavior(const Entity& entity) {
        const auto b = entity.behavior();
        if (!b || !is_a(*b, T::CLASS)) {
            return std::nullopt;
        }
        return T{*b};
    }

    explicit Model(uintptr_t address)
        : m_address{address} {}

    uintptr_t address() const { return m_address; }

    std::optional<Vector4f> position() const;
    std::optional<float> facing() const;

protected:
    static bool is_a(uintptr_t object, std::string_view class_name);

    uintptr_t m_address{};
};

class Obj : public Model {
public:
    static constexpr std::string_view CLASS = "cObj";
    using Model::Model;

    std::optional<uintptr_t> entity() const; // back-pointer to the owning Entity
    std::optional<uint32_t> model_index() const;
};

class BehaviorAppBase : public Obj {
public:
    static constexpr std::string_view CLASS = "BehaviorAppBase";
    using Obj::Obj;

    // Raw field read. Prefer the game's own getHp script function (sdk/ScriptFunctions) when on the game thread.
    std::optional<uint32_t> health_field() const;
};

class Pl0000 : public BehaviorAppBase {
public:
    static constexpr std::string_view CLASS = "Pl0000";
    using BehaviorAppBase::BehaviorAppBase;

    std::optional<float> speed() const;
    std::optional<uint32_t> buddy_handle() const;
};

class EmBase : public BehaviorAppBase {
public:
    static constexpr std::string_view CLASS = "EmBase";
    using BehaviorAppBase::BehaviorAppBase;
};

// Moves a cModel-derived behavior. Player characters (Pl0000) use the game's own teleport, Pl0000.setPosResetHap
// (+0x4F16B0 -> +0x4F0FA0: also resets the previous-frame positions and the velocity, so the physics does not pull
// it back). Anything else: EXPERIMENTAL direct write of cModel::position (the game may overwrite it on the next
// update). Game thread only; false if not a cModel, not finite or the call failed.
bool set_model_position(uintptr_t behavior, const Vector3f& pos);

// The game's action state machine (Behavior::setAction, vtable slot 0x90): what the character is doing (idle, run,
// attack, open a door...). set_action runs the object's own override (Pl0000, EmBase... add their checks), game thread
// only; false if the object is not a Behavior, the BehaviorSetAction anchor failed or the call faulted. An id the
// class does not know can crash the game later, outside our SEH guard.
struct Action {
    int32_t action{};
    int32_t sub{};
    int32_t a3{};
    int32_t a4{};
};
std::optional<Action> get_action(uintptr_t behavior);
bool set_action(uintptr_t behavior, const Action& action);

// Behavior of the entity with this handle as a T (Model, Pl0000...), nullopt if the entity is gone or its behavior does
// not derive from T::CLASS.
template <typename T> std::optional<T> behavior_as(uint32_t handle);
} // namespace nierfw::sdk
