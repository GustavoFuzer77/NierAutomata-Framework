// Calling the game's registered script functions by name ("Class.function").
// Signatures FROM AutomataMP (não validado na build atual): sdk/Behavior.hpp, sdk/BehaviorAppBase.hpp.
// Ported from AutomataMP (https://github.com/praydog/AutomataMP), MIT, (c) 2022 praydog.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nierfw::sdk::script {
enum class Shape { I32, F32, Void, VoidI32 }; // return/argument shape (first argument is always `this`)

struct Known {
    const char* name;      // registry key, e.g. "BehaviorAppBase.getHp"
    const char* owner;     // RTTI class `this` must derive from
    Shape shape;
    const char* signature; // for display
};

// Functions with a known signature (only these can be called).
const std::vector<Known>& known();
const Known* find_known(std::string_view name);

template <typename T> struct Result {
    std::optional<T> value;
    std::string error; // empty on success
};

// All calls: only on the game thread (core::game_thread::is_game_thread), only for a `self` whose RTTI
// derives from the function's owner class, SEH-guarded.
Result<int32_t> call_i32(std::string_view name, uintptr_t self);
Result<float> call_f32(std::string_view name, uintptr_t self);
Result<bool> call_void(std::string_view name, uintptr_t self);
Result<bool> call_void_i32(std::string_view name, uintptr_t self, int32_t arg);

// Native address of a registered function (cached). Any thread.
std::optional<uintptr_t> address_of(std::string_view name);

// Last getHp/getHpMax obtained on the game thread for an entity handle (for UI / field cross-checks).
struct HpSample {
    int32_t hp;
    int32_t hp_max;
};
std::optional<HpSample> last_hp(uint32_t handle);
// Queues a getHp/getHpMax query for the entity on the game thread (no-op if one is pending).
void request_hp(uint32_t handle);
} // namespace nierfw::sdk::script
