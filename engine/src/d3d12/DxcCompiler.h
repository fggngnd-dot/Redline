#pragma once
// Shader Model 6 through the DirectX Shader Compiler (DXC), loaded at run time
// from dxcompiler.dll + dxil.dll next to the game (cmake/Dxc.cmake fetches
// them). If either is missing the renderer stays on FXC / Shader Model 5.0.

#include <d3dcommon.h>
#include <wrl/client.h>

#include <string>

namespace redline::dxc {

// Loads DXC once; false (and `why` says why) if it isn't usable.
bool load(std::string& why);
// "DXC 1.9.2609" or similar, once loaded.
std::string version();
// Compiles `entry` for `target` (vs_6_0, ps_6_0...) into signed DXIL. Throws
// std::runtime_error with the compiler's messages if it fails.
Microsoft::WRL::ComPtr<ID3DBlob> compile(const std::string& source, const char* entry, const char* target,
                                         const D3D_SHADER_MACRO* defines);

} // namespace redline::dxc
