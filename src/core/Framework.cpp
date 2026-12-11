#include <cstdint>

#include <Windows.h>

#include <spdlog/spdlog.h>

#include "Addresses.hpp"
#include "AnchorResolver.hpp"
#include "Config.hpp"
#include "CameraHook.hpp"
#include "DamageHooks.hpp"
#include "MeshOverrides.hpp"
#include "PodHooks.hpp"
#include "GameThread.hpp"
#include "InputHooks.hpp"
#include "MemoryPools.hpp"
#include "Log.hpp"
#include "Paths.hpp"
#include "Version.hpp"
#include "EventBus.hpp"
#include "api/lua/ScriptRunner.hpp"
#include "api/plugin/PluginLoader.hpp"
#include "loader/D3D11Hook.hpp"
#include "loader/Dinput8Proxy.hpp"
#include "sdk/Player.hpp"
#include "ui/Renderer.hpp"

#include "Framework.hpp"

namespace nierfw {
namespace {
HANDLE g_first_present_event{};

void on_present(IDXGISwapChain* swapchain) {
    static bool signaled = false;
    if (!signaled) {
        signaled = true;
        SetEvent(g_first_present_event);
    }

    ui::on_present(swapchain);
}
} // namespace

Framework::Framework(HMODULE self)
    : m_self{self} {
    // config::load() and addresses::register_all() already ran in DllMain.
    log::init(config::get().console, config::get().log_level);

    spdlog::info("NierFramework {} starting (built {} {})", NIERFW_VERSION_STRING, __DATE__, __TIME__);
    read_game_info();
    core::memory_pools::log_startup_report();

    if (loader::load_original_dinput8() != nullptr) {
        spdlog::info("Original dinput8.dll loaded");
    } else {
        spdlog::error("Failed to load System32\\dinput8.dll");
    }

    g_first_present_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);

    ui::install_cursor_hooks();
    core::input::install_hooks();

    // Lua runs only on the render thread, once per frame of the game's own swapchain, before the UI.
    ui::set_on_frame([] {
        core::game_thread::on_present();
        core::camera::on_present();
        lua::ScriptRunner::get().on_frame();
        core::EventBus::get().dispatch_frame(); // native plugins' on_frame
    });

    m_d3d11_hooked = loader::install_d3d11_hook(loader::D3D11Callbacks{
        .on_present = &on_present,
        .on_pre_resize = &ui::on_pre_resize,
        .on_post_resize = &ui::on_post_resize,
    });

    if (m_d3d11_hooked) {
        spdlog::info("D3D11 hooks installed, waiting for first Present");
    } else {
        spdlog::error("D3D11 hook failed: UI disabled (the game keeps running)");
    }
}

void Framework::late_init() {
    auto& anchors = core::AnchorResolver::get();

    // Resolve anchors once the game is actually rendering: by then the executable is fully
    // initialized (any startup unpacking done) and scanning here doesn't stall the render thread.
    const DWORD wait = m_d3d11_hooked ? WaitForSingleObject(g_first_present_event, 60'000) : WAIT_TIMEOUT;
    if (wait != WAIT_OBJECT_0) {
        spdlog::warn("No Present seen yet, resolving anchors anyway");
    }

    anchors.resolve_all(GetModuleHandleW(nullptr));

    // Game-thread hooks (GameUpdate / EntitySpawn) need resolved anchors.
    core::game_thread::install_hooks();
    core::EventBus::get().on_update([] { sdk::tick_god_mode(); }); // Player tab "God mode"
    core::damage::install_hooks();
    core::pod::install_hooks();
    core::mesh_override::install_hooks();

    // Experimental camera hook (Camera tab).
    core::camera::install_hook();

    // Native plugins last: they may query anchors and register for game-thread events.
    plugin::load_all();
}

void Framework::read_game_info() {
    spdlog::info("Game dir: {}", paths::to_utf8(paths::game_dir()));

    // PE header info identifies the exact game build (useful when anchors break after a patch).
    const auto base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);

    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);

    m_game.base = reinterpret_cast<uintptr_t>(base);
    m_game.size_of_image = nt->OptionalHeader.SizeOfImage;
    m_game.timestamp = nt->FileHeader.TimeDateStamp;
    m_game.exe_name = paths::to_utf8(std::filesystem::path{exe}.filename());

    spdlog::info("Game module: {} base=0x{:X} size=0x{:X} timestamp=0x{:08X}", m_game.exe_name, m_game.base, m_game.size_of_image,
        m_game.timestamp);
}
} // namespace nierfw
