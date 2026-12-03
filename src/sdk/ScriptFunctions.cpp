#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "core/GameThread.hpp"
#include "EntityList.hpp"
#include "ScriptCatalog.hpp"

#include "ScriptFunctions.hpp"

namespace nierfw::sdk::script {
namespace {
std::mutex g_mutex{};
std::unordered_map<uint32_t, HpSample> g_hp{};
std::unordered_set<uint32_t> g_hp_pending{};
} // namespace

std::optional<HpSample> last_hp(uint32_t handle) {
    std::scoped_lock _{g_mutex};
    const auto it = g_hp.find(handle);
    return it != g_hp.end() ? std::optional{it->second} : std::nullopt;
}

void request_hp(uint32_t handle) {
    {
        std::scoped_lock _{g_mutex};
        if (!g_hp_pending.insert(handle).second) {
            return;
        }
    }

    core::game_thread::run_on_game_thread([handle] {
        // Re-resolve on the game thread: the entity may be gone by now.
        const auto ent = EntityList::get_by_handle(handle);
        const auto behavior = ent ? ent->behavior() : std::nullopt;
        if (behavior) {
            const auto hp = call_int("BehaviorAppBase.getHp", *behavior);
            const auto hp_max = call_int("BehaviorAppBase.getHpMax", *behavior);
            if (hp && hp_max) {
                std::scoped_lock _{g_mutex};
                g_hp[handle] = HpSample{static_cast<int32_t>(*hp), static_cast<int32_t>(*hp_max)};
            }
        }

        std::scoped_lock _{g_mutex};
        g_hp_pending.erase(handle);
    });
}
} // namespace nierfw::sdk::script
