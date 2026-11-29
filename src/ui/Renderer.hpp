#pragma once

#include <dxgi.h>

namespace nierfw::ui {
// ImGui lifecycle on top of the game's DX11 swapchain. All functions run on the render thread
// (called from the Present / ResizeBuffers hooks).
void on_present(IDXGISwapChain* swapchain);
void on_pre_resize(IDXGISwapChain* swapchain);
void on_post_resize(IDXGISwapChain* swapchain);

// Called once per frame of the game's swapchain (render thread), before the ImGui frame starts.
void set_on_frame(void (*fn)());

// Menu visibility (toggled with Insert).
bool is_menu_open();

// Installs user32 hooks (SetCursorPos / ClipCursor) that keep the cursor free while the menu is open.
void install_cursor_hooks();
} // namespace nierfw::ui
