#pragma once

#include <cstdint>

namespace nierfw::sdk::seh {
// Each returns false if the native function raised an SEH exception.
bool call_i32(uintptr_t fn, uintptr_t self, int32_t* out) noexcept;
bool call_f32(uintptr_t fn, uintptr_t self, float* out) noexcept;
bool call_void(uintptr_t fn, uintptr_t self) noexcept;
bool call_void_i32(uintptr_t fn, uintptr_t self, int32_t arg) noexcept;
} // namespace nierfw::sdk::seh
