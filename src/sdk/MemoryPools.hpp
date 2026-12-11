#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// The game's fixed-size memory pools (heaps), created once at startup by one function
// (MemoryPoolSetup anchor, +0x86B970 on build 0x6AC89519). NierFramework reversing (2026-12-11):
//
//   root:  lea r9, "TEXTURE ROOT" / mov edx, size / mov r8d, type (or xor r8d, r8d) / lea rcx, root / call CreateRoot
//   pool:  lea r9, "PL VRAM"      / mov edx, size / lea r8, root                    / lea rcx, pool / call CreatePool
//
// Each root's size is exactly the sum of its pools' sizes (5 roots: WORK, BUFFER, GPURW_BUFFER, FILE,
// TEXTURE). Large texture/model mods overflow pools like "PL VRAM" (200 MB) and the game shows a
// garbled loading error; Wolf's Limit Break (Nexus 70) patched the exe's sizes. Here the `mov edx, imm32`
// immediates are rewritten in memory before the function runs (from DllMain), and every root grows by
// the total growth of its pools. A root's size is an imm32: at most 4 GB.
namespace nierfw::sdk::memory_pools {
struct Pool {
    std::string name;       // "PL VRAM"
    uint32_t size{};        // bytes, as currently written in the code
    uintptr_t size_site{};  // address of the imm32 of `mov edx, size`
    uintptr_t object{};     // the pool's global object (rcx)
    uintptr_t parent{};     // root object the pool belongs to (0 for a root)
    bool root{};
};

// Parses the setup function in [start, end). Recognises only the two shapes above; pools created any
// other way (SCENE, EFFECT, ...) are not listed. Every root must call the same function, and so must
// every pool; every pool's parent must be a listed root. Empty on any inconsistency.
std::vector<Pool> parse(uintptr_t start, uintptr_t end, std::string* error = nullptr);

struct Request {
    std::string name;
    double megabytes{};
};

struct Patch {
    uintptr_t size_site{};
    std::string name;
    uint32_t old_size{};
    uint32_t new_size{};
};

struct Plan {
    std::vector<Patch> patches;        // pools first, then their roots
    std::vector<std::string> warnings; // ignored requests, refused roots
};

// Requests -> immediates to rewrite. Only increases are applied (a smaller value is ignored with a
// warning), sizes are rounded up to 64 KB, roots are not requested directly: they grow by the sum of
// their pools' growth. A root that would pass 4 GB refuses every change of its pools.
Plan plan(const std::vector<Pool>& pools, const std::vector<Request>& requests);

// Requests equivalent to Wolf's Limit Break 0.2 (Nexus 70), values read from its patched exe.
std::vector<Request> limit_break_preset();
} // namespace nierfw::sdk::memory_pools
