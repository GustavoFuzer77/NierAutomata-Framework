#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <map>

#include "core/Memory.hpp"

#include "MemoryPools.hpp"

namespace nierfw::sdk::memory_pools {
namespace {
constexpr size_t MAX_FUNCTION_SIZE = 0x4000;
constexpr uint64_t MAX_ROOT_SIZE = 0xFFFFC000; // imm32, and the game rounds a root up to 16 KB
constexpr uint32_t ROUND = 0x10000;            // pools are rounded up to 64 KB

int32_t rel32(const uint8_t* p) {
    int32_t v{};
    std::memcpy(&v, p, 4);
    return v;
}

uint32_t imm32(const uint8_t* p) {
    uint32_t v{};
    std::memcpy(&v, p, 4);
    return v;
}

// Printable zero-terminated name at `address` (empty if unreadable or not text).
std::string read_name(uintptr_t address) {
    char buf[64]{};
    if (!mem::safe_copy(buf, reinterpret_cast<const void*>(address), sizeof(buf) - 1)) {
        return {};
    }
    const std::string name{buf};
    const bool printable = !name.empty() && name.size() < sizeof(buf) - 1 &&
                           std::all_of(name.begin(), name.end(), [](char c) { return c >= 0x20 && c < 0x7F; });
    return printable ? name : std::string{};
}

struct Decoded {
    Pool pool;
    uintptr_t call_target{};
    size_t length{};
};

// One pool/root creation starting at code[i] (address = base + i). The instructions may come in any
// order (the first root loads r8d before edx); anything else in between rejects the sequence.
std::optional<Decoded> decode(const uint8_t* code, size_t size, size_t i, uintptr_t base) {
    std::optional<uintptr_t> r9, rcx, r8_lea, call;
    bool r8_imm = false;
    std::optional<uint32_t> edx;
    uintptr_t edx_site{};

    size_t p = i;
    for (int n = 0; n < 6 && p < size; ++n) {
        const auto left = size - p;
        const uint8_t* c = code + p;
        const auto at = base + p;
        if (left >= 7 && c[0] == 0x4C && c[1] == 0x8D && c[2] == 0x0D) { // lea r9, [rip+d]
            r9 = at + 7 + rel32(c + 3);
            p += 7;
        } else if (left >= 7 && c[0] == 0x4C && c[1] == 0x8D && c[2] == 0x05) { // lea r8, [rip+d]
            r8_lea = at + 7 + rel32(c + 3);
            p += 7;
        } else if (left >= 7 && c[0] == 0x48 && c[1] == 0x8D && c[2] == 0x0D) { // lea rcx, [rip+d]
            rcx = at + 7 + rel32(c + 3);
            p += 7;
        } else if (left >= 5 && c[0] == 0xBA) { // mov edx, imm32
            edx = imm32(c + 1);
            edx_site = at + 1;
            p += 5;
        } else if (left >= 6 && c[0] == 0x41 && c[1] == 0xB8) { // mov r8d, imm32
            r8_imm = true;
            p += 6;
        } else if (left >= 3 && c[0] == 0x45 && c[1] == 0x33 && c[2] == 0xC0) { // xor r8d, r8d
            r8_imm = true;
            p += 3;
        } else if (left >= 5 && c[0] == 0xE8) { // call rel32
            call = at + 5 + rel32(c + 1);
            p += 5;
            break;
        } else {
            return std::nullopt;
        }
    }

    if (!r9 || !rcx || !edx || !call || r8_imm == r8_lea.has_value()) {
        return std::nullopt;
    }
    auto name = read_name(*r9);
    if (name.empty()) {
        return std::nullopt;
    }
    Decoded d{};
    d.pool = Pool{std::move(name), *edx, edx_site, *rcx, r8_lea.value_or(0), r8_imm};
    d.call_target = *call;
    d.length = p - i;
    return d;
}
} // namespace

std::vector<Pool> parse(uintptr_t start, uintptr_t end, std::string* error) {
    const auto fail = [&](std::string why) {
        if (error != nullptr) {
            *error = std::move(why);
        }
        return std::vector<Pool>{};
    };
    if (start == 0 || end <= start || end - start > MAX_FUNCTION_SIZE) {
        return fail("bad function bounds");
    }

    std::vector<uint8_t> code(end - start);
    if (!mem::safe_copy(code.data(), reinterpret_cast<const void*>(start), code.size())) {
        return fail("function not readable");
    }

    std::vector<Pool> pools{};
    std::optional<uintptr_t> root_fn, pool_fn;
    for (size_t i = 0; i + 7 <= code.size();) {
        auto d = decode(code.data(), code.size(), i, start);
        if (!d) {
            ++i;
            continue;
        }
        auto& fn = d->pool.root ? root_fn : pool_fn;
        if (fn && *fn != d->call_target) {
            return fail(std::format("{} calls a different function than the other {}", d->pool.name, d->pool.root ? "roots" : "pools"));
        }
        fn = d->call_target;
        pools.push_back(std::move(d->pool));
        i += d->length;
    }

    const auto is_root = [&](uintptr_t obj) {
        return std::any_of(pools.begin(), pools.end(), [&](const Pool& p) { return p.root && p.object == obj; });
    };
    if (!root_fn || !pool_fn) {
        return fail("no roots or no pools found");
    }
    for (const auto& p : pools) {
        if (!p.root && !is_root(p.parent)) {
            return fail(std::format("pool {} belongs to an unknown root", p.name));
        }
    }
    return pools;
}

Plan plan(const std::vector<Pool>& pools, const std::vector<Request>& requests) {
    Plan out{};
    std::map<std::string, uint32_t> wanted{}; // pool name -> new size (later requests win)

    for (const auto& r : requests) {
        const auto it = std::find_if(pools.begin(), pools.end(), [&](const Pool& p) { return p.name == r.name; });
        if (it == pools.end()) {
            out.warnings.push_back(std::format("unknown pool \"{}\" ignored", r.name));
            continue;
        }
        if (it->root) {
            out.warnings.push_back(std::format("\"{}\" is a root: it grows by itself with its pools, ignored", r.name));
            continue;
        }
        const double bytes = std::ceil(r.megabytes * 1024.0 * 1024.0);
        if (!(bytes > 0.0) || bytes > static_cast<double>(MAX_ROOT_SIZE)) {
            out.warnings.push_back(std::format("\"{}\" = {} MB is out of range, ignored", r.name, r.megabytes));
            continue;
        }
        auto size = static_cast<uint64_t>(bytes);
        size = (size + ROUND - 1) / ROUND * ROUND;
        if (size < it->size) {
            out.warnings.push_back(std::format("\"{}\" = {} MB is smaller than the game's {:.2f} MB: only increases are applied, ignored",
                r.name, r.megabytes, it->size / 1048576.0));
            wanted.erase(r.name);
            continue;
        }
        wanted[r.name] = static_cast<uint32_t>(size);
    }

    for (const auto& root : pools) {
        if (!root.root) {
            continue;
        }
        uint64_t growth = 0;
        std::vector<Patch> children{};
        for (const auto& p : pools) {
            const auto it = wanted.find(p.name);
            if (p.root || p.parent != root.object || it == wanted.end() || it->second == p.size) {
                continue;
            }
            growth += it->second - p.size;
            children.push_back(Patch{p.size_site, p.name, p.size, it->second});
        }
        if (children.empty()) {
            continue;
        }
        const uint64_t new_root = root.size + growth;
        if (new_root > MAX_ROOT_SIZE) {
            out.warnings.push_back(std::format("{} would need {:.1f} MB, more than the 4 GB it can hold: its pools were left unchanged", root.name,
                new_root / 1048576.0));
            continue;
        }
        out.patches.insert(out.patches.end(), children.begin(), children.end());
        out.patches.push_back(Patch{root.size_site, root.name, root.size, static_cast<uint32_t>(new_root)});
    }
    return out;
}

std::vector<Request> limit_break_preset() {
    // Wolf's Limit Break 0.2 (Nexus 70) patched exe vs the original sizes (build 0x60D3A8D2 / 0x6AC89519):
    // PL FILE 62.25 -> 110.25, EM+BG FILE 68 -> 132, UI FILE 8 -> 15, UIFont FILE 5 -> 10,
    // PL VRAM 200 -> 680, EM+BG VRAM 888.5 -> 1144.5, UI VRAM 96 -> 240, UIFont VRAM 288 -> 336.
    return {
        {"PL FILE", 110.25},
        {"EM+BG FILE", 132.0},
        {"UI FILE", 15.0},
        {"UIFont FILE", 10.0},
        {"PL VRAM", 680.0},
        {"EM+BG VRAM", 1144.5},
        {"UI VRAM", 240.0},
        {"UIFont VRAM", 336.0},
    };
}
} // namespace nierfw::sdk::memory_pools
