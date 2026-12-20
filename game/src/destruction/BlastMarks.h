#pragma once
// What a blast leaves on the walls and the street around it, besides holes
// and broken glass: a soot scorch where the fireball touched, plaster and
// brick spalled off close in, fragment pocks from grenades and rockets, and
// cracks radiating through render. Found by casting rays out from the blast
// against the city's solid geometry; drawn as decal cards (Material::Decal)
// from one atlas painted at startup (blastMarksAtlas), 2 x 2 cells.
//
// Marks wash off / get patched after a while, out of sight. Not saved: they
// are the look of the aftermath, not part of the city's state.

#include <redline/Mesh.h>
#include <redline/Textures.h>
#include <redline/physics/PhysicsWorld.h>

#include <glm/vec3.hpp>

#include <cstdint>
#include <functional>
#include <vector>

#include "World.h"

namespace sandbox::destruction {

enum class MarkKind : uint8_t { Scorch = 0, Spall = 1, Pocks = 2, Cracks = 3 };

struct BlastMark {
    glm::vec3 position{0.0f}, normal{0.0f, 1.0f, 0.0f};
    float size = 1.0f;   // metres across
    float angle = 0.0f;  // turned about its normal
    MarkKind kind = MarkKind::Scorch;
    glm::vec3 tint{1.0f};
    float age = 0.0f;
};

class BlastMarks {
public:
    // Ray casts for the marks (the city's solid geometry; true = hit).
    using Cast = std::function<redline::physics::RayHit(const glm::vec3& from, const glm::vec3& to)>;
    // Points that belong to a building already breaking (marks there would hang in the air when it comes apart).
    std::function<bool(const glm::vec3& p)> onLiveBuilding;

    // A charge of `tntKg` at `centre`. highExplosive: fragments (pocks) and spalling;
    // a fuel explosion leaves soot and a little cracking.
    void blast(const glm::vec3& centre, float tntKg, bool highExplosive, const Cast& cast);
    // Ages marks; ones older than kLife fade off while `viewer` is far.
    void step(float dt, const glm::vec3& viewer);
    void clear();
    // One mark placed directly (soot over a window a fire burnt out of).
    void addMark(const BlastMark& m) { add(m); }
    // Drops marks that now sit on a building coming apart (onLiveBuilding).
    void prune();

    const std::vector<BlastMark>& marks() const { return m_marks; }
    uint32_t version() const { return m_version; }

    static constexpr size_t kMaxMarks = 700;
    static constexpr float kLife = 1800.0f; // seconds before they're cleaned / painted over (out of sight)

    // The decal cards for every mark, relative to `origin`.
    // Marks on the ground draped over any craters (none over the hole itself).
    static void cards(const std::vector<BlastMark>& marks, int layer, const glm::vec3& origin, redline::MeshData& out,
                      const std::vector<GroundCrater>* craters = nullptr);

private:
    void add(const BlastMark& m);
    std::vector<BlastMark> m_marks;
    uint32_t m_version = 0;
    uint32_t m_seed = 0x9E3779B9u;
};

// The atlas: scorch, spall, fragment pocks, cracks (white-ish where the
// mark's tint should show through).
redline::TextureLayerDesc blastMarksAtlas();

} // namespace sandbox::destruction
