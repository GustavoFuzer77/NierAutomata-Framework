// Decoding of the game's script-function signatures.
//
// NierFramework reversing (build 0x6AC89519, 2026-12-02): every node of the script-function list is an
// object whose vtable is a template instance `hap::detail::PuidClassCall2<Owner, MemberFnPtr>`. Its MSVC
// RTTI name therefore spells the exact C++ signature of the native function, e.g.
//   .?AV?$PuidClassCall2@VBehaviorAppBase@@P81@EBAHXZ@detail@hap@@   -> int BehaviorAppBase::*() const
// This file only parses that compiler ABI string; it never touches game memory.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nierfw::sdk::script {
enum class Type {
    Void,
    Bool,
    Int32,
    UInt32,
    Int64,
    UInt64,
    Float,
    Double,
    Enum,  // passed as int32
    Vec4Ref, // const Hw::cVec4& (argument only): passed as a pointer to 4 floats x, y, z, w
    Other, // classes, references, pointers...: not callable from Lua
};

struct Param {
    Type type{Type::Other};
    std::string text; // C++ spelling for display, e.g. "int", "const cVec4&", "QuestId"
};

struct Signature {
    std::string owner;        // class the function is registered on, e.g. "Pl0000", "hap::MiscState"
    std::string declared_in;  // class declaring the method (may be a base), e.g. "cObj"
    Param ret;
    std::vector<Param> args;
    bool is_const{};

    // True when the return type and every argument are plain values we can pass in registers
    // (bool/int/float/enum, const Hw::cVec4& arguments, at most 4 arguments besides `this`).
    bool callable() const;
    // "int BehaviorAppBase.getHp() const" for name = "BehaviorAppBase.getHp".
    std::string format(std::string_view name) const;
};

inline constexpr size_t MAX_ARGS = 4;

// nullopt if `decorated` is not a PuidClassCall2 RTTI name or uses an encoding we don't understand.
std::optional<Signature> parse_puid_class_call(std::string_view decorated);
} // namespace nierfw::sdk::script
