// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.

#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <format>
#include <mutex>
#include <unordered_map>
#include <vector>

#include <spdlog/spdlog.h>

#include "core/Addresses.hpp"
#include "core/Config.hpp"
#include "core/GameThread.hpp"
#include "core/Memory.hpp"
#include "Entity.hpp"
#include "EntityList.hpp"
#include "Offsets.hpp"
#include "SehCall.hpp"

#include "Spawn.hpp"

namespace nierfw::sdk::spawn {
namespace {
// FROM AutomataMP (não validado na build atual): EntitySpawnParams::PositionalData.
struct alignas(16) Placement {
    Vector4f forward{1.0f, 0.0f, 0.0f, 0.0f};
    Vector4f up{0.0f, 1.0f, 0.0f, 0.0f};
    Vector4f right{0.0f, 0.0f, 1.0f, 0.0f};
    Vector4f w{0.0f, 0.0f, 0.0f, 1.0f};
    Vector4f position{0.0f, 0.0f, 0.0f, 1.0f};
    Vector4f unknown{0.0f, 0.0f, 0.0f, 0.0f}; // AutomataMP copies the player's cModel+0x90 here
    Vector4f unknown2{1.0f, 1.0f, 1.0f, 0.0f};
    std::array<uint32_t, 8> tail{0, 0, 0, 0, 0, 0, 1, 0};
};
static_assert(sizeof(Placement) == 0x90);

// FROM AutomataMP (não validado na build atual): EntitySpawnParams.
struct Params {
    const char* name{};
    uint32_t model{};
    uint32_t model2{};
    Placement* placement{};
    uint64_t unk1{0};
    uint32_t unk2{1};
    uint32_t pad{0};
    uint64_t unk3{0};
    Vector4f unk4{};
    Vector4f unk5{};
    uint64_t unk6{0};
};
} // namespace

std::optional<uint32_t> spawn(const std::string& name, uint32_t model, uint32_t model2, const Vector3f& pos) {
    const auto fn = addresses::entity_spawn;
    const auto self = addresses::entity_spawn_this;
    if (!core::game_thread::is_game_thread() || fn == nullptr || !fn->ok() || self == nullptr || !self->ok() ||
        !std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z) || name.empty() || name.size() > 31) {
        return std::nullopt;
    }
    Placement placement{};
    placement.position = Vector4f{pos.x, pos.y, pos.z, 1.0f};
    if (const auto player = EntityList::current_player_handle()) {
        if (const auto e = EntityList::get_by_handle(*player)) {
            const auto behavior = mem::safe_read<uintptr_t>(e->address() + Entity::OFFSET_BEHAVIOR);
            if (behavior && *behavior != 0) {
                placement.unknown = mem::safe_read<Vector4f>(*behavior + 0x90).value_or(Vector4f{});
            }
        }
    }
    Params params{};
    params.name = name.c_str();
    params.model = model;
    params.model2 = model2;
    params.placement = &placement;

    const uint64_t args[4]{reinterpret_cast<uint64_t>(&params), 0, 0, 0};
    uint64_t out{};
    if (!seh::call_generic(*fn->get(), *self->get(), args, 0, false, &out) || out == 0) {
        spdlog::warn("[Spawn] '{}' model {:#x}/{:#x}: the game returned no entity", name, model, model2);
        return std::nullopt;
    }
    const auto handle = mem::safe_read<uint32_t>(out + Entity::OFFSET_HANDLE);
    spdlog::info("[Spawn] '{}' model {:#x}/{:#x} -> entity {:#x} handle {:#x}", name, model, model2, out, handle.value_or(0));
    return handle;
}

namespace {
std::mutex g_override_mutex;
std::unordered_map<uint32_t, uint32_t> g_overrides; // behavior id -> visual id

std::string read_name(uintptr_t params) {
    const auto ptr = mem::safe_read<uintptr_t>(params + offsetof(Params, name));
    const auto raw = ptr && *ptr != 0 ? mem::safe_read<std::array<char, 32>>(*ptr) : std::nullopt;
    return raw ? std::string{raw->data(), strnlen(raw->data(), raw->size())} : std::string{"?"};
}
} // namespace

namespace {
bool call_model_fn(core::Anchor* anchor, uint32_t model, uint64_t* out) {
    if (anchor == nullptr || !anchor->ok() || model == 0) {
        return false;
    }
    const uint64_t args[4]{};
    return seh::call_generic(*anchor->get(), model, args, 0, false, out);
}

// Keeps / drops the framework's reference on a model, on the game thread.
void hold_model(uint32_t model, bool hold) {
    core::game_thread::run_on_game_thread([model, hold] {
        if (hold) {
            const bool ok = request_model(model);
            spdlog::info("[Spawn] requested model {:#x}: {}", model, ok ? "ok" : "FAILED");
        } else {
            release_model(model);
        }
    });
}
} // namespace

bool request_model(uint32_t model) {
    uint64_t out{};
    return core::game_thread::is_game_thread() && call_model_fn(addresses::model_request, model, &out) && static_cast<uint32_t>(out) != 0;
}

void release_model(uint32_t model) {
    uint64_t out{};
    if (core::game_thread::is_game_thread()) {
        call_model_fn(addresses::model_release, model, &out);
    }
}

bool model_loaded(uint32_t model) {
    uint64_t out{};
    return call_model_fn(addresses::model_is_loaded, model, &out) && static_cast<uint32_t>(out) != 0;
}

void set_visual_override(uint32_t behavior, uint32_t visual) {
    uint32_t old = 0;
    {
        std::scoped_lock _{g_override_mutex};
        if (const auto it = g_overrides.find(behavior); it != g_overrides.end()) {
            old = it->second;
        }
        if (visual == 0) {
            g_overrides.erase(behavior);
        } else {
            g_overrides[behavior] = visual;
        }
    }
    if (old == visual) {
        return;
    }
    if (visual != 0) {
        hold_model(visual, true);
    }
    if (old != 0) {
        hold_model(old, false);
    }
    spdlog::info("[Spawn] visual override {:#x} -> {:#x}", behavior, visual);
}

void clear_visual_overrides() {
    std::unordered_map<uint32_t, uint32_t> old;
    {
        std::scoped_lock _{g_override_mutex};
        old.swap(g_overrides);
    }
    for (const auto& [behavior, visual] : old) {
        hold_model(visual, false);
    }
}

std::optional<uint32_t> visual_override(uint32_t behavior) {
    std::scoped_lock _{g_override_mutex};
    const auto it = g_overrides.find(behavior);
    return it != g_overrides.end() ? std::optional<uint32_t>{it->second} : std::nullopt;
}

namespace {
// File-name aliases of rewritten spawns ("pl0000" -> "pl0100"): kept for the session, the swapped entities live on.
struct Alias {
    std::string from, to;
};
std::mutex g_alias_mutex;
std::vector<Alias> g_aliases;
std::atomic<bool> g_have_aliases{false};
std::atomic<uint64_t> g_alias_hits{0};

void add_file_alias(uint32_t behavior, uint32_t visual) {
    const auto from = model_prefix(behavior);
    const auto to = model_prefix(visual);
    if (from.empty() || to.empty() || from == to) {
        return;
    }
    std::scoped_lock _{g_alias_mutex};
    for (const auto& a : g_aliases) {
        if (a.from == from && a.to == to) {
            return;
        }
    }
    g_aliases.push_back({from, to});
    g_have_aliases = true;
    spdlog::info("[Spawn] file alias {} -> {} (files the behavior looks up under its own name)", from, to);
}
} // namespace

std::string model_prefix(uint32_t model) {
    const auto anchor = addresses::model_name;
    if (anchor == nullptr || !anchor->ok() || model == 0) {
        return {};
    }
    std::array<char, 64> buf{};
    const uint64_t args[4]{buf.size(), model, 0, 0};
    uint64_t out{};
    if (!seh::call_generic(*anchor->get(), reinterpret_cast<uintptr_t>(buf.data()), args, 0, false, &out)) {
        return {};
    }
    return std::string{buf.data(), strnlen(buf.data(), buf.size())};
}

bool has_file_aliases() {
    return g_have_aliases.load(std::memory_order_relaxed);
}

int32_t find_with_aliases(const char* name, int32_t (*find)(uintptr_t, const char*), uintptr_t set) {
    if (name == nullptr) {
        return -1;
    }
    std::vector<Alias> aliases;
    {
        std::scoped_lock _{g_alias_mutex};
        aliases = g_aliases;
    }
    for (const auto& a : aliases) {
        if (_strnicmp(name, a.from.c_str(), a.from.size()) != 0) {
            continue;
        }
        const auto alt = a.to + (name + a.from.size());
        if (const auto r = find(set, alt.c_str()); r != -1) {
            if (g_alias_hits.fetch_add(1, std::memory_order_relaxed) < 32) {
                spdlog::info("[Spawn] file '{}' missing, using '{}'", name, alt);
            }
            return r;
        }
    }
    return -1;
}

Pending before_spawn(uintptr_t params) {
    Pending p{params};
    const auto visual = mem::safe_read<uint32_t>(params + offsetof(Params, model));
    const auto behavior = mem::safe_read<uint32_t>(params + offsetof(Params, model2));
    if (!visual || !behavior) {
        return p;
    }
    p.visual = *visual;
    if (const auto to = visual_override(*behavior); to && *to != *visual) {
        if (!model_loaded(*to)) { // the game crashes on a model whose files are not loaded
            spdlog::warn("[Spawn] '{}': visual model {:#x} not loaded yet, spawn kept its own ({:#x})", read_name(params), *to, *visual);
            return p;
        }
        add_file_alias(*behavior, *to);
        p.rewritten = mem::safe_write<uint32_t>(params + offsetof(Params, model), *to);
    }
    return p;
}

void after_spawn(const Pending& p, uintptr_t entity) {
    if (p.params == 0) {
        return;
    }
    if (config::get().log_spawns || p.rewritten) {
        const auto visual = mem::safe_read<uint32_t>(p.params + offsetof(Params, model)).value_or(0);
        const auto behavior = mem::safe_read<uint32_t>(p.params + offsetof(Params, model2)).value_or(0);
        const auto handle = entity != 0 ? mem::safe_read<uint32_t>(entity + Entity::OFFSET_HANDLE).value_or(0) : 0;
        spdlog::info("[Spawn] game: '{}' visual {:#x}{} behavior {:#x} -> entity {:#x} handle {:#x}", read_name(p.params), visual,
                     p.rewritten ? std::format(" (was {:#x})", p.visual) : std::string{}, behavior, entity, handle);
    }
    if (p.rewritten) { // the params belong to the caller: give it back what it passed
        mem::safe_write<uint32_t>(p.params + offsetof(Params, model), p.visual);
    }
}
} // namespace nierfw::sdk::spawn
