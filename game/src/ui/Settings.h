#pragma once
// Everything the player can set in the menus, saved to a small text file
// (settings.ini: one "key = value" per line, easy to read and edit by hand).
//   Windows: %APPDATA%\Redline\settings.ini      elsewhere: ~/.config/redline/settings.ini

#include <redline/Window.h>

#include <string>
#include <vector>

namespace sandbox::ui {

// The graphics presets, lowest first (GameSettings::preset, saved as graphics.quality).
enum Preset : int {
    kPresetMinimum = 0, // GTX 1050 2 GB laptop, the minimum card
    kPresetLow = 1,     // GTX 1060 6 GB
    kPresetMedium = 2,
    kPresetHigh = 3,
    kPresetUltra = 4,   // RTX 5060, the look the game was tuned on
    kPresetCustom = 5,  // the player changed an option by hand
};
inline const char* presetName(int p)
{
    static const char* const names[] = {"Minimum", "Low", "Medium", "High", "Ultra", "Custom"};
    return names[p < 0 ? 0 : p > 5 ? 5 : p];
}


enum class Units { Metric, Imperial };

struct GameSettings {
    // --- Display ---
    int windowMode = 1;           // 0 windowed, 1 borderless full screen, 2 exclusive full screen
    int width = 0, height = 0;    // full-screen resolution (0 = the desktop's)
    bool vsync = true;
    int frameCap = 0;             // frames per second, 0 = no cap
    float fov = 62.0f;            // on foot, vertical degrees (cars add their own)
    float brightness = 1.0f;
    float gamma = 1.0f;

    // --- Graphics ---
    int preset = 4;               // kPresetMinimum .. kPresetUltra, kPresetCustom
    int textureQuality = 2;       // 0 low (512), 1 medium (1024), 2 high (2048)
    int shadows = 3;              // 0 off, 1 low, 2 medium, 3 high, 4 ultra (how far they reach)
    int vehicleMemoryMB = 1024;   // video memory for vehicles' near models (cars' near bodies, packs, boats, aircraft)
    int worldDetail = 2;          // 0 low .. 3 ultra: how far buildings keep their modelled windows and trim
    int clouds = 1;               // 0 low, 1 medium, 2 high: volumetric cloud quality (march steps 48 / 72 / 110, extra scraps on high)
    bool ambientOcclusion = true;
    bool reflections = true;
    float reflectionStrength = 1.0f; // 0.25 .. 1.5: how strongly glass, water, paint and wet streets mirror (1 = true to life)
    bool bloom = true;
    bool antiAliasing = true;
    bool temporalAA = true; // replaces FXAA while on
    float filmGrain = 0.0f;
    float filmHighlights = 1.0f;  // 0 .. 1: bright coloured lights run to white like film (Renderer::filmLook; 0 = the old per-channel curve)
    float motionBlur = 0.0f;      // 0 off (vvslov: off by default) .. 1 (how long the shutter stays open, in 60 fps frames)
    bool depthOfField = true;     // aiming focuses on the target and softens the background
    bool lensEffects = true;      // lens dirt, colour fringing, ghosts of bright lights
    bool rayTracing = false;      // ray-traced ambient occlusion (Direct3D 12 + DXR 1.1 cards only)
    bool variableRateShading = true; // VRS Tier 2 cards (RTX 20+, RX 6000+, Arc): even-toned, fast-moving parts shaded coarser
    bool volumetricLight = true;  // sun shafts through the haze, halos round lamps
    int localExposure = 2;        // 0 off, 1 subtle, 2 normal, 3 strong: bright skies and dark streets both readable (Unreal-style local exposure)
    int renderScale = 0;          // 0 native, 1 quality (77%), 2 balanced (67%), 3 performance (50%): draw fewer pixels, upscale and sharpen
    int dlss = 2;                 // NVIDIA DLSS (RTX cards, Direct3D 12): 0 off, 1 DLAA, 2 Quality, 3 Balanced, 4 Performance, 5 Ultra Performance; replaces TAA + resolution scale where it runs
    int frameGeneration = 0;      // NVIDIA DLSS Frame Generation (RTX 40/50, Direct3D 12): 0 off, 1 2x, 2 3x, 3 4x (3x/4x: RTX 50)
    int reflex = 1;               // NVIDIA Reflex low latency: 0 off, 1 on, 2 on + boost (always on with Frame Generation)
    bool liveStats = true;  // bin/logs/live-stats.csv: a line of performance stats a second (stress tests)

    // --- Audio ---
    float masterVolume = 0.8f;
    float musicVolume = 0.7f;
    float effectsVolume = 1.0f;
    float dialogueVolume = 1.0f;
    float radioVolume = 0.8f;
    float stationsVolume = 0.75f; // the music radio: car radios, shops, boomboxes (radio/GameRadio)
    float interfaceVolume = 0.7f;
    bool monoAudio = false;
    float reverbAmount = 1.0f;  // how much the spaces ring (recorded tunnels, alleys, garages...)
    bool headphones3D = false; // 3D sound for headphones (head model: time and level between the ears)
    bool scoreInPlay = false;  // (unused: no score plays in the game since the 12-24 playtest; kept so old settings files load)
    bool scoreOverRadio = false; // the score keeps playing (quieter) over a car radio that's on
    bool exploreMusic = false; // pieces of score while just walking or driving round (off: the city, the radio, headphones)

    // --- Controls ---
    float mouseSensitivity = 1.0f;
    bool invertMouseY = false;
    float padSensitivity = 1.0f;
    bool invertPadY = false;
    float padDeadzone = 0.18f;
    bool vibration = true;
    float vibrationStrength = 1.0f;
    std::vector<redline::InputBinding> bindings; // one per ui::actions(), with each action's hold/toggle

    // --- Gameplay ---
    bool hud = true;
    bool minimap3d = false;       // the minimap's buildings stand up in 3D (comma toggles)
    bool mapFog = false;          // unused: the map has no fog of war any more (kept so old settings files read cleanly)
    int mapColours = 0;           // the pause map's colours: 0 day, 1 pale, 2 night (map/MapUi.h MapTheme)
    bool map3dOpen = false;       // the pause map opens in 3D
    Units units = Units::Imperial;
    float cameraShake = 1.0f;     // weapon kick, impacts, blasts (camera/Trauma.h), cutscene camera sway
    int actionCameras = 2;        // 0 off, 1 rare, 2 on: short cinematic angles on big moments (camera/ActionBeats.h)
    bool aimSlowMotion = false;   // time slows while aiming (accessibility)
    float gameSpeed = 1.0f;       // 0.5 .. 1 (accessibility)
    int goreLevel = 2;            // 0 off, 1 reduced, 2 full (gore/GoreSettings.h)
    int seasonMode = 0;           // 0 your computer's date, 1 fast seasons, 2 one month always (weather/Seasons.h)
    float seasonDays = 7.0f;      // fast seasons: in-game days a season lasts
    int seasonMonth = 0;          // one month always: which (0 January .. 11 December)

    // --- Accessibility ---
    bool subtitles = true;
    int subtitleSize = 1;         // 0 small, 1 medium, 2 large, 3 extra large
    float subtitleBackground = 0.6f;
    bool speakerNames = true;
    bool speakerColors = true;
    bool soundCaptions = false;   // [Gunfire, left] and the like
    bool soundIndicators = false; // arrows round the middle of the screen toward loud sounds
    int colorblind = 0;           // 0 off, 1 protanopia, 2 deuteranopia, 3 tritanopia
    float colorblindStrength = 1.0f;
    float uiScale = 1.0f;         // menus, HUD text, subtitles (0.75 .. 1.5)
    bool highContrast = false;    // menus: solid dark panels, brighter text, thicker outlines
    bool readableFont = false;    // menus and subtitles in Atkinson Hyperlegible
    bool reduceMotion = false;    // no camera drift on the title screen, no animated menus, no flashes
    bool narration = false;       // read menus aloud (Windows voice)
    int narrationRate = 0;        // -5 .. 5

    GameSettings();
    // The hold/toggle switch of one action (by its id in ui::actions()).
    bool toggle(const char* actionId) const;
    void setToggle(const char* actionId, bool on);
    // Fill in a graphics preset's values.
    void applyPreset(int preset);
};

std::string settingsPath();
// Loads the file over `out` (anything missing keeps its value). False if there is no file yet.
// The graphics card, as far as the game knows it (set once the renderer is up; --gpu-profile can fake it).
// The menus grey out what the card can't run, and a first launch picks its preset from it.
struct GpuInfo {
    std::string name;
    int memoryMB = 0;        // dedicated video memory (0 = not known, e.g. OpenGL)
    bool dlss = false;       // NVIDIA DLSS can run (GeForce RTX, Direct3D 12)
    bool frameGen = false;   // DLSS Frame Generation can run (RTX 40/50)
    bool rayTracing = false; // DXR 1.1 hardware ray tracing
    bool faked = false;      // --gpu-profile: these are the pretend card's
};
GpuInfo& gpuInfo();
// The preset a first launch starts on: Minimum for cards under 3 GB (the GTX 1050 2 GB, the minimum),
// Low for a 6 GB card without RTX (the GTX 1060),
// Medium for 6 GB RTX cards and 7 GB+ cards without DLSS, Ultra for RTX cards with 7 GB or more
// (the RTX 5060 the game was tuned on). Unknown memory (OpenGL) = High.
int presetForGpu(const GpuInfo& gpu);

bool loadSettings(GameSettings& out, const std::string& path = settingsPath());
bool saveSettings(const GameSettings& s, const std::string& path = settingsPath());

// Texture size in pixels for a quality level.
int textureSizeFor(int quality);
// How far sun shadows reach for a shadow setting (Direct3D 12 cascades, OpenGL's single map).
float shadowDistanceFor(int shadows);
float shadowRadiusFor(int shadows);
// How far (metres) the city keeps full building detail, beyond which buildings
// use their simple shapes with painted windows.
float worldDetailDistanceFor(int worldDetail);
// How far shop and building interiors are drawn (the streamer's interiors layer), metres.
float interiorsReachFor(int worldDetail);
// Resolution scale of a renderScale choice (1 = native).
float renderScaleFor(int renderScale);

} // namespace sandbox::ui
