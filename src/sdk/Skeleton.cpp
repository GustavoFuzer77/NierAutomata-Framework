#include "core/Memory.hpp"
#include "Offsets.hpp"

#include "Skeleton.hpp"

namespace nierfw::sdk::skeleton {
namespace {
namespace off = offsets::cModel;
namespace bone_off = offsets::Bone;

// Upper bound for sanity: A2 has 144 bones; a garbage count would make walk() read far.
constexpr uint32_t MAX_BONES = 0x1000;

struct View {
    uintptr_t map;
    uintptr_t bones;
    uint32_t count;

    std::optional<uint16_t> read(uint32_t i) const { return mem::safe_read<uint16_t>(map + i * sizeof(uint16_t)); }
    uintptr_t at(uint32_t index) const { return bones + static_cast<uintptr_t>(index) * bone_off::size; }
};

std::optional<View> view(uintptr_t model) {
    if (model == 0) {
        return std::nullopt;
    }
    const auto map = mem::safe_read<uintptr_t>(model + off::bone_map);
    const auto bones = mem::safe_read<uintptr_t>(model + off::bones);
    const auto count = mem::safe_read<int32_t>(model + off::bone_count);
    if (!map || !bones || !count || *map == 0 || *bones == 0 || *count <= 0 || static_cast<uint32_t>(*count) > MAX_BONES) {
        return std::nullopt;
    }
    return View{*map, *bones, static_cast<uint32_t>(*count)};
}

std::optional<uint32_t> index_of(const View& v, uint32_t id) {
    return lookup([&](uint32_t i) { return v.read(i); }, id, v.count);
}
} // namespace

std::optional<uint32_t> bone_count(uintptr_t model) {
    const auto v = view(model);
    return v ? std::optional<uint32_t>{v->count} : std::nullopt;
}

std::vector<uint32_t> bone_ids(uintptr_t model) {
    std::vector<uint32_t> out{};
    if (const auto v = view(model)) {
        for (const auto& e : walk([&](uint32_t i) { return v->read(i); }, v->count)) {
            out.push_back(e.id);
        }
    }
    return out;
}

std::optional<uintptr_t> bone_address(uintptr_t model, uint32_t id) {
    const auto v = view(model);
    const auto index = v ? index_of(*v, id) : std::nullopt;
    return index ? std::optional<uintptr_t>{v->at(*index)} : std::nullopt;
}

std::optional<Vector3f> bone_position(uintptr_t model, uint32_t id) {
    const auto addr = bone_address(model, id);
    const auto p = addr ? mem::safe_read<Vector4f>(*addr + bone_off::world_position) : std::nullopt;
    if (!p || !is_finite(*p)) {
        return std::nullopt;
    }
    return Vector3f{p->x, p->y, p->z};
}

std::optional<Bone> get_bone(uintptr_t model, uint32_t id) {
    const auto v = view(model);
    const auto index = v ? index_of(*v, id) : std::nullopt;
    if (!index) {
        return std::nullopt;
    }
    const auto addr = v->at(*index);

    Bone b{};
    b.id = id;
    b.index = *index;
    if (!mem::safe_copy(b.world.data(), reinterpret_cast<const void*>(addr + bone_off::world), sizeof(b.world))) {
        return std::nullopt;
    }
    const auto local = mem::safe_read<Vector4f>(addr + bone_off::local_position);
    const auto rot = mem::safe_read<Vector4f>(addr + bone_off::rotation);
    const auto scale = mem::safe_read<Vector4f>(addr + bone_off::scale);
    const auto parent = mem::safe_read<uintptr_t>(addr + bone_off::parent);
    if (!local || !rot || !scale || !parent || !is_finite(b.world[3])) {
        return std::nullopt;
    }
    b.local_position = *local;
    b.rotation = *rot;
    b.scale = *scale;

    // Parent pointer: another bone of this array, or the model root (model+0x10) for top-level bones.
    if (*parent >= v->bones && *parent < v->at(v->count) && (*parent - v->bones) % bone_off::size == 0) {
        const auto parent_index = static_cast<uint32_t>((*parent - v->bones) / bone_off::size);
        for (const auto& e : walk([&](uint32_t i) { return v->read(i); }, v->count)) {
            if (e.index == parent_index) {
                b.parent_id = e.id;
                break;
            }
        }
    }
    return b;
}
} // namespace nierfw::sdk::skeleton
