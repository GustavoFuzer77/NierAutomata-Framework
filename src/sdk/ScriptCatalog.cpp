#include <algorithm>
#include <bit>
#include <cctype>
#include <cmath>
#include <format>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include <Windows.h>
#include <spdlog/spdlog.h>

#include "core/GameThread.hpp"
#include "core/Memory.hpp"
#include "core/ScriptFunctionTable.hpp"
#include "Rtti.hpp"
#include "SehCall.hpp"

#include "ScriptCatalog.hpp"

namespace nierfw::sdk::script {
namespace {
using core::script_table::NodeLayout;

std::mutex g_mutex{};
std::shared_ptr<const Catalog> g_catalog{};

bool is_ident_start(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) != 0 || c == '_';
}
bool is_ident(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

// "Class.function" strings in the exe's read-only, non-executable sections whose CRC32 is wanted.
std::unordered_map<uint32_t, std::string> find_names(const std::unordered_set<uint32_t>& wanted) {
    std::unordered_map<uint32_t, std::string> out{};
    const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const auto* sec = IMAGE_FIRST_SECTION(nt);

    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        const auto ch = sec->Characteristics;
        if ((ch & IMAGE_SCN_MEM_READ) == 0 || (ch & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_WRITE)) != 0) {
            continue;
        }
        const auto* p = reinterpret_cast<const char*>(base + sec->VirtualAddress);
        const size_t n = std::min<size_t>(sec->Misc.VirtualSize, sec->SizeOfRawData);

        for (size_t s = 0; s < n; ++s) {
            if (!is_ident_start(p[s]) || (s > 0 && p[s - 1] > 0x20 && p[s - 1] < 0x7F)) {
                continue;
            }
            size_t e = s;
            bool dot = false;
            while (e < n && e - s < 128 && (is_ident(p[e]) || (p[e] == '.' && !dot && e > s))) {
                dot = dot || p[e] == '.';
                ++e;
            }
            if (!dot || e >= n || p[e] != '\0' || p[e - 1] == '.') {
                continue;
            }
            const std::string_view str{p + s, e - s};
            const auto crc = core::script_table::crc32(str);
            if (wanted.contains(crc)) {
                out.emplace(crc, str);
            }
            s = e;
        }
    }
    return out;
}

std::shared_ptr<const Catalog> build() {
    struct Raw {
        uintptr_t node;
        uint32_t crc;
        uintptr_t fn;
        int32_t adjust;
        std::string rtti;
    };
    std::vector<Raw> raw{};
    core::script_table::for_each_node([&](uintptr_t node) {
        Raw r{node};
        r.crc = mem::safe_read<uint32_t>(node + NodeLayout::crc).value_or(0);
        r.fn = mem::safe_read<uintptr_t>(node + NodeLayout::function).value_or(0);
        r.adjust = mem::safe_read<int32_t>(node + NodeLayout::this_adjust).value_or(0);
        const auto vt = mem::safe_read<uintptr_t>(node + NodeLayout::vtable);
        if (const auto info = vt ? rtti::from_vtable(*vt) : nullptr) {
            r.rtti = info->decorated;
        }
        raw.push_back(std::move(r));
        return false;
    });
    if (raw.empty()) {
        return nullptr;
    }

    std::unordered_set<uint32_t> wanted{};
    for (const auto& r : raw) {
        wanted.insert(r.crc);
    }
    const auto names = find_names(wanted);

    auto cat = std::make_shared<Catalog>();
    size_t unnamed = 0, unparsed = 0, adjusted = 0;
    for (const auto& r : raw) {
        Function f{};
        f.crc = r.crc;
        f.address = r.fn;
        if (const auto it = names.find(r.crc); it != names.end()) {
            f.name = it->second;
        } else {
            f.name = std::format("#{:08X}", r.crc);
            ++unnamed;
        }
        if (auto sig = parse_puid_class_call(r.rtti)) {
            f.sig = std::move(*sig);
            f.parsed = true;
            f.on_entity = f.sig.owner.find("::") == std::string::npos;
        } else {
            ++unparsed;
        }
        // A non-zero this-adjustor would need `this` shifted: never call those (none on this build).
        if (r.adjust != 0) {
            f.parsed = false;
            ++adjusted;
        }
        cat->push_back(std::move(f));
    }
    std::ranges::sort(*cat, {}, &Function::name);

    const auto callable = std::ranges::count_if(*cat, [](const Function& f) { return f.callable(); });
    spdlog::info("[Script] catalog: {} functions, {} callable, {} unnamed, {} unknown signatures, {} with this-adjustor", cat->size(),
        callable, unnamed, unparsed, adjusted);
    return cat;
}

// Lua numbers / booleans -> the 64-bit register value for `type`.
std::optional<uint64_t> to_register(const Value& v, Type type, std::string& error, size_t index) {
    const auto bad = [&](std::string_view want) {
        error = std::format("argument {} must be {}", index + 1, want);
        return std::nullopt;
    };
    switch (type) {
    case Type::Bool:
        if (const auto* b = std::get_if<bool>(&v)) {
            return *b ? 1u : 0u;
        }
        return bad("a boolean");
    case Type::Float:
        if (const auto* i = std::get_if<int64_t>(&v)) {
            return std::bit_cast<uint32_t>(static_cast<float>(*i));
        }
        if (const auto* d = std::get_if<double>(&v); d && std::isfinite(*d)) {
            return std::bit_cast<uint32_t>(static_cast<float>(*d));
        }
        return bad("a finite number");
    case Type::Int32:
    case Type::UInt32:
    case Type::Enum:
    case Type::Int64:
    case Type::UInt64:
        if (const auto* i = std::get_if<int64_t>(&v)) {
            return static_cast<uint64_t>(*i);
        }
        return bad("an integer");
    default: return bad("a supported type");
    }
}

Value from_register(uint64_t r, Type type) {
    switch (type) {
    case Type::Bool: return (r & 0xFF) != 0;
    case Type::Int32:
    case Type::Enum: return static_cast<int64_t>(static_cast<int32_t>(r));
    case Type::UInt32: return static_cast<int64_t>(static_cast<uint32_t>(r));
    case Type::Int64:
    case Type::UInt64: return static_cast<int64_t>(r);
    case Type::Float: return static_cast<double>(std::bit_cast<float>(static_cast<uint32_t>(r)));
    default: return std::monostate{};
    }
}
} // namespace

std::string Function::display() const {
    if (!parsed) {
        return name + " (unknown signature)";
    }
    return sig.format(name);
}

std::shared_ptr<const Catalog> catalog() {
    std::scoped_lock _{g_mutex};
    if (!g_catalog) {
        g_catalog = build(); // stays null (retried next time) until the game filled the table
    }
    return g_catalog;
}

const Function* find_function(const Catalog& c, std::string_view name) {
    const auto it = std::ranges::lower_bound(c, name, {}, &Function::name);
    return it != c.end() && it->name == name ? &*it : nullptr;
}

CallResult call(const Function& fn, uintptr_t self, std::span<const Value> args) {
    CallResult r{};
    if (!fn.callable()) {
        r.error = std::format("{}: not callable (signature: {})", fn.name, fn.display());
        return r;
    }
    if (!fn.on_entity) {
        r.error = std::format("{}: belongs to the game's script system ({}), not to an entity", fn.name, fn.sig.owner);
        return r;
    }
    if (!core::game_thread::is_game_thread()) {
        r.error = std::format("{}: must be called on the game thread (on_update)", fn.name);
        return r;
    }
    if (args.size() != fn.sig.args.size()) {
        r.error = std::format("{}: expects {} argument(s): {}", fn.name, fn.sig.args.size(), fn.display());
        return r;
    }
    const auto info = rtti::from_object(self);
    if (info == nullptr || !rtti::derives_from(*info, fn.sig.owner)) {
        r.error = std::format("{}: object is not a {}", fn.name, fn.sig.owner);
        return r;
    }

    uint64_t regs[MAX_ARGS]{};
    alignas(16) Vec4 vectors[MAX_ARGS]{}; // storage for const Hw::cVec4& arguments, alive during the call
    unsigned float_mask = 0;
    for (size_t i = 0; i < args.size(); ++i) {
        if (fn.sig.args[i].type == Type::Vec4Ref) {
            const auto* v = std::get_if<Vec4>(&args[i]);
            if (v == nullptr || !std::isfinite(v->x) || !std::isfinite(v->y) || !std::isfinite(v->z) || !std::isfinite(v->w)) {
                r.error = std::format("{}: argument {} must be a vector {{x, y, z[, w]}} of finite numbers ({})", fn.name, i + 1,
                    fn.display());
                return r;
            }
            vectors[i] = *v;
            regs[i] = reinterpret_cast<uint64_t>(&vectors[i]);
            continue;
        }
        std::string err{};
        const auto v = to_register(args[i], fn.sig.args[i].type, err, i);
        if (!v) {
            r.error = std::format("{}: {} ({})", fn.name, err, fn.display());
            return r;
        }
        regs[i] = *v;
        if (fn.sig.args[i].type == Type::Float) {
            float_mask |= 1u << i;
        }
    }

    uint64_t out{};
    if (!seh::call_generic(fn.address, self, regs, float_mask, fn.sig.ret.type == Type::Float, &out)) {
        r.error = std::format("{}: native function raised an exception (this={:X})", fn.name, self);
        spdlog::error("[Script] {}", r.error);
        return r;
    }
    r.value = from_register(out, fn.sig.ret.type);
    return r;
}

CallResult call_by_name(std::string_view name, uintptr_t self, std::span<const Value> args) {
    const auto cat = catalog();
    if (!cat) {
        return CallResult{std::nullopt, "script-function table not available yet"};
    }
    const auto* fn = find_function(*cat, name);
    if (fn == nullptr) {
        return CallResult{std::nullopt, std::format("unknown script function '{}'", name)};
    }
    return call(*fn, self, args);
}

std::optional<int64_t> call_int(std::string_view name, uintptr_t self, std::span<const Value> args) {
    const auto r = call_by_name(name, self, args);
    if (!r.value) {
        return std::nullopt;
    }
    if (const auto* i = std::get_if<int64_t>(&*r.value)) {
        return *i;
    }
    if (const auto* b = std::get_if<bool>(&*r.value)) {
        return *b ? 1 : 0;
    }
    return std::nullopt;
}
} // namespace nierfw::sdk::script
