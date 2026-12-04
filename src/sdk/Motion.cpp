#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "core/Addresses.hpp"
#include "core/GameThread.hpp"
#include "core/Memory.hpp"
#include "Offsets.hpp"
#include "Rtti.hpp"
#include "SehCall.hpp"

#include "Motion.hpp"

namespace nierfw::sdk::motion {
namespace {
namespace unit_off = offsets::MotionUnit;
namespace node_off = offsets::NodePlay;
namespace mot_off = offsets::MotData;

constexpr std::string_view NODE_PLAY_CLASS = "Animation::Motion::NodePlay";
constexpr int MAX_NODES = 16; // the list is a game structure: never trust it to end

bool is_node_play(uintptr_t node) {
    const auto info = rtti::from_object(node);
    return info != nullptr && info->name == NODE_PLAY_CLASS;
}

std::optional<Playing> read_node(uintptr_t node) {
    const auto mot = mem::safe_read<uintptr_t>(node + node_off::mot);
    const auto magic = mot ? mem::safe_read<std::array<char, 4>>(*mot) : std::nullopt;
    if (!magic || std::memcmp(magic->data(), "mot", 4) != 0) {
        return std::nullopt;
    }
    const auto name = mem::safe_read<std::array<char, mot_off::name_size>>(*mot + mot_off::name);
    const auto frames = mem::safe_read<uint16_t>(*mot + mot_off::frame_count);
    const auto time = mem::safe_read<float>(node + node_off::time);
    const auto length = mem::safe_read<float>(node + node_off::length);
    const auto speed = mem::safe_read<float>(node + node_off::speed);
    const auto loops = mem::safe_read<int32_t>(node + node_off::loops);
    if (!name || !frames || !time || !length || !speed || !loops || !std::isfinite(*time) || !std::isfinite(*length)) {
        return std::nullopt;
    }

    Playing p{};
    p.name.assign(name->data(), strnlen(name->data(), name->size()));
    p.time = *time;
    p.length = *length;
    p.speed = *speed;
    p.frames = *frames;
    p.loops = *loops;
    p.frame = (*length > 0.0f && *frames > 1) ? *time / *length * static_cast<float>(*frames - 1) : 0.0f;
    return p;
}

std::optional<uintptr_t> unit_of(uintptr_t entity) {
    const auto unit = entity != 0 ? mem::safe_read<uintptr_t>(entity + offsets::Entity::motion_unit) : std::nullopt;
    if (!unit || *unit == 0 || mem::safe_read<uintptr_t>(*unit + unit_off::entity) != entity) { // back-pointer check
        return std::nullopt;
    }
    return unit;
}
} // namespace

bool play(uintptr_t entity, uint32_t number, float blend) {
    if (!core::game_thread::is_game_thread() || number > 0xFFFF || !std::isfinite(blend) || blend < 0.0f ||
        addresses::motion_play == nullptr || !addresses::motion_play->ok()) {
        return false;
    }
    const auto unit = unit_of(entity);
    if (!unit) {
        return false;
    }
    std::array<char, 8> text{};
    std::snprintf(text.data(), text.size(), "%04x", number);
    uint64_t out{};
    return seh::call_play_motion(*addresses::motion_play->get(), *unit, text.data(), 0, blend, 1.0f, 0, -1.0f, 1.0f, &out);
}

std::vector<Playing> playing(uintptr_t entity) {
    std::vector<Playing> out{};
    const auto unit = unit_of(entity);
    if (!unit) {
        return out;
    }
    auto link = mem::safe_read<uintptr_t>(*unit + unit_off::first_node);
    for (int i = 0; link && *link != 0 && i < MAX_NODES; ++i) {
        const auto node = *link - node_off::list_link;
        if (!is_node_play(node)) {
            break;
        }
        if (auto p = read_node(node)) {
            out.push_back(std::move(*p));
        }
        link = mem::safe_read<uintptr_t>(*link); // next
    }
    return out;
}
} // namespace nierfw::sdk::motion
