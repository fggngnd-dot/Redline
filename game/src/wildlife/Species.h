#pragma once
// Every kind of animal in Kaskaw's wild country: how big it is, what it
// looks like, how it moves, where it lives, how it behaves, and what its
// pelt is worth. Pure data, no geometry (AnimalBody.cpp builds the bodies
// from these numbers).
//
// Sizes are real ones: a whitetail buck stands about a metre at the
// shoulder, a bull elk 1.5 m, a black bear 0.9 m on all fours.

#include <glm/vec3.hpp>

#include <array>
#include <cstdint>

namespace sandbox::wildlife {

enum class SpeciesId : uint8_t {
    Whitetail, // deer: the most common big game, in woods and field edges
    Elk,       // big herds on the mountain meadows
    Wolf,      // packs in the mountains: hunt elk and deer, and you if you're careless
    Coyote,    // farm country and woods, alone or in pairs
    BlackBear, // woods and mountains; mostly avoids people, but not always
    RedFox,    // field edges
    Cottontail,// rabbits: everywhere there's grass
    Boar,      // feral hogs in the river bottoms; charge when cornered
    Count
};
constexpr int kSpeciesCount = int(SpeciesId::Count);

enum class Temperament : uint8_t {
    Prey,     // runs from anything that scares it
    Skittish, // small predator: runs from people, hunts small things
    Predator, // hunts prey animals; may attack the player
    Defensive,// stands its ground and charges if pushed (boar, bear with cubs)
};

enum class Gait : uint8_t { Walk, Trot, Gallop, Bound };

// What the coat looks like: colours from the spine down to the belly, plus markings.
struct Coat {
    glm::vec3 back, side, belly;  // sRGB
    glm::vec3 muzzle, legs;       // nose/face and lower legs
    glm::vec3 tailTop, tailUnder; // a whitetail's flag is white underneath
    float speckle = 0.06f;        // how much the fur colour varies from hair to hair
};

struct SpeciesInfo {
    const char* name;       // as shown in the HUD
    const char* plural;
    const char* peltName;   // what the store calls its pelt
    Temperament temperament;
    // Body, metres (adult; males scaled by maleScale).
    float shoulderHeight;   // ground to the top of the shoulders
    float bodyLength;       // rump to chest
    float bodyWidth;        // across the ribs
    float bodyDepth;        // back to belly at the ribs
    float neckLength;
    float neckAngle;        // radians above horizontal
    float headLength;
    float tailLength;
    float legThickness;     // upper leg radius
    float maleScale;
    float massKg;
    Coat coat;
    // Shape: 0 deer-like (slim legs, hooves) .. 1 bear-like (thick, paws).
    float stocky;
    bool canid;             // pointed ears, bushy tail
    bool antlersOnMales;
    bool longEars;          // rabbits
    bool tusks;             // boar
    bool hump;              // shoulder hump (bears)
    // Movement, m/s.
    float walkSpeed, trotSpeed, runSpeed;
    float stride;           // metres per full gait cycle at a walk
    Gait runGait;
    // Senses (metres): how far it sees a person moving in the open, hears a
    // footstep, and smells someone upwind of... downwind of it.
    float sight, hearing, smell;
    float health;           // a person has 100
    // Where it lives (0..1 preference) and how many are seen together.
    float likesForest, likesOpen, likesMountains, likesWater;
    int groupMin, groupMax;
    float spawnWeight;      // how common it is
    // Hunting.
    int peltValue;          // dollars for a perfect pelt
    int meatValue;          // dollars for the meat
    // Which game it is: 0 small game (shotgun, bow), 1 medium, 2 big (rifle, bow).
    int gameClass;
};

const SpeciesInfo& species(SpeciesId id);
inline const SpeciesInfo& species(int id) { return species(SpeciesId(id)); }

} // namespace sandbox::wildlife
