#pragma once

// Local weather W6b: rain running off the city. Where the water a roof catches
// comes down, near the camera: out of the downspouts at a building's corners,
// over the front of gutters that can't keep up (or are blocked with leaves),
// and dripping off the heads of street lamps.
//
// The numbers:
//  - A roof sheds nearly all the rain on it: flow Q = rain rate x catchment
//    (100 mm/h on 30 m2 of roof = 0.83 L/s down one downspout).
//  - Eave gutters are sized for a ~10-minute, 10%-a-year storm: about
//    100 mm/h in the codes (NZ E1/AS1; AS/NZS 3500.3), more for box gutters.
//    Past that they overflow along their whole front. A gutter blocked with
//    leaves or sagging overflows in ordinary heavy rain (~25 mm/h).
//  - Towers drain their flat roofs through internal pipes: nothing pours off
//    them in the street (only drips off ledges and canopies).
//  - After the rain the eaves, gutters and lamps keep dripping for a few minutes.
//
// Runoff only finds where the water goes; CombatView draws it (streaming drops).

#include <glm/glm.hpp>

#include <functional>
#include <vector>

namespace sandbox::weather {

class WindShelter;

struct RunoffSpout {
    enum class Kind {
        Downspout, // a stream out of the foot of a downspout, onto the sidewalk
        Overflow,  // a curtain of water over the front of a gutter
        Drip,      // drips off a lamp head (or an eave after the rain)
    } kind = Kind::Downspout;
    glm::vec3 at{0.0f};      // where the water leaves (the middle of a curtain)
    glm::vec3 along{0.0f};   // a curtain's half-length along the edge (m)
    glm::vec2 out{0.0f};     // which way it's thrown, horizontally (unit)
    float flow = 0.0f;       // L/s
    float ground = 0.0f;     // the ground under it (where it splashes)
};

class Runoff {
public:
    // Street lamps near p (their foot), for the drips.
    std::function<void(glm::vec2 p, float radius, std::vector<glm::vec3>& feet)> lampsNear;
    std::function<float(glm::vec2)> groundHeight;
    // The collision, to put each spout on the real wall and eave (the wind grid is
    // only 6 m): true on a hit, with where. Optional.
    std::function<bool(glm::vec3 from, glm::vec3 to, glm::vec3& hit)> ray;

    // rain = mm/h falling now; afterRain = 0..1 how wet things still are (drips on after the rain).
    void update(const WindShelter& shelter, glm::vec3 camera, float rain, float afterRain);
    const std::vector<RunoffSpout>& spouts() const { return m_spouts; }

    static constexpr float kGutterHolds = 100.0f;   // mm/h a clear gutter carries
    static constexpr float kBlockedHolds = 25.0f;   // mm/h a blocked one does
    static constexpr float kRadius = 45.0f;         // m round the camera

private:
    std::vector<RunoffSpout> m_spouts;
};

} // namespace sandbox::weather
