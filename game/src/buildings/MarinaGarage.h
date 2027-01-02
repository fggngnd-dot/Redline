#pragma once
// Marina Towers' big-vehicle garage (vvslov 12-26: "expanding on Marina Pity, there needs to be a
// spacious underground parking garage for specifically these bigger vehicles like the bus").
//
// One big level dug under the plaza between and around the two cobs, for what the spirals can't take:
// buses, semis with their trailers, RVs, fire engines, the city's trucks.
//
//   * 5.5 m clear under the slab (4.9 m under its beams: the sign at the top of the ramp says so), so
//     a fire engine's ladder or a bus's roof units never touch.
//   * The way in is a two-way ramp off the east street: 9.2 m between its walls, down 6.2 m over 67 m
//     on a smooth S-curve (about 14% at its steepest, easing in at both ends so a low trailer or a long
//     bus overhang doesn't scrape), open to the sky until it goes under the plaza.
//   * Pull-through bays run north-south between two aisles, 5 m wide and 26 m long: a semi with a 53 ft
//     trailer (about 22 m) drives in from the north aisle and out onto the south one. Long bays along
//     the south wall for RVs and coaches. One drive-through wash bay, a workshop corner by the east
//     cob's lift, the stairs up to the plaza in the southwest corner.
//   * Both cobs' lifts come down to it ("Garage (big vehicles)").
//   * What you leave standing in a bay stays there: saved with the game (MarinaGarageKeeper), brought
//     back when you come near. The Collection's long cars (and the school bus) have their own bays here,
//     with their plaques.
//
// Nothing sits under the site: the ground is the city's flat fill, the Kessick's bank is 14 m south of
// the garage's south wall and the Crimson Line subway (12 m down) runs under the street 14 m west of
// its west wall. The site is dug below the lake's level (World::dugBelowSea), so no water is drawn in it.
//
// Local frame: Marina Towers' (MarinaPity.h): x east, y up from the plaza (kerb height), z south,
// metres from the site's middle. Untested on Windows until vvslov plays it.

#include <glm/glm.hpp>
#include <iosfwd>
#include <string>
#include <vector>

namespace redline { class MeshBuilder; struct LocalLight; struct Bounds; }

namespace sandbox {
class World;
class Simulation;
struct LandmarkPlacement;
}

namespace sandbox::buildings {

struct TowerLayout;

namespace garage {
constexpr float kFloor = -6.4f;      // the garage floor (local y)
constexpr float kCeiling = -0.9f;    // the slab's underside
constexpr float kBeam = 0.6f;        // the beams' depth under it
constexpr float kHalfX = 67.0f;      // inside of the east and west walls
constexpr float kNorth = -29.6f;     // inside of the north wall (west of the ramp's foot; the ramp's own north wall east of it)
constexpr float kSouth = 30.0f;      // inside of the south wall
constexpr float kRampSouth = -20.4f; // the ramp's south wall (the garage's north wall east of kRampRoof)
constexpr float kRampStreet = 71.0f; // the ramp's mouth on the east street (the site's edge)
constexpr float kRampTop = 69.0f;    // where it leaves street level
constexpr float kRampFoot = 2.0f;    // where it meets the garage floor
constexpr float kRampRoof = 14.0f;   // roofed (under the plaza) west of this, open to the sky east of it
constexpr float kAisleN = -12.0f;    // the north aisle's south edge = the pull-through bays' north end
constexpr float kAisleS = 14.0f;     // the south aisle's north edge = the bays' south end
constexpr float kLongBayN = 26.0f;   // the long bays along the south wall start here
constexpr float kBayWidth = 5.0f;
} // namespace garage

// The ramp's surface (local y) at local x (street level east of kRampTop, the floor west of kRampFoot).
float garageRampY(float x);

struct GarageBay {
    enum class Kind { PullThrough, Long, Wash };
    Kind kind = Kind::PullThrough;
    glm::vec3 at{0.0f};          // world: the middle of the bay on the floor
    float yaw = 0.0f;            // the way a vehicle parks in it (nose: (sin yaw, 0, cos yaw))
    float length = 0.0f, width = 0.0f;
    int number = 0;              // painted on the floor (1..)
    std::string reserved;        // a Collection car's id (its own bay, with its plaque), or "school-bus"
};

// The garage's bays (world), worked out once per world. Empty without Marina Towers.
const std::vector<GarageBay>& marinaGarageBays(const World& world);
// Is p (world) inside the garage (under the plaza, or on its ramp)?
bool inMarinaGarage(const World& world, const glm::vec3& p);
// The bay a point stands in (-1: none). `margin` widens the bays.
int marinaGarageBayAt(const World& world, const glm::vec3& p, float margin = 0.0f);
// The bay kept for a Collection car (or "school-bus"), -1 if it has none.
int marinaGarageReserved(const World& world, const std::string& id);
// Too long or wide for the spirals' petal bays (sent down to the garage instead).
bool tooBigForTheCobs(float length, float width);

// The garage's geometry (with Marina Towers' own: the plaza over it, the ramp, the lift landings).
void buildMarinaGarage(redline::MeshBuilder& mb, const World& world, const LandmarkPlacement& site, bool far);
// Its lamps and its room (lit, indoors) for the towers' layout.
void addMarinaGarageLayout(TowerLayout& L);

// Big vehicles left in the garage's bays: kept, saved, brought back.
class MarinaGarageKeeper {
public:
    explicit MarinaGarageKeeper(const World& world) : m_world(world) {}
    struct Kept {
        int bay = 0;
        int model = 0;
        uint32_t paint = 0;
        glm::vec3 position{0.0f};
        float yaw = 0.0f;
        float damage = 0.0f;
        double miles = -1.0; // its odometer (-1: an old save, it keeps its own)
        int trailer = -1;   // a semi's trailer, coupled behind it (catalogue index; -1 none)
        uint32_t carId = 0; // standing there now (0: not spawned)
    };
    // Each frame: notices vehicles left standing in a bay (kept), forgets ones driven out, brings kept
    // ones back when the player comes near. `messages` gets what the player should be told. Returns
    // true when what's kept changed (worth an autosave).
    bool update(Simulation& sim, std::vector<std::string>& messages);
    void reset(); // the cars were cleared (a load, a teleport): spawn them again
    void clear(); // a new game: nothing kept
    void save(std::ostream& out) const;
    bool loadLine(const std::string& line);
    const std::vector<Kept>& kept() const { return m_kept; }
    // Park a vehicle in a bay as if it had been left there (the dev flag, tests): kept and spawned.
    uint32_t park(Simulation& sim, int bay, int model, uint32_t paint = 0, float along = 0.0f, int trailer = -1);

    static constexpr float kRange = 130.0f; // kept vehicles stand in their bays inside this

private:
    const World& m_world;
    std::vector<Kept> m_kept;
    bool m_toldTooBig = false;
};

} // namespace sandbox::buildings
