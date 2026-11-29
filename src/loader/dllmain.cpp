// NierFramework - DLL entry point.
// DllMain only spawns the init thread; nothing heavy runs under the loader lock.

#include <Windows.h>

#include "core/Framework.hpp"

namespace {
DWORD WINAPI startup_thread(LPVOID param) {
    nierfw::g_framework = new nierfw::Framework{static_cast<HMODULE>(param)};
    nierfw::g_framework->late_init();
    return 0;
}
} // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);

        if (const auto thread = CreateThread(nullptr, 0, startup_thread, module, 0, nullptr); thread != nullptr) {
            CloseHandle(thread);
        }
    }

    return TRUE;
}
