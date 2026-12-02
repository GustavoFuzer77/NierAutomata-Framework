#include <algorithm>
#include <cctype>
#include <string>

#include <Windows.h>

#include "core/Addresses.hpp"
#include "core/GameThread.hpp"
#include "core/Memory.hpp"
#include "Offsets.hpp"

#include "GameState.hpp"

namespace nierfw::sdk::game {
namespace {
namespace off = offsets::GameFlags;

uint32_t group_offset(FlagGroup g) {
    switch (g) {
    case FlagGroup::STA: return off::sta;
    case FlagGroup::STP: return off::stp;
    case FlagGroup::GAME: return off::game;
    case FlagGroup::DISP: return off::disp;
    }
    return 0;
}

// Address of the uint32 word holding `bit`, and its mask (the game numbers bits MSB-first).
std::optional<std::pair<uintptr_t, uint32_t>> locate(FlagGroup g, uint32_t bit) {
    if (addresses::game_flags == nullptr || bit >= group_bits(g)) {
        return std::nullopt;
    }
    const auto base = addresses::game_flags->get();
    if (!base) {
        return std::nullopt;
    }
    return std::pair{*base + group_offset(g) + (bit >> 5) * 4, 0x80000000u >> (bit & 31)};
}
} // namespace

std::optional<FlagGroup> parse_group(std::string_view name) {
    std::string up{name};
    std::ranges::transform(up, up.begin(), [](char c) { return static_cast<char>(std::toupper(static_cast<unsigned char>(c))); });
    if (up == "STA") {
        return FlagGroup::STA;
    }
    if (up == "STP") {
        return FlagGroup::STP;
    }
    if (up == "GAME") {
        return FlagGroup::GAME;
    }
    if (up == "DISP") {
        return FlagGroup::DISP;
    }
    return std::nullopt;
}

const char* group_name(FlagGroup g) {
    switch (g) {
    case FlagGroup::STA: return "STA";
    case FlagGroup::STP: return "STP";
    case FlagGroup::GAME: return "GAME";
    case FlagGroup::DISP: return "DISP";
    }
    return "?";
}

uint32_t group_bits(FlagGroup g) {
    switch (g) {
    case FlagGroup::STA: return off::sta_bits;
    case FlagGroup::STP: return off::stp_bits;
    case FlagGroup::GAME: return off::game_bits;
    case FlagGroup::DISP: return off::disp_bits;
    }
    return 0;
}

std::optional<bool> flag(FlagGroup g, uint32_t bit) {
    const auto loc = locate(g, bit);
    const auto word = loc ? mem::safe_read<uint32_t>(loc->first) : std::nullopt;
    return word ? std::optional{(*word & loc->second) != 0} : std::nullopt;
}

std::vector<uint32_t> set_flags(FlagGroup g) {
    std::vector<uint32_t> out{};
    for (uint32_t w = 0; w < group_bits(g) / 32; ++w) {
        const auto loc = locate(g, w * 32);
        const auto word = loc ? mem::safe_read<uint32_t>(loc->first) : std::nullopt;
        if (!word) {
            return {};
        }
        for (uint32_t b = 0; b < 32; ++b) {
            if ((*word & (0x80000000u >> b)) != 0) {
                out.push_back(w * 32 + b);
            }
        }
    }
    return out;
}

bool set_flag(FlagGroup g, uint32_t bit, bool on) {
    if (!core::game_thread::is_game_thread()) {
        return false;
    }
    const auto loc = locate(g, bit);
    if (!loc || !mem::safe_read<uint32_t>(loc->first)) {
        return false;
    }
    // The game updates these words with plain or/and on its own thread; we are on that thread too.
    auto* word = reinterpret_cast<volatile LONG*>(loc->first);
    if (on) {
        InterlockedOr(word, static_cast<LONG>(loc->second));
    } else {
        InterlockedAnd(word, static_cast<LONG>(~loc->second));
    }
    return true;
}

std::optional<bool> is_paused() {
    if (addresses::pause_state == nullptr) {
        return std::nullopt;
    }
    const auto a = addresses::pause_state->get();
    const auto v = a ? mem::safe_read<uint32_t>(*a) : std::nullopt;
    return v ? std::optional{(*v & offsets::PauseState::menu_open) != 0} : std::nullopt;
}

std::optional<bool> is_loading() {
    if (addresses::loading_flag == nullptr) {
        return std::nullopt;
    }
    const auto a = addresses::loading_flag->get();
    const auto v = a ? mem::safe_read<int32_t>(*a) : std::nullopt;
    return v ? std::optional{*v == 0} : std::nullopt;
}
} // namespace nierfw::sdk::game
