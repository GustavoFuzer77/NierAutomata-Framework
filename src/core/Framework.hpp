#pragma once

#include <cstdint>
#include <string>

#include <Windows.h>

namespace nierfw {
struct GameInfo {
    uintptr_t base{};
    uint32_t size_of_image{};
    uint32_t timestamp{}; // PE TimeDateStamp, identifies the game build
    std::string exe_name{};
};

// Owns framework lifetime. Created on a dedicated thread spawned from DllMain.
class Framework {
public:
    explicit Framework(HMODULE self);
    // Blocking part of init (waits for the first Present, resolves anchors). Runs on the init thread.
    void late_init();

    HMODULE self_module() const { return m_self; }
    const GameInfo& game_info() const { return m_game; }
    bool d3d11_hooked() const { return m_d3d11_hooked; }

private:
    void read_game_info();

    HMODULE m_self{};
    GameInfo m_game{};
    bool m_d3d11_hooked{};
};

inline Framework* g_framework{};
} // namespace nierfw
