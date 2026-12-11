#include <cstring>

#include <Windows.h>

#include <spdlog/spdlog.h>

#include "Addresses.hpp"
#include "Config.hpp"
#include "Memory.hpp"

#include "MemoryPools.hpp"

namespace nierfw::core::memory_pools {
namespace mp = sdk::memory_pools;

namespace {
Status g_status{};

// [start, end) of the setup function from the exe's unwind table (.pdata).
bool function_bounds(uintptr_t start, uintptr_t& end) {
    DWORD64 image_base{};
    const auto fn = RtlLookupFunctionEntry(start, &image_base, nullptr);
    if (fn == nullptr || image_base + fn->BeginAddress != start) {
        return false;
    }
    end = image_base + fn->EndAddress;
    return true;
}

std::vector<mp::Pool> parse_setup(std::string* error) {
    const auto anchor = addresses::memory_pool_setup;
    if (anchor == nullptr || !anchor->ok()) {
        if (error != nullptr) {
            *error = "MemoryPoolSetup anchor not found";
        }
        return {};
    }
    const auto start = *anchor->get();
    uintptr_t end{};
    if (!function_bounds(start, end)) {
        if (error != nullptr) {
            *error = "MemoryPoolSetup has no unwind entry";
        }
        return {};
    }
    return mp::parse(start, end, error);
}

bool write_imm32(uintptr_t site, uint32_t expected, uint32_t value) {
    if (mem::safe_read<uint32_t>(site) != expected) {
        return false;
    }
    DWORD old{};
    if (!VirtualProtect(reinterpret_cast<void*>(site), sizeof(value), PAGE_EXECUTE_READWRITE, &old)) {
        return false;
    }
    std::memcpy(reinterpret_cast<void*>(site), &value, sizeof(value));
    VirtualProtect(reinterpret_cast<void*>(site), sizeof(value), old, &old);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(site), sizeof(value));
    return true;
}
} // namespace

void apply_at_startup() {
    const auto& cfg = config::get();
    std::vector<mp::Request> requests{};
    if (cfg.memory_limit_break) {
        requests = mp::limit_break_preset();
    }
    for (const auto& [name, mb] : cfg.memory_pools) {
        requests.push_back(mp::Request{name, mb});
    }
    if (requests.empty()) {
        return;
    }
    g_status.requested = true;

    if (addresses::memory_pool_setup != nullptr) {
        addresses::memory_pool_setup->resolve(GetModuleHandleW(nullptr));
    }
    std::string error{};
    const auto pools = parse_setup(&error);
    if (pools.empty()) {
        g_status.failure = error;
        return;
    }

    auto plan = mp::plan(pools, requests);
    g_status.warnings = std::move(plan.warnings);
    for (const auto& p : plan.patches) {
        // Pools come before their root: a root is only rewritten together with its pools.
        if (!write_imm32(p.size_site, p.old_size, p.new_size)) {
            // Undo the others: a pool bigger than its root would break the game's allocator.
            for (auto it = g_status.patches.rbegin(); it != g_status.patches.rend(); ++it) {
                write_imm32(it->size_site, it->new_size, it->old_size);
            }
            g_status.patches.clear();
            g_status.failure = "could not write the size of " + p.name;
            return;
        }
        g_status.patches.push_back(p);
    }
    g_status.applied = !g_status.patches.empty();
}

void log_startup_report() {
    const auto& s = g_status;
    if (!s.requested) {
        return;
    }
    for (const auto& w : s.warnings) {
        spdlog::warn("[Memory] {}", w);
    }
    for (const auto& p : s.patches) {
        spdlog::info("[Memory] {:<22} {:8.2f} MB -> {:8.2f} MB", p.name, p.old_size / 1048576.0, p.new_size / 1048576.0);
    }
    if (!s.failure.empty()) {
        spdlog::error("[Memory] pool sizes not changed: {} (the game keeps its own sizes)", s.failure);
    } else if (!s.applied) {
        spdlog::info("[Memory] nothing to change: the requested sizes are the game's");
    }
}

const Status& status() {
    return g_status;
}

std::vector<mp::Pool> pools() {
    return parse_setup(nullptr);
}
} // namespace nierfw::core::memory_pools
