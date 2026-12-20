#pragma once
// Craters: what a big high-explosive charge leaves in the ground under it.
//
// Size from the field data on surface bursts (Ambrosini, Luccioni et al.,
// "Craters produced by explosions on the soil surface", 2002): apparent
// diameter D = 0.8 W^(1/3) m (W in kg of TNT) for a charge lying on soil,
// about a quarter as deep as it is wide. That fits the Murrah building's
// ~1,800 kg truck bomb (about 9 m across and 2.4 m deep). A charge held up
// off the ground (in a car, against a wall) makes a smaller one, none at
// all once it sits more than ~1.5 W^(1/3) m up; pavement (asphalt on a
// compacted base) gives about 60% of the soil diameter, with the torn
// asphalt standing as a lip of broken slabs. So grenades, rockets and a
// sticky bomb scoop a little hole in a lawn but only mark a street; a car
// bomb opens the road.
//
// A crater is part of the ground: World keeps the list (a snapshot the mesh
// and collision workers read), and carveCraters() cuts the chunk's ground
// open round each one and lays the bowl, its rim and the thrown-out chunks
// in its place, so the drawn ground and the solid ground are the same.
// Street craters are coned off, plated over with steel road plates and then
// patched by the city; craters in soil stay (as real ones do) while the
// grass grows back.

#include "World.h"

#include <cstdint>
#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <redline/WorldStreamer.h>

namespace sandbox::destruction {

// Apparent crater of `tntKg` going off `height` m above ground of this kind.
// Radius 0 = no crater (just the scorch).
struct CraterSize {
    float radius = 0.0f, depth = 0.0f;
};
CraterSize craterSize(float tntKg, float height, bool soil);

// How far the crater lowers the ground at p (negative on the raised rim),
// and whether p is inside the hole proper (for its look).
float craterDrop(const GroundCrater& c, glm::vec2 p, bool* inside = nullptr);
// Under the steel road plates laid over a street crater (Plated stage)?
bool underPlates(const GroundCrater& c, glm::vec2 p);
// Where the ground is cut: everything within this of the centre.
inline float craterReach(const GroundCrater& c) { return c.radius * 1.45f + 0.05f; }

// Cuts every crater touching the chunk ([lo, hi] in X/Z) into its ground.
// far: coarser rings and only the big ones; collision: the solid mesh
// (leaves out the little clods and the cones).
void carveCraters(redline::MeshData& data, const std::vector<GroundCrater>& craters, glm::vec2 lo, glm::vec2 hi, bool far,
                  bool collision);

class CraterSystem {
public:
    explicit CraterSystem(std::shared_ptr<const World> world);

    // A charge went off `height` m over ground at `surface` (the point hit
    // straight below it, `soil` = natural ground). Returns the crater it
    // made or deepened, or null.
    const GroundCrater* blast(const glm::vec3& surface, float tntKg, float height, bool soil);
    // Ages them; the city's crews move street craters on (cones, plates,
    // patch) by game hours, while `viewer` is not standing over them.
    // clock: game hours (body::Body::clock).
    void step(double clock, const glm::vec3& viewer);
    void clear();
    // Dev / screenshots: every crater to this stage now.
    void forceStage(GroundCrater::Stage stage);

    const std::vector<GroundCrater>& craters() const { return m_craters; }
    // Bumped whenever any crater changes (views rebuild what they drape over them).
    uint32_t version() const { return m_version; }
    // Chunks whose ground changed since the last call.
    std::vector<redline::ChunkCoord> takeChunkRebuilds();
    // Open holes in a road: traffic goes round them.
    struct Hole {
        glm::vec2 centre{0.0f};
        float radius = 0.0f;
    };
    std::vector<Hole> roadHoles() const;

    // "crater x z radius depth y seed soil stage age scorch hours"
    void save(std::ostream& f) const;
    bool loadLine(const std::string& line);

    static constexpr size_t kMaxCraters = 160;
    // Game hours from the blast to each stage, for a street crater.
    static constexpr float kConedHours = 0.75f, kPlatedHours = 5.0f, kPatchedHours = 52.0f;

private:
    void publish(const GroundCrater& changed);
    std::shared_ptr<const World> m_world;
    std::vector<GroundCrater> m_craters;
    std::vector<redline::ChunkCoord> m_rebuilds;
    uint32_t m_seed = 0x2545F491u;
    double m_lastClock = -1.0;
    uint32_t m_version = 0;
    std::vector<float> m_shownScorch; // scorch each crater was last carved with
};

} // namespace sandbox::destruction
