// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <format>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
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
std::unordered_map<uint32_t, ModelRule> g_overrides; // behavior id -> rule
// Swapped entities still alive -> the models they hold. The game holds no reference on a swapped visual (for it the
// character is still its behavior's model): releasing ours while the entity lives unloads its files and crashes.
std::unordered_map<uint32_t, std::vector<uint32_t>> g_live;
// [Debug] LogSpawns file-lookup trace (trace_lookup): resource sets of swapped entities, names already logged.
std::mutex g_trace_mutex;
std::unordered_set<uintptr_t> g_traced_sets;
std::unordered_set<std::string> g_traced_names;
std::atomic<bool> g_tracing{false};
// Set on the spawning thread for the duration of a rewritten spawn: the entity looks its files up inside the spawn
// call, before after_spawn knows its resource set.
thread_local bool t_trace_spawn = false;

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

std::vector<uint32_t> ModelRule::models() const {
    std::vector<uint32_t> out{visual};
    out.insert(out.end(), extra.begin(), extra.end());
    return out;
}

std::optional<uint32_t> model_variant(uint32_t model) {
    const auto state = addresses::model_variant_state;
    const auto table = addresses::model_variant_table;
    if (state == nullptr || !state->ok() || table == nullptr || !table->ok()) {
        return std::nullopt;
    }
    if (mem::safe_read<int32_t>(*state->get()).value_or(0) == 0) {
        return std::nullopt;
    }
    for (uintptr_t e = *table->get(), n = 0; n < 64; e += 8, ++n) { // same walk as the game's helpers (+0x84ECC0)
        const auto key = mem::safe_read<int32_t>(e);
        if (!key || *key == -1) {
            break;
        }
        if (static_cast<uint32_t>(*key) == model) {
            const auto v = mem::safe_read<uint32_t>(e + 4);
            return v && *v != model ? v : std::nullopt;
        }
    }
    return std::nullopt;
}

void set_visual_override(uint32_t behavior, uint32_t visual, std::vector<uint32_t> extra, Owner owner) {
    std::optional<ModelRule> old;
    if (visual != 0) { // the game loads a model's paired variant with it: A2's look crashes without 0x1010D
        auto models = extra;
        models.insert(models.begin(), visual);
        models.push_back(behavior); // its files are the fallback for what the visual lacks (find_in_behavior_models)
        for (const auto m : models) {
            const auto v = model_variant(m);
            if (v && std::find(extra.begin(), extra.end(), *v) == extra.end() && *v != visual && *v != behavior) {
                extra.push_back(*v);
                spdlog::info("[Spawn] model {:#x} also needs its variant {:#x} (the game's pair table)", m, *v);
            }
        }
    }
    ModelRule rule{visual, std::move(extra), owner};
    {
        std::scoped_lock _{g_override_mutex};
        if (const auto it = g_overrides.find(behavior); it != g_overrides.end()) {
            old = it->second;
        }
        if (visual == 0) {
            g_overrides.erase(behavior);
        } else {
            g_overrides[behavior] = rule;
        }
    }
    if (visual != 0) { // new references first: a model in both rules never drops to 0
        for (const auto m : rule.models()) {
            hold_model(m, true);
        }
    }
    if (old) {
        for (const auto m : old->models()) {
            hold_model(m, false);
        }
    }
    spdlog::info("[Spawn] visual override {:#x} -> {:#x} (+{} extra)", behavior, visual, rule.extra.size());
}

void clear_visual_overrides(Owner owner) {
    std::unordered_map<uint32_t, ModelRule> old;
    {
        std::scoped_lock _{g_override_mutex};
        for (auto it = g_overrides.begin(); it != g_overrides.end();) {
            if (it->second.owner == owner) {
                old.insert(*it);
                it = g_overrides.erase(it);
            } else {
                ++it;
            }
        }
    }
    for (const auto& [behavior, rule] : old) {
        for (const auto m : rule.models()) {
            hold_model(m, false);
        }
    }
}

std::optional<ModelRule> visual_override(uint32_t behavior) {
    std::scoped_lock _{g_override_mutex};
    const auto it = g_overrides.find(behavior);
    return it != g_overrides.end() ? std::optional<ModelRule>{it->second} : std::nullopt;
}

void on_entity_destroyed(uint32_t handle) {
    std::vector<uint32_t> models;
    {
        std::scoped_lock _{g_override_mutex};
        const auto it = g_live.find(handle);
        if (it == g_live.end()) {
            return;
        }
        models = std::move(it->second);
        g_live.erase(it);
    }
    for (const auto m : models) {
        hold_model(m, false);
    }
}

namespace {
// File-name aliases of rewritten spawns ("pl0000" -> "pl0100"): kept for the session, the swapped entities live on.
struct Alias {
    std::string from, to;
    uint32_t behavior{};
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
    g_aliases.push_back({from, to, behavior});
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
        // The character's own data first: a file its own models have (2B's pl000d.dat: pl0000ExpInfo.csv = level / max
        // HP) stays missing here, so ResourceData / ResourceSize, which call this lookup, return 0 and their hooks serve
        // it from those models (find_in_behavior_models). Otherwise the visual's table wins: the Bunker NPC look gave
        // 2B the NPC's max HP. Only the look changes.
        std::vector<uint32_t> own{a.behavior};
        if (const auto v = model_variant(a.behavior)) {
            own.push_back(*v);
        }
        for (const auto m : own) {
            const auto dat = model_dat(m);
            uintptr_t tmp[2]{dat, 0}; // the game's set layout: {.dat, .dtt}
            if (dat != 0 && find(reinterpret_cast<uintptr_t>(tmp), name) != -1) {
                return -1;
            }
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

uintptr_t model_dat(uint32_t model) {
    const auto anchor = addresses::model_entry;
    if (anchor == nullptr || !anchor->ok() || model == 0) {
        return 0;
    }
    const uint64_t args[4]{};
    uint64_t entry{};
    if (!seh::call_generic(*anchor->get(), model, args, 0, false, &entry) || entry == 0) {
        return 0;
    }
    const auto dat = mem::safe_read<uintptr_t>(entry + 0x38).value_or(0);
    return dat != 0 && mem::safe_read<uint32_t>(dat).value_or(0) == 0x544144 ? dat : 0; // "DAT" header
}

uint64_t find_in_behavior_models(const char* name, uint64_t (*get)(uintptr_t set, const char* name)) {
    if (name == nullptr) {
        return 0;
    }
    std::vector<Alias> aliases;
    {
        std::scoped_lock _{g_alias_mutex};
        aliases = g_aliases;
    }
    std::vector<uint32_t> tried;
    for (const auto& a : aliases) {
        if (_strnicmp(name, a.from.c_str(), a.from.size()) != 0) {
            continue;
        }
        std::vector<uint32_t> models{a.behavior};
        if (const auto v = model_variant(a.behavior)) {
            models.push_back(*v);
        }
        for (const auto m : models) {
            if (std::find(tried.begin(), tried.end(), m) != tried.end()) {
                continue;
            }
            tried.push_back(m);
            const auto dat = model_dat(m);
            if (dat == 0) {
                continue;
            }
            uintptr_t set[2]{dat, 0}; // the game's set layout: {.dat, .dtt}
            if (const auto r = get(reinterpret_cast<uintptr_t>(set), name); r != 0) {
                if (g_alias_hits.fetch_add(1, std::memory_order_relaxed) < 32) {
                    spdlog::info("[Spawn] file '{}' missing from the visual, taken from model {:#x}", name, m);
                }
                return r;
            }
        }
    }
    return 0;
}

Pending before_spawn(uintptr_t params) {
    Pending p{params};
    const auto visual = mem::safe_read<uint32_t>(params + offsetof(Params, model));
    const auto behavior = mem::safe_read<uint32_t>(params + offsetof(Params, model2));
    if (!visual || !behavior) {
        return p;
    }
    p.visual = *visual;
    const auto rule = visual_override(*behavior);
    if (!rule || rule->visual == *visual) {
        return p;
    }
    for (const auto m : rule->models()) {
        if (!model_loaded(m)) { // the game crashes on a model whose files are not loaded
            spdlog::warn("[Spawn] '{}': model {:#x} not loaded yet, spawn kept its own ({:#x})", read_name(params), m, *visual);
            return p;
        }
    }
    add_file_alias(*behavior, rule->visual);
    p.rewritten = mem::safe_write<uint32_t>(params + offsetof(Params, model), rule->visual);
    if (p.rewritten) {
        p.models = rule->models();
        t_trace_spawn = config::get().log_spawns;
    }
    return p;
}

void after_spawn(const Pending& p, uintptr_t entity) {
    t_trace_spawn = false;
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
        const auto handle = entity != 0 ? mem::safe_read<uint32_t>(entity + Entity::OFFSET_HANDLE).value_or(0) : 0;
        if (handle != 0) { // the entity keeps its own references until it is destroyed
            for (const auto m : p.models) {
                hold_model(m, true);
            }
            std::scoped_lock _{g_override_mutex};
            g_live[handle] = p.models;
        }
        // [Debug] LogSpawns: trace the files this entity looks up (its resource set = behavior + 0x5A0, the set the
        // game's ResourceData / ResourceSize callers pass: "lea rcx, [rbp+0x5A0]").
        if (config::get().log_spawns && entity != 0) {
            if (const auto behavior = mem::safe_read<uintptr_t>(entity + Entity::OFFSET_BEHAVIOR); behavior && *behavior != 0) {
                std::scoped_lock _{g_trace_mutex};
                g_traced_sets.insert(*behavior + 0x5A0);
                g_tracing = true;
            }
        }
    }
}

void trace_lookup(uintptr_t set, const char* name, int32_t found, int32_t result) {
    if ((!t_trace_spawn && !g_tracing.load(std::memory_order_relaxed)) || name == nullptr) {
        return;
    }
    std::scoped_lock _{g_trace_mutex};
    if ((!t_trace_spawn && !g_traced_sets.contains(set)) || g_traced_names.size() >= 1000) {
        return;
    }
    const auto raw = mem::safe_read<std::array<char, 64>>(reinterpret_cast<uintptr_t>(name));
    if (!raw) {
        return;
    }
    std::string n{raw->data(), strnlen(raw->data(), raw->size())};
    if (!g_traced_names.insert(std::format("{:x}/{}", set, n)).second) {
        return; // once per entity and name
    }
    spdlog::info("[Spawn] lookup set {:#x} '{}': {}", set, n,
        found != -1 ? "found" : result != -1 ? "found through an alias" : "missing");
}
} // namespace nierfw::sdk::spawn
