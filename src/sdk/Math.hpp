#pragma once

namespace nierfw::sdk {
struct Vector3f {
    float x{}, y{}, z{};
};

struct Vector4f {
    float x{}, y{}, z{}, w{};
};

static_assert(sizeof(Vector3f) == 12);
static_assert(sizeof(Vector4f) == 16);
} // namespace nierfw::sdk
