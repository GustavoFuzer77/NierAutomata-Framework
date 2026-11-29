#include <array>
#include <mutex>
#include <unordered_map>

#include "core/Memory.hpp"

#include "Rtti.hpp"

namespace nierfw::sdk::rtti {
namespace {
// x64 MSVC RTTI structures (all pointers are image-relative RVAs).
struct CompleteObjectLocator {
    uint32_t signature; // 1 on x64
    uint32_t offset;
    uint32_t cd_offset;
    int32_t type_descriptor;
    int32_t class_descriptor;
    int32_t self;
};

struct ClassHierarchyDescriptor {
    uint32_t signature;
    uint32_t attributes;
    uint32_t num_base_classes;
    int32_t base_class_array;
};

constexpr size_t TYPE_DESCRIPTOR_NAME_OFFSET = 0x10; // after pVFTable + spare
constexpr size_t MAX_NAME = 512;
constexpr uint32_t MAX_BASES = 64;

std::mutex g_cache_mutex{};
std::unordered_map<uintptr_t, std::shared_ptr<const ClassInfo>> g_cache{};

std::optional<std::string> read_decorated_name(uintptr_t type_descriptor) {
    std::string out{};
    for (size_t i = 0; i < MAX_NAME; ++i) {
        const auto c = mem::safe_read<char>(type_descriptor + TYPE_DESCRIPTOR_NAME_OFFSET + i);
        if (!c) {
            return std::nullopt;
        }
        if (*c == '\0') {
            return out.starts_with(".?A") ? std::optional{out} : std::nullopt;
        }
        out.push_back(*c);
    }
    return std::nullopt;
}

std::shared_ptr<const ClassInfo> build(uintptr_t vtable) {
    const auto col_ptr = mem::safe_read<uintptr_t>(vtable - sizeof(void*));
    if (!col_ptr) {
        return nullptr;
    }

    const auto col = mem::safe_read<CompleteObjectLocator>(*col_ptr);
    if (!col || col->signature != 1) {
        return nullptr;
    }

    const auto image_base = *col_ptr - static_cast<uintptr_t>(col->self);
    const auto decorated = read_decorated_name(image_base + col->type_descriptor);
    if (!decorated) {
        return nullptr;
    }

    auto info = std::make_shared<ClassInfo>();
    info->decorated = *decorated;
    info->name = undecorate(*decorated);

    if (const auto chd = mem::safe_read<ClassHierarchyDescriptor>(image_base + col->class_descriptor);
        chd && chd->num_base_classes <= MAX_BASES) {
        for (uint32_t i = 0; i < chd->num_base_classes; ++i) {
            const auto bcd_rva = mem::safe_read<int32_t>(image_base + chd->base_class_array + i * sizeof(int32_t));
            if (!bcd_rva) {
                break;
            }
            // BaseClassDescriptor starts with the TypeDescriptor RVA.
            const auto td_rva = mem::safe_read<int32_t>(image_base + *bcd_rva);
            if (!td_rva) {
                break;
            }
            if (const auto base_name = read_decorated_name(image_base + *td_rva); base_name) {
                info->bases.push_back(undecorate(*base_name));
            }
        }
    }

    if (info->bases.empty()) {
        info->bases.push_back(info->name);
    }

    return info;
}
} // namespace

std::string undecorate(std::string_view d) {
    // .?AV (class) / .?AU (struct) + Name@Scope1@Scope2@@
    if (d.size() < 6 || !(d.starts_with(".?AV") || d.starts_with(".?AU")) || !d.ends_with("@@") || d.find("?$") != std::string_view::npos) {
        return std::string{d};
    }

    auto body = d.substr(4, d.size() - 6);
    std::vector<std::string_view> parts{};
    while (!body.empty()) {
        const auto at = body.find('@');
        parts.push_back(body.substr(0, at));
        if (at == std::string_view::npos) {
            break;
        }
        body.remove_prefix(at + 1);
    }

    std::string out{};
    for (auto it = parts.rbegin(); it != parts.rend(); ++it) {
        if (!out.empty()) {
            out += "::";
        }
        out += *it;
    }
    return out;
}

std::shared_ptr<const ClassInfo> from_vtable(uintptr_t vtable) {
    if (vtable == 0) {
        return nullptr;
    }

    {
        std::scoped_lock _{g_cache_mutex};
        if (const auto it = g_cache.find(vtable); it != g_cache.end()) {
            return it->second;
        }
    }

    auto info = build(vtable);

    std::scoped_lock _{g_cache_mutex};
    // Negative results are cached too, but bounded: garbage "vtables" from stale objects must not
    // grow the cache forever.
    if (info != nullptr || g_cache.size() < 4096) {
        g_cache.emplace(vtable, info);
    }
    return info;
}

std::shared_ptr<const ClassInfo> from_object(uintptr_t object) {
    const auto vtable = mem::safe_read<uintptr_t>(object);
    return vtable ? from_vtable(*vtable) : nullptr;
}

bool derives_from(const ClassInfo& info, std::string_view class_name) {
    for (const auto& b : info.bases) {
        if (b == class_name) {
            return true;
        }
    }
    return false;
}
} // namespace nierfw::sdk::rtti
