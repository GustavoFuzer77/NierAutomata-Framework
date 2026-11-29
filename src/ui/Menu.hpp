#pragma once

namespace nierfw::ui {
// Draws all framework UI for this frame (inside an ImGui frame, render thread).
// menu_open: whether the main NierFramework window is visible.
void draw(bool menu_open);
} // namespace nierfw::ui
