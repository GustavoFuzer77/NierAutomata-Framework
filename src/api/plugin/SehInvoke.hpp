#pragma once

#include <cstdint>

#include <nierframework/API.h>

namespace nierfw::plugin {
// Return false if the plugin code raised an SEH exception.
bool invoke(NierFWVoidCallback cb, void* user) noexcept;
bool invoke(NierFWEntityCallback cb, uint32_t handle, void* user) noexcept;
bool invoke(NierFWDamageCallback cb, const NierFWDamageEvent* e, void* user) noexcept;
bool invoke_initialize(NierFWPluginInitializeFn fn, const NierFWPluginInitParam* param, bool* result) noexcept;
} // namespace nierfw::plugin
