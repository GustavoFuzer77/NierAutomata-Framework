// Smoke-test plugin: its on_update callback dereferences null on the 3rd tick. The framework must catch
// the SEH exception, remove the callback, log it and keep running.

#include <nierframework/API.h>

namespace {
const NierFWFunctions* g_fn{};
int g_ticks = 0;

void on_update(void*) {
    if (++g_ticks == 3) {
        volatile int* p = nullptr;
        *p = 42; // intentional access violation
    }
}
} // namespace

extern "C" __declspec(dllexport) bool nierfw_plugin_initialize(const NierFWPluginInitParam* param) {
    g_fn = param->functions;
    g_fn->on_update(&on_update, nullptr);
    g_fn->log(NIERFW_LOG_INFO, "[crash_plugin] initialized");
    return true;
}
