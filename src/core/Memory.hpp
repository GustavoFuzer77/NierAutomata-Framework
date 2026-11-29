#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace nierfw::mem {
// Copies memory under SEH. Returns false (instead of crashing) if any byte is unreadable.
bool safe_copy(void* dst, const void* src, size_t size) noexcept;

// Reads a T from a game address; nullopt if the address is null or unreadable.
template <typename T> std::optional<T> safe_read(uintptr_t address) noexcept {
    T value{};
    if (address == 0 || !safe_copy(&value, reinterpret_cast<const void*>(address), sizeof(T))) {
        return std::nullopt;
    }
    return value;
}

// PE section info for an address inside a loaded module.
struct SectionInfo {
    std::string name;
    bool executable{};
    bool writable{};
};
std::optional<SectionInfo> section_of(uintptr_t module_base, uintptr_t address);
} // namespace nierfw::mem
