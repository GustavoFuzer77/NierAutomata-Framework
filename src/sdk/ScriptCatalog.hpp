// Catalog of every script function the game registers ("Class.function"), with its native address and
// its C++ signature, plus a generic SEH-guarded caller for the ones that take/return plain values.
//
// NierFramework reversing (build 0x6AC89519, 2026-12-02):
// - Names: the list only stores CRC32("Class.function"); names are recovered by CRC-matching the
//   "Class.function" strings of the exe's read-only data (869/869 matched on this build).
// - Signatures: from the RTTI name of each node's vtable (see ScriptSignature.hpp).
// - Address: node+0x20 is the member function (this-adjustor at +0x28 is 0 for every node on this build).
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "ScriptSignature.hpp"

namespace nierfw::sdk::script {
struct Function {
    std::string name;    // "Pl0000.setCamReset" ("#<crc>" if the name was not found)
    uint32_t crc{};
    uintptr_t address{}; // native function
    Signature sig;
    bool parsed{};       // false: unknown signature encoding (sig is empty, never callable)
    // Owner is a game object class (global namespace, e.g. Pl0000 / EmBase / Behavior): called on an
    // entity's behavior. Otherwise it belongs to the game's script system (hap::*, app::*), whose
    // objects we can't locate yet.
    bool on_entity{};

    bool callable() const { return parsed && sig.callable(); }
    std::string display() const; // "int BehaviorAppBase.getHp() const"
};

using Catalog = std::vector<Function>;

// Built once, the first time the script-function table is available (null before that). Thread-safe.
std::shared_ptr<const Catalog> catalog();
const Function* find_function(const Catalog& c, std::string_view name);

struct Vec4 {
    float x{}, y{}, z{}, w{1.0f};
};
using Value = std::variant<std::monostate, bool, int64_t, double, Vec4>; // monostate = void

struct CallResult {
    std::optional<Value> value;
    std::string error; // empty on success
};

// Calls `fn` on `self` (an entity's behavior). Checks: game thread, signature callable, argument count
// and types, `self` RTTI derives from the owner class. SEH-guarded.
CallResult call(const Function& fn, uintptr_t self, std::span<const Value> args);

// Same as call(), looking the function up by name ("Pl0000.onFlashLight"). Error if the catalog is not built yet or the
// name is unknown. The one entry point for calling a game function from framework code.
CallResult call_by_name(std::string_view name, uintptr_t self, std::span<const Value> args = {});

// call_by_name for functions returning an integer (int/uint/enum/bool): the value, or nullopt on any error.
std::optional<int64_t> call_int(std::string_view name, uintptr_t self, std::span<const Value> args = {});
} // namespace nierfw::sdk::script
