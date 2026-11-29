#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace nierfw::sdk::fields {
enum class Type { U32, I32, F32, Bool, Vec4, Ptr, Handle };

enum class Status {
    Unverified, // FROM AutomataMP, not yet confirmed on the current build
    Validated,  // confirmed on the current build (see note)
};

// Runtime consistency check: true = consistent, false = inconsistent, nullopt = can't tell.
using CheckFn = std::optional<bool> (*)(uintptr_t entity, uintptr_t object);

struct Def {
    const char* owner; // RTTI class name that declares the field, e.g. "cModel"
    const char* name;
    uint32_t offset;
    Type type;
    Status status;
    const char* note; // origin / how it was validated
    CheckFn check{};  // optional self-check
};

// Every known field, in hierarchy order (cModel first).
const std::vector<Def>& all();

// Fields declared by `owner`.
std::vector<const Def*> for_class(const std::string& owner);

// Current value formatted for display; nullopt if unreadable.
std::optional<std::string> read_formatted(const Def& def, uintptr_t object);

const char* to_string(Type type);
} // namespace nierfw::sdk::fields
