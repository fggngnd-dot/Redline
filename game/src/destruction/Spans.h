#pragma once
// Bridges and the El coming down (destruction milestone 7).
//
// The grid's bridges are steel plate-girder decks one road strip long (64 m
// between the junction squares at either end); the El is a riveted steel
// viaduct over the street: plate girders under the two tracks, resting on
// cross girders that sit on pairs of columns at the kerbs (a "bent") every
// 16 m. Each strip of either is a span here, and spans take damage:
//
//   * blasts: steel takes a charge close in (the Army's steel-cutting rule
//     of thumb wants a few kg of contact charge per member) and shrugs off
//     overpressure far out. Damage is the charge over what the member needs,
//     falling off with the cube of distance in charge-scaled metres; a fuel
//     fireball counts for a sixth of its TNT equivalent against steel. Two
//     sticky bombs on one El column cut it, a car bomb on a bridge deck drops
//     the deck, a rocket into a column does a third of a column;
//   * trucks and buses into an El column: impact energy over ~1.2 MJ (a
//     loaded semi at 45 mph; a car at 70 mph does a third).
//
// A bent that fails takes the spans either side of it: they drop at that
// end and swing down on their seats at the far bents (hinges), then come off
// them when they land, as viaduct spans do. A bridge deck breaks at the
// blast: two halves hinged at the abutments fold into the river in a V, or,
// hit near one end, the whole deck drops off that end. Steel groans first
// (damage past half), rivets and girders snap, pieces land with dust and
// splash. Pieces are moving Jolt bodies while they fall (cars on the deck
// ride it down, cars under the El are crushed), then lie as static ruins:
// saved, closed to traffic, and cleared and rebuilt by construction/
// (SiteKind::Span). World::setSpanState tells the city's meshes, collision
// and traffic about it.

#include "destruction/DestructionSystem.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Constraints/Constraint.h>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <functional>
#include <iosfwd>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sandbox {
class World;
class PedestrianSystem;
} // namespace sandbox

namespace sandbox::destruction {

// One piece of a fallen span, in the strip's frame: X along the strip (from
// its middle), Z across it, Y up from street level.
struct SpanPiece {
    enum class Kind : uint8_t {
        Deck,        // a bridge deck length [a0, a1]: slab, three girders, parapets
        ElSpan,      // an El span [a0, a1]: four plate girders, bracing, ties and rails (and platforms at a station)
        Column,      // an El column (box `half`)
        CrossGirder, // the girder across the street on top of a bent
        Chunk,       // a lump of deck concrete or a length of rail (box `half`)
    };
    Kind kind = Kind::Chunk;
    float a0 = 0.0f, a1 = 0.0f; // along the strip (Deck, ElSpan)
    float deck = 0.0f;          // the deck's top (Deck)
    glm::vec3 half{0.5f};       // Column, CrossGirder, Chunk
    bool station = false;       // an El span with platforms
    bool rail = false;          // a Chunk that's a length of rail (steel, not concrete)
    int brokeAt = 0;            // which end tore off (-1 low a, +1 high a, 0 none, 2 both)
    glm::vec3 position{0.0f};   // where its body is now (world)
    glm::quat rotation{1, 0, 0, 0};
    float mass = 0.0f;
    // While falling:
    JPH::BodyID body;
    JPH::Ref<JPH::Constraint> hinge;
    glm::vec3 hingeAt{0.0f}; // world
    bool keepHinge = false;  // stays hung on its seat (one half of a V)
    float still = 0.0f;      // seconds it's been barely moving
    float lastVy = 0.0f;
    bool landed = false;
};

struct Span {
    uint64_t id = 0; // spanId(axis, line, i)
    int axis = 0, line = 0, i = 0;
    glm::vec2 lo{0.0f}, hi{0.0f}; // the strip
    bool bridge = false;          // a bridge deck (RoadKind::Bridge)
    bool el = false;              // the El runs over it
    float deck = 0.0f;            // the bridge deck's top (0 in the city)
    float bed = 0.0f;             // the ground or river bed under the middle
    bool overWater = false;
    enum class State : uint8_t { Standing, Falling, Down, Cleared } state = State::Standing;
    float deckDamage = 0.0f;       // 0..1 (the deck goes at 1)
    float bentDamage[4] = {0, 0, 0, 0};
    uint8_t bentsDown = 0;         // the El's bents down (bit k)
    bool deckDown = false;         // the bridge deck has fallen
    bool stale = false;            // the city's collision here still has what fell (rebuilding)
    float t = 0.0f;                // seconds since it started falling
    float groanQuiet = 0.0f;
    uint32_t version = 1;          // bumps when what's drawn changes
    std::vector<SpanPiece> pieces;
    std::vector<JPH::BodyID> ruins; // static bodies once it's down

    glm::vec2 centre() const { return (lo + hi) * 0.5f; }
    float length() const { return axis == 0 ? hi.x - lo.x : hi.y - lo.y; }
    glm::quat frame() const;                      // strip frame to world
    glm::vec3 toWorld(const glm::vec3& l) const;  // strip frame point to world
    glm::vec3 toLocal(const glm::vec3& w) const;
};

uint64_t spanId(int axis, int line, int i);

class SpanSystem {
public:
    SpanSystem(redline::physics::PhysicsWorld& physics, std::shared_ptr<const World> world);
    ~SpanSystem();

    // An opening (bascule) bridge's deck went down: the game breaks its two
    // moving leaves (infra::BridgeSystem::breakLeaf). Argument: the index in
    // World::movableBridges().
    std::function<void(int)> onBasculeDown;

    // Spans that have taken damage, are falling, down or being rebuilt.
    const std::vector<Span>& spans() const { return m_spans; }
    const Span* span(uint64_t id) const;

    // A blast of `tntKg` (TNT equivalent; a fuel fireball passes highExplosive = false).
    // Returns how many spans it brought down.
    int blast(const glm::vec3& centre, float tntKg, bool highExplosive);
    // Something drove into the city at `point` (a CrashEvent): El columns take the blow.
    // Returns true if it brought a bent down.
    bool carImpact(const glm::vec3& point, float speed, float mass, const glm::vec3& direction);
    // Dev / tests / --span-collapse: bring down the nearest bridge deck or El bent within
    // `reach` m of `at`. bridge: true for a deck, false for the El. Its name, or empty.
    std::string bringDownNearest(const glm::vec3& at, float reach, bool bridge);
    // The nearest standing bridge deck / El strip, for the checks: false if none within reach.
    bool nearestStrip(const glm::vec3& at, float reach, bool bridge, int& axis, int& line, int& i) const;

    // Falls on: people/playerPos as for DestructionSystem::step.
    void step(float dt, PedestrianSystem* people, const glm::vec3& playerPos, float& playerDamage, glm::vec3& playerPush);
    std::vector<DestructionEvent> takeEvents() { return std::exchange(m_events, {}); }
    std::vector<redline::ChunkCoord> takeChunkRebuilds() { return std::exchange(m_rebuilds, {}); }
    // Messages for the player ("The bridge is coming down!").
    std::vector<std::pair<glm::vec3, std::string>> takeMessages() { return std::exchange(m_messages, {}); }

    // Construction: the wreck hauled out (Cleared), then the span back (restore).
    void clearRuin(uint64_t id);
    void restore(uint64_t id);

    // Is the city's collision for this chunk still being rebuilt? (Simulation: CollisionStreamer::rebuilding.)
    std::function<bool(redline::ChunkCoord)> collisionPending;

    // Contacts between falling pieces and the city's (stale) static deck or El around them.
    bool allowContact(const JPH::Body& a, const JPH::Body& b, const glm::vec3& point) const;

    // Saves: "span <axis> <line> <i> <state> <bents> <pieces...>" for every span that isn't standing.
    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);
    void clear(); // everything standing again

    // What the members take (kg TNT equivalent in contact) and how blows add up.
    static constexpr float kDeckNeedsKg = 3.1f;    // a bridge deck: ~4 sticky bombs, a car bomb at once
    static constexpr float kColumnNeedsKg = 2.0f;  // an El column: 2 sticky bombs
    static constexpr float kFuelAgainstSteel = 0.16f;
    static constexpr float kImpactShrugJ = 0.25e6f; // an El column shrugs off a car at city speed
    static constexpr float kImpactFailJ = 1.2e6f;
    static constexpr float kMaxPieceKg = 120000.0f; // (for the solver: still nothing a car can stop)

private:
    Span& touch(int axis, int line, int i);
    Span* find(uint64_t id);
    void collapseDeck(Span& s, float breakAlong);
    void collapseBents(Span& s, uint8_t newBents, const glm::vec3& from, const glm::vec3& push);
    void addPiece(Span& s, SpanPiece p, const glm::vec3& velocity, const glm::vec3& spin);
    void hingePiece(Span& s, SpanPiece& p, float hingeAlong, float hingeY);
    void settle(Span& s);
    void dropBodies(Span& s);
    void publish(const Span& s); // the strip's World state + a chunk rebuild
    JPH::Ref<JPH::Shape> shapeFor(const SpanPiece& p) const;
    float bedUnder(const Span& s, glm::vec2 at) const;
    std::vector<redline::ChunkCoord> chunksOf(const Span& s) const;

    redline::physics::PhysicsWorld& m_physics;
    std::shared_ptr<const World> m_world;
    std::vector<Span> m_spans;
    std::vector<DestructionEvent> m_events;
    std::vector<redline::ChunkCoord> m_rebuilds;
    std::vector<std::pair<glm::vec3, std::string>> m_messages; // where, what
    std::vector<uint8_t> m_isPiece; // by body index
    uint64_t m_seed = 0x5BA25EEDull;
};

// Draws the pieces (falling and in ruins).
class SpansView {
public:
    void draw(const SpanSystem& system, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out);
    void clear();
    // A piece's geometry about its body origin (tests: no renderer needed).
    static redline::MeshData pieceMesh(const SpanPiece& p);

private:
    struct Cached {
        uint64_t id = 0;
        uint32_t version = 0;
        std::vector<std::unique_ptr<redline::Mesh>> meshes;
    };
    std::vector<Cached> m_cache;
};

} // namespace sandbox::destruction
