#pragma once
// Every kind of four-legged animal (and lizard) in Kaskaw's wild country:
// how big it is, what it looks like, how it moves, where it lives, how it
// behaves, and what its pelt is worth. Pure data, no geometry
// (AnimalBody.cpp builds the bodies from these numbers).
//
// Sizes are real ones: a whitetail buck stands about a metre at the
// shoulder, a bull elk 1.5 m, a black bear 0.9 m on all fours, an
// elephant 3 m.
//
// The roster is dense on purpose. Kaskaw's own animals (deer, elk, moose,
// bison, bears, big cats, coyotes, raccoons, skunks, beavers, gators...)
// live where they really would. The back country also holds animals that
// have no business being there: the descendants of Big Ernie's Safari
// Kingdom, a roadside safari park in the Ironback foothills that went bust
// in a storm years ago and never caught everything. Tigers, lions,
// zebras, giraffes, elephants, rhinos, hippos, camels, kangaroos and
// crocodiles breed out there now, far from any town (`exotic`).

#include <glm/vec3.hpp>

#include <array>
#include <cstdint>

namespace sandbox::wildlife {

enum class SpeciesId : uint8_t {
    // The first eight (the original roster; saves count kills by index, so new kinds go on the end).
    Whitetail, // deer: the most common big game, in woods and field edges
    Elk,       // big herds on the mountain meadows
    Wolf,      // packs in the mountains: hunt elk and deer, and you if you're careless
    Coyote,    // farm country and woods, alone or in pairs
    BlackBear, // woods and mountains; mostly avoids people, but not always
    RedFox,    // field edges
    Cottontail,// rabbits: everywhere there's grass
    Boar,      // feral hogs in the river bottoms; charge when cornered
    // Kaskaw's other natives.
    MuleDeer, Moose, Pronghorn, Bison, Bighorn, MountainGoat, Grizzly, Cougar, Bobcat, Lynx, GrayFox,
    Raccoon, Opossum, Skunk, Porcupine, Beaver, Badger, Wolverine, Otter, Groundhog, Squirrel, Jackrabbit,
    Armadillo, WildHorse, Burro, Alligator, SnappingTurtle,
    // Big Ernie's escapees (back country only).
    Tiger, Lion, Jaguar, SnowLeopard, Hyena, Zebra, Giraffe, Elephant, Rhino, Hippo, WaterBuffalo, Camel,
    Kangaroo, Llama, Capybara, Crocodile, Komodo, Iguana,
    Count
};
constexpr int kSpeciesCount = int(SpeciesId::Count);

enum class Temperament : uint8_t {
    Prey,     // runs from anything that scares it
    Skittish, // small predator: runs from people, hunts small things
    Predator, // hunts prey animals; may attack the player (packs, or a bold big cat on its own)
    Defensive,// stands its ground and charges if pushed (boar, bears, moose, bison, rhino, hippo, gator)
};

enum class Gait : uint8_t { Walk, Trot, Gallop, Bound };

// The parts that make one animal look like itself.
enum class Ears : uint8_t { Deer, Pointed, Round, Long, Tufted, Upright, Fan, Tiny, None };
enum class TailKind : uint8_t {
    Stub,   // bears, elk
    Thin,   // a boar's tassel, a possum's bare tail
    Bushy,  // canids, skunks, squirrels
    Flag,   // a whitetail's broad flag
    Cotton, // rabbits
    Long,   // big cats
    Tufted, // a long thin tail with a tuft (lion, zebra, bison, elephant)
    Flat,   // a beaver's paddle
    Thick,  // reptiles, otters, kangaroos: thick at the base, tapering long
    Horse,  // a long fall of hair
};
enum class Horns : uint8_t { None, Antlers, Palmate, Prong, Curl, Spike, Bison, Buffalo, NoseHorn, Ossicones };
enum class Feet : uint8_t { Hoof, Paw, Pad, Claw };
enum class Mane : uint8_t { None, Lion, Ridge, Shaggy, Beard };
enum class Pattern : uint8_t { None, Stripes, Spots, Rosettes, Patches, Mask, SkunkStripe, Badger, Bands, Scutes };
enum class Tusks : uint8_t { None, Boar, Elephant, Hippo };

// What the coat looks like: colours from the spine down to the belly, plus markings.
struct Coat {
    glm::vec3 back, side, belly;  // sRGB
    glm::vec3 muzzle, legs;       // nose/face and lower legs
    glm::vec3 tailTop, tailUnder; // a whitetail's flag is white underneath
    float speckle = 0.06f;        // how much the fur colour varies from hair to hair
};

struct SpeciesInfo {
    const char* name = "";       // as shown in the HUD
    const char* plural = "";
    const char* peltName = "";   // what the store calls its pelt
    Temperament temperament = Temperament::Prey;
    // Body, metres (adult; males scaled by maleScale).
    float shoulderHeight = 1.0f; // ground to the top of the shoulders
    float bodyLength = 1.0f;     // rump to chest
    float bodyWidth = 0.3f;      // across the ribs
    float bodyDepth = 0.4f;      // back to belly at the ribs
    float neckLength = 0.4f;
    float neckAngle = 0.7f;      // radians above horizontal
    float headLength = 0.3f;
    float tailLength = 0.2f;
    float legThickness = 0.07f;  // upper leg radius
    float maleScale = 1.1f;
    float massKg = 50.0f;
    Coat coat{};
    // Shape: 0 deer-like (slim legs, hooves) .. 1 bear-like (thick, paws).
    float stocky = 0.0f;
    bool canid = false;          // a long narrow muzzle (dogs, hyenas)
    bool feline = false;         // a short round face (cats)
    Ears ears = Ears::Deer;
    float earScale = 1.0f;
    TailKind tail = TailKind::Stub;
    Horns horns = Horns::None;
    bool hornsOnFemales = false; // goats, bison, rhinos, giraffes...
    float hornScale = 1.0f;
    glm::vec3 hornColour{0.72f, 0.64f, 0.5f};
    Feet feet = Feet::Hoof;
    Mane mane = Mane::None;
    bool maneMalesOnly = false;  // a lion's
    Pattern pattern = Pattern::None;
    glm::vec3 mark{0.05f};       // the pattern's colour
    float patternScale = 1.0f;   // bigger = larger stripes/spots
    Tusks tusks = Tusks::None;
    bool hump = false;           // shoulder hump (bears, bison)
    int humps = 0;               // camel humps on the back
    bool sprawl = false;         // legs out to the side (lizards, crocodilians, turtles)
    bool shell = false;          // a turtle
    bool quills = false;         // a porcupine
    bool spines = false;         // a row of spines down the back (iguana)
    bool trunk = false;          // an elephant
    bool hopper = false;         // big hind legs, small arms, sits up (kangaroo)
    bool scaly = false;          // skin, not fur
    bool rears = false;          // stands up on its hind legs to look and swipe (bears)
    float backSlope = 1.0f;      // rump height relative to the shoulders (hyena, giraffe < 1)
    float muzzleWidth = 0.0f, muzzleHeight = 0.0f; // 0 = the usual for its kind
    float headDrop = -1.0f;      // y of the head's direction (-1 = the usual)
    // Movement, m/s.
    float walkSpeed = 1.2f, trotSpeed = 3.0f, runSpeed = 10.0f;
    float stride = 1.0f;         // metres per full gait cycle at a walk
    Gait runGait = Gait::Gallop;
    // Senses (metres): how far it sees a person moving in the open, hears a
    // footstep, and smells someone upwind of it.
    float sight = 50.0f, hearing = 40.0f, smell = 100.0f;
    float health = 50.0f;        // a person has 100
    // Where it lives (0..1 preference) and how many are seen together.
    float likesForest = 0.5f, likesOpen = 0.5f, likesMountains = 0.3f, likesWater = 0.3f;
    int groupMin = 1, groupMax = 1;
    float spawnWeight = 0.3f;    // how common it is
    bool exotic = false;         // one of Big Ernie's: back country only, far from towns
    float aggression = 0.0f;     // predators: how keen it is to go for a person on its own (0..1)
    // Hunting.
    int peltValue = 10;          // dollars for a perfect pelt
    int meatValue = 5;           // dollars for the meat
    // Which game it is: 0 small game (shotgun, bow), 1 medium, 2 big (rifle, bow).
    int gameClass = 1;
    // The coat (wildlife W1): how long the body's hair is in its winter coat, metres (guard
    // hairs, measured on the back and sides; 0 = bare skin or scales), and how long the
    // summer coat is as a share of that (animals from warm places keep one coat all year).
    float furLength = 0.0f;
    float summerCoat = 0.55f;
};

// How long a species' coat is today, as a share of its winter coat: `winter` 0 (high
// summer) .. 1 (the depth of winter).
float coatShare(const SpeciesInfo& s, float winter);

const SpeciesInfo& species(SpeciesId id);
inline const SpeciesInfo& species(int id) { return species(SpeciesId(id)); }
// Small enough for a fox, bobcat or coyote to take.
bool smallPrey(SpeciesId id);

} // namespace sandbox::wildlife
