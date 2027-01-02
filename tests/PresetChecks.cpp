// Headless checks of the graphics presets and the minimum card (game/src/ui/Settings):
//
//   * a first launch picks Minimum for a GTX 1050 2 GB (the minimum card), Low for a GTX 1060 6 GB, Medium for 6 GB RTX cards and
//     8 GB cards without DLSS, Ultra for an RTX 5060 (the card the game was tuned on), High when
//     the memory isn't known (OpenGL);
//   * Low turns off what a 1060 can't afford (volumetric light, lens effects, ray tracing, Frame
//     Generation), keeps 1024 textures and a 512 MB vehicle budget, and draws at 77%;
//   * Minimum goes further for 2 GB: 512 px textures, 192 MB for vehicles, drawn at 50%, no depth of field;
//   * settings saved before Minimum came in (graphics.preset, one lower) load on the same preset;
//   * Ultra keeps the look the game had before the presets learned those options.
//
// Run RedlinePresetChecks; it returns non-zero if any check failed.

#include "ui/Settings.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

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
    GpuInfo gtx1050{"NVIDIA GeForce GTX 1050", 2048, false, false, false, false};
    GpuInfo gtx1060{"NVIDIA GeForce GTX 1060", 6144, false, false, false, false};
    GpuInfo rtx2060{"NVIDIA GeForce RTX 2060", 6144, true, false, true, false};
    GpuInfo gtx1080{"NVIDIA GeForce GTX 1080", 8192, false, false, false, false};
    GpuInfo rtx5060{"NVIDIA GeForce RTX 5060 Ti", 8151, true, true, true, false};
    GpuInfo unknown{};
    check(presetForGpu(gtx1050) == kPresetMinimum, "a GTX 1050 2 GB starts on Minimum");
    check(presetForGpu(gtx1060) == kPresetLow, "a GTX 1060 6 GB starts on Low");
    check(presetForGpu(rtx2060) == kPresetMedium, "a 6 GB RTX card starts on Medium");
    check(presetForGpu(gtx1080) == kPresetMedium, "an 8 GB card without DLSS starts on Medium");
    check(presetForGpu(rtx5060) == kPresetUltra, "an RTX 5060 Ti starts on Ultra");
    check(presetForGpu(unknown) == kPresetHigh, "a card of unknown memory (OpenGL) starts on High");

    GameSettings minimum;
    minimum.applyPreset(kPresetMinimum);
    check(minimum.preset == kPresetMinimum && textureSizeFor(minimum.textureQuality) == 512 && minimum.vehicleMemoryMB == 192 &&
              renderScaleFor(minimum.renderScale) <= 0.5f && !minimum.depthOfField && !minimum.volumetricLight && !minimum.ambientOcclusion && !minimum.reflections &&
              minimum.clouds == 0 && minimum.worldDetail == 0,
          "Minimum: 512 px textures, 192 MB for vehicles, drawn at 50%, the costly options off");

    GameSettings low;
    low.applyPreset(kPresetLow);
    check(low.preset == kPresetLow && !low.volumetricLight && !low.lensEffects && !low.rayTracing && low.frameGeneration == 0,
          "Low turns off volumetric light, lens effects, ray tracing and Frame Generation");
    check(low.textureQuality == 1 && textureSizeFor(low.textureQuality) == 1024, "Low keeps 1024 px textures");
    check(low.vehicleMemoryMB == 512, "Low gives vehicles 512 MB");
    check(low.renderScale == 1 && renderScaleFor(low.renderScale) < 0.8f, "Low draws at 77% and upscales");

    GameSettings defaults, ultra;
    ultra.applyPreset(kPresetUltra);
    check(ultra.textureQuality == 2 && ultra.shadows == 4 && ultra.worldDetail == 3 && ultra.volumetricLight == defaults.volumetricLight &&
              ultra.lensEffects == defaults.lensEffects && ultra.localExposure == defaults.localExposure &&
              ultra.renderScale == defaults.renderScale && ultra.vehicleMemoryMB == defaults.vehicleMemoryMB && ultra.dlss == defaults.dlss,
          "Ultra keeps the look it had (the new options at their defaults)");

    check(defaults.preset == kPresetUltra, "with no settings file the game is on Ultra (until the first launch picks)");

    {
        // A settings file from before Minimum: graphics.preset 0 (Low) .. 3 (Ultra), 4 Custom.
        namespace fs = std::filesystem;
        const std::string path = (fs::temp_directory_path() / "redline-presetchecks.ini").string();
        bool ok = true;
        for (int old = 0; old <= 4; ++old) {
            { std::ofstream(path) << "[graphics]\ngraphics.preset = " << old << "\n"; }
            GameSettings g;
            ok = ok && loadSettings(g, path) && g.preset == old + 1;
        }
        GameSettings saved;
        saved.applyPreset(kPresetMinimum);
        GameSettings back;
        ok = ok && saveSettings(saved, path) && loadSettings(back, path) && back.preset == kPresetMinimum;
        fs::remove(path);
        check(ok, "old settings files keep their preset (Low stays Low), and Minimum saves and loads");
    }

    std::printf("%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
