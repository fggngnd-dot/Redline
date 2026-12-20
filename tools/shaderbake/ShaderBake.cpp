// RedlineShaderBake: run by the build after RedlineSandbox links. Compiles
// every Direct3D 12 shader into bin/cache/d3d12-shaders, so the game's first
// launch after a build reads them instead of compiling (only shaders whose
// source changed are compiled again). Never fails the build: if DXC is
// missing the game simply compiles at first launch, as before.
#include <redline/ShaderBake.h>

#include <cstdio>
#include <string>

int main()
{
    std::string report;
    const bool ok = redline::bakeShaders(report);
    std::printf("Redline shader bake: %s\n", report.c_str());
    return ok ? 0 : 0;
}
