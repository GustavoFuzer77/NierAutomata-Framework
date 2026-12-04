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

#include "Math.hpp"

namespace nierfw::sdk::spawn {
// Asks the game to spawn `name` with the given model ids at `pos`. Game thread only. Returns the new entity's handle,
// or nullopt if the anchors failed, the call faulted or the game returned no entity. The behavior class comes from the
// model (e.g. 0x10000 = a Pl0000 2B); the entity may finish loading a few frames later.
std::optional<uint32_t> spawn(const std::string& name, uint32_t model, uint32_t model2, const Vector3f& pos);
} // namespace nierfw::sdk::spawn
