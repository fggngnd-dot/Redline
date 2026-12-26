#pragma once
// The Collection: Shy Town's one-off cars, kept in the east cob of Marina
// Pity ("the Corncobs", buildings/MarinaPity). Every car has its own bay with
// a plaque on a post at the lane side (its name and year), and its story
// shows when you stand by it.
//
//   * A car you haven't found yet sits in its bay as a shape under a dust
//     cover: you can see something belongs there, not what.
//   * Each one waits at its own fixed spot in Shy Town (OneOff::Spot): at a kerb,
//     outside a landmark, in a fenced yard or in a garage with its door open. Drive it into
//     Marina Towers and it's yours: it joins The Collection (a story flag,
//     "collection.<id>", so it's kept in the save), and from then on it's
//     parked in its bay whenever you come by. Take it out for a drive: it's
//     back in its bay the next time you visit.
//
// The cars are catalogue models named by slug (the cars thread's carSlug():
// make and model lowercased, spaces and dashes as one dash). Until the cars
// overhaul builds the real one-offs (its "One-offs" class, V5) each entry
// borrows a roster model in its own paint; then only the slug changes.

#include "World.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <cstdint>
#include <string>
#include <vector>

namespace redline { class MeshBuilder; }
namespace sandbox {
class Simulation;
struct CarDesign;
namespace story { class StoryState; }
} // namespace sandbox

namespace sandbox::buildings {

struct OneOff {
    const char* id;      // save key: "collection.<id>"
    const char* plaque;  // the plaque's lettering (also a landmark sign: Signs.cpp)
    const char* name;    // "The Widowmaker"
    const char* maker;   // the coachbuilder or factory (parody)
    int year;
    const char* story;   // shown beside the car
    const char* slug;    // catalogue model (placeholder until the one-off is modelled)
    glm::vec3 paint;     // sRGB
    bool metallic;
    glm::vec2 hideout;   // map units: roughly where in Shy Town it waits to be found (its spot's anchor)
    int turn, bay;       // its bay in the east cob
    // Its one fixed spot (vvslov 12-26: one spawn each, the first unique cars you collect and keep):
    //   Kerb      parked at a kerb on a street near the hideout, nose with the traffic
    //   Landmark  at the kerb outside a modelled landmark or place (the hideout is that place's map point)
    //   Yard      in the gateway of a fenced yard in the Stockyards or Steel Harbor, under a dust cover
    //   Garage    inside a garage on a street, its roll-up door open (World draws the door up and the room
    //             behind it: buildings/Collection's collectionGarageSide), maybe under a dust cover
    // No two share a street, a yard or a building.
    enum class Spot : uint8_t { Kerb, Landmark, Yard, Garage };
    Spot spot = Spot::Kerb;
    // A readable clue at the spot where the story's place isn't a modelled building: a sign on a post at the
    // back of the sidewalk (kerb), on the yard's gate post, or over the garage door. nullptr: none (the place
    // is there to see, or the story says it sits in plain sight).
    const char* clue = nullptr;
    bool covered = false; // waits under a dust cover until you walk up to it (yards always)
};

// Every one-off, in plaque order.
const std::vector<OneOff>& collection();

// "Hoshida" + "Serene" -> "toyoyo-calmly" (the cars thread's carSlug rule).
std::string slugOf(const std::string& make, const std::string& model);
std::string slugOf(const CarDesign& design);
// The catalogue index for a slug, or -1.
int catalogueIndex(const std::string& slug);
// The car to spawn: its own design once the cars roster has it (slug of maker + name, e.g.
// "holloway-coachworks-the-widowmaker"), until then the stand-in roster model in slug.
int collectionModel(const OneOff& car);

// Where its bay is (floor middle, nose out) and its yaw.
glm::vec3 collectionBay(const World& world, const OneOff& car, float* yaw = nullptr);
// The plaque on its post at the lane side of the bay: the panel's centre and
// the way it faces (toward the lane).
glm::vec3 collectionPlaque(const World& world, const OneOff& car, glm::vec3* facing = nullptr);
// Where it waits to be found (its OneOff::Spot, worked out once per world; road, yard or garage floor level)
// and its yaw. False if no spot of its kind was found (shouldn't happen in Shy Town).
bool collectionHideout(const World& world, const OneOff& car, glm::vec3& at, float& yaw);

// A car's spot as found in the world.
struct CollectionSpot {
    bool found = false;
    glm::vec3 at{0.0f};  // where the car stands (its middle, on the ground)
    float yaw = 0.0f;    // nose
    int bx = 0, bz = 0;  // the block it belongs to (kerb: the block beside it; yard/garage: the lot's)
    uint64_t lot = 0;    // yard/garage: the lot's seed
    int side = -1;       // garage: the lot side with the door (0 -Z, 1 +Z, 2 -X, 3 +X, as Lot::facing)
    float depth = 0.0f;  // garage: how deep its room goes
    glm::vec2 door{0.0f}; // garage: the middle of its door, on the wall
    glm::vec3 sign{0.0f}, signFacing{0.0f}; // the clue's panel centre and the way it faces (OneOff::clue)
    bool signOnWall = false; // over a garage door (no post)
};
// Every car's spot, in collection() order.
const std::vector<CollectionSpot>& collectionSpots(const World& world);
// A collection garage's door side for a lot (-1: not one). For World's buildings: the door is drawn open and
// centred on that side, with the room behind it. Filled by collectionSpots() (the chunk builder asks first).
int collectionGarageSide(uint64_t lotSeed, float* depth = nullptr, glm::vec2* door = nullptr);
// Is p (within radius) where a Collection car waits or drives out from (its stretch of kerb, a garage's or a yard's
// way out to the street)? Parked cars keep off all of them, street furniture off the ways out (kerbs false).
bool collectionKeepsClear(const World& world, glm::vec2 p, float radius = 0.0f, bool kerbs = true);
// The clue signs and posts standing in a block (for the block's chunk, collision included).
void collectionDressing(redline::MeshBuilder& mb, const World& world, int bx, int bz);

// Inside Marina Towers' site (where a delivered car counts).
bool inMarinaPity(const World& world, const glm::vec3& p);

std::string collectionKey(const OneOff& car);
bool collectionFound(const story::StoryState& story, const OneOff& car);
int collectionFoundCount(const story::StoryState& story);

// Keeps the found cars in their bays and the unfound ones waiting at their
// kerbs, and notices a delivery.
class CollectionSystem {
public:
    explicit CollectionSystem(const World& world);

    // Each frame (or step). `messages` gets what the player should be told.
    void update(Simulation& sim, story::StoryState& story, std::vector<std::string>& messages);
    // Forget every car it spawned (a load or a teleport cleared the cars).
    void reset();

    // The car in its bay (0: none), the car waiting at its kerb (0: none).
    uint32_t bayCar(size_t i) const { return m_slots[i].bay; }
    uint32_t wildCar(size_t i) const { return m_slots[i].wild; }
    // The entry whose bay you're standing by (-1: none), for the plaque text.
    int nearBay(const glm::vec3& p) const;

    static constexpr float kBayRange = 110.0f;     // found cars stand in their bays inside this
    static constexpr float kHideoutRange = 120.0f; // an unfound car is put at its kerb inside this

private:
    struct Slot {
        uint32_t bay = 0;   // in its bay
        uint32_t out = 0;   // taken out of its bay (left to the car system until it's gone)
        uint32_t wild = 0;  // at its hideout / being delivered
        bool delivered = false;
    };
    const World& m_world;
    std::vector<Slot> m_slots;
    std::vector<glm::vec3> m_bays;
    std::vector<float> m_bayYaw;
};

} // namespace sandbox::buildings
