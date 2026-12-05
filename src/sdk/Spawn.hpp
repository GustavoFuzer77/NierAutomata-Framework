// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.
//
// Spawning entities through the game's own spawn function (EntitySpawn / EntitySpawnThis anchors).
// The parameter layout is FROM AutomataMP (não validado na build atual): shared/sdk/EntityList.hpp EntitySpawnParams.
// The game's own call at +0x836588 passes {name = "MapInstance", model = 0x00090001} the same way.
// TODO(reversing): what model (+0x08) vs model2 (+0x0C) select; AutomataMP always passed the same id twice.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Math.hpp"

namespace nierfw::sdk::spawn {
// Asks the game to spawn `name` with the given model ids at `pos`. Game thread only. Returns the new entity's handle,
// or nullopt if the anchors failed, the call faulted or the game returned no entity. The behavior class comes from the
// model (e.g. 0x10000 = a Pl0000 2B); the entity may finish loading a few frames later.
std::optional<uint32_t> spawn(const std::string& name, uint32_t model, uint32_t model2, const Vector3f& pos);

// Model files by model id (ModelRequest / ModelIsLoaded / ModelRelease anchors): the game loads them asynchronously and
// keeps a reference count. Game thread only for request / release; is_loaded any thread.
bool request_model(uint32_t model);
void release_model(uint32_t model);
bool model_loaded(uint32_t model);

// Model swap (EXPERIMENTAL): every spawn the game asks for whose behavior id (params +0x0C) is `behavior` gets the visual
// model `visual` (params +0x08) instead. Applies to spawns after the call (area / save load, partner join...). visual = 0
// removes the rule. Any thread. `extra` = other models the visual needs loaded (A2's look: 0x10101, 0x1010D, 0x1010E).
// The framework requests the rule's models while the rule exists (on the game thread) and only rewrites a spawn once all
// are loaded (otherwise the game crashes): the spawn keeps its own model and a warning is logged. Each swapped entity
// then holds its own references until it is destroyed: the game holds none on a visual it did not ask for, and
// unloading the files under a live entity crashes.
// The game's paired variant of a model (ModelVariantTable, 0x10100 -> 0x1010D), only while ModelVariantState != 0 (the
// game's own condition); nullopt otherwise. set_visual_override adds the variants of the visual and extras by itself.
std::optional<uint32_t> model_variant(uint32_t model);
// Who set a rule: a Lua script reload clears only Lua's rules, a native plugin's stay.
enum class Owner { Lua, Plugin };
struct ModelRule {
    uint32_t visual{};
    std::vector<uint32_t> extra;
    Owner owner{Owner::Lua};
    std::vector<uint32_t> models() const; // visual + extra
};
void set_visual_override(uint32_t behavior, uint32_t visual, std::vector<uint32_t> extra = {}, Owner owner = Owner::Lua);
void clear_visual_overrides(Owner owner);
std::optional<ModelRule> visual_override(uint32_t behavior);
// Called by the EntityTerminate hook (core/GameThread): drops the references of a swapped entity.
void on_entity_destroyed(uint32_t handle);

// File prefix of a model id through the game's ModelName ("pl0100" for 0x10100); empty if unavailable. Any thread.
std::string model_prefix(uint32_t model);

// A swapped entity's code still looks its files up by its behavior id ("pl0000expinfo.csv" = the level / max-HP table,
// loader +0x40FDC0), but its resource set holds the visual model's files ("pl0100expinfo.csv"): without it max HP is 0
// and the game plays its dying effect. Every rewritten spawn adds an alias behavior prefix -> visual prefix; the
// ResourceIndex hook (core/GameThread) retries a failed lookup under the alias. The game does the same for A2 itself
// (the loader's id argument = 0x10100 for 0x10101). Aliases stay for the session. Any thread.
bool has_file_aliases();
int32_t find_with_aliases(const char* name, int32_t (*find)(uintptr_t set, const char* name), uintptr_t set);
// When the visual has no such file at all (Commander / Anemone: no ExpInfo.csv -> max HP 0 -> dying screen), the
// ResourceData / ResourceSize hooks look it up in the behavior's own loaded models (the behavior id and its variant:
// 2B -> 0x1000D, whose pl000d.dat holds pl0000ExpInfo.csv / BaseInfo.csv) through a temporary {dat, 0} set; `get` = the
// game's getter. 0 = not found. The rule holds those models for the swapped entity. Any thread.
uint64_t find_in_behavior_models(const char* name, uint64_t (*get)(uintptr_t set, const char* name));
// The .dat of a loaded model (ModelEntry +0x38, "DAT" header checked), 0 if not loaded or not in the loader's table.
uintptr_t model_dat(uint32_t model);

// Called by the EntitySpawn hook (core/GameThread) around the game's spawn: applies the overrides to the params in place
// and returns what to restore afterwards; logs the spawn when [Debug] LogSpawns=1.
struct Pending {
    uintptr_t params{};
    uint32_t visual{};      // value the game passed
    bool rewritten{};
    std::vector<uint32_t> models; // models of the rule applied
};
Pending before_spawn(uintptr_t params);
void after_spawn(const Pending& p, uintptr_t entity);
// [Debug] LogSpawns: called by the ResourceIndex hook with the game's result (`found`) and ours after the aliases
// (`result`); logs once per name the files a swapped entity looks up in its own resource set. Any thread.
void trace_lookup(uintptr_t set, const char* name, int32_t found, int32_t result);
} // namespace nierfw::sdk::spawn
