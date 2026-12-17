#pragma once
#include "redline/Renderer.h"
#include "redline/Window.h"

#include <memory>

namespace redline {

// A window plus the renderer that draws into it.
struct Graphics {
    std::unique_ptr<Window> window;
    std::unique_ptr<Renderer> renderer;
};

// Opens a window and starts a renderer for it.
//
// With GraphicsApi::Auto (or Direct3D12) on Windows, it tries Direct3D 12
// first. If that can't start (old graphics card or driver), it logs why and
// falls back to OpenGL, so the game still runs.
Graphics createGraphics(const WindowSettings& settings, GraphicsApi api = GraphicsApi::Auto);

} // namespace redline
