// Headless checks of the graphics presets and the minimum card (game/src/ui/Settings):
//
//   * a first launch picks Low for a GTX 1060 6 GB (the minimum), Medium for 6 GB RTX cards and
//     8 GB cards without DLSS, Ultra for an RTX 5060 (the card the game was tuned on), High when
//     the memory isn't known (OpenGL);
//   * Low turns off what a 1060 can't afford (volumetric light, lens effects, ray tracing, Frame
//     Generation), keeps 1024 textures and a 512 MB vehicle budget, and draws at 77%;
//   * Ultra keeps the look the game had before the presets learned those options.
//
// Run RedlinePresetChecks; it returns non-zero if any check failed.

#include "ui/Settings.h"

#include <cstdio>

namespace {
int failures = 0;
void check(bool ok, const char* what)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        ++failures;
}
} // namespace

int main()
{
    using namespace sandbox::ui;
    GpuInfo gtx1060{"NVIDIA GeForce GTX 1060", 6144, false, false, false, false};
    GpuInfo rtx2060{"NVIDIA GeForce RTX 2060", 6144, true, false, true, false};
    GpuInfo gtx1080{"NVIDIA GeForce GTX 1080", 8192, false, false, false, false};
    GpuInfo rtx5060{"NVIDIA GeForce RTX 5060 Ti", 8151, true, true, true, false};
    GpuInfo unknown{};
    check(presetForGpu(gtx1060) == 0, "a GTX 1060 6 GB starts on Low");
    check(presetForGpu(rtx2060) == 1, "a 6 GB RTX card starts on Medium");
    check(presetForGpu(gtx1080) == 1, "an 8 GB card without DLSS starts on Medium");
    check(presetForGpu(rtx5060) == 3, "an RTX 5060 Ti starts on Ultra");
    check(presetForGpu(unknown) == 2, "a card of unknown memory (OpenGL) starts on High");

    GameSettings low;
    low.applyPreset(0);
    check(low.preset == 0 && !low.volumetricLight && !low.lensEffects && !low.rayTracing && low.frameGeneration == 0,
          "Low turns off volumetric light, lens effects, ray tracing and Frame Generation");
    check(low.textureQuality == 1 && textureSizeFor(low.textureQuality) == 1024, "Low keeps 1024 px textures");
    check(low.vehicleMemoryMB == 512, "Low gives vehicles 512 MB");
    check(low.renderScale == 1 && renderScaleFor(low.renderScale) < 0.8f, "Low draws at 77% and upscales");

    GameSettings defaults, ultra;
    ultra.applyPreset(3);
    check(ultra.textureQuality == 2 && ultra.shadows == 4 && ultra.worldDetail == 3 && ultra.volumetricLight == defaults.volumetricLight &&
              ultra.lensEffects == defaults.lensEffects && ultra.localExposure == defaults.localExposure &&
              ultra.renderScale == defaults.renderScale && ultra.vehicleMemoryMB == defaults.vehicleMemoryMB && ultra.dlss == defaults.dlss,
          "Ultra keeps the look it had (the new options at their defaults)");

    std::printf("%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
