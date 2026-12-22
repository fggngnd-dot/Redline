#pragma once
// Birds and snakes: the rest of Kaskaw's wild things. Pure data (Wildlife.cpp
// moves them, AnimalMeshes.cpp draws them).
//
// Birds fly in flocks and land where their kind would: geese and ducks on
// fields and water, herons and cranes wading at the edge, turkeys and
// pheasants walking the field edges (and bursting up when flushed), hawks,
// eagles and vultures circling on thermals. Big Ernie's escapees fly (or
// run) in the back country: macaws, flamingos, pelicans, condors, peafowl
// and ostriches.
//
// Snakes slither through the grass, coil and rattle (or raise a hood) when
// you come close, and strike if you keep coming.

#include <glm/vec3.hpp>

#include <cstdint>

namespace sandbox::wildlife {

// The first three are the original kinds (saves and hunting code name them).
enum class BirdKind : uint8_t {
    Crow, Goose, Hawk,
    BaldEagle, Vulture, Mallard, Heron, Crane, Turkey, Pheasant, Owl, Gull, Parakeet, Cardinal,
    // Big Ernie's escapees.
    Macaw, Flamingo, Pelican, Condor, Peafowl, Ostrich,
    Count
};
constexpr int kBirdKindCount = int(BirdKind::Count);

enum class Beak : uint8_t { Short, Hook, Flat, Spear, Pouch, Bent, Parrot };

struct BirdInfo {
    BirdKind kind = BirdKind::Crow;
    const char* name = "";
    float size = 0.4f;            // body length, metres
    glm::vec3 body{0.1f}, belly{0.1f}, head{0.1f}, wing{0.1f}, wingTip{0.1f}, beakColour{0.2f}, legColour{0.2f}, tail{0.1f};
    float neck = 0.1f;            // neck length, metres
    float beakLength = 0.04f;
    Beak beak = Beak::Short;
    float legLength = 0.0f;       // 0: legs tucked away out of sight
    float tailLength = 0.12f;
    bool fanTail = false;         // a turkey's or peacock's train
    bool crest = false;
    bool wattle = false;
    float span = 0.5f, chord = 0.18f; // one wing, metres
    int flockMin = 1, flockMax = 1;
    float cruise = 11.0f;         // m/s
    float flapRate = 4.0f;        // beats a second
    bool soars = false;           // circles on thermals, barely flapping
    bool ground = false;          // lives on the ground, walking (flushes up, or runs)
    bool flightless = false;      // never flies (an ostrich runs instead)
    bool wader = false;           // stands in the shallows
    bool water = false;           // lands on or by water
    float forest = 0.3f, open = 0.7f, mountains = 0.2f, wet = 0.2f; // where it's found
    float weight = 0.3f;          // how common
    bool exotic = false;          // back country only
    int value = 2;                // dollars (feathers or the bird dressed)
    bool food = false;            // a game bird: sold dressed
    bool protectedBird = false;   // illegal to take
    int seasonFrom = 0, seasonTo = 0; // days of the year it's in season (0: any time, if not protected)
};

const BirdInfo& birdInfo(BirdKind kind);
inline const char* birdName(BirdKind kind) { return birdInfo(kind).name; }

enum class SnakeKind : uint8_t { TimberRattler, Copperhead, Cottonmouth, RatSnake, Python, Cobra,
                                 MonocledCobra, // Springfield, 1953 (springfield/Calendar.h): never wild here
                                 Count };
constexpr int kSnakeKindCount = int(SnakeKind::Count);
enum class SnakeMarks : uint8_t { Plain, Bands, Blotches, Hourglass, Saddles };

struct SnakeInfo {
    const char* name = "";
    float length = 1.0f;          // metres
    float girth = 0.03f;          // body radius at its thickest
    glm::vec3 base{0.3f}, mark{0.1f}, belly{0.6f}, head{0.3f};
    SnakeMarks marks = SnakeMarks::Plain;
    float speed = 1.2f;           // m/s slithering (flees a little faster)
    bool venomous = false;
    float bite = 6.0f;            // damage of a strike
    float venom = 0.0f;           // damage over the next half minute
    bool rattle = false;
    bool hood = false;            // rears up and spreads a hood
    bool monocle = false;         // a pale ring on the back of it
    bool constrictor = false;
    float forest = 0.5f, open = 0.5f, mountains = 0.2f, wet = 0.2f;
    float weight = 0.3f;
    bool exotic = false;
    int value = 10;               // the skin
};

const SnakeInfo& snakeInfo(SnakeKind kind);
inline const char* snakeName(SnakeKind kind) { return snakeInfo(kind).name; }

} // namespace sandbox::wildlife
