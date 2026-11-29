#include <cstdint>

#include <Windows.h>

#include <spdlog/spdlog.h>

#include "Config.hpp"
#include "Log.hpp"
#include "Paths.hpp"
#include "Version.hpp"
#include "loader/D3D11Hook.hpp"
#include "loader/Dinput8Proxy.hpp"
#include "ui/Renderer.hpp"

#include "Framework.hpp"

namespace nierfw {
Framework::Framework(HMODULE self)
    : m_self{self} {
    config::load();
    log::init(config::get().console, config::get().log_level);

    spdlog::info("NierFramework {} starting (built {} {})", NIERFW_VERSION_STRING, __DATE__, __TIME__);
    read_game_info();

    if (loader::load_original_dinput8() != nullptr) {
        spdlog::info("Original dinput8.dll loaded");
    } else {
        spdlog::error("Failed to load System32\\dinput8.dll");
    }

    ui::install_cursor_hooks();

    m_d3d11_hooked = loader::install_d3d11_hook(loader::D3D11Callbacks{
        .on_present = &ui::on_present,
        .on_pre_resize = &ui::on_pre_resize,
        .on_post_resize = &ui::on_post_resize,
    });

    if (m_d3d11_hooked) {
        spdlog::info("D3D11 hooks installed, waiting for first Present");
    } else {
        spdlog::error("D3D11 hook failed: UI disabled (the game keeps running)");
    }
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
