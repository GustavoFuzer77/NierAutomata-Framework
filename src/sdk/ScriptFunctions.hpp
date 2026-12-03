// getHp/getHpMax samples taken on the game thread, for the UI and the field cross-checks (sdk/Fields).
// Calls go through the script-function catalog (ScriptCatalog.hpp: call_by_name / call_int).
#pragma once

#include <cstdint>
#include <optional>

namespace nierfw::sdk::script {
// Last getHp/getHpMax obtained on the game thread for an entity handle.
struct HpSample {
    int32_t hp;
    int32_t hp_max;
};
std::optional<HpSample> last_hp(uint32_t handle);
// Queues a getHp/getHpMax query for the entity on the game thread (no-op if one is pending).
void request_hp(uint32_t handle);
} // namespace nierfw::sdk::script
