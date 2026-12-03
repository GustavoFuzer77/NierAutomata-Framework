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
