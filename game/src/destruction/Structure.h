#pragma once
// A breakable building as a bond graph (the research doc's "author the
// pieces, simulate only the fall").
//
// The building is cut, when it is first hit, into convex chunks: wall piers
// and spandrels between the windows, floor slabs, interior walls, the roof,
// the chimney, each Voronoi-fractured into a few chunks of its material.
// Chunks that touch are joined by bonds (the contact area between them).
// Chunks touching the ground are anchors.
//
// Two checks decide what stands:
//   * Connectivity: anything that can no longer reach an anchor through
//     intact bonds falls (Teardown's rule: cheap and readable).
//   * Load: every chunk's weight, plus what rests on it, flows toward the
//     ground along the support paths (breadth-first from the anchors). A
//     bond carrying more than its contact area can hold starts to creak,
//     and after a short, random delay (0.15-1.2 s: the warning, and time
//     for dust) it snaps. Losing a few wall piers holds; losing a whole
//     wall brings the floor above down, a slab hanging off one corner tears.
//
// Pure simulation (no Jolt, no drawing): DestructionSystem turns detached
// chunks into rigid bodies, DestructionView draws them.

#include "destruction/Convex.h"

#include <redline/Mesh.h>

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::destruction {

enum class StructMat : uint8_t { WoodFrame, Brick, Concrete, Roof, Count };

struct MaterialInfo {
    const char* name;
    float density;      // kg/m³ (a wood-frame wall is mostly air: studs, sheathing, siding)
    float vertical;     // N per m² of contact a bond can carry downward (bearing)
    float lateral;      // N per m² of contact sideways (shear and tension: much weaker)
    float toughness;    // blast/impact damage per m³ to smash a chunk to rubble
    glm::vec3 dust;     // colour of the dust it throws (sRGB)
    glm::vec3 core;     // colour of the broken inside
};
const MaterialInfo& materialInfo(StructMat m);

// How a face of a piece is painted (DestructionView): texture layer, tint, shading.
struct Skin {
    int texture = -1;
    glm::vec3 tint{1.0f};
    redline::Material material = redline::Material::Plain;
};

// One structural piece before fracture: a wall pier, a slab, a gable...
struct Element {
    ConvexCell shape;            // world space, rest pose
    StructMat mat = StructMat::Brick;
    std::vector<Skin> skins;     // by face tag (missing = core)
    Skin core;                   // broken faces
    glm::vec3 cellSize{1.0f};    // roughly how big its chunks are
    std::string role;            // "wall", "slab", "roof"... (debugging, tests)
};

// A window or door opening in an outside wall: where flames and smoke come
// out of a burning room (and where glass breaks).
struct Opening {
    glm::vec3 centre{0.0f};
    glm::vec3 out{0.0f, 0.0f, 1.0f}; // horizontal, pointing outside
    glm::vec2 size{1.2f, 1.6f};      // width, height
};

struct StructureSpec {
    uint64_t id = 0;              // the lot's seed: names this building in saves
    glm::vec2 lo{0.0f}, hi{0.0f}; // footprint (world X/Z), roof overhangs and all
    float baseY = 0.0f;           // ground level
    float topY = 0.0f;
    int floors = 1;
    bool house = false;
    // Lightweight engineered floor joists (I-joists, trusses): in a fire they
    // fail in ~6 minutes where old sawn lumber lasts ~19 (UL/NIST).
    bool engineered = false;
    std::vector<Opening> openings;
    std::vector<Element> elements;
};

struct Chunk {
    ConvexCell cell;          // world space, rest pose
    glm::vec3 centroid{0.0f};
    float volume = 0.0f, mass = 0.0f;
    float radius = 0.0f;      // furthest corner from the centroid
    int element = 0;
    StructMat mat = StructMat::Brick;
    bool anchor = false;      // stands on the ground
    bool attached = true;     // still part of the standing building
    float damage = 0.0f;
    float strength = 1.0f;    // what fire has left of it (1 = sound): scales what its bonds carry
    float charred = 0.0f;     // 0 clean .. 1 burnt black (drawing)
    std::vector<int> bonds;
};

struct Bond {
    int a = 0, b = 0;
    float area = 0.0f;              // m² of contact
    glm::vec3 point{0.0f};          // middle of the contact
    glm::vec3 normal{0.0f, 1.0f, 0.0f}; // from a toward b
    bool broken = false;
    bool tie = false;               // masonry wall to the wall above, across a floor: only carries once the floor is gone
    float stress = 0.0f;            // load / what it can carry (>= 1: failing)
    float timer = -1.0f;            // creaking: seconds until it snaps (-1 = fine)
};

// What changed in one step.
struct StructureEvents {
    struct Smashed {
        int chunk;
        glm::vec3 velocity; // thrown by the blast
        bool crushed = false; // ground to dust under the load (no debris body)
    };
    std::vector<Smashed> smashed;            // chunks blown out or crushed (each its own debris)
    std::vector<std::vector<int>> islands;   // pieces that lost their support: each falls as one
    std::vector<glm::vec3> snapped;          // bonds that gave way (dust, a crack)
    std::vector<glm::vec3> creaking;         // bonds that started to fail (groans)
};

class Structure {
public:
    // Fractures every element (deterministic for the spec's id).
    explicit Structure(StructureSpec spec);

    const StructureSpec& spec() const { return m_spec; }
    const std::vector<Chunk>& chunks() const { return m_chunks; }
    const std::vector<Bond>& bonds() const { return m_bonds; }
    size_t attachedCount() const;
    // The share of the original mass still standing (1 = untouched).
    float standingFraction() const;
    bool collapsed() const { return standingFraction() < 0.35f; }

    // Damage per kPa per m^2 of face (Structure::blastCharge): tuned so a car
    // going up against a house wall blows a hole and a C4 block breaches brick.
    static constexpr float kBlastDamagePerKpa = 3.0f;
    // A blast: chunks near it are smashed (thrown out) or weakened.
    void blast(const glm::vec3& centre, float radius, float strength);
    // The same, from the charge (kg TNT equivalent): each chunk takes the
    // overpressure at its face (destruction/Blast.h) over its area. Returns
    // how many chunks it knocked out.
    int blastCharge(const glm::vec3& centre, float tntKg);
    // Something heavy hit at `point` with this much kinetic energy (joules).
    void impact(const glm::vec3& point, float energy, const glm::vec3& direction);
    // Removes one chunk outright (tests, demolition charges).
    void smash(int chunk, const glm::vec3& velocity = glm::vec3(0.0f), bool crushed = false);
    // Fire: what's left of a chunk's strength (0..1, only ever lowers it) and
    // how burnt it looks. Weakening re-runs the load pass (it may creak and fall).
    void weaken(int chunk, float strength);
    void setCharred(int chunk, float charred);

    // Marks chunks as gone without events (loading a save).
    void restore(const std::vector<bool>& attached);

    // Creaking bonds count down and snap; what lost support falls.
    void step(float dt);
    // Takes what happened since the last call.
    StructureEvents takeEvents();

    // Re-runs connectivity and load (after any change). Public for tests.
    void settle();

    // Saves: one bit per chunk (still standing), as hex.
    std::string saveState() const;
    bool loadState(const std::string& hex);

private:
    void fracture();
    void findBonds();
    void detachUnsupported();
    void computeLoads();

    StructureSpec m_spec;
    std::vector<Chunk> m_chunks;
    std::vector<Bond> m_bonds;
    float m_totalMass = 0.0f;
    bool m_dirty = false;
    StructureEvents m_events;
};

} // namespace sandbox::destruction
