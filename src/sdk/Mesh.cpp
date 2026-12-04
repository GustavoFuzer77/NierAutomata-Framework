#include <array>
#include <cstring>

#include "core/Memory.hpp"
#include "Offsets.hpp"

#include "Mesh.hpp"

namespace nierfw::sdk::mesh {
namespace {
namespace off = offsets::cModel;
namespace data_off = offsets::MeshData;
namespace state_off = offsets::MeshState;

constexpr int32_t MAX_MESHES = 256; // sanity bound: player models have < 32
constexpr size_t MAX_NAME = 64;

struct View {
    uintptr_t entries;
    uintptr_t states; // may be 0: names without visibility
    int32_t count;
    int32_t state_count;
};

std::optional<View> view(uintptr_t model) {
    const auto data = model != 0 ? mem::safe_read<uintptr_t>(model + off::mesh_data) : std::nullopt;
    if (!data || *data == 0) {
        return std::nullopt;
    }
    const auto entries = mem::safe_read<uintptr_t>(*data + data_off::entries);
    const auto count = mem::safe_read<int32_t>(*data + data_off::count);
    if (!entries || !count || *entries == 0 || *count <= 0 || *count > MAX_MESHES) {
        return std::nullopt;
    }
    const auto states = mem::safe_read<uintptr_t>(model + off::mesh_states).value_or(0);
    const auto state_count = mem::safe_read<int32_t>(model + off::mesh_count).value_or(0);
    return View{*entries, states, *count, states != 0 ? state_count : 0};
}

std::optional<std::string> name_at(const View& v, int32_t i) {
    const auto ptr = mem::safe_read<uintptr_t>(v.entries + static_cast<uintptr_t>(i) * data_off::entry_size + data_off::entry_name);
    const auto raw = ptr && *ptr != 0 ? mem::safe_read<std::array<char, MAX_NAME>>(*ptr) : std::nullopt;
    if (!raw) {
        return std::nullopt;
    }
    return std::string{raw->data(), strnlen(raw->data(), raw->size())};
}
} // namespace

std::vector<Mesh> list(uintptr_t model) {
    std::vector<Mesh> out{};
    const auto v = view(model);
    if (!v) {
        return out;
    }
    for (int32_t i = 0; i < v->count; ++i) {
        auto name = name_at(*v, i);
        if (!name) {
            break;
        }
        bool visible = false;
        if (i < v->state_count) {
            visible = mem::safe_read<int32_t>(v->states + static_cast<uintptr_t>(i) * state_off::size + state_off::visible).value_or(0) != 0;
        }
        out.push_back({std::move(*name), visible});
    }
    return out;
}

std::optional<uint32_t> find(uintptr_t model, std::string_view name) {
    const auto v = view(model);
    if (!v) {
        return std::nullopt;
    }
    for (int32_t i = 0; i < v->count; ++i) {
        if (name_at(*v, i) == name) {
            return static_cast<uint32_t>(i);
        }
    }
    return std::nullopt;
}

bool set_visible(uintptr_t model, uint32_t index, bool visible) {
    const auto states = model != 0 ? mem::safe_read<uintptr_t>(model + off::mesh_states) : std::nullopt;
    const auto count = model != 0 ? mem::safe_read<int32_t>(model + off::mesh_count) : std::nullopt;
    if (!states || !count || *states == 0 || *count <= 0 || *count > MAX_MESHES || index >= static_cast<uint32_t>(*count)) {
        return false;
    }
    return mem::safe_write<int32_t>(*states + static_cast<uintptr_t>(index) * state_off::size + state_off::visible, visible ? 1 : 0);
}
} // namespace nierfw::sdk::mesh
