#pragma once
// The Collection: Shy Town's one-off cars, kept in the east cob of Marina
// Pity ("the Corncobs", buildings/MarinaPity). Every car has its own bay with
// a plaque on a post at the lane side (its name and year), and its story
// shows when you stand by it.
//
//   * A car you haven't found yet sits in its bay as a shape under a dust
//     cover: you can see something belongs there, not what.
//   * Each one waits somewhere in Shy Town, parked at a kerb. Drive it into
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
    glm::vec2 hideout;   // map units: roughly where in Shy Town it waits to be found
    int turn, bay;       // its bay in the east cob
    // Waits under a dust cover in the gateway of a fenced yard in an old industrial block (out of sight of the
    // streets), not at a kerb: the Tangle Taxi, the one checkered cab of its kind (vvslov, 12-23: the Metro Cab
    // is the everyday cab, this is the rarity). Its own shut cab garage is for the buildings thread later.
    bool backLot = false;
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
// Where it waits to be found: a kerb spot on a street near its hideout (road
// level), and its yaw. False if there's no street near (shouldn't happen).
bool collectionHideout(const World& world, const OneOff& car, glm::vec3& at, float& yaw);
// A back-lot car's yard gateway near its hideout (OneOff::backLot), or false.
bool collectionBackLot(const World& world, const OneOff& car, glm::vec3& at, float& yaw);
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
