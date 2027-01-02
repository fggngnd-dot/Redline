#include "ui/Settings.h"
#include "ui/Controls.h"

#include <redline/Log.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>

namespace sandbox::ui {

GameSettings::GameSettings() : bindings(defaultBindings()) {}

bool GameSettings::toggle(const char* id) const
{
    for (size_t i = 0; i < actions().size() && i < bindings.size(); ++i)
        if (std::string(actions()[i].id) == id)
            return bindings[i].toggle;
    return false;
}

void GameSettings::setToggle(const char* id, bool on)
{
    for (size_t i = 0; i < actions().size() && i < bindings.size(); ++i)
        if (std::string(actions()[i].id) == id)
            bindings[i].toggle = on;
}

void GameSettings::applyPreset(int p)
{
    preset = p;
    // Minimum is the GTX 1050 2 GB laptop (the minimum card: about 720p drawn, FSR to the window, under
    // ~1.6 GB of video memory), Low the GTX 1060 6 GB at 1080p (30+ fps, under ~5.5 GB), Medium the cards
    // between, High and Ultra the RTX 5060 the game was tuned on (Ultra = the look as it was before the
    // presets learned the other options).
    switch (p) {
    case kPresetMinimum:
        textureQuality = 0; clouds = 0; shadows = 1; worldDetail = 0; ambientOcclusion = false; reflections = false; bloom = true; antiAliasing = true;
        volumetricLight = false; lensEffects = false; localExposure = 1; renderScale = 3; vehicleMemoryMB = 192; rayTracing = false; frameGeneration = 0;
        depthOfField = false; // (the laptop: drawn at 50% it still ran ~5 fps GPU-bound; every full-screen pass counts)
        break;
    case kPresetLow:
        textureQuality = 1; clouds = 0; shadows = 1; worldDetail = 0; ambientOcclusion = false; reflections = false; bloom = true; antiAliasing = true;
        volumetricLight = false; lensEffects = false; localExposure = 1; renderScale = 1; vehicleMemoryMB = 512; rayTracing = false; frameGeneration = 0;
        break;
    case kPresetMedium:
        textureQuality = 1; clouds = 1; shadows = 2; worldDetail = 1; ambientOcclusion = false; reflections = true; bloom = true; antiAliasing = true;
        volumetricLight = true; lensEffects = true; localExposure = 2; renderScale = 0; vehicleMemoryMB = 768; rayTracing = false;
        break;
    case kPresetHigh:
        textureQuality = 2; shadows = 3; clouds = 1; worldDetail = 2; ambientOcclusion = true; reflections = true; bloom = true; antiAliasing = true;
        volumetricLight = true; lensEffects = true; localExposure = 2; renderScale = 0; vehicleMemoryMB = 1024;
        break;
    case kPresetUltra:
        textureQuality = 2; shadows = 4; clouds = 2; worldDetail = 3; ambientOcclusion = true; reflections = true; bloom = true; antiAliasing = true;
        volumetricLight = true; lensEffects = true; localExposure = 2; renderScale = 0; vehicleMemoryMB = 1024;
        break;
    default: break;
    }
}

GpuInfo& gpuInfo()
{
    static GpuInfo info;
    return info;
}

int presetForGpu(const GpuInfo& gpu)
{
    if (gpu.memoryMB <= 0)
        return kPresetHigh;
    if (gpu.memoryMB < 3000)
        return kPresetMinimum;
    if (gpu.memoryMB < 7000)
        return gpu.dlss ? kPresetMedium : kPresetLow;
    return gpu.dlss ? kPresetUltra : kPresetMedium;
}

int textureSizeFor(int q) { return q <= 0 ? 512 : q == 1 ? 1024 : 2048; }
float shadowDistanceFor(int s) { return s <= 1 ? 300.0f : s == 2 ? 600.0f : s == 3 ? 900.0f : 1400.0f; }
float worldDetailDistanceFor(int d) { return d <= 0 ? 100.0f : d == 1 ? 130.0f : d == 2 ? 160.0f : 220.0f; }
float interiorsReachFor(int d) { return d <= 0 ? 60.0f : d == 1 ? 100.0f : 150.0f; }
float renderScaleFor(int r) { return r <= 0 ? 1.0f : r == 1 ? 0.77f : r == 2 ? 0.67f : 0.5f; }
float shadowRadiusFor(int s) { return s <= 1 ? 120.0f : s == 2 ? 200.0f : s == 3 ? 260.0f : 340.0f; }

std::string settingsPath()
{
    namespace fs = std::filesystem;
    fs::path dir;
#if defined(_WIN32)
    if (const char* appData = std::getenv("APPDATA"))
        dir = fs::path(appData) / "Redline";
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        dir = fs::path(xdg) / "redline";
    else if (const char* home = std::getenv("HOME"))
        dir = fs::path(home) / ".config" / "redline";
#endif
    if (dir.empty())
        dir = fs::current_path();
    return (dir / "settings.ini").string();
}

namespace {

// Every saved value, by name: how to write it and how to read it back.
struct Field {
    std::function<std::string()> write;
    std::function<void(const std::string&)> read;
};

std::string num(float v)
{
    char b[32];
    std::snprintf(b, sizeof b, "%.3g", double(v));
    return b;
}

std::map<std::string, Field> fields(GameSettings& s)
{
    std::map<std::string, Field> f;
    auto add = [&](const char* name, auto* v) {
        using T = std::remove_pointer_t<decltype(v)>;
        if constexpr (std::is_same_v<T, bool>)
            f[name] = {[v] { return std::string(*v ? "true" : "false"); },
                       [v](const std::string& x) { *v = x == "true" || x == "1" || x == "yes" || x == "on"; }};
        else if constexpr (std::is_same_v<T, int>)
            f[name] = {[v] { return std::to_string(*v); }, [v](const std::string& x) { *v = std::atoi(x.c_str()); }};
        else
            f[name] = {[v] { return num(*v); }, [v](const std::string& x) { *v = float(std::atof(x.c_str())); }};
    };
    add("display.window_mode", &s.windowMode);
    add("display.width", &s.width);
    add("display.height", &s.height);
    add("display.vsync", &s.vsync);
    add("display.frame_cap", &s.frameCap);
    add("graphics.vehicle_memory_mb", &s.vehicleMemoryMB);
    add("display.fov", &s.fov);
    add("display.brightness", &s.brightness);
    add("display.gamma", &s.gamma);
    add("graphics.quality", &s.preset); // (was graphics.preset, one lower: Minimum came in under Low)
    add("graphics.textures", &s.textureQuality);
    add("graphics.shadows", &s.shadows);
    add("graphics.world_detail", &s.worldDetail);
    add("graphics.clouds", &s.clouds);
    add("graphics.ambient_occlusion", &s.ambientOcclusion);
    add("graphics.reflections", &s.reflections);
    add("graphics.reflection_strength", &s.reflectionStrength);
    add("graphics.bloom", &s.bloom);
    add("graphics.anti_aliasing", &s.antiAliasing);
    add("graphics.temporal_aa", &s.temporalAA);
    add("graphics.film_grain", &s.filmGrain);
    add("graphics.film_highlights", &s.filmHighlights);
    add("graphics.motion_blur", &s.motionBlur);
    add("graphics.depth_of_field", &s.depthOfField);
    add("graphics.lens_effects", &s.lensEffects);
    add("graphics.volumetric_light", &s.volumetricLight);
    add("graphics.ray_tracing", &s.rayTracing);
    add("graphics.variable_rate_shading", &s.variableRateShading);
    add("graphics.render_scale", &s.renderScale);
    add("graphics.local_exposure", &s.localExposure);
    add("graphics.dlss", &s.dlss);
    add("graphics.frame_generation", &s.frameGeneration);
    add("graphics.reflex", &s.reflex);
    add("debug.live_stats", &s.liveStats);
    add("audio.master", &s.masterVolume);
    add("audio.music", &s.musicVolume);
    add("audio.effects", &s.effectsVolume);
    add("audio.dialogue", &s.dialogueVolume);
    add("audio.radio", &s.radioVolume);
    add("audio.stations", &s.stationsVolume);
    add("audio.interface", &s.interfaceVolume);
    add("audio.mono", &s.monoAudio);
    add("audio.headphones", &s.headphones3D);
    add("audio.reverb", &s.reverbAmount);
    add("audio.score", &s.scoreInPlay);
    add("audio.score_over_radio", &s.scoreOverRadio);
    add("audio.explore_music", &s.exploreMusic);
    add("controls.mouse_sensitivity", &s.mouseSensitivity);
    add("controls.invert_mouse_y", &s.invertMouseY);
    add("controls.pad_sensitivity", &s.padSensitivity);
    add("controls.invert_pad_y", &s.invertPadY);
    add("controls.pad_deadzone", &s.padDeadzone);
    add("controls.vibration", &s.vibration);
    add("controls.vibration_strength", &s.vibrationStrength);
    add("gameplay.hud", &s.hud);
    add("gameplay.minimap3d", &s.minimap3d);
    add("gameplay.map_fog", &s.mapFog);
    add("gameplay.map_colours", &s.mapColours);
    add("gameplay.map_3d", &s.map3dOpen);
    f["gameplay.units"] = {[&s] { return std::string(s.units == Units::Metric ? "metric" : "imperial"); },
                           [&s](const std::string& x) { s.units = x == "metric" ? Units::Metric : Units::Imperial; }};
    add("gameplay.camera_shake", &s.cameraShake);
    add("gameplay.aim_slow_motion", &s.aimSlowMotion);
    add("gameplay.game_speed", &s.gameSpeed);
    add("gameplay.gore", &s.goreLevel);
    add("gameplay.season_mode", &s.seasonMode);
    add("gameplay.season_days", &s.seasonDays);
    add("gameplay.season_month", &s.seasonMonth);
    add("gameplay.action_cameras", &s.actionCameras);
    add("accessibility.subtitles", &s.subtitles);
    add("accessibility.subtitle_size", &s.subtitleSize);
    add("accessibility.subtitle_background", &s.subtitleBackground);
    add("accessibility.speaker_names", &s.speakerNames);
    add("accessibility.speaker_colors", &s.speakerColors);
    add("accessibility.sound_captions", &s.soundCaptions);
    add("accessibility.sound_indicators", &s.soundIndicators);
    add("accessibility.colorblind", &s.colorblind);
    add("accessibility.colorblind_strength", &s.colorblindStrength);
    add("accessibility.ui_scale", &s.uiScale);
    add("accessibility.high_contrast", &s.highContrast);
    add("accessibility.readable_font", &s.readableFont);
    add("accessibility.reduce_motion", &s.reduceMotion);
    add("accessibility.narration", &s.narration);
    add("accessibility.narration_rate", &s.narrationRate);
    // Bindings: "bind.jump = 32 -1 600 hold"
    for (size_t i = 0; i < actions().size(); ++i) {
        redline::InputBinding* b = &s.bindings[i];
        f[std::string("bind.") + actions()[i].id] = {
            [b] {
                return std::to_string(b->keys[0]) + " " + std::to_string(b->keys[1]) + " " + std::to_string(b->pad) +
                       (b->toggle ? " toggle" : " hold");
            },
            [b](const std::string& x) {
                std::istringstream in(x);
                int k0 = b->keys[0], k1 = b->keys[1], p = b->pad;
                std::string mode;
                if (in >> k0 >> k1 >> p) {
                    auto ok = [](int c) { return c >= -1 && c < redline::input::kCodeCount; };
                    if (ok(k0) && ok(k1) && ok(p)) {
                        b->keys[0] = k0;
                        b->keys[1] = k1;
                        b->pad = p;
                    }
                }
                if (in >> mode)
                    b->toggle = mode == "toggle";
            }};
    }
    return f;
}

std::string trim(const std::string& s)
{
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos)
        return {};
    const size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

void clampAll(GameSettings& s)
{
    s.windowMode = std::clamp(s.windowMode, 0, 2);
    s.frameCap = std::clamp(s.frameCap, 0, 1000);
    s.vehicleMemoryMB = std::clamp(s.vehicleMemoryMB, 128, 8192);
    s.fov = std::clamp(s.fov, 45.0f, 100.0f);
    s.brightness = std::clamp(s.brightness, 0.5f, 1.5f);
    s.gamma = std::clamp(s.gamma, 0.6f, 1.6f);
    s.preset = std::clamp(s.preset, 0, int(kPresetCustom));
    s.textureQuality = std::clamp(s.textureQuality, 0, 2);
    s.shadows = std::clamp(s.shadows, 0, 4);
    s.clouds = std::clamp(s.clouds, 0, 2);
    s.worldDetail = std::clamp(s.worldDetail, 0, 3);
    s.renderScale = std::clamp(s.renderScale, 0, 3);
    s.localExposure = std::clamp(s.localExposure, 0, 3);
    s.dlss = std::clamp(s.dlss, 0, 5);
    s.frameGeneration = std::clamp(s.frameGeneration, 0, 3);
    s.reflex = std::clamp(s.reflex, 0, 2);
    s.filmGrain = std::clamp(s.filmGrain, 0.0f, 1.0f);
    s.reflectionStrength = std::clamp(s.reflectionStrength, 0.25f, 1.5f);
    for (float* v : {&s.masterVolume, &s.musicVolume, &s.effectsVolume, &s.dialogueVolume, &s.radioVolume, &s.stationsVolume, &s.interfaceVolume,
                     &s.vibrationStrength, &s.subtitleBackground, &s.colorblindStrength, &s.cameraShake})
        *v = std::clamp(*v, 0.0f, 1.0f);
    s.mouseSensitivity = std::clamp(s.mouseSensitivity, 0.1f, 5.0f);
    s.padSensitivity = std::clamp(s.padSensitivity, 0.1f, 5.0f);
    s.padDeadzone = std::clamp(s.padDeadzone, 0.0f, 0.6f);
    s.gameSpeed = std::clamp(s.gameSpeed, 0.5f, 1.0f);
    s.subtitleSize = std::clamp(s.subtitleSize, 0, 3);
    s.colorblind = std::clamp(s.colorblind, 0, 3);
    s.goreLevel = std::clamp(s.goreLevel, 0, 2);
    s.actionCameras = std::clamp(s.actionCameras, 0, 2);
    s.uiScale = std::clamp(s.uiScale, 0.75f, 1.5f);
    s.narrationRate = std::clamp(s.narrationRate, -5, 5);
}

} // namespace

bool loadSettings(GameSettings& out, const std::string& path)
{
    std::ifstream file(path);
    if (!file)
        return false;
    auto f = fields(out);
    std::string line;
    bool sawPhone = false, sawQuality = false;
    int legacyPreset = -1;
    while (std::getline(file, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[')
            continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        const std::string key = trim(line.substr(0, eq));
        if (key == "graphics.preset") { // saved before Minimum came in: 0 Low .. 3 Ultra, 4 Custom
            legacyPreset = std::atoi(trim(line.substr(eq + 1)).c_str());
            continue;
        }
        sawQuality = sawQuality || key == "graphics.quality";
        auto it = f.find(key);
        if (it != f.end())
            it->second.read(trim(line.substr(eq + 1)));
        sawPhone = sawPhone || trim(line.substr(0, eq)) == "bind.phone";
    }
    if (!sawQuality && legacyPreset >= 0)
        out.preset = legacyPreset + 1;
    if (!sawPhone) {
        // Settings saved before Teo had a phone: the Up arrow was a second key for
        // walking forward and D-pad up was the horn. Both belong to the phone now.
        for (size_t i = 0; i < actions().size() && i < out.bindings.size(); ++i) {
            const std::string id = actions()[i].id;
            redline::InputBinding& b = out.bindings[i];
            if (id == "move_forward" && b.keys[1] == redline::input::key(redline::Key::Up))
                b.keys[1] = redline::input::kNone;
            if (id == "horn" && b.pad == redline::input::pad(redline::input::PadUp))
                b.pad = redline::input::pad(redline::input::PadLS);
        }
    }
    clampAll(out);
    redline::log::info("Settings loaded from " + path);
    return true;
}

bool saveSettings(const GameSettings& s, const std::string& path)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    std::ofstream file(path);
    if (!file) {
        redline::log::warn("Could not save settings to " + path);
        return false;
    }
    GameSettings copy = s;
    auto f = fields(copy);
    file << "# Redline settings. Change them in the game (Esc > Settings), or here by hand.\n";
    file << "# Key bindings: main key, second key, gamepad (input codes, -1 = none), hold or toggle.\n";
    std::string section;
    for (const auto& [name, field] : f) {
        const std::string sec = name.substr(0, name.find('.'));
        if (sec != section) {
            file << "\n[" << sec << "]\n";
            section = sec;
        }
        file << name << " = " << field.write() << "\n";
    }
    return bool(file);
}

} // namespace sandbox::ui
