#pragma once

#include <dxgi.h>

namespace nierfw::loader {
// Hooks IDXGISwapChain::Present / ResizeBuffers. Addresses come from the vtable of a dummy
// swapchain we create ourselves (slots 8 and 13 of the public COM interface), so nothing
// game-specific is involved. Callbacks run on the game's render thread.
struct D3D11Callbacks {
    void (*on_present)(IDXGISwapChain*){};
    void (*on_pre_resize)(IDXGISwapChain*){};
    void (*on_post_resize)(IDXGISwapChain*){};
};

bool install_d3d11_hook(const D3D11Callbacks& callbacks);
} // namespace nierfw::loader
