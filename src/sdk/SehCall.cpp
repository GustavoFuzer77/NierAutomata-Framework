// SEH-guarded calls into native game functions. Kept in their own translation unit with no C++
// objects in scope (a requirement of __try/__except). A caught exception means the game function
// faulted: the call is abandoned and the caller logs it.

#include <cstdint>

#include <Windows.h>

#include "SehCall.hpp"

namespace nierfw::sdk::seh {
bool call_i32(uintptr_t fn, uintptr_t self, int32_t* out) noexcept {
    __try {
        *out = reinterpret_cast<int32_t (*)(uintptr_t)>(fn)(self);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool call_f32(uintptr_t fn, uintptr_t self, float* out) noexcept {
    __try {
        *out = reinterpret_cast<float (*)(uintptr_t)>(fn)(self);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool call_void(uintptr_t fn, uintptr_t self) noexcept {
    __try {
        reinterpret_cast<void (*)(uintptr_t)>(fn)(self);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool call_void_i32(uintptr_t fn, uintptr_t self, int32_t arg) noexcept {
    __try {
        reinterpret_cast<void (*)(uintptr_t, int32_t)>(fn)(self, arg);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace nierfw::sdk::seh
