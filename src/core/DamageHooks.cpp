#include <algorithm>
#include <cstdint>

#include <spdlog/spdlog.h>

#include "Addresses.hpp"
#include "EventBus.hpp"
#include "HookManager.hpp"
#include "Memory.hpp"
#include "sdk/Entity.hpp"
#include "sdk/Offsets.hpp"

#include "DamageHooks.hpp"

namespace nierfw::core::damage {
namespace {
// Entity handle of a behavior (cObj::entity back-pointer), 0 if unknown.
uint32_t handle_of(uintptr_t behavior) {
    const auto entity = mem::safe_read<uintptr_t>(behavior + sdk::offsets::cObj::entity);
    return entity && *entity != 0 ? sdk::Entity{*entity}.handle().value_or(0) : 0;
}

// Runs right BEFORE the game's `sub [victim+hp_offset], amount`.
void emit(uintptr_t victim, uint32_t attacker, uint32_t amount_reg, uint32_t hp_offset) {
    const auto amount = static_cast<int32_t>(amount_reg);
    if (amount <= 0 || victim == 0) {
        return;
    }
    const auto before = mem::safe_read<int32_t>(victim + hp_offset);
    if (!before) {
        return;
    }
    if (attacker == 0xFFFFFFFF) {
        attacker = 0;
    }
    EventBus::get().dispatch_damage(DamageEvent{handle_of(victim), attacker, amount, std::max(*before - amount, 0)});
}

void install(const char* name, core::Anchor* anchor, safetyhook::MidHookFn fn) {
    if (anchor == nullptr || !anchor->ok()) {
        spdlog::warn("[Damage] {} anchor unavailable: those damage events are disabled", name);
        return;
    }
    HookManager::get().create_mid(name, reinterpret_cast<void*>(*anchor->get()), fn);
}
} // namespace

void install_hooks() {
    // `sub [rdi+0x858], ebx`: rdi = victim (EmBase), ebx = damage, rbp = hit info ([rbp+0x68] = attacker handle).
    install("EnemyDamage", addresses::enemy_damage, [](safetyhook::Context& ctx) {
        const auto info = static_cast<uintptr_t>(ctx.rbp);
        const auto attacker = info != 0 ? mem::safe_read<uint32_t>(info + 0x68).value_or(0) : 0;
        emit(static_cast<uintptr_t>(ctx.rdi), attacker, static_cast<uint32_t>(ctx.rbx), sdk::offsets::BehaviorAppBase::health);
    });

    // `sub [rbx+0x10668], edi`: rbx = victim (Pl0000), edi = damage. The hit handler stored the attacker before.
    install("PlayerDamage", addresses::player_damage, [](safetyhook::Context& ctx) {
        const auto victim = static_cast<uintptr_t>(ctx.rbx);
        const auto attacker = mem::safe_read<uint32_t>(victim + sdk::offsets::Pl0000::last_attacker).value_or(0);
        emit(victim, attacker, static_cast<uint32_t>(ctx.rdi), sdk::offsets::Pl0000::health_real);
    });
    // Not hits (no attacker): the direct-damage function (same registers) and A2's berserk drain (amount in ecx).
    install("PlayerDamageDirect", addresses::player_damage_direct, [](safetyhook::Context& ctx) {
        emit(static_cast<uintptr_t>(ctx.rbx), 0, static_cast<uint32_t>(ctx.rdi), sdk::offsets::Pl0000::health_real);
    });
    install("PlayerDamageBerserk", addresses::player_damage_berserk, [](safetyhook::Context& ctx) {
        emit(static_cast<uintptr_t>(ctx.rbx), 0, static_cast<uint32_t>(ctx.rcx), sdk::offsets::Pl0000::health_real);
    });
}
} // namespace nierfw::core::damage
