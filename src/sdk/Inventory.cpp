#include <spdlog/spdlog.h>

#include "core/Addresses.hpp"
#include "core/GameThread.hpp"
#include "core/Memory.hpp"
#include "ScriptCatalog.hpp"
#include "SehCall.hpp"

#include "Inventory.hpp"

namespace nierfw::sdk::inventory {
namespace {
struct RawSlot {
    int32_t id;
    uint32_t flags; // 0x70000 on every slot seen live; meaning unknown
    int32_t count;
};
static_assert(sizeof(RawSlot) == 12);

std::optional<uintptr_t> slot_address(int index) {
    const auto a = addresses::inventory_slot;
    if (a == nullptr || !a->ok()) {
        return std::nullopt;
    }
    const uint64_t args[4]{};
    uint64_t out{};
    if (!seh::call_generic(*a->get(), static_cast<uintptr_t>(index), args, 0, false, &out) || out == 0) {
        return std::nullopt;
    }
    return static_cast<uintptr_t>(out);
}
} // namespace

std::vector<Slot> list() {
    std::vector<Slot> out{};
    for (int i = 0; i < SLOT_COUNT; ++i) {
        const auto p = slot_address(i);
        const auto s = p ? mem::safe_read<RawSlot>(*p) : std::nullopt;
        if (!p) {
            break; // anchor failed: nothing to list
        }
        if (s && s->id != -1 && s->count > 0) {
            out.push_back(Slot{i, s->id, s->count});
        }
    }
    return out;
}

std::optional<int32_t> count(int32_t item_id) {
    if (!slot_address(0)) {
        return std::nullopt;
    }
    int32_t total = 0;
    for (const auto& s : list()) {
        if (s.id == item_id) {
            total += s.count;
        }
    }
    return total;
}

namespace {
namespace save_off {
constexpr uint32_t weapons = 0x1804;
constexpr int weapon_count = 80;
constexpr uint32_t weapon_size = 0x14;
constexpr uint32_t programs = 0x1E48;
constexpr int program_count = 32;
constexpr uint32_t program_size = 8;
constexpr uint32_t chips = 0x1F54;
constexpr int chip_count = 300;
constexpr uint32_t chip_size = 0x30;
} // namespace save_off

std::optional<uintptr_t> save_block() {
    const auto a = addresses::save_data;
    if (a == nullptr || !a->ok()) {
        return std::nullopt;
    }
    const auto p = mem::safe_read<uintptr_t>(*a->get());
    return p && *p != 0 ? p : std::nullopt;
}

struct RawWeapon {
    int32_t id;
    int32_t level;
    int32_t unknown[3];
};
static_assert(sizeof(RawWeapon) == save_off::weapon_size);

struct RawChip {
    int32_t id;
    int32_t type;
    int32_t level;
    int32_t size;
    int32_t presets[6];
    int32_t zero;
    int32_t serial;
};
static_assert(sizeof(RawChip) == save_off::chip_size);
} // namespace

std::vector<Weapon> weapons() {
    std::vector<Weapon> out{};
    const auto base = save_block();
    for (int i = 0; base && i < save_off::weapon_count; ++i) {
        const auto w = mem::safe_read<RawWeapon>(*base + save_off::weapons + i * save_off::weapon_size);
        if (!w) {
            break;
        }
        if (w->id != -1) {
            out.push_back({w->id, w->level});
        }
    }
    return out;
}

std::vector<int32_t> pod_programs() {
    std::vector<int32_t> out{};
    const auto base = save_block();
    for (int i = 0; base && i < save_off::program_count; ++i) {
        const auto id = mem::safe_read<int32_t>(*base + save_off::programs + i * save_off::program_size);
        if (!id) {
            break;
        }
        if (*id != -1) {
            out.push_back(*id);
        }
    }
    return out;
}

std::vector<Chip> chips() {
    std::vector<Chip> out{};
    const auto base = save_block();
    for (int i = 0; base && i < save_off::chip_count; ++i) {
        const auto c = mem::safe_read<RawChip>(*base + save_off::chips + i * save_off::chip_size);
        if (!c) {
            break;
        }
        if (c->id == -1) {
            continue;
        }
        bool equipped = false;
        for (const auto p : c->presets) {
            equipped = equipped || p != -1;
        }
        out.push_back({i, c->id, c->type, c->level, c->size, equipped});
    }
    return out;
}

bool add(int32_t item_id, int32_t amount) {
    if (!core::game_thread::is_game_thread() || item_id < 0 || amount == 0) {
        return false;
    }
    // MiscState.addItem is a script-system function (hap::MiscState), but its body ignores `this`: it is
    // "lea rcx, [inventory owner]; jmp <add item>(rcx, id, count)" (build 0x6AC89519, +0x3827C0). Checked at runtime
    // before calling, so a game update that changes it disables this instead of passing a bad `this`.
    const auto cat = script::catalog();
    const auto* fn = cat ? script::find_function(*cat, "MiscState.addItem") : nullptr;
    if (fn == nullptr || fn->sig.args.size() != 2) {
        return false;
    }
    const auto op = mem::safe_read<uint32_t>(fn->address);
    const auto jmp = mem::safe_read<uint8_t>(fn->address + 7);
    if (!op || !jmp || (*op & 0xFFFFFF) != 0x0D8D48 || *jmp != 0xE9) {
        spdlog::warn("[Inventory] MiscState.addItem no longer looks like 'lea rcx, [..]; jmp': add disabled");
        return false;
    }
    const uint64_t args[4]{static_cast<uint32_t>(item_id), static_cast<uint32_t>(amount), 0, 0};
    uint64_t out{};
    return seh::call_generic(fn->address, 0, args, 0, false, &out);
}
} // namespace nierfw::sdk::inventory
