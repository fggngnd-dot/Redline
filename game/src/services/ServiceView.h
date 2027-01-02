#pragma once
#include <array>
// Drawing and hearing the emergency services: light bars flashing red and
// blue, sirens, burning cars (flames and smoke), firefighters' hose water,
// stretchers, officers' pistols and muzzle flashes, and the HUD: wanted
// stars, what the police know, your health, the radio chatter, and the
// big BUSTED / WASTED.

#include "../CarAudio.h"
#include "../wildlife/AnimalBody.h"

#include "../fx/FireFlipbooks.h"
#include "HeliWreckView.h"
#include <redline/Mesh.h>
#include <redline/Overlay.h>
#include <redline/Renderer.h>

#include <cstdio>

#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace sandbox {

class Simulation;
struct AirUnit;

// How strongly a light bar's flash lights up the street and walls around it
// (its red/blue wash), 0..1 for each side: x = the left (red) half, y = the
// right (blue) half. `time` in seconds, `unit` gives each car its own beat,
// `darkness` 0 (noon) .. 1 (night). The bar itself still flashes hard; the
// wash rises and falls over each half-beat (with a little of the double
// flash in it), so walls pulse instead of strobing frame to frame, and in
// daylight the sun drowns most of it, as it does in real life.
glm::vec2 lightBarWash(float time, int unit, float darkness);
// How far round a period car's beacon has turned (radians), each unit's its own.
float beaconTurn(float time, int unit);

struct TrafficAgent;
struct Car;
// A vehicle whose light bar is drawn: each unit the services have out, and any other car with a bar
// whose driver switched its lights or beacons on (the player in a cruiser they took). `on`: flashing.
struct BarredVehicle {
    int model = 0;
    uint32_t beat = 0; // each one flashes on its own beat
    bool on = false;
    const TrafficAgent* agent = nullptr; // a unit on the services' books (or null: `car` alone)
    const Car* car = nullptr;            // the car, when it's one that drives on physics
};
std::vector<BarredVehicle> barredVehicles(const Simulation& sim);

// Peak brightness of one side's wash at night (LocalLight colour scale) and its reach (m).
constexpr float kLightBarWashPower = 22.0f;
constexpr float kLightBarWashRadius = 20.0f;

class ServiceView {
public:
    bool healthBar = true; // off: the minimap shows health instead
    ServiceView();
    ~ServiceView();

    // Adds the services' meshes (`time`: seconds, for flashing and flicker).
    // `lights`, if given, gets the flashing light bars' glow on what's around them.
    void draw(const Simulation& sim, float blend, const glm::vec3& viewPos, float time,
              std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>* lights = nullptr);
    // Every siren that's on (for CarAudio::sirens).
    std::vector<SirenSource> sirens(const Simulation& sim) const;
    // Radio chatter to show (from Simulation::takeMessages).
    void message(const std::string& text, float time);
    // What was said on the police radio, for subtitles.
    void radioSubtitle(const std::string& who, const std::string& text, float time);
    // With subtitles on, the radio's words, the call log and what the police
    // know show on screen.
    bool subtitles = false;
    // Off: the radio's words go to the shared subtitle stack (ui/Captions.h) instead of being drawn here.
    bool drawSubtitles = true;
    // Off: getting killed or arrested shows Redline's own full-screen moment (hud/DeathScreen.h), not a banner.
    bool banners = true;
    // The radio's own words always show while the dispatcher has no recorded
    // voice (no synthetic voices: her calls are subtitles over real radio noise).
    bool radioSubtitles = true;
    // 0 day .. 1 night (Environment::nightLights): how strongly the light bars
    // wash the walls around them (set each frame before draw).
    float darkness = 1.0f;
    // The light bars' wash on the street around them (--police-lights S, 1 = normal).
    float policeLightStrength = 1.0f;
    // Adds the HUD to a canvas that's already drawing (after the combat HUD).
    void drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, const Simulation& sim, float time, bool flying);

private:
    struct LightBar {
        std::unique_ptr<redline::Mesh> leftOn, leftOff, rightOn, rightOff; // a beacon has only leftOn, its glowing glass, and rightOn, its turning beams
        int packVersion = 0;      // the model's pack when they were made: lit from its own lamps once its body is read
        bool fromBody = true;     // (false: made before the body was read, made again when it is)
    };
    const LightBar& lightBar(const Simulation& sim, int model);

    void drawAir(const Simulation& sim, const AirUnit& a, float blend, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out,
                 std::vector<redline::LocalLight>* lights);
    std::unique_ptr<redline::Mesh> m_heli, m_armyHeli, m_heliRotor, m_heliTail, m_heliWhite, m_heliRed, m_heliGreen;
    heli::WreckView m_wreckView; // blades gone, the pieces, the wreck burning (HeliDamage.h)

    std::map<int, LightBar> m_bars;
    // Police dogs: one shepherd build, skinned per dog every frame.
    std::unique_ptr<wildlife::AnimalSkeleton> m_dogSkeleton;
    redline::SkinnedMeshData m_dogSkin;
    std::map<uint32_t, std::unique_ptr<redline::Mesh>> m_dogMeshes;
    std::vector<redline::Vertex> m_dogVertices;
    std::vector<glm::mat4> m_dogBones;
    // Baked fire (fx/FireFlipbooks.h): one upright card per simulation, its texture layer in the vertices.
    std::array<std::unique_ptr<redline::Mesh>, size_t(fx::FireSim::Count)> m_fireCards; // (none for Plume: fx/SmokeColumn)
    std::unique_ptr<redline::Mesh> m_flame, m_flameSheet, m_flameCore, m_smoke, m_smokeGrey, m_ember, m_drop, m_stretcher, m_pistol, m_flash, m_duffel, m_spikes;
    glm::vec3 m_pistolMuzzle{0.0f}, m_rifleMuzzle{0.0f};
    std::unique_ptr<redline::Mesh> m_rifle;
    struct Line {
        std::string text;
        float time;
    };
    std::deque<Line> m_lines;
    struct Subtitle {
        std::string who, text;
        float time;
        float duration;
    };
    std::deque<Subtitle> m_subs;
    std::string m_banner; // BUSTED / WASTED
    float m_bannerTime = -100.0f;
};

} // namespace sandbox
