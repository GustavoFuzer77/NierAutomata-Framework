#pragma once

#include <cmath>

namespace nierfw::sdk {
struct Vector3f {
    float x{}, y{}, z{};
};

struct Vector4f {
    float x{}, y{}, z{}, w{};
};

// No NaN / infinity in x, y, z (game memory read mid-update, or a bad script value).
inline bool is_finite(const Vector3f& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
inline bool is_finite(const Vector4f& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

static_assert(sizeof(Vector3f) == 12);
static_assert(sizeof(Vector4f) == 16);
} // namespace nierfw::sdk
