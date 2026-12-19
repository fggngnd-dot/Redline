#pragma once
// Compiles every Direct3D 12 shader into the shader cache (cache/d3d12-shaders
// next to the game) without a graphics card. The build runs it after linking
// (tools/shaderbake), so the first launch after a build skips the shader
// compiler entirely. Windows builds with DXC only; false + `report` says why
// otherwise.

#include <string>

namespace redline {

bool bakeShaders(std::string& report);

} // namespace redline
