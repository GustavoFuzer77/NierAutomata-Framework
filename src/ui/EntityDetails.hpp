#pragma once

#include <cstdint>

namespace nierfw::ui {
// Details of one entity (looked up again by handle every frame). Returns false if it no longer exists.
bool draw_entity_details(uint32_t handle);
} // namespace nierfw::ui
