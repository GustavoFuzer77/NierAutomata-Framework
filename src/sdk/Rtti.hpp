#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nierfw::sdk::rtti {
// Class info recovered from the MSVC RTTI of a vtable (CompleteObjectLocator -> TypeDescriptor /
// ClassHierarchyDescriptor). This is the compiler ABI, not game data, and every read is SEH-checked,
// so it's safe on arbitrary/stale object pointers.
struct ClassInfo {
    std::string name;               // undecorated, e.g. "Pl0000", "app::layout_obj::StateGet"
    std::string decorated;          // e.g. ".?AVPl0000@@"
    std::vector<std::string> bases; // full hierarchy as listed by the compiler, self first
};

// Cached per vtable (thread-safe). nullptr if the vtable has no readable RTTI.
std::shared_ptr<const ClassInfo> from_vtable(uintptr_t vtable);
std::shared_ptr<const ClassInfo> from_object(uintptr_t object);

bool derives_from(const ClassInfo& info, std::string_view class_name);

// ".?AVFoo@bar@@" -> "bar::Foo". Templates/unknown forms are returned unchanged.
std::string undecorate(std::string_view decorated);
} // namespace nierfw::sdk::rtti
