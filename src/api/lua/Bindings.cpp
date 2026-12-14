#include <chrono>
#include <format>

#include <imgui.h>
#include <spdlog/spdlog.h>

#include "core/GameThread.hpp"
#include "core/Memory.hpp"
#include "core/Paths.hpp"
#include "sdk/Enums.hpp"
#include "sdk/GameText.hpp"
#include "sdk/Offsets.hpp"
#include "sdk/Player.hpp"

#include "CameraBindings.hpp"
#include "ConfigBindings.hpp"
#include "EntityBindings.hpp"
#include "EnumBindings.hpp"
#include "GameBindings.hpp"
#include "InputBindings.hpp"
#include "InventoryBindings.hpp"
#include "LuaUtil.hpp"
#include "PodBindings.hpp"

#include "Bindings.hpp"

namespace nierfw::lua {
namespace {
bool g_imgui_allowed{false};
const std::string* g_current_script{};

std::string script_tag() {
    return g_current_script != nullptr && !g_current_script->empty() ? *g_current_script : std::string{"?"};
}

void require_imgui(const char* fn) {
    if (!g_imgui_allowed) {
        throw sol::error{std::string{"imgui."} + fn + " can only be called inside nier.on_draw_ui"};
    }
}

// Joins print(...) arguments with tabs, like the stock Lua print.
std::string join_args(sol::variadic_args args, sol::this_state ts) {
    sol::state_view lua{ts};
    sol::protected_function tostring = lua["tostring"];
    std::string out{};

    for (size_t i = 0; i < args.size(); ++i) {
        if (i > 0) {
            out += '\t';
        }
        const sol::protected_function_result r = tostring(args[i]);
        out += r.valid() ? r.get<std::string>() : std::string{"<?>"};
    }

    return out;
}
} // namespace

std::string current_script_name() {
    return script_tag();
}

void set_imgui_allowed(bool allowed) {
    g_imgui_allowed = allowed;
}

void bind_nier(sol::state& lua, BindingContext ctx) {
    g_current_script = ctx.current_script;
    auto nier = lua.create_named_table("nier");

    const auto registrar = [ctx](std::vector<Callback> CallbackLists::*list) {
        return [ctx, list](sol::protected_function fn) { (ctx.callbacks->*list).push_back(Callback{std::move(fn), *ctx.current_script}); };
    };

    nier["on_frame"] = registrar(&CallbackLists::on_frame);
    nier["on_draw_ui"] = registrar(&CallbackLists::on_draw_ui);
    nier["on_update"] = registrar(&CallbackLists::on_update);
    nier["on_entity_spawn"] = registrar(&CallbackLists::on_entity_spawn);
    nier["on_entity_destroy"] = registrar(&CallbackLists::on_entity_destroy);
    nier["on_input"] = registrar(&CallbackLists::on_input);
    nier["on_damage"] = registrar(&CallbackLists::on_damage);

    bind_entities(lua, nier);
    bind_camera(lua, nier);
    bind_game(lua, nier);
    bind_config(lua, nier);
    bind_inventory(lua, nier);
    bind_enums(lua, nier);
    bind_input(lua, nier);

    // Seconds (monotonic clock, fractional) for timing in scripts: speeds, cooldowns, blends.
    nier["time"] = [] {
        static const auto start = std::chrono::steady_clock::now();
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    };

    // Absolute path (UTF-8, '/' separators, no trailing slash) of the nierframework folder next to the
    // game exe. Use it for files a script reads/writes: the process working directory is not the game
    // folder when launched from Steam, so relative paths fail.
    nier["data_dir"] = [] {
        static const std::string dir = [] {
            auto s = paths::to_utf8(paths::framework_dir());
            for (auto& c : s) {
                if (c == '\\') {
                    c = '/';
                }
            }
            return s;
        }();
        return dir;
    };

    nier["log"] = [](sol::variadic_args args, sol::this_state ts) { spdlog::info("[Lua:{}] {}", script_tag(), join_args(args, ts)); };

    // Snapshot of the controlled character, or nil when unavailable (menus, loading, anchors failed).
    // A snapshot (plain table) never holds game pointers, so scripts can't read stale memory.
    nier["get_player"] = [](sol::this_state ts) -> sol::object {
        sol::state_view lua{ts};
        const auto player = sdk::Player::get();
        if (!player) {
            return sol::make_object(lua, sol::lua_nil);
        }

        const auto pos = player->position();
        const auto facing = player->facing();
        if (!pos || !facing) {
            return sol::make_object(lua, sol::lua_nil);
        }

        auto t = lua.create_table();
        t["name"] = player->entity().name().value_or("");
        t["handle"] = player->entity().handle().value_or(0);
        t["position"] = vec3_table(lua, *pos);
        t["facing"] = *facing;

        // Action state of the player (what it is doing now: idle, moving, attacking...). See
        // sdk::offsets::Pl0000::action_state for the values mapped so far.
        if (const auto s = mem::safe_read<uint32_t>(player->behavior() + sdk::offsets::Pl0000::action_state)) {
            t["action_state"] = *s;
            if (const auto n = sdk::enums::name_of(sdk::enums::action, static_cast<int32_t>(*s))) {
                t["action_name"] = std::string{*n}; // nier.enums.action key; nil for values not named yet
            }
        }
        if (const auto s = mem::safe_read<uint32_t>(player->behavior() + sdk::offsets::Pl0000::action_substate)) {
            t["action_substate"] = *s;
        }

        // Stats. A field that can't be read is left nil.
        t["character"] = sdk::to_string(player->character());
        if (const auto v = player->model_id()) {
            t["model_id"] = *v;
        }
        if (const auto v = player->hp()) {
            t["hp"] = *v;
        }
        if (const auto v = player->hp_max()) {
            t["hp_max"] = *v;
        }
        if (const auto v = player->level()) {
            t["level"] = *v;
        }
        if (const auto v = player->max_level()) {
            t["max_level"] = *v;
        }
        if (const auto v = sdk::experience()) {
            t["exp"] = *v;
        }
        if (const auto v = sdk::money()) {
            t["money"] = *v;
        }

        // Weapons: weapon_set = 1 or 2 (active set), weapons[set] = { light = id, heavy = id } (nil = empty slot).
        if (const auto v = player->weapon_set()) {
            t["weapon_set"] = *v + 1;
        }
        if (const auto w = sdk::equipped_weapons()) {
            auto sets = lua.create_table();
            for (int set = 0; set < 2; ++set) {
                auto slot = lua.create_table();
                if (w->ids[set][0] > 0) { // -1 and 0 both mean empty
                    slot["light"] = w->ids[set][0];
                    slot["light_name"] = sdk::text::item_name(w->ids[set][0]);
                }
                if (w->ids[set][1] > 0) {
                    slot["heavy"] = w->ids[set][1];
                    slot["heavy_name"] = sdk::text::item_name(w->ids[set][1]);
                }
                sets[set + 1] = slot;
            }
            t["weapons"] = sets;
        }

        // Pods: pod = "A"/"B"/"C" (active Pod), pod_programs = { A = id, B = id, C = id } (raw program ids),
        // pod_program_names = { A = "A170: Scanner", ... } (nil = no program / no text), pod_levels = { A = 1..4, ... }.
        constexpr const char* POD_NAMES[] = {"A", "B", "C"};
        if (const auto v = player->pod()) {
            t["pod"] = POD_NAMES[*v];
        }
        if (const auto p = sdk::pod_programs()) {
            auto programs = lua.create_table();
            auto names = lua.create_table();
            for (int i = 0; i < 3; ++i) {
                programs[POD_NAMES[i]] = p->ids[i];
                names[POD_NAMES[i]] = sdk::text::pod_program_name(p->ids[i]);
            }
            t["pod_programs"] = programs;
            t["pod_program_names"] = names;
        }
        if (const auto lv = sdk::pod_levels()) {
            auto levels = lua.create_table();
            for (int i = 0; i < 3; ++i) {
                levels[POD_NAMES[i]] = lv->levels[i];
            }
            t["pod_levels"] = levels;
        }
        // pod_skin = item id of the skin all Pods wear (nil = default look), pod_skin_name = its name.
        if (const auto skin = sdk::pod_skin(); skin && *skin >= 0) {
            t["pod_skin"] = *skin;
            t["pod_skin_name"] = sdk::text::item_name(*skin);
        }
        if (const auto v = player->costume()) {
            t["costume"] = *v;
        }
        if (const auto v = player->flashlight()) {
            t["flashlight"] = *v;
        }
        if (const auto v = player->invincible_frames()) {
            t["invincible"] = *v > 0.0f;
        }
        t["god_mode"] = sdk::god_mode();
        // Lock-on: lock_on = a target is locked; target = its entity handle (nil when not locked).
        t["lock_on"] = player->locked_on();
        if (const auto h = player->target()) {
            t["target"] = *h;
        }
        return t;
    };

    // Writes on the controlled character / global stats. Game thread only (nier.on_update).
    auto player_tbl = lua.create_table();
    // Sets the player's HP (clamped to 0..hp_max). Returns false if there is no player.
    player_tbl["set_hp"] = [](int32_t hp) -> bool {
        require_game_thread("nier.player.set_hp");
        const auto player = sdk::Player::get();
        return player && player->set_hp(hp);
    };
    // Sets the money (G); negative values become 0. Returns false if the money anchor failed.
    player_tbl["set_money"] = [](int32_t value) -> bool {
        require_game_thread("nier.player.set_money");
        return sdk::set_money(value);
    };
    // Pod program: pod = "A"/"B"/"C", id 0 (none) .. 24. Applies immediately. Raises on bad arguments.
    player_tbl["set_pod_program"] = [](const std::string& pod, int32_t id) -> bool {
        require_game_thread("nier.player.set_pod_program");
        const int index = pod == "A" ? 0 : pod == "B" ? 1 : pod == "C" ? 2 : -1;
        if (index < 0) {
            throw sol::error{"nier.player.set_pod_program: pod must be \"A\", \"B\" or \"C\""};
        }
        if (id < 0 || id > sdk::MAX_POD_PROGRAM) {
            throw sol::error{std::format("nier.player.set_pod_program: program id must be 0..{}", sdk::MAX_POD_PROGRAM)};
        }
        return sdk::set_pod_program(index, id);
    };
    // Weapon slot: set 1/2, slot "light"/"heavy", id = weapon item id or nil (empty). Returns written, applied:
    // applied is always false for now (the weapons change at the next pause / menu close; see sdk::set_weapon).
    // Raises on bad arguments or unknown weapon ids (they could crash the game).
    player_tbl["set_weapon"] = [](int set, const std::string& slot, sol::optional<int32_t> id) -> std::tuple<bool, bool> {
        require_game_thread("nier.player.set_weapon");
        if (set != 1 && set != 2) {
            throw sol::error{"nier.player.set_weapon: set must be 1 or 2"};
        }
        const int slot_index = slot == "light" ? 0 : slot == "heavy" ? 1 : -1;
        if (slot_index < 0) {
            throw sol::error{"nier.player.set_weapon: slot must be \"light\" or \"heavy\""};
        }
        const int32_t weapon = id.value_or(-1);
        if (weapon != -1 && !sdk::is_known_weapon(weapon)) {
            throw sol::error{std::format("nier.player.set_weapon: unknown weapon id {}", weapon)};
        }
        return {sdk::set_weapon(set - 1, slot_index, weapon), false};
    };
    // Locked-on target as an Entity, or nil (not locked / target gone). Any thread.
    player_tbl["get_target"] = []() -> sol::optional<LuaEntity> {
        const auto player = sdk::Player::get();
        const auto h = player ? player->target() : std::nullopt;
        return h ? sol::optional<LuaEntity>{LuaEntity{*h}} : sol::nullopt;
    };
    // God mode (same switch as the Player tab): any thread. Keeps the game's invincibility timer topped up.
    player_tbl["set_god_mode"] = [](bool on) { sdk::set_god_mode(on); };
    player_tbl["god_mode"] = [] { return sdk::god_mode(); };
    // Invincible for `seconds` (the game's own timer, counts down; 0 ends it). Game thread only.
    player_tbl["set_invincible"] = [](float seconds) -> bool {
        require_game_thread("nier.player.set_invincible");
        const auto player = sdk::Player::get();
        return player && player->set_invincible_frames(seconds * 60.0f);
    };
    // Flashlight on/off through the game's own functions. Game thread only.
    player_tbl["set_flashlight"] = [](bool on) -> bool {
        require_game_thread("nier.player.set_flashlight");
        const auto player = sdk::Player::get();
        return player && player->set_flashlight(on);
    };
    // Switch to the AI partner (2B <-> 9S) like the game does. Game thread. partner() = its Entity or nil (any thread).
    player_tbl["swap"] = []() -> bool {
        require_game_thread("nier.player.swap");
        return sdk::swap_player();
    };
    player_tbl["partner"] = []() -> sol::optional<LuaEntity> {
        const auto h = sdk::partner_handle();
        return h ? sol::optional<LuaEntity>{LuaEntity{*h}} : sol::nullopt;
    };
    // Outfit: 2B 0..3, 9S / A2 0..1 (1 = DLC outfit, needs the DLC). animate = the menu's change effect. Game thread.
    player_tbl["set_costume"] = [](int costume, sol::optional<bool> animate) -> bool {
        require_game_thread("nier.player.set_costume");
        const auto player = sdk::Player::get();
        return player && player->set_costume(costume, animate.value_or(false));
    };
    nier["player"] = player_tbl;
    bind_pod(lua, nier);

    // Route the stock print to the framework log.
    lua["print"] = [](sol::variadic_args args, sol::this_state ts) { spdlog::info("[Lua:{}] {}", script_tag(), join_args(args, ts)); };
}

void bind_imgui(sol::state& lua) {
    auto imgui = lua.create_named_table("imgui");

    imgui["text"] = [](const std::string& s) {
        require_imgui("text");
        ImGui::TextUnformatted(s.c_str());
    };

    imgui["text_colored"] = [](const std::string& s, float r, float g, float b, sol::optional<float> a) {
        require_imgui("text_colored");
        ImGui::TextColored(ImVec4{r, g, b, a.value_or(1.0f)}, "%s", s.c_str());
    };

    imgui["button"] = [](const std::string& label) -> bool {
        require_imgui("button");
        return ImGui::Button(label.c_str());
    };

    // Returns changed, new_value
    imgui["checkbox"] = [](const std::string& label, bool value) -> std::tuple<bool, bool> {
        require_imgui("checkbox");
        const bool changed = ImGui::Checkbox(label.c_str(), &value);
        return {changed, value};
    };

    // Returns changed, new_text (single line, up to 255 bytes).
    imgui["input_text"] = [](const std::string& label, const std::string& text) -> std::tuple<bool, std::string> {
        require_imgui("input_text");
        char buf[256]{};
        text.copy(buf, sizeof(buf) - 1);
        const bool changed = ImGui::InputText(label.c_str(), buf, sizeof(buf));
        return {changed, std::string{buf}};
    };

    // Returns changed, new_value
    imgui["slider_float"] = [](const std::string& label, float value, float min, float max) -> std::tuple<bool, float> {
        require_imgui("slider_float");
        const bool changed = ImGui::SliderFloat(label.c_str(), &value, min, max);
        return {changed, value};
    };

    imgui["collapsing_header"] = [](const std::string& label) -> bool {
        require_imgui("collapsing_header");
        return ImGui::CollapsingHeader(label.c_str());
    };

    imgui["same_line"] = [] {
        require_imgui("same_line");
        ImGui::SameLine();
    };

    imgui["separator"] = [] {
        require_imgui("separator");
        ImGui::Separator();
    };
}
} // namespace nierfw::lua
