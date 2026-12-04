// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.

#include <algorithm>
#include <array>
#include <cmath>

#include <atomic>

#include "core/Addresses.hpp"
#include "core/GameThread.hpp"
#include "Mesh.hpp"
#include "Rtti.hpp"
#include "SehCall.hpp"
#include "ScriptCatalog.hpp"
#include "core/Memory.hpp"
#include "EntityList.hpp"
#include "Offsets.hpp"

#include "Player.hpp"

namespace nierfw::sdk {
namespace {
thread_local const char* g_reason = "";

std::nullopt_t fail(const char* reason) {
    g_reason = reason;
    return std::nullopt;
}
} // namespace

std::optional<Player> Player::get() {
    if (addresses::entity_list == nullptr || !addresses::entity_list->ok()) {
        return fail("EntityList anchor not resolved");
    }
    if (addresses::current_player_handle == nullptr || !addresses::current_player_handle->ok()) {
        return fail("CurrentPlayerHandle anchor not resolved");
    }
    if (addresses::vtable_pl0000 == nullptr || !addresses::vtable_pl0000->ok()) {
        return fail("Pl0000 vtable anchor not resolved");
    }
    if (!EntityList::available()) {
        return fail("EntityList not allocated yet");
    }
    if (!EntityList::capacity()) {
        return fail("EntityList capacity unreadable/invalid (layout changed?)");
    }

    const auto handle = EntityList::current_player_handle();
    if (!handle) {
        return fail("no controlled entity (menu / loading?)");
    }

    const auto entity = EntityList::get_by_handle(*handle);
    if (!entity) {
        return fail("player handle not found in EntityList");
    }

    const auto behavior = entity->behavior();
    if (!behavior) {
        return fail("entity has no behavior");
    }

    // Only trust the transform offsets if the object really is a Pl0000.
    if (mem::safe_read<uintptr_t>(*behavior) != addresses::vtable_pl0000->get()) {
        return fail("controlled entity is not a Pl0000");
    }

    g_reason = "";
    return Player{*entity, *behavior};
}

std::optional<Vector4f> Player::position() const {
    return pl().position();
}

std::optional<float> Player::facing() const {
    return pl().facing();
}

const char* player_unavailable_reason() {
    return g_reason;
}

std::optional<int32_t> Player::hp() const {
    return mem::safe_read<int32_t>(m_behavior + offsets::BehaviorAppBase::health);
}

std::optional<int32_t> Player::hp_max() const {
    // Same sum as Pl0000 getHpMax (+0x433A00).
    const auto base = mem::safe_read<int32_t>(m_behavior + offsets::BehaviorAppBase::health_max);
    const auto bonus = mem::safe_read<int32_t>(m_behavior + offsets::Pl0000::health_max_bonus);
    if (!base || !bonus) {
        return std::nullopt;
    }
    return *base + *bonus;
}

std::optional<int32_t> Player::level() const {
    return mem::safe_read<int32_t>(m_behavior + offsets::Pl0000::level);
}

std::optional<int32_t> Player::max_level() const {
    return mem::safe_read<int32_t>(m_behavior + offsets::Pl0000::max_level);
}

std::optional<int32_t> Player::weapon_set() const {
    const auto v = mem::safe_read<int32_t>(m_behavior + offsets::Pl0000::weapon_set);
    return v && (*v == 0 || *v == 1) ? v : std::nullopt;
}

std::optional<int32_t> Player::pod() const {
    const auto v = mem::safe_read<int32_t>(m_behavior + offsets::Pl0000::pod_index);
    return v && *v >= 0 && *v <= 2 ? v : std::nullopt;
}

std::optional<uint32_t> Player::model_id() const {
    return mem::safe_read<uint32_t>(m_behavior + offsets::cObj::model_index);
}

Character Player::character() const {
    const auto id = model_id();
    if (!id || (*id >> 16) != 1) {
        return Character::Unknown;
    }
    switch ((*id >> 8) & 0xFF) {
    case 0x01:
        return Character::A2; // validated live (0x10100)
    // 2B / 9S: from code, not seen live yet. +0x4B125F picks the animation set by model id: 0x10100 -> "pl0100",
    // 0x10200 -> "pl0200", anything else -> "pl0000"; so the id is 0x10000 + the pl number (pl0000 = 2B,
    // pl0200 = 9S). 9S also has a variant 0x10203, tested together with 0x10200 all over the code.
    case 0x00:
        return Character::TwoB;
    case 0x02:
        return Character::NineS;
    default:
        return Character::Unknown;
    }
}

std::optional<float> Player::invincible_frames() const {
    return character_invincible_frames(m_behavior);
}

bool Player::set_invincible_frames(float frames) const {
    return set_character_invincible(m_behavior, frames);
}

std::optional<float> character_invincible_frames(uintptr_t behavior) {
    const auto info = behavior != 0 ? rtti::from_object(behavior) : nullptr;
    if (info == nullptr) {
        return std::nullopt;
    }
    if (rtti::derives_from(*info, "Pl0000")) {
        return mem::safe_read<float>(behavior + offsets::Pl0000::invincible_timer);
    }
    if (rtti::derives_from(*info, "EmBase")) {
        return mem::safe_read<float>(behavior + offsets::EmBase::invincible_timer);
    }
    return std::nullopt;
}

bool set_character_invincible(uintptr_t behavior, float frames) {
    const auto info = behavior != 0 ? rtti::from_object(behavior) : nullptr;
    if (!core::game_thread::is_game_thread() || info == nullptr || !std::isfinite(frames)) {
        return false;
    }
    frames = std::max(frames, 0.0f);
    if (rtti::derives_from(*info, "Pl0000")) {
        return mem::safe_write(behavior + offsets::Pl0000::invincible_timer, frames);
    }
    if (rtti::derives_from(*info, "EmBase")) {
        const script::Value arg = static_cast<double>(frames);
        return script::call_by_name("EmBase.setMutekiTimer", behavior, {&arg, 1}).error.empty();
    }
    return false;
}

const char* costume_mesh(Character c, int32_t costume) {
    switch (c) {
    case Character::TwoB: {
        constexpr std::array<const char*, 4> meshes{"Body", "DLC_Body", "Armor_Body", "Armor_Body"};
        return costume >= 0 && costume < 4 ? meshes[costume] : nullptr;
    }
    case Character::NineS:
    case Character::A2:
        return costume == 0 ? "Body" : costume == 1 ? "DLC_Body" : nullptr;
    default:
        return nullptr;
    }
}

std::optional<int32_t> Player::costume() const {
    return mem::safe_read<int32_t>(m_behavior + offsets::Pl0000::costume);
}

bool Player::set_costume(int32_t costume, bool animate) const {
    const auto* mesh = costume_mesh(character(), costume);
    if (!core::game_thread::is_game_thread() || mesh == nullptr || !mesh::find(m_behavior, mesh) ||
        addresses::player_set_costume == nullptr || !addresses::player_set_costume->ok()) {
        return false;
    }
    const std::array<uint64_t, 4> args{static_cast<uint32_t>(costume), animate ? 1u : 0u, 0, 0};
    uint64_t out{};
    return seh::call_generic(*addresses::player_set_costume->get(), m_behavior, args.data(), 0, false, &out);
}

std::optional<uint32_t> partner_handle() {
    const auto player = EntityList::current_player_handle();
    std::optional<uint32_t> found{};
    EntityList::for_each([&](const EntityList::Entry& e) {
        if (player && e.handle == *player) {
            return true;
        }
        const auto pl = behavior_as<Pl0000>(e.handle);
        if (pl && mem::safe_read<uint32_t>(pl->address() + offsets::Pl0000::control_type) == 1u) {
            found = e.handle;
            return false;
        }
        return true;
    });
    return found;
}

bool swap_player() {
    const auto h = core::game_thread::is_game_thread() ? partner_handle() : std::nullopt;
    const auto partner = h ? behavior_as<Pl0000>(*h) : std::nullopt;
    // call_by_name checks the game thread, the object's class and guards the call (SEH).
    return partner && script::call_by_name("Pl0000.changePlayer", partner->address()).error.empty();
}

std::optional<bool> Player::flashlight() const {
    const auto v = mem::safe_read<int32_t>(m_behavior + offsets::Pl0000::flashlight);
    return v ? std::optional<bool>{*v > 0} : std::nullopt;
}

bool Player::set_flashlight(bool on) const {
    // Checks game thread + class, SEH-guarded.
    return script::call_by_name(on ? "Pl0000.onFlashLight" : "Pl0000.offFlashLight", m_behavior).error.empty();
}

namespace {
std::atomic_bool g_god_mode{false};
// Kept above this many frames (2 s at 60 Hz): the game tick can be slower than the render frame rate.
constexpr float GOD_MODE_FRAMES = 120.0f;
} // namespace

void set_god_mode(bool on) {
    g_god_mode = on;
}

bool god_mode() {
    return g_god_mode;
}

void tick_god_mode() {
    if (!g_god_mode || !core::game_thread::is_game_thread()) {
        return;
    }
    if (const auto player = Player::get()) {
        if (const auto t = player->invincible_frames(); t && *t < GOD_MODE_FRAMES) {
            player->set_invincible_frames(GOD_MODE_FRAMES);
        }
    }
}

bool Player::set_hp(int32_t hp) const {
    return set_character_hp(m_behavior, hp);
}

bool set_character_hp(uintptr_t behavior, int32_t hp) {
    const auto info = behavior != 0 ? rtti::from_object(behavior) : nullptr;
    if (!core::game_thread::is_game_thread() || info == nullptr || !rtti::derives_from(*info, "BehaviorAppBase")) {
        return false;
    }
    // Same max as the game's getHpMax: base, plus the player's bonus.
    auto max = mem::safe_read<int32_t>(behavior + offsets::BehaviorAppBase::health_max);
    const bool player = rtti::derives_from(*info, "Pl0000");
    if (max && player) {
        *max += mem::safe_read<int32_t>(behavior + offsets::Pl0000::health_max_bonus).value_or(0);
    }
    if (!max || *max <= 0) {
        return false;
    }
    hp = std::clamp(hp, 0, *max);
    // Player: the real value too (the per-frame update copies it into health; writing only health is undone).
    if (player && !mem::safe_write<int32_t>(behavior + offsets::Pl0000::health_real, hp)) {
        return false;
    }
    return mem::safe_write<int32_t>(behavior + offsets::BehaviorAppBase::health, hp);
}

bool Player::locked_on() const {
    return mem::safe_read<int32_t>(m_behavior + offsets::Pl0000::lock_on).value_or(0) != 0;
}

std::optional<uint32_t> Player::target() const {
    if (!locked_on()) {
        return std::nullopt;
    }
    const auto h = mem::safe_read<uint32_t>(m_behavior + offsets::Pl0000::target_handle);
    return h && EntityList::get_by_handle(*h) ? h : std::nullopt;
}

const char* to_string(Character c) {
    switch (c) {
    case Character::TwoB:
        return "2B";
    case Character::NineS:
        return "9S";
    case Character::A2:
        return "A2";
    default:
        return "unknown";
    }
}

namespace {
std::optional<uintptr_t> global(core::Anchor* anchor) {
    return anchor != nullptr && anchor->ok() ? anchor->get() : std::nullopt;
}
} // namespace

std::optional<int32_t> money() {
    const auto a = global(addresses::player_money);
    return a ? mem::safe_read<int32_t>(*a) : std::nullopt;
}

std::optional<int32_t> experience() {
    const auto a = global(addresses::player_exp);
    return a ? mem::safe_read<int32_t>(*a) : std::nullopt;
}

// Weapons table of the current character: the game uses the table at +0x14 for 9S (+0x9409D9: model 0x10200 or
// 0x10203 -> index 1, stride 0x14). TODO(reversing): validate live with 9S.
static std::optional<uintptr_t> weapons_table() {
    const auto a = global(addresses::player_weapons);
    if (!a) {
        return std::nullopt;
    }
    const auto player = Player::get();
    const auto model = player ? player->model_id() : std::nullopt;
    const bool nine_s = model && (*model == 0x10200 || *model == 0x10203);
    return *a + (nine_s ? 0x14 : 0);
}

std::optional<EquippedWeapons> equipped_weapons() {
    const auto a = weapons_table();
    return a ? mem::safe_read<EquippedWeapons>(*a) : std::nullopt;
}

std::optional<PodPrograms> pod_programs() {
    const auto a = global(addresses::player_pod_programs);
    return a ? mem::safe_read<PodPrograms>(*a) : std::nullopt;
}

std::optional<PodLevels> pod_levels() {
    const auto a = global(addresses::pod_levels);
    return a ? mem::safe_read<PodLevels>(*a) : std::nullopt;
}

std::optional<int32_t> pod_skin() {
    const auto a = global(addresses::pod_skins);
    const auto player = Player::get();
    if (!a || !player) {
        return std::nullopt;
    }
    // Same choice as the Pod spawn code (+0x4846FF): A2 -> 2, otherwise 2B / 9S.
    int index = -1;
    switch (player->character()) {
    case Character::TwoB:
        index = 0;
        break;
    case Character::NineS:
        index = 1;
        break;
    case Character::A2:
        index = 2;
        break;
    default:
        return std::nullopt;
    }
    const auto v = mem::safe_read<int32_t>(*a + index * sizeof(int32_t));
    if (!v || *v < -1 || *v > 9) { // +0x7E83A0 accepts skins 0..9
        return std::nullopt;
    }
    return *v < 0 ? -1 : 950 + *v; // +0x7F5780: skin == item id - 950
}

namespace {
// Weapon ids of the game's weapon upgrade table (rows id/level/cost/material, stride 0xB8), read live on build
// 0x6AC89519 (2026-12-02): 117 rows, 39 weapons. 1875-1877 are probably DLC weapons.
constexpr int32_t KNOWN_WEAPONS[] = {1003, 1013, 1020, 1030, 1040, 1050, 1060, 1070, 1071, 1080, 1090, 1203, 1213, 1220,
    1230, 1240, 1250, 1260, 1261, 1270, 1400, 1420, 1430, 1440, 1450, 1460, 1470, 1471, 1480, 1600, 1610, 1620, 1621,
    1630, 1640, 1650, 1875, 1876, 1877};
} // namespace

bool is_known_weapon(int32_t weapon_id) {
    return std::find(std::begin(KNOWN_WEAPONS), std::end(KNOWN_WEAPONS), weapon_id) != std::end(KNOWN_WEAPONS);
}

bool set_pod_program(int pod, int32_t program_id) {
    const auto a = global(addresses::player_pod_programs);
    if (!a || pod < 0 || pod > 2 || program_id < 0 || program_id > MAX_POD_PROGRAM) {
        return false;
    }
    return mem::safe_write<int32_t>(*a + pod * sizeof(int32_t), program_id);
}

bool set_weapon(int set, int slot, int32_t weapon_id) {
    const auto a = weapons_table();
    if (!a || set < 0 || set > 1 || slot < 0 || slot > 1 || (weapon_id != -1 && !is_known_weapon(weapon_id))) {
        return false;
    }
    return mem::safe_write<int32_t>(*a + (set * 2 + slot) * sizeof(int32_t), weapon_id);
}

bool set_money(int32_t value) {
    const auto a = global(addresses::player_money);
    return a && mem::safe_write<int32_t>(*a, std::max(value, 0));
}
} // namespace nierfw::sdk
