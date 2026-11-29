#pragma once

#include <cstdint>
#include <optional>

namespace nierfw::ui {
// Entities tab: every EntityList entry with its RTTI class, filters by category and a details pane.
void draw_entity_explorer();

// Handle of the entity selected in the explorer (if any).
std::optional<uint32_t> selected_entity_handle();
} // namespace nierfw::ui
