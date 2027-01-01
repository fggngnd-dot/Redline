#pragma once
// The generated interiors at run time (I1): the buildings round the player,
// their street, flat and back doors swinging open as someone comes up to them
// and shutting behind, which building, floor and room the player is in, and
// the rooms to light as indoors (their own light, not the sun's).
//
// The rooms themselves are static world geometry (WorldMeshes' interiors
// layer, buildInterior()); this only adds what moves.

#include "interiors/Clutter.h"
#include "interiors/FixtureKit.h"
#include "interiors/InteriorLifts.h"
#include "interiors/InteriorPieces.h"
#include "interiors/Portals.h"
#include "interiors/Interiors.h"
#include "interiors/Tenants.h"
#include "places/PlaceDesign.h"

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <future>
#include <iosfwd>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <unordered_map>
#include <vector>

namespace sandbox {
class World;
}
namespace redline::physics {
class PhysicsWorld;
}

namespace sandbox::interiors {

// A door leaf that swings: hinged at `hinge` (world, at the floor), closed
// it lies along `along`; open it turns toward `into` (both unit, flat).
struct DoorLeaf {
    glm::vec3 hinge{0.0f};
    glm::vec3 along{1, 0, 0};
    glm::vec3 into{0, 0, 1};
    float width = 0.9f, height = 2.1f;
    DoorKind kind = DoorKind::Unit;
    bool outer = false;   // in an outside wall (its outer face sees the street)
    uint64_t look = 0;    // picks its paint and pattern
    float open = 0.0f;    // 0 shut .. 1 wide open (about 95 degrees)
    float target = 0.0f;
    // Locks (doors that work): when it's open to anyone, on the 24 h clock (a shop's
    // hours, a lobby's 6 AM to 11 PM; open == close: never locked; both < 0: always). A flat's own door
    // (`keyed`) is locked at night and, by day, whenever nobody's in.
    float openFrom = 0.0f, openTo = 0.0f;
    bool keyed = false;
    bool locked = false;  // right now
    bool broken = false;  // kicked in: never locks or quite shuts again (saved)
    int strength = 3;     // kicks it takes
    int kicks = 0;        // taken so far
    std::string sign;     // what a closed shop's door says ("Kelly's Tap opens at 11 AM")
    glm::vec3 centre() const { return hinge + along * (width * 0.5f) + glm::vec3(0.0f, height * 0.5f, 0.0f); }
    // The leaf's frame now: x along the leaf from the hinge, y up, z its thickness.
    glm::mat3 rotation() const;
};

class InteriorSystem {
public:
    explicit InteriorSystem(const World& world);

    // The hour (0-24) the locks go by; set it before update().
    void setHour(float hour) { m_hour = hour; }
    // Makes the doors near the player solid (kinematic leaves that block and push).
    void setPhysics(redline::physics::PhysicsWorld* physics);
    int solidDoorCount() const { return int(m_bodies.size()); }
    // The lifts of the buildings round the player (step them before physics).
    LiftSet& lifts() { return m_lifts; }
    const LiftSet& lifts() const { return m_lifts; }

    // `people`: anyone else walking about who opens doors (feet positions).
    void update(const glm::vec3& playerFeet, float dt, const std::vector<glm::vec3>* people = nullptr);

    const std::vector<DoorLeaf>& doors() const { return m_doors; }
    // The catalogue furniture standing in those buildings (I2), world placed.
    const std::vector<Fitting>& furniture() const { return m_furniture; }
    // Each one's frame (its yaw, or however it was left after being knocked about; I10a).
    const std::vector<glm::mat3>& furnitureBasis() const { return m_furnitureBasis; }
    // A hand-built piece's moving parts (furniture()[i], furniture/FurnitureCatalog.h): how far open each is,
    // `rest` until someone has worked one. Kept by the piece's key, so a drawer left open stays open.
    const std::vector<float>* pieceOpen(size_t i, const std::vector<float>& rest) const;
    void setPieceOpen(size_t i, std::vector<float> open);
    uint64_t furnitureKey(size_t i) const { return i < m_furnitureKeys.size() ? m_furnitureKeys[i] : 0; }
    // The fixture kit's parts (kitchens, baths, laundry, lights; I3), world placed.
    struct KitInstance {
        Kit kit;
        glm::mat3 basis;
        glm::vec3 position;
        uint64_t key = 0; // which fitting of which block (I10a pieces)
    };
    const std::vector<KitInstance>& fixtures() const { return m_fixtures; }
    // What the households leave about (I4), world placed.
    struct PropInstance {
        Prop prop;
        glm::mat3 basis;
        glm::vec3 position;
        uint64_t key = 0; // which prop of which building (taken ones stay gone)
        int value = 0;    // dollars it's worth to you (cash, or what a fence pays)
        int count = 1;    // pills, cans
    };
    const std::vector<PropInstance>& props() const { return m_props; }
    // Something you could pocket in front of you, within arm's reach (I4c).
    const PropInstance* lootAt(const glm::vec3& feet, const glm::vec3& forward) const;
    // Takes it: it's gone for good. Returns it as it was.
    PropInstance take(const PropInstance& p);
    // A locked door right in front of you (within reach, facing it), or nullptr.
    const DoorLeaf* lockedDoorAt(const glm::vec3& feet, const glm::vec3& forward) const;
    // Kicks that door: true when it gives (it swings open and stays broken).
    struct Kick {
        bool broke = false;
        glm::vec3 at{0.0f};
        int left = 0;          // kicks still to go
        bool home = false;     // a flat's door (someone may be in)
    };
    Kick kick(const DoorLeaf& d);
    int brokenCount() const { return int(m_broken.size()); }

    // ---- For whatever breaks or burns the rooms (I10a, interiors/InteriorPieces.h) ----
    // Every loose thing round the player: furniture, kit fittings, clutter.
    std::vector<InteriorPiece> pieces() const;
    // Gone for good (smashed, burnt): not drawn, no collider. Saved.
    void markBroken(uint64_t key);
    bool isBroken(uint64_t key) const { return m_brokenPieces.count(key) > 0; }
    // Left somewhere else (knocked over, thrown): `basis` its axes, `position` its model origin
    // (furniture and clutter: the middle of its base; kit: as placed). Saved.
    void setPieceTransform(uint64_t key, const glm::mat3& basis, const glm::vec3& position);
    // The buildings round the player, their plans and frames (rooms, doors, stairs).
    std::vector<const PlacedPlan*> buildings() const;
    int pieceBodyCount() const { return int(m_pieceBodies.size()); }
    int takenCount() const { return int(m_taken.size()); }
    // Work out new blocks on a worker thread as you walk (the game); tests leave it off.
    void streamInBackground(bool on) { m_background = on; }
    bool busy() const { return m_job.valid() || !m_pending.empty(); }
    ~InteriorSystem();
    void save(std::ostream& f) const;
    bool loadLine(const std::string& line);
    // The building the player is in, the floor and room (nullptr / -1: outside).
    const PlacedPlan* inside() const { return m_inside >= 0 ? &m_near[size_t(m_inside)].pp : nullptr; }
    int floor() const { return m_floor; }
    int room() const { return m_room; }
    // "2R, kitchen" or "Lobby": where the player is, in words ("" outside).
    std::string whereText() const;

    // Rooms near `around` to light as indoors: the floor the player's on and
    // the ones above and below first, then the nearest buildings' ground floors.
    void litRooms(const glm::vec3& around, float reach, std::vector<redline::Bounds>& out) const;
    // The same rooms with their light's colour (warm 2700 K in homes, 3500-4000 K in
    // offices and shops, dimmer at night when the lamps carry it), and the
    // lamps of the fittings near `around` as local lights (I3).
    // Where people are asleep (Occupants.h): the lamps and ceiling lights round them stay off.
    void setSleepers(std::vector<glm::vec3> beds) { m_sleepers = std::move(beds); }
    bool nearSleeper(const glm::vec3& p, float reach) const;
    // Nobody's paying the electric (I11b): an empty flat or shop, a derelict or burnt-out
    // building. Its lamps stay dark.
    bool unpowered(const glm::vec3& p) const;
    // Either: draw that lamp switched off.
    bool lightsOut(const glm::vec3& p) const { return nearSleeper(p, 4.2f) || unpowered(p); }
    struct LitRoom {
        redline::Bounds box;
        glm::vec3 light;
    };
    void roomLighting(const glm::vec3& around, float reach, float night, std::vector<LitRoom>& rooms,
                      std::vector<redline::LocalLight>& lamps) const;

    // The plans of the buildings round a point (within `reach` metres), for tests and tools.
    int nearCount() const { return int(m_near.size()); }

    // The n-th building with a real interior, counting out from the middle of
    // Shy Town (dev flag --interior N). False if there are fewer.
    static bool find(const World& world, int n, PlacedPlan& out);
    // Just inside its street door, facing in, and the floor's height there (world).
    static glm::vec3 entry(const PlacedPlan& pp, int floor, float& yawDegrees);

    // Where people can be in the generated buildings of a block (I10b): every
    // spot (beds, seats, desks, counters) placed in the world, and the homes.
    struct PlacedSpot {
        Spot spot;
        glm::vec3 feet{0.0f}; // lying: the pelvis's point on the mattress top
        float yaw = 0.0f;     // radians, 0 = facing +Z
        int building = 0;     // index into the block's buildings
        glm::vec3 piece{0.0f}; // the piece's footprint centre (a bed: on the mattress top)
        // Work posts: the hours someone is always there (a shop's opening hours, a lobby's
        // front desk), whoever the census sends; open < 0: only when a worker comes in.
        float open = -1.0f, close = -1.0f;
        std::string place; // the shop's name ("Kelly's Tap"), the lobby's building
        int business = -1; // customer seats: the shop's trade (a Business)
    };
    struct PeoplePlaces {
        int bx = 0, bz = 0;
        std::vector<PlacedSpot> spots;
        std::vector<HomeSlot> homes;
        std::vector<int> posts;          // indices into spots: the work posts, in order
        std::vector<uint64_t> buildings; // each building's lot seed
        std::vector<std::string> unitLabels; // per home slot: "2R", "3B"...
    };
    // The blocks round the player that are built (the centre one first).
    std::vector<std::shared_ptr<const PeoplePlaces>> peoplePlaces() const;
    // Worked out for one block (tests; the game uses the cached ones).
    static PeoplePlaces placesFor(const World& world, int bx, int bz);

    // ---- Rooms and portals (I11a, interiors/Portals.h) ----
    // Works out what the camera can see from where it stands: when it's inside one of
    // the generated buildings, the rooms seen through its doors, stair wells and
    // windows, and whether (and where) the outside shows. Call once a frame, after update().
    void see(const glm::vec3& eye, const glm::mat4& viewProj);
    // The camera's in one of the buildings (culling applies).
    bool viewInside() const { return m_viewBuilding >= 0; }
    const PortalView& view() const { return m_view; }
    // The building the camera is in (see()), its planned volume; nullptr when not in a room.
    const redline::Bounds* viewBuildingBox() const;
    // Something at `p` the camera can't possibly see: in a room of the camera's
    // building that no portal shows, or outside it when no window or open door does;
    // or, with the camera outside, in a room of a near building that none of its
    // windows or open doors on screen shows (portals P3). REDLINE_NO_PORTALS_OUTSIDE=1
    // turns that last part off.
    bool hiddenFromView(const glm::vec3& p) const;
    // The walls, floors and ceilings round the rooms seen, for the occlusion buffer.
    void viewOccluders(const glm::vec3& eye, size_t maxBoxes, std::vector<redline::OccluderBox>& out) const;

    static constexpr float kReach = 60.0f;     // buildings this close have their doors
    static constexpr float kOpenRange = 1.7f;  // a door opens for someone this close

private:
    struct Building {
        PlacedPlan pp;
        size_t firstDoor = 0, doorCount = 0;
        std::shared_ptr<const PortalGraph> portals; // rooms and the openings between them (I11a)
    };
    int m_viewBuilding = -1; // the building the camera is in (index into m_near), -1: none
    PortalView m_view;
    // Portals P3: with the camera outside, per near building (index as m_near) the rooms its
    // windows and open doors on screen show; an empty `seen`: not worked out (nothing hidden).
    std::vector<PortalView> m_outViews;
    static constexpr float kOutsideViewReach = 40.0f; // buildings this close (the contents are drawn within 32 m)
    const World& m_world;
    std::vector<Building> m_near;
    std::vector<glm::vec3> m_sleepers;
    std::vector<DoorLeaf> m_doors;
    std::vector<Fitting> m_furniture;
    std::vector<uint64_t> m_furnitureKeys;
    std::unordered_map<uint64_t, std::vector<float>> m_pieceOpen;
    std::vector<glm::mat3> m_furnitureBasis;
    std::vector<KitInstance> m_fixtures;
    std::set<uint64_t> m_brokenPieces;
    struct Moved {
        glm::mat3 basis;
        glm::vec3 position;
    };
    std::map<uint64_t, Moved> m_moved;
    std::map<uint64_t, uint32_t> m_pieceBodies; // solid pieces near the player -> their bodies
    void updatePieceBodies(const glm::vec3& feet);
    std::vector<PropInstance> m_props;
    std::set<uint64_t> m_taken;
    std::set<uint64_t> m_broken;          // door looks kicked in
    float m_hour = 12.0f;
    redline::physics::PhysicsWorld* m_physics = nullptr;
    std::map<uint64_t, uint32_t> m_bodies;
    LiftSet m_lifts; // door look -> its kinematic body (JPH::BodyID's value)
    void updateLocks();
    void updateBodies(const glm::vec3& feet, float dt);
    void dropBodies();
    int m_bx = -1 << 20, m_bz = -1 << 20;
    int m_inside = -1, m_floor = -1, m_room = -1;
    // Each block's buildings, doors, furniture and clutter, worked out once (I5).
    struct BlockContents {
        std::vector<Building> near;
        std::vector<DoorLeaf> doors;
        std::vector<Fitting> furniture;
        std::vector<uint64_t> furnitureKeys;
        std::vector<KitInstance> fixtures;
        std::vector<PropInstance> props;
        PeoplePlaces people;
    };
    static std::shared_ptr<const BlockContents> buildBlock(const World& world, int bx, int bz);
    std::map<std::pair<int, int>, std::shared_ptr<const BlockContents>> m_cache;
    std::vector<std::pair<int, int>> m_pending;
    std::future<std::shared_ptr<const BlockContents>> m_job;
    std::pair<int, int> m_jobBlock{0, 0};
    bool m_background = false;
    void gather(int bx, int bz);
    void startJob();
    void pollJob();
    void assemble();
};

// The leaf's look: a wood or painted panel door, the street door glazed,
// handles, a kick plate. Built at its real size about its hinge (x along,
// y up, z through it, centred).
redline::MeshData doorLeafMesh(const DoorLeaf& leaf);

} // namespace sandbox::interiors
