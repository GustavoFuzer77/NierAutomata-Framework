#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>

#include <Windows.h>

#include <spdlog/spdlog.h>

#include "Addresses.hpp"
#include "HookManager.hpp"
#include "Memory.hpp"
#include "sdk/Math.hpp"
#include "sdk/Offsets.hpp"
#include "sdk/EntityList.hpp"
#include "sdk/GameState.hpp"
#include "sdk/Player.hpp"

#include "CameraHook.hpp"

namespace nierfw::core::camera {
namespace {

safetyhook::InlineHook* g_hook{};

std::mutex g_exp_mutex{}; // guards g_exp, g_script_offset, g_script_active
Experiment g_exp{};
Offset g_script_offset{};
bool g_script_active{};
sdk::Vector3f g_script_focus{};
bool g_focus_active{};

// Camera subject override. Requested from any thread; everything else lives on the camera update's thread.
std::atomic<uint32_t> g_subject_request{0};
uint32_t g_subject_written{0}; // handle we wrote into the camera (0 = not overriding)
uint32_t g_subject_game{0};    // handle the game had before we overrode it

std::atomic<uint64_t> g_calls{0};
std::atomic<uint32_t> g_tid{0};
std::atomic<uintptr_t> g_self{0};
std::atomic<double> g_rate{0.0};
std::atomic<const char*> g_skip_reason{nullptr};
std::atomic<Source> g_source{Source::None};

bool read_vec(uintptr_t address, sdk::Vector3f& out) {
    const auto v = mem::safe_read<sdk::Vector3f>(address);
    if (!v || !sdk::is_finite(*v)) {
        return false;
    }
    out = *v;
    return true;
}

bool same(const sdk::Vector3f& a, const sdk::Vector3f& b) {
    return std::memcmp(&a, &b, sizeof(a)) == 0;
}

// The game feeds its previous-frame position back into the next update (smoothing), so a rewrite
// left in place compounds every frame (scale 1.1 -> camera flies off). We save what the game
// computed, write our version for rendering, and put the game's values back before its next update.
struct PairState {
    bool valid{};
    sdk::Vector3f game_pos{}, game_tgt{};       // what the game computed
    sdk::Vector3f written_pos{}, written_tgt{}; // what we wrote over it
};

struct Pair {
    uint32_t pos_off, tgt_off;
    CopyMask mask;
    PairState state;
};

Pair g_pairs[] = {
    {sdk::offsets::cCameraGame::position, sdk::offsets::cCameraGame::target, COPY_MAIN, {}},
    {sdk::offsets::cCameraGame::position_copy1, sdk::offsets::cCameraGame::target_copy1, COPY_1, {}},
    {sdk::offsets::cCameraGame::position_copy2, sdk::offsets::cCameraGame::target_copy2, COPY_2, {}},
};

// Before the game's update: undo our previous rewrite, unless the game already changed the values.
void restore_pair(uintptr_t self, Pair& p) {
    if (!p.state.valid) {
        return;
    }
    p.state.valid = false;

    sdk::Vector3f pos{}, tgt{};
    if (!read_vec(self + p.pos_off, pos) || !read_vec(self + p.tgt_off, tgt)) {
        return;
    }
    if (same(pos, p.state.written_pos)) {
        mem::safe_write(self + p.pos_off, p.state.game_pos);
    }
    if (same(tgt, p.state.written_tgt)) {
        mem::safe_write(self + p.tgt_off, p.state.game_tgt);
    }
}

// After the game's update: rewrite one (position, target) pair for rendering.
void apply_pair(uintptr_t self, Pair& p, const Offset& e, const sdk::Vector3f* focus) {
    sdk::Vector3f pos{}, tgt{};
    if (!read_vec(self + p.pos_off, pos) || !read_vec(self + p.tgt_off, tgt)) {
        return;
    }
    p.state.game_pos = pos;
    p.state.game_tgt = tgt;

    // Focus: move the whole camera so it looks at the focus point from the same direction and distance.
    if (focus != nullptr) {
        pos = {focus->x + (pos.x - tgt.x), focus->y + (pos.y - tgt.y), focus->z + (pos.z - tgt.z)};
        tgt = *focus;
    }

    // Pitch: rotate the camera around the target in its vertical plane (same yaw and distance).
    if (e.pitch != 0.0f) {
        const float vx = pos.x - tgt.x, vy = pos.y - tgt.y, vz = pos.z - tgt.z;
        const float h = std::sqrt(vx * vx + vz * vz);
        if (h > 1e-4f) {
            constexpr float deg = 3.14159265f / 180.0f;
            const float r = std::sqrt(h * h + vy * vy);
            const float angle = std::clamp(std::atan2(vy, h) + e.pitch * deg, -85.0f * deg, 85.0f * deg);
            const float nh = r * std::cos(angle);
            pos = {tgt.x + vx / h * nh, tgt.y + r * std::sin(angle), tgt.z + vz / h * nh};
        }
    }

    // Yaw: orbit the camera around the target horizontally (same height and distance).
    if (e.yaw != 0.0f) {
        const float a = e.yaw * (3.14159265f / 180.0f);
        const float vx = pos.x - tgt.x, vz = pos.z - tgt.z;
        const float c = std::cos(a), s = std::sin(a);
        pos.x = tgt.x + vx * c - vz * s;
        pos.z = tgt.z + vx * s + vz * c;
    }

    // Horizontal right vector of the camera (Y is up). Sign not reversed yet: the shoulder slider
    // accepts negative values.
    const float fx = tgt.x - pos.x, fz = tgt.z - pos.z;
    const float len = std::sqrt(fx * fx + fz * fz);
    float rx = 0.0f, rz = 0.0f;
    if (len > 1e-4f) {
        rx = -fz / len;
        rz = fx / len;
    }

    const sdk::Vector3f shift{rx * e.shoulder, e.height, rz * e.shoulder};

    sdk::Vector3f new_pos{
        tgt.x + (pos.x - tgt.x) * e.distance_scale + shift.x,
        tgt.y + (pos.y - tgt.y) * e.distance_scale + shift.y,
        tgt.z + (pos.z - tgt.z) * e.distance_scale + shift.z,
    };
    const sdk::Vector3f new_tgt = e.shift_target ? sdk::Vector3f{tgt.x + shift.x, tgt.y + shift.y, tgt.z + shift.z} : tgt;

    mem::safe_write(self + p.pos_off, new_pos);
    mem::safe_write(self + p.tgt_off, new_tgt);

    p.state.written_pos = new_pos;
    p.state.written_tgt = new_tgt;
    p.state.valid = true;
}

// The rewrite is only applied in plain gameplay: loading screens, menus and cutscenes keep the
// game's camera untouched. Returns why the rewrite is skipped this frame, or nullptr.
const char* should_skip(uintptr_t self) {
    if (self == 0 || addresses::camera_game == nullptr || !addresses::camera_game->ok() || self != *addresses::camera_game->get()) {
        return "not the global cCameraGame";
    }
    // Mode 0 is the only value seen during exploration and combat (live recordings); other modes
    // (cutscenes, scripted cameras) are not reversed yet.
    if (const auto mode = mem::safe_read<int32_t>(self + sdk::offsets::cCameraGame::mode); !mode || *mode != 0) {
        return "camera mode != 0";
    }
    if (sdk::game::is_loading().value_or(false)) {
        return "loading";
    }
    if (!sdk::Player::get()) {
        return "no player (loading / menu)";
    }
    // Game distance outside the normal range = camera cut / teleport in progress.
    const auto distance = mem::safe_read<float>(self + sdk::offsets::cCameraGame::distance);
    if (!distance || !std::isfinite(*distance) || *distance < 0.05f || *distance > 30.0f) {
        return "game distance out of range";
    }
    return nullptr;
}

// Writes the camera's subject the way the game's setter +0x73F8A0 does (pointers first, the handle the update
// resolves last). False if the entity is gone.
bool write_subject(uintptr_t self, uint32_t handle) {
    const auto entity = sdk::EntityList::get_by_handle(handle);
    if (!entity) {
        return false;
    }
    const auto behavior = entity->behavior();
    const auto extra = mem::safe_read<uintptr_t>(entity->address() + sdk::Entity::OFFSET_CAMERA_SUBJECT);
    if (!behavior || !extra || *behavior == 0 || *extra == 0) {
        return false;
    }
    namespace cam = sdk::offsets::cCameraGame;
    return mem::safe_write(self + cam::subject_behavior, *behavior) && mem::safe_write(self + cam::subject_extra, *extra) &&
           mem::safe_write(self + cam::subject_handle, handle);
}

// Before the game's update: apply / keep / undo the script subject.
void update_subject(uintptr_t self) {
    if (addresses::camera_game == nullptr || !addresses::camera_game->ok() || self != *addresses::camera_game->get()) {
        return;
    }
    const uint32_t request = g_subject_request;
    if (request == 0 && g_subject_written == 0) {
        return;
    }
    const auto current = mem::safe_read<uint32_t>(self + sdk::offsets::cCameraGame::subject_handle);
    if (!current) {
        return;
    }
    // The game picked a new subject itself (player change, area load): that is now the one to give back.
    if (g_subject_written != 0 && *current != g_subject_written) {
        g_subject_game = *current;
        g_subject_written = 0;
    }

    if (request != 0 && !sdk::game::is_loading().value_or(true)) {
        if (g_subject_written == request) {
            return;
        }
        if (sdk::EntityList::get_by_handle(request)) {
            if (g_subject_written == 0) {
                g_subject_game = *current;
            }
            if (write_subject(self, request)) {
                g_subject_written = request;
            }
            return;
        }
        spdlog::info("[Camera] subject 0x{:X} is gone: the camera follows the game's subject again", request);
        uint32_t expected = request;
        g_subject_request.compare_exchange_strong(expected, 0);
    }

    // No request (or loading / entity gone): give the game its subject back.
    if (g_subject_written != 0) {
        if (!write_subject(self, g_subject_game)) {
            if (const auto player = sdk::EntityList::current_player_handle()) {
                write_subject(self, *player);
            }
        }
        g_subject_written = 0;
        g_subject_game = 0;
    }
}

// void cCameraGame::update(this). Only rcx is used by the function; the other argument registers
// are forwarded untouched anyway.
uintptr_t camera_update_hook(uintptr_t self, uintptr_t a2, uintptr_t a3, uintptr_t a4) {
    if (self != 0) {
        for (auto& p : g_pairs) {
            restore_pair(self, p);
        }
        update_subject(self);
    }

    const auto result = g_hook->original<decltype(&camera_update_hook)>()(self, a2, a3, a4);

    ++g_calls;
    g_tid = GetCurrentThreadId();
    g_self = self;

    // Pick the source: the Camera-tab experiment overrides the script offset.
    Source source = Source::None;
    Offset offset{};
    uint32_t copies = 0;
    bool use_focus = false;
    sdk::Vector3f focus{};
    {
        std::scoped_lock _{g_exp_mutex};
        if (g_exp.enabled) {
            source = Source::Experiment;
            offset = g_exp.offset;
            copies = g_exp.copies;
        } else if (g_script_active || g_focus_active) {
            source = Source::Script;
            offset = g_script_active ? g_script_offset : Offset{};
            copies = COPY_1;
            use_focus = g_focus_active;
            focus = g_script_focus;
        }
    }

    const char* skip = source != Source::None ? should_skip(self) : nullptr;
    g_source = source;
    g_skip_reason = skip;

    if (source != Source::None && skip == nullptr) {
        for (auto& p : g_pairs) {
            if (copies & p.mask) {
                apply_pair(self, p, offset, use_focus ? &focus : nullptr);
            }
        }
    }

    return result;
}
} // namespace

void install_hook() {
    if (addresses::camera_update == nullptr || !addresses::camera_update->ok()) {
        spdlog::warn("[Camera] CameraUpdate anchor unavailable: camera experiment disabled");
        return;
    }

    g_hook = HookManager::get().create_inline("CameraUpdate", reinterpret_cast<void*>(*addresses::camera_update->get()),
        reinterpret_cast<void*>(&camera_update_hook));
}

Experiment experiment() {
    std::scoped_lock _{g_exp_mutex};
    return g_exp;
}

void set_experiment(const Experiment& e) {
    std::scoped_lock _{g_exp_mutex};
    g_exp = e;
}

void set_script_offset(const Offset& o) {
    std::scoped_lock _{g_exp_mutex};
    g_script_offset = o;
    g_script_active = true;
}

void clear_script_offset() {
    std::scoped_lock _{g_exp_mutex};
    g_script_active = false;
}

void set_script_focus(float x, float y, float z) {
    std::scoped_lock _{g_exp_mutex};
    g_script_focus = {x, y, z};
    g_focus_active = true;
}

void clear_script_focus() {
    std::scoped_lock _{g_exp_mutex};
    g_focus_active = false;
}

void set_script_subject(uint32_t entity_handle) {
    g_subject_request = entity_handle;
}

void clear_script_subject() {
    g_subject_request = 0;
}

uint32_t script_subject() {
    return g_subject_request;
}

const char* to_string(Source s) {
    switch (s) {
    case Source::Experiment:
        return "Camera tab experiment";
    case Source::Script:
        return "script (nier.camera)";
    default:
        return "none";
    }
}

void on_present() {
    using Clock = std::chrono::steady_clock;
    static auto window_start = Clock::now();
    static uint64_t window_calls = 0;

    const auto now = Clock::now();
    const double secs = std::chrono::duration<double>(now - window_start).count();
    if (secs < 1.0) {
        return;
    }

    const uint64_t calls = g_calls;
    g_rate = static_cast<double>(calls - window_calls) / secs;
    window_calls = calls;
    window_start = now;
}

Stats stats() {
    Stats s{};
    s.installed = g_hook != nullptr;
    s.calls = g_calls;
    s.rate = g_rate;
    s.tid = g_tid;
    s.self = g_self;
    s.skip_reason = g_skip_reason;
    s.source = g_source;
    s.self_is_global = s.self != 0 && addresses::camera_game != nullptr && addresses::camera_game->ok() &&
                       s.self == *addresses::camera_game->get();
    return s;
}
} // namespace nierfw::core::camera
