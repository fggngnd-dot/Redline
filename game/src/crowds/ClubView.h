#pragma once
// The club's lights (crowds C2b): everything in the room that moves with the
// DJ's set (Club.h), on the same beat clock as the dancers.
//
//   * Moving heads on the truss: real spot lights (renderer local lights)
//     with their beams drawn in the haze, sweeping slow circles in the
//     intro, fanning faster through the build, snapping to a new mark on
//     every beat of the drop, all on the mirror ball for the breakdown.
//   * The LED wall behind the DJ: a grid of tiles playing patterns in the
//     song's colours (scrolling bars, a rising fill in the build, rings
//     bursting out from the middle on each beat of the drop, slow waves in
//     the breakdown), throwing its colour back over the crowd.
//   * The lit dance floor: tiles pulsing under the dancers' feet.
//   * Strobes: white flashes on the beat (at most a little over 2 a second)
//     for the first bars of a drop. `strobes = false` turns them off
//     (dev menu: WORLD > CROWDS > Club strobes).
//
// The tiles and beams are a few prebuilt glowing meshes per colour, placed
// and scaled each frame: nothing is rebuilt while the set plays.

#include "crowds/Club.h"

#include <memory>
#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <vector>

namespace sandbox::crowds {

class ClubView {
public:
    void draw(const Clubs& clubs, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out,
              std::vector<redline::LocalLight>& lights);
    bool strobes = true;
    float drawDistance = 90.0f;
    float haze = 0.035f; // the beams' opacity in the haze

    struct Stats {
        int tiles = 0, beams = 0, lights = 0;
        bool strobing = false;
    };
    Stats stats() const { return m_stats; }

    static constexpr int kColours = 8;  // per palette entry: the colours a song's lights use
    static constexpr int kLevels = 4;   // brightness steps of an LED tile

private:
    bool m_ready = false;
    // A unit tile (1 x 1, facing +Z, centred) per colour and brightness; a unit beam cone (apex at the
    // origin, 1 m long down -Y, 1 m across at the end) per colour.
    std::unique_ptr<redline::Mesh> m_tile[kColours][kLevels];
    std::unique_ptr<redline::Mesh> m_beam[kColours];
    std::unique_ptr<redline::Mesh> m_head;   // a moving head's body
    std::unique_ptr<redline::Mesh> m_strobe; // a strobe's lit face
    Stats m_stats;
    void build();
};

// The lights' colours: six palettes of two to three colours (+ white), one per song.
glm::vec3 clubColour(int palette, int index);

} // namespace sandbox::crowds
