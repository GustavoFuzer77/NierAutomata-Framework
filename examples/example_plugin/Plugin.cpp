// NierFramework example native plugin.
// Build: part of the main CMake project (target example_plugin). Install: copy example_plugin.dll into
// <game>/nierframework/plugins/. It shows: logging, game-thread on_update, entity events, the entity
// API and drawing ImGui in the menu's "Plugins" tab.

#include <atomic>
#include <cstdio>

#include <imgui.h>

#include <nierframework/API.h>

namespace {
const NierFWFunctions* g_fn{};
std::atomic<uint64_t> g_updates{0}, g_frames{0}, g_spawns{0}, g_destroys{0};
bool g_logged_update{false};
bool g_logged_ui{false};

void log(NierFWLogLevel level, const char* fmt, auto... args) {
    char buffer[512]{};
    std::snprintf(buffer, sizeof(buffer), fmt, args...);
    char line[600]{};
    std::snprintf(line, sizeof(line), "[example_plugin] %s", buffer);
    g_fn->log(level, line);
}

void on_update(void*) {
    // Game thread: game functions (entity_get_hp) are allowed here.
    if (++g_updates == 5 && !g_logged_update) {
        g_logged_update = true;
        log(NIERFW_LOG_INFO, "on_update ticks=5 game_thread=%d", g_fn->is_game_thread() ? 1 : 0);
    }
}

void on_frame(void*) {
    ++g_frames;
}

void on_spawn(uint32_t, void*) {
    ++g_spawns;
}

void on_destroy(uint32_t, void*) {
    ++g_destroys;
}

void on_draw_ui(void*) {
    if (!ImGui::CollapsingHeader("Example plugin (C API)", ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }

    ImGui::Text("frames %llu  game ticks %llu  spawns %llu  destroys %llu", static_cast<unsigned long long>(g_frames.load()),
        static_cast<unsigned long long>(g_updates.load()), static_cast<unsigned long long>(g_spawns.load()),
        static_cast<unsigned long long>(g_destroys.load()));

    const uint32_t player = g_fn->get_player_handle();
    if (player == 0) {
        ImGui::TextDisabled("No player");
    } else {
        char name[64]{};
        char cls[64]{};
        g_fn->entity_get_name(player, name, sizeof(name));
        g_fn->entity_get_class(player, cls, sizeof(cls));
        NierFWVec3 pos{};
        g_fn->entity_get_position(player, &pos);
        ImGui::Text("Player %08X %s (%s) at %.2f, %.2f, %.2f", player, name, cls, pos.x, pos.y, pos.z);
    }

    ImGui::Text("Entities: %u", g_fn->get_entities(nullptr, 0));
    ImGui::Text("EntityList anchor: %llX", static_cast<unsigned long long>(g_fn->get_anchor("EntityList")));

    if (!g_logged_ui) {
        g_logged_ui = true;
        log(NIERFW_LOG_INFO, "drew UI");
    }
}
} // namespace

extern "C" __declspec(dllexport) void nierfw_plugin_required_version(NierFWPluginVersion* out) {
    out->major = NIERFW_API_VERSION_MAJOR;
    out->minor = NIERFW_API_VERSION_MINOR;
}

extern "C" __declspec(dllexport) bool nierfw_plugin_initialize(const NierFWPluginInitParam* param) {
    g_fn = param->functions;

    // Share NierFramework's ImGui context and allocators (same Dear ImGui version required).
    if (const auto ctx = g_fn->get_imgui_context(); ctx != nullptr) {
        void* alloc{};
        void* free{};
        void* user{};
        g_fn->get_imgui_allocators(&alloc, &free, &user);
        ImGui::SetAllocatorFunctions(reinterpret_cast<ImGuiMemAllocFunc>(alloc), reinterpret_cast<ImGuiMemFreeFunc>(free), user);
        ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx));
        g_fn->on_draw_ui(&on_draw_ui, nullptr);
    }

    g_fn->on_update(&on_update, nullptr);
    g_fn->on_frame(&on_frame, nullptr);
    g_fn->on_entity_spawn(&on_spawn, nullptr);
    g_fn->on_entity_destroy(&on_destroy, nullptr);

    log(NIERFW_LOG_INFO, "initialized (API %u.%u, function table %u bytes)", param->api_version_major, param->api_version_minor,
        g_fn->size);
    return true;
}
