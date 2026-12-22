#pragma once
// Everything solid round the player on a planet: the ground under their feet,
// tree trunks and boulders, ships' hulls, and buildings that break. Buildings
// are Redline's bond graphs (game/src/destruction): cut into chunks held
// together by their contacts, so blowing out what holds a roof up brings the
// roof down.
#include "Flora.h"

#include "destruction/Structure.h"

#include <future>

#include <redline/physics/CharacterController.h>
#include <redline/physics/PhysicsWorld.h>

namespace farwake {

// A building (a base, a ruin, a cave's roof) standing on a planet.
struct Building {
    uint64_t id = 0;
    glm::dvec3 at{0.0};  // its floor's middle, from the planet's centre
    glm::dmat3 axes{1.0};
    bool base = false;   // the player's own
    sandbox::destruction::StructureSpec spec;
    std::unique_ptr<sandbox::destruction::Structure> structure;
    std::string state;   // what stands, when it is not in memory
    bool dirty = true;   // needs its mesh (and bodies, if it has any) made again
    bool solid = false;  // has bodies
    std::shared_ptr<redline::Mesh> mesh;
    std::vector<JPH::BodyID> bodies;
    std::future<std::unique_ptr<sandbox::destruction::Structure>> coming; // being cut up on another thread
    glm::vec3 toLocal(const glm::dvec3& p) const { return glm::vec3(glm::transpose(axes) * (p - at)); }
    glm::dvec3 toPlanet(const glm::vec3& p) const { return at + axes * glm::dvec3(p); }
    void wake();         // makes the structure from the spec and state
    void rebuildFrom();  // after adding elements: keeps what stands
};

struct FallNote { // something to hear, see and be crushed by
    enum Kind { Smash, Fall, Snap, Creak } kind = Smash;
    glm::dvec3 at{0.0}; // from the planet's centre
    float size = 1.0f;
    glm::vec3 color{0.6f};
};

class Solids {
public:
    Solids(const Globe& globe, const Frame& frame);
    ~Solids();
    void reanchor(const Frame& frame);
    // Keeps ground, trunks and buildings solid round a point (frame metres).
    void around(const glm::vec3& at, const Flora& flora, const std::unordered_set<uint64_t>& gone);
    void wakeBuildings(const glm::vec3& at, bool solid); // near a point: worth seeing, and worth bumping into
    void groundChanged(const glm::dvec3& at, float radius); // from the planet's centre
    void step(float dt);
    redline::physics::PhysicsWorld& world() { return *m_world; }
    redline::physics::CharacterController& walker() { return *m_walker; }

    Building& add(std::unique_ptr<Building> b);
    std::vector<std::unique_ptr<Building>>& buildings() { return m_buildings; }
    // Sets off a charge (kg of TNT) at a point from the planet's centre. Returns chunks knocked out.
    int blast(const glm::dvec3& at, float tntKg);
    void shot(const glm::dvec3& at, const glm::vec3& dir, float energy); // a bolt hitting a building
    std::vector<FallNote> takeNotes();
    // Boxes that move with something (a landed ship): replaces the last ones for this key.
    void setBoxes(int key, const glm::dvec3& at, const glm::dmat3& axes, const std::vector<std::pair<glm::vec3, glm::vec3>>& boxes);
    void draw(const glm::vec3& eye, std::vector<redline::MeshInstance>& out) const;
    // A ray against everything solid (frame metres).
    redline::physics::RayHit ray(const glm::vec3& from, const glm::vec3& to) const { return m_world->castBullet(from, to); }
    Building* buildingAt(const glm::dvec3& at, float slack = 1.0f);

private:
    struct Tile { JPH::BodyID body; glm::ivec2 cell; };
    struct Debris {
        JPH::BodyID body;
        std::shared_ptr<redline::Mesh> mesh;
        float age = 0.0f, size = 1.0f;
        glm::vec3 color{0.6f};
        bool landed = false;
    };
    struct Prop { JPH::BodyID body; uint64_t id; };
    void tile(const glm::ivec2& c);
    void embody(Building& b);
    void refresh(Building& b);
    void drop(Building& b, const std::vector<int>& chunks, const glm::vec3& velocity);
    void clearBodies();
    const Globe& m_globe;
    Frame m_frame;
    std::unique_ptr<redline::physics::PhysicsWorld> m_world;
    std::unique_ptr<redline::physics::CharacterController> m_walker;
    std::vector<Tile> m_tiles;
    std::vector<Debris> m_debris;
    std::vector<Prop> m_props;
    glm::vec3 m_propsAt{1e9f};
    std::vector<std::unique_ptr<Building>> m_buildings;
    std::map<int, std::vector<JPH::BodyID>> m_boxes;
    std::vector<FallNote> m_notes;
    float m_left = 0.0f;
};

// Mesh of some chunks, in the building's own axes, moved by -origin.
redline::MeshData chunkMesh(const sandbox::destruction::Structure& s, const std::vector<int>& chunks, const glm::vec3& origin);

} // namespace farwake
