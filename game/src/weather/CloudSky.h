#pragma once
// Volumetric clouds (clouds C1): the game's side. Turns the weather
// (WeatherSystem: regime, storm cells, lake bands, fronts) into the cloud
// weather map the renderer marches (redline::clouds::CloudMap), a few rows a
// frame, and answers questions about the clouds for gameplay: is this plane
// in cloud, can this helicopter's spotter see the car below, how much does
// the cloud hide the sun here.
//
// Every answer comes from the same density the shaders draw
// (redline::clouds::density), so what you see is what the game knows.

#include "redline/Clouds.h"
#include "weather/WeatherSystem.h"

#include <glm/glm.hpp>
#include <vector>

namespace redline {
class Renderer;
struct Environment;
}

namespace sandbox::weather {

class CloudSky {
public:
    static constexpr int kMapSize = 96;           // texels a side (~450 m each over a 20 km island + 12 km round it)
    static constexpr float kMargin = 12000.0f;    // m of sky past the island's edge (seen from the coast and high up)
    static constexpr int kRowsPerFrame = 12;      // the map is refreshed every 8 frames

    // Once a frame, after the weather stepped: builds the next rows of the
    // map (and hands a finished map to the renderer), moves the clouds with
    // the wind aloft and sets Environment::cloudDrift / cloudSun.
    // `here` = the weather at the camera; `dt` real seconds; `sunAbove` the
    // sun's strength before the weather dimmed it (the light on the cloud tops).
    void update(const WeatherSystem& wx, const WeatherHere& here, glm::vec3 camera, float halfSize, float dt, float time, float sunAbove,
                redline::Renderer& renderer, redline::Environment& env);
    // Build the whole map now, without a renderer (tests, a loaded save).
    void buildAll(const WeatherSystem& wx, float halfSize);
    // Forget the map: the renderer falls back to the camera's weather
    // everywhere (--clouds, title screens).
    void clear(redline::Renderer& renderer);

    // --- Questions for gameplay (aircraft, police helicopters, missions) ---
    // Cloud density at p (0 clear air .. ~1.5 the heart of a storm).
    float densityAt(glm::vec3 p) const;
    // Inside a cloud: density above a wisp.
    bool inCloud(glm::vec3 p) const { return densityAt(p) > 0.05f; }
    // How much of the view from a to b gets through the cloud (1 clear .. 0 hidden).
    float visibility(glm::vec3 a, glm::vec3 b) const;
    // How much direct sun reaches p through the clouds (0..1), sunDir toward the sun.
    float sunVisibility(glm::vec3 p, glm::vec3 sunDir) const;
    // 0..1 cirrus at ~9 km from the time (s), the nearest storms' strength (0..1) and the cover overhead.
    static float cirrusAmount(float time, float storms, float coverHere);
    // Metres of sight inside the cloud at p (how far a pilot sees; 1e9 in clear air).
    float sightDistance(glm::vec3 p) const;
    // The lowest cloud base and highest top over the island (m).
    glm::vec2 heightRange() const { return m_range; }
    // The weather map the renderer has (valid() false before the first is built).
    const redline::clouds::CloudMap& map() const { return m_map; }
    const redline::clouds::Sky& sky() const { return m_sky; }

    // One map texel from the weather at a place (also used by tests).
    static uint32_t texelFor(const WeatherHere& w);
    // Fills rows [firstRow, endRow) of the map being built (on the worker threads too).
    void buildRows(const WeatherSystem& wx, float halfSize, int firstRow, int endRow);

    // Evening (and morning) banks: on some fair days, while the sun is low, heavy banks
    // of towering cumulus build low over the water and the country round the island, a
    // wall of cloud behind the skyline lit gold by the low sun. 0 none .. 1 full.
    // From the time (s, which days), the sun's height (sine) and the cover overhead.
    // The light on the cloud tops (Environment::cloudSun) from the sun's strength above the
    // weather; by night the moon's, lower the lower it is.
    static float cloudSunFor(float sunAbove, const redline::Environment& env);
    static float bankAmount(float time, float sunHeight, float coverHere);
    // A texel with the banks added at world xz p (`halfSize` = the island's half size).
    static uint32_t withBanks(uint32_t texel, glm::vec2 p, float halfSize, float banks);
    // --cloud-banks A: force the banks (A >= 0) instead of the weather choosing.
    float forcedBanks = -1.0f;
    float banks() const { return m_banks; }
    // A low stratus deck over the whole map (C3: the deck that wraps the skyline, tower tops
    // poking out above it): base 40 m, thinning out from ~130 m. Snow brings its own from the weather;
    // --low-deck A forces this one (A >= 0).
    static uint32_t withLowDeck(uint32_t texel, float deck);
    float forcedLowDeck = -1.0f;

private:
    redline::clouds::CloudMap m_map, m_building;
    redline::clouds::Sky m_sky;
    glm::vec2 m_range{0.0f};
    int m_nextRow = 0;
    float m_banks = 0.0f;
    float m_lowDeck = 0.0f;
    glm::vec2 m_aloft{4.0f, 0.6f}; // the wind aloft (m/s): anvils stream out downwind
    // Storm towers in the map (cumulonimbus texels clumped, up to four) -> m_sky.storms, the anvils.
    void findStorms();
};

// Water on the lens or windscreen while flying through cloud (clouds C4). Cloud droplets
// gather on the glass in a second or two inside a cloud, then run off or dry over ~8 s in
// clear air; the faster you go, the more they streak back. Pure: tested.
struct LensWater {
    float water = 0.0f;  // 0..1 how many drops (ScreenEffects::lensWater)
    float streak = 0.0f; // 0..1 how fast they run (ScreenEffects::lensStreak)
    // density: the cloud where the camera is (CloudSky::densityAt), speed in m/s.
    void update(float density, float speed, float dt);
};

// How hard the air buffets you inside a cloud (clouds C4): a camera shake amount 0..~0.4 for
// CameraTrauma::sustain. Cumulus are full of updrafts: light chop in a thin edge, moderate
// in a heap's heart, worse the faster you fly through it; none in clear air or at a walk.
float cloudBuffet(float density, float speed);

} // namespace sandbox::weather
