#include <algorithm>
#include <cstddef>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include <imgui.h>
#include <spdlog/spdlog.h>

#include "core/AnchorResolver.hpp"
#include "core/EventBus.hpp"
#include "core/GameThread.hpp"
#include "core/Memory.hpp"
#include "core/PodHooks.hpp"
#include "sdk/EntityList.hpp"
#include "sdk/GameText.hpp"
#include "sdk/Inventory.hpp"
#include "sdk/Math.hpp"
#include "sdk/Offsets.hpp"
#include "sdk/Player.hpp"
#include "sdk/Pod.hpp"
#include "sdk/Rtti.hpp"
#include "sdk/Objects.hpp"
#include "sdk/ScriptCatalog.hpp"
#include "sdk/Spawn.hpp"
#include "ui/Renderer.hpp"

#include "SehInvoke.hpp"

#include "PluginApi.hpp"

namespace nierfw::plugin {
namespace {
using core::EventBus;

// Shared between the EventBus subscription and its own lambda so a crashing callback can remove itself.
struct Registration {
    EventBus::Id id{};
};

void report_crash(const char* event, EventBus::Id id) {
    spdlog::error("[Plugin] {} callback #{} crashed (SEH exception) and was removed", event, id);
}

template <typename Subscribe> NierFWCallbackId register_void(const char* event, Subscribe subscribe, NierFWVoidCallback cb, void* user) {
    if (cb == nullptr) {
        return 0;
    }
    auto reg = std::make_shared<Registration>();
    reg->id = subscribe([cb, user, reg, event] {
        if (!invoke(cb, user)) {
            report_crash(event, reg->id);
            EventBus::get().remove(reg->id);
        }
    });
    return reg->id;
}

template <typename Subscribe> NierFWCallbackId register_entity(const char* event, Subscribe subscribe, NierFWEntityCallback cb, void* user) {
    if (cb == nullptr) {
        return 0;
    }
    auto reg = std::make_shared<Registration>();
    reg->id = subscribe([cb, user, reg, event](uint32_t handle, uintptr_t) {
        if (!invoke(cb, handle, user)) {
            report_crash(event, reg->id);
            EventBus::get().remove(reg->id);
        }
    });
    return reg->id;
}

uint32_t copy_string(const std::string& s, char* buffer, uint32_t size) {
    if (buffer != nullptr && size > 0) {
        const auto n = std::min<size_t>(s.size(), size - 1);
        std::memcpy(buffer, s.data(), n);
        buffer[n] = '\0';
    }
    return static_cast<uint32_t>(s.size());
}

std::optional<uintptr_t> behavior_of(uint32_t handle) {
    const auto ent = sdk::EntityList::get_by_handle(handle);
    return ent ? ent->behavior() : std::nullopt;
}

bool behavior_is_a(uintptr_t behavior, std::string_view cls) {
    const auto info = sdk::rtti::from_object(behavior);
    return info != nullptr && sdk::rtti::derives_from(*info, cls);
}

// --- Table entries -------------------------------------------------------------------------------
void api_log(NierFWLogLevel level, const char* message) {
    const char* msg = message != nullptr ? message : "";
    switch (level) {
    case NIERFW_LOG_DEBUG:
        spdlog::debug("{}", msg);
        break;
    case NIERFW_LOG_WARN:
        spdlog::warn("{}", msg);
        break;
    case NIERFW_LOG_ERROR:
        spdlog::error("{}", msg);
        break;
    default:
        spdlog::info("{}", msg);
        break;
    }
}

NierFWCallbackId api_on_frame(NierFWVoidCallback cb, void* user) {
    return register_void("on_frame", [](auto fn) { return EventBus::get().on_frame(std::move(fn)); }, cb, user);
}
NierFWCallbackId api_on_draw_ui(NierFWVoidCallback cb, void* user) {
    return register_void("on_draw_ui", [](auto fn) { return EventBus::get().on_draw_ui(std::move(fn)); }, cb, user);
}
NierFWCallbackId api_on_update(NierFWVoidCallback cb, void* user) {
    return register_void("on_update", [](auto fn) { return EventBus::get().on_update(std::move(fn)); }, cb, user);
}
NierFWCallbackId api_on_entity_spawn(NierFWEntityCallback cb, void* user) {
    return register_entity("on_entity_spawn", [](auto fn) { return EventBus::get().on_entity_spawn(std::move(fn)); }, cb, user);
}
NierFWCallbackId api_on_entity_destroy(NierFWEntityCallback cb, void* user) {
    return register_entity("on_entity_destroy", [](auto fn) { return EventBus::get().on_entity_destroy(std::move(fn)); }, cb, user);
}
// on_damage: the game applies damage on worker threads, so each registration queues the events (on_damage
// subscription) and delivers them on the game thread (on_update subscription). The id handed to the plugin is the
// on_update one; g_paired maps it to the on_damage one so remove_callback drops both.
struct DamageRegistration {
    EventBus::Id update_id{};
    EventBus::Id damage_id{};
    std::mutex mutex{};
    std::deque<NierFWDamageEvent> queue{};
};
std::mutex g_paired_mutex{};
std::unordered_map<EventBus::Id, EventBus::Id> g_paired{};
constexpr size_t MAX_QUEUED_DAMAGE = 1024;

void api_remove_callback(NierFWCallbackId id) {
    EventBus::get().remove(id);
    std::scoped_lock _{g_paired_mutex};
    if (const auto it = g_paired.find(id); it != g_paired.end()) {
        EventBus::get().remove(it->second);
        g_paired.erase(it);
    }
}

NierFWCallbackId api_on_damage(NierFWDamageCallback cb, void* user) {
    if (cb == nullptr) {
        return 0;
    }
    auto reg = std::make_shared<DamageRegistration>();
    reg->damage_id = EventBus::get().on_damage([reg](const core::DamageEvent& e) {
        std::scoped_lock _{reg->mutex};
        if (reg->queue.size() < MAX_QUEUED_DAMAGE) {
            reg->queue.push_back(NierFWDamageEvent{e.victim, e.attacker, e.amount, e.hp});
        }
    });
    reg->update_id = EventBus::get().on_update([cb, user, reg] {
        std::deque<NierFWDamageEvent> events{};
        {
            std::scoped_lock _{reg->mutex};
            events.swap(reg->queue);
        }
        for (const auto& e : events) {
            if (!invoke(cb, &e, user)) {
                report_crash("on_damage", reg->update_id);
                api_remove_callback(reg->update_id);
                return;
            }
        }
    });
    std::scoped_lock _{g_paired_mutex};
    g_paired[reg->update_id] = reg->damage_id;
    return reg->update_id;
}

bool api_is_game_thread() {
    return core::game_thread::is_game_thread();
}
bool api_is_menu_open() {
    return ui::is_menu_open();
}

uint32_t api_get_player_handle() {
    const auto p = sdk::Player::get();
    return p ? p->entity().handle().value_or(0) : 0;
}

uint32_t api_get_entities(uint32_t* out, uint32_t capacity) {
    uint32_t total = 0;
    sdk::EntityList::for_each([&](const sdk::EntityList::Entry& e) {
        if (out != nullptr && total < capacity) {
            out[total] = e.handle;
        }
        ++total;
        return true;
    });
    return total;
}

bool api_entity_is_valid(uint32_t handle) {
    return sdk::EntityList::get_by_handle(handle).has_value();
}

uint32_t api_entity_get_name(uint32_t handle, char* buffer, uint32_t size) {
    const auto ent = sdk::EntityList::get_by_handle(handle);
    const auto name = ent ? ent->name() : std::nullopt;
    return name ? copy_string(*name, buffer, size) : copy_string({}, buffer, size);
}

uint32_t api_entity_get_class(uint32_t handle, char* buffer, uint32_t size) {
    const auto behavior = behavior_of(handle);
    const auto info = behavior ? sdk::rtti::from_object(*behavior) : nullptr;
    return copy_string(info ? info->name : std::string{}, buffer, size);
}

bool api_entity_is_a(uint32_t handle, const char* cls) {
    const auto behavior = behavior_of(handle);
    return cls != nullptr && behavior && behavior_is_a(*behavior, cls);
}

bool api_entity_get_position(uint32_t handle, NierFWVec3* out) {
    const auto model = sdk::behavior_as<sdk::Model>(handle);
    const auto p = model ? model->position() : std::nullopt;
    if (out == nullptr || !p) {
        return false;
    }
    *out = NierFWVec3{p->x, p->y, p->z};
    return true;
}

bool api_entity_get_facing(uint32_t handle, float* out) {
    const auto model = sdk::behavior_as<sdk::Model>(handle);
    const auto f = model ? model->facing() : std::nullopt;
    if (out == nullptr || !f) {
        return false;
    }
    *out = *f;
    return true;
}

bool api_entity_get_hp(uint32_t handle, int32_t* hp, int32_t* hp_max) {
    const auto behavior = behavior_of(handle);
    if (!behavior) {
        return false;
    }
    const auto a = sdk::script::call_int("BehaviorAppBase.getHp", *behavior); // checks game thread + class
    const auto b = sdk::script::call_int("BehaviorAppBase.getHpMax", *behavior);
    if (!a || !b) {
        return false;
    }
    if (hp != nullptr) {
        *hp = static_cast<int32_t>(*a);
    }
    if (hp_max != nullptr) {
        *hp_max = static_cast<int32_t>(*b);
    }
    return true;
}

uintptr_t api_get_anchor(const char* name) {
    if (name == nullptr) {
        return 0;
    }
    const auto* anchor = core::AnchorResolver::get().find(name);
    return anchor != nullptr ? anchor->get().value_or(0) : 0;
}

void* api_get_imgui_context() {
    return ImGui::GetCurrentContext();
}

void api_get_imgui_allocators(void** alloc_func, void** free_func, void** user_data) {
    ImGuiMemAllocFunc a{};
    ImGuiMemFreeFunc f{};
    void* u{};
    ImGui::GetAllocatorFunctions(&a, &f, &u);
    if (alloc_func != nullptr) {
        *alloc_func = reinterpret_cast<void*>(a);
    }
    if (free_func != nullptr) {
        *free_func = reinterpret_cast<void*>(f);
    }
    if (user_data != nullptr) {
        *user_data = u;
    }
}

bool api_get_player_info(NierFWPlayerInfo* out) {
    // The struct grows at the end: accept the 1.1 layout (up to pod_programs), fill newer fields only if they fit.
    constexpr size_t SIZE_1_1 = offsetof(NierFWPlayerInfo, pod_programs) + sizeof(NierFWPlayerInfo::pod_programs);
    if (out == nullptr || out->size < SIZE_1_1) {
        return false;
    }
    const auto player = sdk::Player::get();
    if (!player) {
        return false;
    }
    const auto pos = player->position();
    const auto facing = player->facing();
    if (!pos || !facing) {
        return false;
    }

    out->handle = player->entity().handle().value_or(0);
    switch (player->character()) {
    case sdk::Character::TwoB: out->character = NIERFW_CHARACTER_2B; break;
    case sdk::Character::NineS: out->character = NIERFW_CHARACTER_9S; break;
    case sdk::Character::A2: out->character = NIERFW_CHARACTER_A2; break;
    default: out->character = NIERFW_CHARACTER_UNKNOWN; break;
    }
    out->model_id = player->model_id().value_or(0);
    out->position = NierFWVec3{pos->x, pos->y, pos->z};
    out->facing = *facing;
    out->hp = player->hp().value_or(-1);
    out->hp_max = player->hp_max().value_or(-1);
    out->level = player->level().value_or(-1);
    out->max_level = player->max_level().value_or(-1);
    out->exp = sdk::experience().value_or(-1);
    out->money = sdk::money().value_or(-1);
    out->weapon_set = player->weapon_set().value_or(-1);
    out->pod = player->pod().value_or(-1);
    const auto programs = sdk::pod_programs();
    for (int i = 0; i < 3; ++i) {
        out->pod_programs[i] = programs ? programs->ids[i] : -1;
    }
    const auto w = sdk::equipped_weapons();
    for (int set = 0; set < 2; ++set) {
        for (int slot = 0; slot < 2; ++slot) {
            out->weapons[set][slot] = w ? w->ids[set][slot] : -1;
        }
    }
    if (out->size >= offsetof(NierFWPlayerInfo, pod_skin) + sizeof(int32_t)) {
        const auto levels = sdk::pod_levels();
        for (int i = 0; i < 3; ++i) {
            out->pod_levels[i] = levels ? levels->levels[i] : -1;
        }
        out->pod_skin = sdk::pod_skin().value_or(-1);
    }
    return true;
}

bool api_player_set_hp(int32_t hp) {
    if (!core::game_thread::is_game_thread()) {
        return false;
    }
    const auto player = sdk::Player::get();
    return player && player->set_hp(hp);
}

bool api_player_set_money(int32_t money) {
    return core::game_thread::is_game_thread() && sdk::set_money(money);
}

bool api_player_set_pod_program(int32_t pod, int32_t program_id) {
    return core::game_thread::is_game_thread() && sdk::set_pod_program(pod, program_id);
}

bool api_player_set_weapon(int32_t set, int32_t slot, int32_t weapon_id) {
    return core::game_thread::is_game_thread() && sdk::set_weapon(set, slot, weapon_id);
}

void api_player_set_god_mode(bool on) {
    sdk::set_god_mode(on);
}

bool api_player_get_god_mode() {
    return sdk::god_mode();
}

bool api_player_set_invincible(float seconds) {
    const auto player = sdk::Player::get();
    return player && player->set_invincible_frames(seconds * 60.0f); // checks the game thread
}

bool api_player_set_flashlight(bool on) {
    const auto player = sdk::Player::get();
    return player && player->set_flashlight(on); // checks the game thread
}

int32_t api_player_get_flashlight() {
    const auto player = sdk::Player::get();
    const auto on = player ? player->flashlight() : std::nullopt;
    return on ? (*on ? 1 : 0) : -1;
}

uint32_t api_player_get_target() {
    const auto player = sdk::Player::get();
    return player ? player->target().value_or(0) : 0;
}

bool api_entity_set_hp(uint32_t handle, int32_t hp) {
    const auto behavior = behavior_of(handle);
    return behavior && sdk::set_character_hp(*behavior, hp); // checks the game thread and the class
}

// --- API 1.4 ---
// The C button bits are the game's own bits (core::pod::BUTTON_*); keep them in sync.
static_assert(NIERFW_BUTTON_LIGHT == core::pod::BUTTON_LIGHT && NIERFW_BUTTON_HEAVY == core::pod::BUTTON_HEAVY &&
              NIERFW_BUTTON_JUMP == core::pod::BUTTON_JUMP && NIERFW_BUTTON_POD_PROGRAM == core::pod::BUTTON_POD_PROGRAM &&
              NIERFW_BUTTON_POD_FIRE == core::pod::BUTTON_POD_FIRE && NIERFW_BUTTON_EVADE == core::pod::BUTTON_EVADE);

void api_player_hold(uint32_t buttons, bool down) {
    core::pod::hold(buttons & core::pod::BUTTON_ALL, down);
}

void api_player_release_all() {
    core::pod::release_all();
}

uint32_t api_player_held() {
    return core::pod::held();
}

uint32_t api_player_buttons() {
    return core::pod::real_buttons();
}

void api_player_block_buttons(bool on) {
    core::pod::set_block_buttons(on);
}

bool api_player_buttons_blocked() {
    return core::pod::block_buttons();
}

void api_player_block_movement(bool on) {
    core::pod::set_block_movement(on);
}

bool api_player_movement_blocked() {
    return core::pod::block_movement();
}

bool api_pod_get(int32_t pod, NierFWPodInfo* out) {
    const auto p = pod < 0 ? sdk::active_pod() : sdk::pod(pod);
    if (out == nullptr || !p) {
        return false;
    }
    const auto active = sdk::active_pod();
    *out = NierFWPodInfo{p->index, p->handle, NierFWVec3{p->position.x, p->position.y, p->position.z},
        active && active->index == p->index, p->firing};
    return true;
}

void api_pod_set_position(float x, float y, float z) {
    if (sdk::is_finite(sdk::Vector3f{x, y, z})) {
        core::pod::set_position(x, y, z);
    }
}

void api_pod_clear_position() {
    core::pod::clear_position();
}

bool api_pod_set_control(bool on) {
    return core::game_thread::is_game_thread() && sdk::set_pod_control(on);
}

int32_t api_pod_get_control() {
    const auto on = sdk::pod_control();
    return on ? (*on ? 1 : 0) : -1;
}

bool api_entity_set_position(uint32_t handle, const NierFWVec3* pos) {
    const auto behavior = behavior_of(handle);
    return pos != nullptr && behavior && sdk::set_model_position(*behavior, sdk::Vector3f{pos->x, pos->y, pos->z});
}

bool api_entity_set_invincible(uint32_t handle, float seconds) {
    const auto behavior = behavior_of(handle);
    return behavior && sdk::set_character_invincible(*behavior, seconds * 60.0f); // checks the game thread and the class
}

bool api_entity_get_invincible(uint32_t handle, float* seconds) {
    const auto behavior = behavior_of(handle);
    const auto frames = behavior ? sdk::character_invincible_frames(*behavior) : std::nullopt;
    if (seconds == nullptr || !frames) {
        return false;
    }
    *seconds = *frames / 60.0f;
    return true;
}

// --- API 1.5 ---
int32_t api_inventory_count(int32_t item_id) {
    return sdk::inventory::count(item_id).value_or(-1);
}

bool api_inventory_add(int32_t item_id, int32_t amount) {
    return sdk::inventory::add(item_id, amount); // checks the game thread
}

uint32_t api_item_get_name(int32_t item_id, char* buffer, uint32_t size) {
    return copy_string(sdk::text::item_name(item_id).value_or(""), buffer, size);
}

uint32_t api_get_text(const char* key, char* buffer, uint32_t size) {
    return copy_string(key != nullptr ? sdk::text::get(key).value_or("") : std::string{}, buffer, size);
}

// --- API 1.6 ---
void api_set_model_override(uint32_t behavior, uint32_t visual, const uint32_t* extra, uint32_t extra_count) {
    std::vector<uint32_t> ids{};
    if (extra != nullptr) {
        ids.assign(extra, extra + std::min<uint32_t>(extra_count, 64));
    }
    sdk::spawn::set_visual_override(behavior, visual, std::move(ids), sdk::spawn::Owner::Plugin);
}

void api_clear_model_overrides() {
    sdk::spawn::clear_visual_overrides(sdk::spawn::Owner::Plugin);
}

bool api_is_model_loaded(uint32_t model) {
    return sdk::spawn::model_loaded(model);
}

uint32_t api_spawn(const char* name, uint32_t model, uint32_t model2, const NierFWVec3* pos) {
    if (name == nullptr || pos == nullptr) {
        return 0;
    }
    return sdk::spawn::spawn(name, model, model2, sdk::Vector3f{pos->x, pos->y, pos->z}).value_or(0); // checks the game thread
}

uintptr_t api_script_function(const char* name) {
    const auto cat = name != nullptr ? sdk::script::catalog() : nullptr;
    const auto* fn = cat ? sdk::script::find_function(*cat, name) : nullptr;
    return fn != nullptr ? fn->address : 0;
}

uintptr_t api_entity_get_behavior(uint32_t handle) {
    return behavior_of(handle).value_or(0);
}

const NierFWFunctions g_functions{
    .size = sizeof(NierFWFunctions),
    .log = &api_log,
    .on_frame = &api_on_frame,
    .on_draw_ui = &api_on_draw_ui,
    .on_update = &api_on_update,
    .on_entity_spawn = &api_on_entity_spawn,
    .on_entity_destroy = &api_on_entity_destroy,
    .remove_callback = &api_remove_callback,
    .is_game_thread = &api_is_game_thread,
    .is_menu_open = &api_is_menu_open,
    .get_player_handle = &api_get_player_handle,
    .get_entities = &api_get_entities,
    .entity_is_valid = &api_entity_is_valid,
    .entity_get_name = &api_entity_get_name,
    .entity_get_class = &api_entity_get_class,
    .entity_is_a = &api_entity_is_a,
    .entity_get_position = &api_entity_get_position,
    .entity_get_facing = &api_entity_get_facing,
    .entity_get_hp = &api_entity_get_hp,
    .get_anchor = &api_get_anchor,
    .get_imgui_context = &api_get_imgui_context,
    .get_imgui_allocators = &api_get_imgui_allocators,
    .get_player_info = &api_get_player_info,
    .player_set_hp = &api_player_set_hp,
    .player_set_money = &api_player_set_money,
    .player_set_pod_program = &api_player_set_pod_program,
    .player_set_weapon = &api_player_set_weapon,
    .player_set_god_mode = &api_player_set_god_mode,
    .player_get_god_mode = &api_player_get_god_mode,
    .player_set_invincible = &api_player_set_invincible,
    .player_set_flashlight = &api_player_set_flashlight,
    .player_get_flashlight = &api_player_get_flashlight,
    .on_damage = &api_on_damage,
    .player_get_target = &api_player_get_target,
    .entity_set_hp = &api_entity_set_hp,
    .player_hold = &api_player_hold,
    .player_release_all = &api_player_release_all,
    .player_held = &api_player_held,
    .player_buttons = &api_player_buttons,
    .player_block_buttons = &api_player_block_buttons,
    .player_buttons_blocked = &api_player_buttons_blocked,
    .player_block_movement = &api_player_block_movement,
    .player_movement_blocked = &api_player_movement_blocked,
    .pod_get = &api_pod_get,
    .pod_set_position = &api_pod_set_position,
    .pod_clear_position = &api_pod_clear_position,
    .pod_set_control = &api_pod_set_control,
    .pod_get_control = &api_pod_get_control,
    .entity_set_position = &api_entity_set_position,
    .entity_set_invincible = &api_entity_set_invincible,
    .entity_get_invincible = &api_entity_get_invincible,
    .inventory_count = &api_inventory_count,
    .inventory_add = &api_inventory_add,
    .item_get_name = &api_item_get_name,
    .get_text = &api_get_text,
    .set_model_override = &api_set_model_override,
    .clear_model_overrides = &api_clear_model_overrides,
    .is_model_loaded = &api_is_model_loaded,
    .spawn = &api_spawn,
    .script_function = &api_script_function,
    .entity_get_behavior = &api_entity_get_behavior,
};
} // namespace

const NierFWFunctions* functions() {
    return &g_functions;
}
} // namespace nierfw::plugin
