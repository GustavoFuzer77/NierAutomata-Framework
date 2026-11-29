// Ported from AutomataMP (https://github.com/praydog/AutomataMP)
// MIT License, Copyright (c) 2022 praydog. See THIRD_PARTY_NOTICES.md.

#include <format>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include <spdlog/spdlog.h>

#include "core/GameThread.hpp"
#include "core/ScriptFunctionTable.hpp"
#include "EntityList.hpp"
#include "Rtti.hpp"
#include "SehCall.hpp"

#include "ScriptFunctions.hpp"

namespace nierfw::sdk::script {
namespace {
// FROM AutomataMP (não validado na build atual): OBJECT_SCRIPT_FUNCTION declarations.
const std::vector<Known> g_known = {
    {"BehaviorAppBase.getHp", "BehaviorAppBase", Shape::I32, "int getHp()"},
    {"BehaviorAppBase.getHpMax", "BehaviorAppBase", Shape::I32, "int getHpMax()"},
    {"BehaviorAppBase.getHpRate100", "BehaviorAppBase", Shape::F32, "float getHpRate100()"},
    {"Behavior.isSuspend", "Behavior", Shape::I32, "int isSuspend()"},
    {"Behavior.setSuspend", "Behavior", Shape::VoidI32, "void setSuspend(int)"},
    {"Behavior.terminate", "Behavior", Shape::Void, "void terminate()"},
    {"BehaviorAppBase.requestAnim", "BehaviorAppBase", Shape::VoidI32, "void requestAnim(int)"},
};

std::mutex g_mutex{};
std::unordered_map<std::string, std::optional<uintptr_t>> g_addresses{};
std::unordered_map<uint32_t, HpSample> g_hp{};
std::unordered_set<uint32_t> g_hp_pending{};

// Common checks before any call. Returns the native function or an error.
std::optional<uintptr_t> prepare(std::string_view name, Shape shape, uintptr_t self, std::string& error) {
    const auto* k = find_known(name);
    if (k == nullptr || k->shape != shape) {
        error = std::format("{}: unknown function or wrong signature", name);
        return std::nullopt;
    }
    if (!core::game_thread::is_game_thread()) {
        error = std::format("{}: must be called on the game thread (on_update)", name);
        return std::nullopt;
    }
    const auto info = rtti::from_object(self);
    if (info == nullptr || !rtti::derives_from(*info, k->owner)) {
        error = std::format("{}: object is not a {}", name, k->owner);
        return std::nullopt;
    }
    const auto fn = address_of(name);
    if (!fn) {
        error = std::format("{}: not found in the script-function table", name);
        return std::nullopt;
    }
    return fn;
}

void report_crash(std::string_view name, uintptr_t self, std::string& error) {
    error = std::format("{}: native function raised an exception (this={:X})", name, self);
    spdlog::error("[Script] {}", error);
}
} // namespace

const std::vector<Known>& known() {
    return g_known;
}

const Known* find_known(std::string_view name) {
    for (const auto& k : g_known) {
        if (name == k.name) {
            return &k;
        }
    }
    return nullptr;
}

std::optional<uintptr_t> address_of(std::string_view name) {
    {
        std::scoped_lock _{g_mutex};
        if (const auto it = g_addresses.find(std::string{name}); it != g_addresses.end() && it->second) {
            return it->second;
        }
    }

    const auto fn = core::script_table::find(name); // negative results are retried (table may fill later)

    std::scoped_lock _{g_mutex};
    g_addresses[std::string{name}] = fn;
    return fn;
}

Result<int32_t> call_i32(std::string_view name, uintptr_t self) {
    Result<int32_t> r{};
    const auto fn = prepare(name, Shape::I32, self, r.error);
    int32_t out{};
    if (fn && seh::call_i32(*fn, self, &out)) {
        r.value = out;
    } else if (fn) {
        report_crash(name, self, r.error);
    }
    return r;
}

Result<float> call_f32(std::string_view name, uintptr_t self) {
    Result<float> r{};
    const auto fn = prepare(name, Shape::F32, self, r.error);
    float out{};
    if (fn && seh::call_f32(*fn, self, &out)) {
        r.value = out;
    } else if (fn) {
        report_crash(name, self, r.error);
    }
    return r;
}

Result<bool> call_void(std::string_view name, uintptr_t self) {
    Result<bool> r{};
    const auto fn = prepare(name, Shape::Void, self, r.error);
    if (fn && seh::call_void(*fn, self)) {
        r.value = true;
    } else if (fn) {
        report_crash(name, self, r.error);
    }
    return r;
}

Result<bool> call_void_i32(std::string_view name, uintptr_t self, int32_t arg) {
    Result<bool> r{};
    const auto fn = prepare(name, Shape::VoidI32, self, r.error);
    if (fn && seh::call_void_i32(*fn, self, arg)) {
        r.value = true;
    } else if (fn) {
        report_crash(name, self, r.error);
    }
    return r;
}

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
            const auto hp = call_i32("BehaviorAppBase.getHp", *behavior);
            const auto hp_max = call_i32("BehaviorAppBase.getHpMax", *behavior);
            if (hp.value && hp_max.value) {
                std::scoped_lock _{g_mutex};
                g_hp[handle] = HpSample{*hp.value, *hp_max.value};
            }
        }

        std::scoped_lock _{g_mutex};
        g_hp_pending.erase(handle);
    });
}
} // namespace nierfw::sdk::script
