// NierFramework - DLL entry point.
// DllMain applies what must happen before the game starts (memory pools) and spawns the init thread;
// nothing heavy runs under the loader lock.

#include <Windows.h>

#include "core/Addresses.hpp"
#include "core/Config.hpp"
#include "core/Framework.hpp"
#include "core/MemoryPools.hpp"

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

        // Before any game code runs (the exe imports dinput8.dll statically): what must change before the
        // game starts. Light work only: config, anchor registration and the memory pool sizes.
        nierfw::config::load();
        nierfw::addresses::register_all(nierfw::core::AnchorResolver::get());
        nierfw::core::memory_pools::apply_at_startup();

        if (const auto thread = CreateThread(nullptr, 0, startup_thread, module, 0, nullptr); thread != nullptr) {
            CloseHandle(thread);
        }
    }

    return TRUE;
}
