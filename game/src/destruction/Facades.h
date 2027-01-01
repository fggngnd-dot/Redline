#pragma once
// Big buildings that stay standing: a blast or a truck takes a bay out of a
// tower or a shop block (the infill between the columns, floor to ceiling)
// and leaves the frame up, the gutted, sooted room open to the street, the
// floor above blown through when it was close, and the rubble in the road.
//
// Why a bay: a framed building's walls between the columns and slabs are
// infill (brick, block, a curtain wall's glass and spandrel panels) that
// carries nothing. It fails as a panel when the reflected blast load passes
// what it takes, while the reinforced-concrete or steel frame round it
// survives far more. What the reports on real blasts show (Oklahoma City
// 1995, Manchester 1996, Bishopsgate 1993: facades stripped for a hundred
// metres, the frames standing), a frame comes down only when a column goes
// (DestructionSystem's breakable buildings do that; these don't).
//
// Thresholds (incident overpressure, times the reflection off a wall facing
// the charge, ~1 + 1.2 cos): curtain-wall units ~25 kPa, a shop front's
// frame ~20, masonry infill ~70; a slab lifts and breaks over ~380 kPa
// (slabs are built for loads from above, not under: the Murrah building's
// failed that way).
//
// World keeps the wounds (a snapshot the mesh and collision workers cut into
// the chunks, as with craters); boards go up over the holes, then the bay is
// rebuilt, over game hours, out of sight.

#include "World.h"
#include "WorldMeshes.h"

#include <cstdint>
#include <functional>
#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>
#include <redline/WorldStreamer.h>
#include <redline/physics/PhysicsWorld.h>

namespace redline {
class Mesh;
}

namespace sandbox::destruction {

inline constexpr float kCurtainWallFails = 25.0f;
inline constexpr float kShopFrontFails = 20.0f;
inline constexpr float kInfillFails = 70.0f;
inline constexpr float kSlabFails = 380.0f;

// Cuts every wound touching the chunk into its facades and builds the room
// behind (near detail), or a dark box (far).
void carveWounds(redline::MeshData& data, const std::vector<FacadeWound>& wounds, glm::vec2 lo, glm::vec2 hi, bool far,
                 bool collision);

// A lump of the wall, thrown into the street.
struct FacadeDebris {
    JPH::BodyID body;            // invalid once it has come to rest
    glm::vec3 position{0.0f};
    glm::quat rotation{1, 0, 0, 0};
    glm::vec3 half{0.1f};
    glm::vec3 tint{1.0f};
    int layer = -1;
    uint32_t seed = 0;           // its broken shape
    float mass = 1.0f;
    float still = 0.0f;          // seconds barely moving
    float age = 0.0f;
    uint64_t lot = 0;
    bool landed = false;         // its thud is out
    std::shared_ptr<redline::Mesh> mesh; // (FacadesView)
};

struct FacadeEvent {
    enum class Kind : uint8_t { BlownOut, Thud } kind = Kind::BlownOut;
    glm::vec3 position{0.0f};
    float size = 1.0f;           // bays (BlownOut) or kg (Thud)
    glm::vec3 dust{-1.0f};       // the dust's colour (sRGB): the wall's own brick or stone
};

// Every piece of debris as boxes (positions relative to `origin`).
// Vertices per piece of debris in debrisMesh (a broken chunk: 12 flat triangles).
inline constexpr size_t kDebrisVertices = 36;
void debrisMesh(const std::vector<FacadeDebris>& debris, const glm::vec3& origin, redline::MeshData& out);

class FacadeDamage {
public:
    FacadeDamage(redline::physics::PhysicsWorld& physics, std::shared_ptr<const World> world);
    ~FacadeDamage();

    // Lots this leaves alone (breakable buildings break their own way).
    std::function<bool(const BlockPlan& block, const Lot& lot)> skipLot;
    // A pane's glass is gone with its bay (true), or back (false).
    std::function<void(uint64_t lot, const glm::vec3& inside, int pane, bool gone)> paneGone;

    // A charge of `tntKg` at `centre`. Returns bays blown out.
    int blast(const glm::vec3& centre, float tntKg);
    // A vehicle hit a building's face at `point`, moving along `dir`, with
    // this much energy (J). Returns bays knocked in.
    int impact(const glm::vec3& point, const glm::vec3& dir, float joules);
    // The bays `panes` of `lot` give way from inside (a fire brought the
    // floor over them down: slab). Returns bays newly open.
    int woundPanes(const BlockPlan& block, const Lot& lot, const std::vector<int>& panes, bool slab);
    // Debris flying and settling.
    void step(float dt);
    // Boards go up and bays are rebuilt by game hours (clock) while `viewer` is away.
    void upkeep(double clock, const glm::vec3& viewer);
    // An open hole's in this point's way (blast marks don't hang in the air).
    bool inHole(const glm::vec3& p) const;
    void clear();

    const std::vector<FacadeWound>& wounds() const { return m_wounds; }
    const std::vector<FacadeDebris>& debris() const { return m_debris; }
    std::vector<FacadeDebris>& debris() { return m_debris; }
    std::vector<redline::ChunkCoord> takeChunkRebuilds();
    std::vector<FacadeEvent> takeEvents();
    // Where the static world is about to lose a wall (the rebuilt collision
    // isn't in yet): nothing should touch it there.
    std::vector<std::pair<glm::vec3, glm::vec3>> ghostBoxes() const;
    uint32_t version() const { return m_version; }

    // "facade lot pane stage hours scorch slab centre right normal ..." (the whole bay, so a changed
    // city plan can't move it).
    void save(std::ostream& f) const;
    bool loadLine(const std::string& line);

    static constexpr size_t kMaxWounds = 900;
    static constexpr size_t kMaxDebris = 260;
    static constexpr float kBoardedHours = 8.0f, kRepairedHours = 130.0f;

private:
    bool wound(const Lot& lot, const FacadeBay& bay, float pressure, bool slab, const glm::vec3& from);
    void publish(const FacadeWound& changed);
    void throwDebris(const FacadeWound& w, float push, const glm::vec3& from);
    void removeDebris(size_t i);

    redline::physics::PhysicsWorld& m_physics;
    std::shared_ptr<const World> m_world;
    std::vector<FacadeWound> m_wounds;
    std::vector<FacadeDebris> m_debris;
    std::vector<redline::ChunkCoord> m_rebuilds;
    std::vector<FacadeEvent> m_events;
    struct Ghost {
        glm::vec3 lo, hi;
        float age = 0.0f;
    };
    std::vector<Ghost> m_ghosts;
    double m_lastClock = -1.0;
    uint32_t m_version = 0;
    uint32_t m_seed = 0x6C078965u;
};

} // namespace sandbox::destruction
