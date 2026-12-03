// SEH-guarded invocation of plugin callbacks (no C++ objects in scope, required by __try).

#include <cstdint>

#include <Windows.h>

#include <nierframework/API.h>

#include "SehInvoke.hpp"

namespace nierfw::plugin {
bool invoke(NierFWVoidCallback cb, void* user) noexcept {
    __try {
        cb(user);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool invoke(NierFWEntityCallback cb, uint32_t handle, void* user) noexcept {
    __try {
        cb(handle, user);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool invoke(NierFWDamageCallback cb, const NierFWDamageEvent* e, void* user) noexcept {
    __try {
        cb(e, user);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool invoke_initialize(NierFWPluginInitializeFn fn, const NierFWPluginInitParam* param, bool* result) noexcept {
    __try {
        *result = fn(param);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
} // namespace nierfw::plugin
