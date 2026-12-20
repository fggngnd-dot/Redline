#pragma once
// Real bullets (gunplay G1): what a round is (mass, calibre, muzzle speed,
// ballistic coefficient), how it flies (G1/G7 drag, gravity, wind, the air's
// density and speed of sound), what it can punch through (a penetration
// budget in centimetres of pine against each material's cost per cm) and
// when it skips off a hard surface instead (ricochet).
//
// Pure maths, no physics world: Combat traces each projectile's path one
// segment per step and asks these functions what happens at each surface.
// Numbers and sources are in the gunplay plan doc (Ballistics section):
// Box O' Truth pine/drywall anchors, Wikipedia free-recoil table, G1/G7
// standard drag functions.

#include "Weapons.h"

#include <glm/vec3.hpp>

#include <cstdint>

namespace sandbox::combat {

// --- What things are made of ---------------------------------------------

enum class SurfaceKind : uint8_t {
    Generic,    // plain boxes: furniture, fittings (wood and fibreboard, mostly)
    Drywall,    // interior partitions, ceilings
    Wood,       // pine boards, doors
    Glass,      // windows, shop fronts, curtain walls
    CarGlass,   // laminated windscreens, side glass
    SheetMetal, // car panels, signs, bins
    Brick,      // facades
    Concrete,   // pavements, slabs, columns, stone
    Asphalt,    // roads
    Steel,      // posts, hydrants, rails, machinery
    Soil,       // natural ground, sand bags
    Water,
    Foliage,    // bushes, hedges
    Flesh,      // people and animals
    Rubber,     // tyres
    Ice,
    Count
};

struct SurfaceInfo {
    const char* name;
    float costPerCm;        // centimetres of pine one centimetre of this is worth to a bullet
    float defaultThicknessCm; // when it can't be measured (an open surface: ground, a facade's skin)
    float maxThicknessCm;   // thicker than this (measured) and it's solid: the bullet stops
    float criticalAngleDeg; // grazing angles below this can ricochet (0 = never)
    float deflectDeg;       // how far a bullet going through is knocked off line (degrees, at most)
};
const SurfaceInfo& surfaceInfo(SurfaceKind kind);

// The surface a static-world triangle is, from its render Material
// (redline::Material, carried in the collision mesh as a surface tag).
SurfaceKind surfaceOfMaterial(uint32_t renderMaterial, float measuredThicknessCm = -1.0f);

// --- The round -----------------------------------------------------------

enum class DragModel : uint8_t { G1, G7 };

struct RoundSpec {
    const char* calibre = "";
    float massKg = 0.008f;
    float diameterM = 0.009f;
    float muzzleSpeed = 360.0f;  // m/s
    float bc = 0.15f;            // ballistic coefficient, lb/in² (the published figure) for `model`
    DragModel model = DragModel::G1;
    float penetrationCm = 15.0f; // pine a fresh round goes through at muzzle speed
    float zeroMetres = 25.0f;    // where the sights meet the bullet's path
    bool expands = false;        // hollow point: stops in flesh, bigger wound
    float sightHeightM = 0.025f; // how far the sights (or the scope) sit above the bore
};
// The round a weapon fires (shotguns: one pellet). Melee and explosives get a default.
const RoundSpec& roundOf(WeaponId id);

// The standard drag function's drag coefficient at a Mach number.
float dragCoefficient(DragModel model, float mach);

// --- The air -------------------------------------------------------------

struct Atmosphere {
    float density = 1.225f;      // kg/m³
    float speedOfSound = 340.3f; // m/s
    glm::vec3 wind{0.0f};        // m/s
    // ISA-like air at an altitude (m above the lake) and temperature (°C).
    static Atmosphere at(float altitudeM, float temperatureC, const glm::vec3& wind = glm::vec3(0.0f));
};

// --- A bullet in flight --------------------------------------------------

struct Projectile {
    WeaponId weapon = WeaponId::Pistol;
    glm::vec3 position{0.0f}, velocity{0.0f};
    float muzzleSpeed = 360.0f;
    float budgetScale = 1.0f;   // < 1 after going through things (the round deformed, lost mass)
    float age = 0.0f;
    float travelled = 0.0f;
    int pierced = 0;            // surfaces gone through
    int bounces = 0;            // ricochets
    bool tumbling = false;      // yawing after a ricochet or a long penetration: more damage, less reach
    bool fromPlayer = true;
    uint32_t pellet = 0;        // shotguns: which pellet (for the first-hit flag)
    uint32_t ignoreCar = 0;     // a car it's flying through (id), 0 = none
    uint32_t ignorePerson = 0;  // a person it just went through
    uint32_t ignoreDummy = 0;   // ...or a range dummy (index + 1)
    bool fresh = false;         // fired this step (its first step is already taken)
    uint8_t model = 0;          // GunModel (GunRoster.h), 0 = the weapon slot's default
    uint8_t ammo = 0;           // AmmoKind (Firearm.h): hollow point, AP, subsonic, slug, birdshot
};

// Acceleration (m/s²) on a projectile from drag and gravity.
glm::vec3 acceleration(const RoundSpec& round, const glm::vec3& velocity, const Atmosphere& air);
// Advances one step (semi-implicit, two half steps for accuracy at rifle speeds).
void integrate(const RoundSpec& round, Projectile& p, const Atmosphere& air, float dt);

// Centimetres of pine the bullet can still go through at this speed.
float penetrationBudget(const RoundSpec& round, float speed, float budgetScale = 1.0f);
// Speed left after spending `costCm` of a `budgetCm` budget at `speed` (0 = stopped).
// Energy goes as speed², budget goes with energy.
float speedAfter(float speed, float budgetCm, float costCm);

// The chance (0..1) a bullet glances off `kind` at a grazing angle (degrees
// between the path and the surface, 0 = skimming, 90 = square on).
float ricochetChance(SurfaceKind kind, float grazingDeg);

// Kinetic energy (J).
inline float energy(const RoundSpec& round, float speed) { return 0.5f * round.massKg * speed * speed; }

// The elevation (radians) to tilt the bore above the line of sight so the
// round, starting sightHeightM below the sights, crosses the line of sight at
// its zero distance, in still standard air.
float zeroAngle(const RoundSpec& round);
// The tilt (radians) above the muzzle-to-target line that gives a zeroed gun's
// real point of impact on a target `targetDistance` away: low up close (the
// bore sits under the sights), on at the zero, low again past it.
float boreTiltToward(const RoundSpec& round, float targetDistance);

// Where the round is after flying `distance` metres along a level line of
// sight from a zeroed gun in still air: drop below the line of sight (m,
// positive = low), time of flight (s), speed (m/s). For tests and the HUD.
struct FlightSample {
    float drop = 0.0f, time = 0.0f, speed = 0.0f;
};
FlightSample flightAt(const RoundSpec& round, float distance, const Atmosphere& air = {});

} // namespace sandbox::combat
