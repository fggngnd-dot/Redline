#pragma once
// The cars of Kaskaw: each make and model is a design (sizes, body lines,
// engine, gearbox, weight) that is turned into a detailed mesh and a set of
// physics settings when the game starts. Every body is generated from smooth
// cross-sections at true size (a family sedan is 4.9 m long, 1.84 m wide),
// with real wheel arches, glass, lights, grille, door seams, mirrors, and
// multi-spoke alloy wheels on tyres with tread grooves.
//
// The brands are parodies, in keeping with the rest of the world
// (Hoshida, Sorano, Halden, Garland, Albrecht, Rhenwald, Voltaic).

#include <array>
#include <redline/Mesh.h>
#include <redline/physics/Vehicle.h>

#include <glm/vec3.hpp>
#include <string>
#include <vector>

namespace sandbox {

enum class BodyStyle { Sedan, Hatchback, Muscle, SUV, Pickup, Coupe };

// The paint scheme of an emergency vehicle (painted into the body itself).
enum class Livery {
    None,
    Police,     // Shy Town P.D.: white, with the blue checkered band along the sides, push bar, light bar
    Ambulance,  // a box-bodied van: white, red stripe, light bar
    FireEngine, // fire-engine red, white stripe, equipment body, ladder, light bar
    // The city's own trucks (city/CityServices.h): amber beacons, not red and blue.
    Garbage,    // Streets & Sanitation packer: white cab, blue packer body with the hopper at the back
    Sweeper,    // a street sweeper: white with an orange band, hopper behind the cab, gutter brooms out front
    TowTruck,   // Calder Road Towing's rollback: white cab, red stripe, a flatbed that carries a car
    RoadCrew,   // Dept. of Transportation pothole truck: white cab, orange band, orange dump body with an asphalt hot box
    AnimalControl, // Animal Care & Control: a white box van with a green band and kennel doors down the sides
    Utility,    // Lakeshore Electric's bucket truck: white, a navy band, utility body, boom turret at the back
    // The building contractors' trucks (city/ConstructionCrews.cpp): what rebuilds wrecked lots.
    DumpTruck,  // a red cab, a steel dump body (drawn by the game so it can tip)
    Mixer,      // a white cab, a ready-mix drum (drawn by the game so it can turn), the chute at the back
    BoomTruck,  // a white cab with a yellow band, a flatbed and a telescopic crane behind the cab
    // More of the city's vans (city/CoronerCrews.cpp, city/MailCarriers.cpp).
    Coroner,    // the Crook County Medical Examiner's removal van: dark navy, a thin silver band, no windows behind the cab
    Mail,       // the U.S. Mail delivery truck: white, a red and blue stripe low down the sides
    SchoolBus,  // a Type C school bus: school bus yellow, black rub rails, the stop arm and 8-way lights (drawn by the game)
    // The Kaskaw National Guard (six stars): olive drab, no light bars.
    Army,       // a troop truck: the medium-duty cab with a canvas-covered cargo body, soldiers on benches
    ArmyApc,    // an armoured car: slab-sided, small windows, a gun turret on the roof
    // Semis (Cars.h CarSystem::spawnRig): a tractor and the trailers it pulls on its fifth wheel.
    SemiTractor, // a long-nose sleeper tractor: chrome stacks, saddle tanks, the fifth wheel on the deck
    DryVan,      // a 53 ft box trailer (general freight)
    Tanker,      // a fuel tanker: an oval aluminium barrel, part-filled loads slosh (physics/Coupling.h TankSlosh)
    Flatbed,     // a 48 ft flatbed carrying strapped lumber bundles
    // Winter (S4): Streets & Sanitation's Snow Command.
    SnowPlow,   // a white cab with the Sanitation blue band, an orange V-box salt spreader behind it,
                // a reversible plow blade out front (the spinner and the salt are drawn by the game)
    // Street vendors (city/StreetVendors.cpp).
    IceCream,   // an ice cream truck: white step van, pastel stripes, a serving window, a giant cone on the roof
    // TV news (city/NewsCrews.cpp): a live truck in a station's colours (CarDesign::liveryVariant
    // is the station, city::NewsStation). The mast, its microwave dish and the satellite dish are
    // drawn by the game so they can go up.
    NewsVan,
};
inline bool armyLivery(Livery l) { return l == Livery::Army || l == Livery::ArmyApc; }
// The city's trucks have amber beacons and never run lights and siren.
inline bool cityLivery(Livery l)
{
    return l == Livery::Garbage || l == Livery::Sweeper || l == Livery::TowTruck || l == Livery::RoadCrew ||
           l == Livery::AnimalControl || l == Livery::Utility || l == Livery::DumpTruck || l == Livery::Mixer ||
           l == Livery::BoomTruck || l == Livery::Coroner || l == Livery::Mail || l == Livery::SchoolBus ||
           l == Livery::SnowPlow;
}
// Trucks (ambulance, fire engine, the city's trucks): heavier, slower, and they don't corner like cars.
// A trailer: no engine, no driver, towed on a tractor's fifth wheel.
inline bool trailerLivery(Livery l) { return l == Livery::DryVan || l == Livery::Tanker || l == Livery::Flatbed; }
inline bool heavyLivery(Livery l)
{
    return l == Livery::Ambulance || l == Livery::FireEngine || cityLivery(l) || armyLivery(l) || l == Livery::IceCream ||
           l == Livery::NewsVan || l == Livery::SemiTractor || trailerLivery(l);
}

// Which real engine recordings the car plays (CarAudio reads this).
enum class EngineSound { Inline4, V6, V8, Flat6, Inline6, Electric, Diesel };

// A hinged piece of a modelled car: which piece ("door_front", "hood", "steering"), a point on its hinge,
// the way it turns and how far it opens. Left-hand side; the right is its mirror image.
struct PieceHinge {
    std::string piece;
    glm::vec3 pivot{0.0f}, axis{0.0f, 1.0f, 0.0f};
    float degrees = 60.0f;
    float slide = 0.0f; // metres along the axis instead of a turn (a trailer's landing legs)
};

// What works on a service vehicle's model, as poses written down by its importer (tools/cars/reworked/gear.py, the
// .gear file beside its packs): back and sliding doors, masts, hoppers, blades, awnings, and the cylinders that move them.
enum class GearControl { Back, FrontLeft, FrontRight, Equipment, Wipers, Count }; // the back doors, the two front ones, the equipment tile, the wipers (vehicles/Wipers.h)
struct GearPiece {
    std::string piece;
    int on = -1;                    // the piece of another control's it rides on (a packer's blades on its tailgate)
    GearControl control = GearControl::Equipment;
    bool far = false;               // seen working from down the street: the light model has it apart, too
    glm::vec3 pivot{0.0f};          // where it stands shut (car frame)
    glm::vec3 spinAxis{0.0f, 1.0f, 0.0f};
    float spin = 0.0f;              // turns a second while its control is out (a broom, a salt spinner)
    std::vector<glm::vec3> at;      // where the pivot goes, shut to open in equal steps
    std::vector<glm::quat> turn;
};

// A modelled line truck's boom, stowed (car frame): the hinges it moves on (city/Boom.h).
struct BoomFit {
    bool fitted = false;
    glm::vec3 turret{0.0f}, lower{0.0f}, upper{0.0f}, bucket{0.0f}; // the pivots
    glm::vec3 floor{0.0f};                                          // the middle of the bucket's floor
    glm::vec3 barrel{0.0f}, rod{0.0f};                              // the lift ram's two ends
    float foldRams = 0.0f;                                          // how far the upper boom's rams slide, m per radian it unfolds
    glm::vec3 legAxis{0.0f};                                        // the left outriggers slide out along this (the right ones mirror it)
    float legSlide = 0.0f;
};

// The boom's pieces, as the packs name them ("boom_turret" ...).
enum class BoomPiece { Turret, Lower, Upper, Bucket, Barrel, Rod, RamOut, RamIn, LegsLeft, LegsRight, Count };
int boomPieceNamed(const std::string& name); // -1: not one

struct CarDesign {
    std::string make, model; // the names shown (plain made-up names: no puns on real makers)
    // Its id for good: the asset folder (assets/cars/<slug>), saved collections, design exports. Set once
    // from the name the model first had, so renaming a model never loses its files.
    std::string slug;
    BodyStyle style = BodyStyle::Sedan;

    // Size (metres)
    float length = 4.88f, width = 1.84f;
    bool scissorDoors = false; // doors that swing up and forward from the A-pillar (supercars), not out
    bool mudTyres = false;     // mud-terrain tyres: big open lugs (lifted off-roaders)
    bool hidden = false;       // a secret (the time car): never in traffic, shops, jobs, collections or exports
    bool gullwing = false;     // doors hinged on the roof's spine, swinging up
    float frontOverhang = 0.95f, wheelbase = 2.83f;
    float wheelRadius = 0.335f, tyreWidth = 0.225f, rimRadius = 0.23f;
    // Staggered wheels (bigger, wider at the back, as on many supercars): 0 = the same as the front.
    float rearWheelRadius = 0.0f, rearTyreWidth = 0.0f;
    float frontTrack = 1.58f, rearTrack = 1.58f;

    // Body lines. Heights above the ground; "from front" distances along the car.
    float clearance = 0.15f;
    float bumperFront = 0.26f, bumperRear = 0.30f; // underside height at each end
    float beltFront = 0.92f, beltRear = 0.98f;     // where the side windows start
    float noseHeight = 0.74f, cowlHeight = 0.98f;  // hood: at the nose, at the windscreen
    float deckHeight = 1.02f, tailHeight = 0.96f;  // trunk / bed: at the back window, at the tail
    float roofHeight = 1.44f;
    float windshieldBase = 1.65f, roofFront = 2.45f, roofBack = 3.40f, backlightBase = 4.05f; // from front
    float tumblehome = 0.76f;  // roof width / body width
    float planRoundness = 5.0f; // how square the corners are seen from above (bigger = squarer)
    float noseRake = 0.10f, tailRake = 0.06f; // how far the top of each end leans back (m)
    bool grille = true, chromeTrim = false, blackCladding = false, twoDoors = false, bed = false;
    bool convertible = false;  // a folding roof (vehicles/VehicleControls.h: the Roof switch)
    bool nitrous = false;      // a nitrous bottle fitted
    float roofSeconds = 14.0f; // how long its roof takes to fold (soft tops ~12 s, folding hard tops ~20 s)
    int spokes = 5;
    glm::vec3 rimColor{0.72f, 0.73f, 0.75f};
    float rimRoughness = 0.22f;
    bool redCalipers = false;
    Livery livery = Livery::None;
    int liveryVariant = 0;         // which of a livery's schemes (NewsVan: the station)
    std::vector<glm::vec3> paints; // sRGB paint colours this model is sold in
    float metallicShare = 0.6f;    // how many of them are metallic

    // Driving
    redline::physics::VehicleSettings physics; // hull, wheels and axles are filled in from the sizes above
    EngineSound sound = EngineSound::Inline4;
    int cylinders = 4;

    // Semis. Tractor: where the fifth wheel's pivot is (z, from the car's middle) and how high its
    // plate sits. Trailer: where its kingpin is, at the same height. Trailers' lengths, weights and
    // wheels are set like any other vehicle's (their two "axles" are the tandem at the back).
    float fifthWheelZ = 0.0f;
    float couplingHeight = 1.22f;
    float tandemSpread = 0.0f;  // tractor: its rear physics axle drawn as two axles this far apart (a tandem)
    bool duals = false;         // twin tyres on the driven/trailer axles
    // The Collection's one-off cars (OneOffCars.h): never in traffic, on the kerb or on a repo list.
    bool oneOff = false;
    bool custom = false; // one of the custom cars (tools/cars/custom), which are one-offs like The Collection's
    // An everyday or service vehicle with a full-detail model of its own (tools/cars/reworked): streamed in up
    // close like a one-off, but still in traffic, at the kerb and on every list its livery puts it on.
    bool reworked = false;
    float engineZ = 0.0f; // the middle of a front engine in the model (0: worked out from the axle)
    BoomFit boom;         // a line truck: where its boom hinges
    int year = 0;                   // the model year, where it matters (an old car is slower and stops longer); 0 = modern
    glm::vec3 driverHips{0.0f};     // its modelled seats
    bool hasRearSeat = false;
    float rearSeatZ = 0.0f;
    std::vector<glm::vec3> tailpipes;
    std::vector<PieceHinge> hinges;
    // A reworked trailer (OneOffCars.h): where its landing legs' shoes hang wound up (car frame; x: half their spread).
    glm::vec3 landingShoe{0.0f};
    float tankFill = 0.0f;      // tanker: how full (0..1); a part-full tank sloshes
    float cargoMass = 0.0f;     // trailer: the load (kg), part of physics.mass
    glm::vec3 rearHips{0.0f};   // and the back seat behind him, with driverHips (0: none)
    glm::vec3 tailpipe{0.0f};   // the exhaust's tip on a modelled body, with driverHips (0: none)

    // Period cars (tools/cars/period): the time travel game's town parks and drives them by the year.
    int madeFrom = 0, madeTo = 0;  // model years it was sold in (0: one of today's cars)
    float share = 1.0f;            // how many were sold a year, against the others
    bool steelWheels = false;      // pressed steel wheels in the car's own colour, chrome hubcaps, drums, bias-ply tyres
    Livery duty = Livery::None;    // Police or Ambulance: a period car in service. Its paint, lettering and equipment are its model's
                                   // own, so `livery` stays None (which is what dresses today's service vehicles)
    glm::vec3 beacon{0.0f};        // its one red roof beacon: the foot of the glass dome (car frame)
    float whitewall = 0.0f;        // the tyres' white sidewall band (m wide)
};

// Every model on the road, in a fixed order (an index is a model id).
const std::vector<CarDesign>& carCatalogue();
// The time travel game's own car (AEON, tools/cars/aeon) and Springfield's period cars go on the end of the
// catalogue. Call it before anything reads the catalogue. The crime game calls it too (its hidden time car,
// timetravel/TimeCarEgg.h): what comes before them keeps its place, and everydayCar() keeps them out of its
// jobs and missions.
void addTimeCarToCatalogue();
// A car anyone in today's city might own: no service livery, not one of the period cars, not a one-off or custom car, not the time car.
bool everydayCar(const CarDesign& d);
// Which car somebody in Springfield owned that year, by when each was made and how fast they wore out:
// `r` in 0..1. -1: before any car the game has. Period cars until 1980; today's from then on, with a rare
// old one kept running. The crime game's streets keep their own list (Cars.cpp, Traffic.cpp).
int periodCarModel(int year, float r);
// Marks the lamps on a car body's right side (-X) so each side's signals blink alone
// (Lamp kind + 0.25; the car shaders read it). Done by buildCarModel; call it on any other car body.
void markLampSides(redline::MeshData& mesh);

// The body's shape in numbers, for the crash structure (vehicles/softbody):
// cross-sections from tail to nose and where the panels part.
struct CarSection {
    float z = 0.0f;         // car frame (+Z forward)
    float halfWidth = 0.0f;
    float bottom = 0.0f;    // underside (lifted over the wheels)
    float belt = 0.0f;      // where the side windows start
    float top = 0.0f;       // hood / roof / trunk line
    float cabin = 0.0f;     // 0 = hood or trunk here, 1 = windows here
    float roofHalf = 0.0f;
};
struct CarShape {
    std::vector<CarSection> sections; // tail (low z) to nose
    float frontAxleZ = 0.0f, rearAxleZ = 0.0f;
    float hoodRearZ = 0.0f;     // the hood's back edge (at the cowl)
    float engineZ = 0.0f;       // the middle of a front engine, where the model says (0: worked out from the axle)
    float firewallZ = 1e9f;     // the firewall, where it is well behind the cowl (far ahead: it isn't)
    float trunkFrontZ = 0.0f;   // the trunk lid's front edge (if it has one)
    bool trunkLid = false;      // sedans and coupes; hatchbacks and SUVs have a tailgate (also hinged at the top)
    bool tailgate = false;      // hatchback / SUV / pickup: hinged lid or gate at the back
    bool bed = false;
    float doorFrontZ = 0.0f, doorMiddleZ = 0.0f, doorRearZ = 0.0f; // shut lines (two-door cars: rear = middle)
    bool twoDoors = false;
    float windshieldZ = 0.0f, roofFrontZ = 0.0f, roofBackZ = 0.0f, backlightZ = 0.0f;
    CarSection at(float z) const; // interpolated
};

// A design turned into geometry, ready to upload.
struct CarModelData {
    CarShape shape;
    redline::MeshData body, bodyFar;     // near (detailed, with the cabin inside) and far (simple, opaque glass) versions
    redline::MeshData bodyMid;           // Blender-built cars only: a lighter near body (no cabin details) past ~15 m
    bool modelled = false;               // body, glass and far body come from a Blender-built pack (loadCarPack)
    redline::MeshData glass;             // the near body's windows: drawn see-through (MeshInstance params.w flag 32)
    redline::MeshData wheel, wheelFar;   // one wheel, axle along X, outer face toward +X, centred at 0
    redline::MeshData caliper;           // brake caliper (turns with steering, doesn't spin)
    // One-off and reworked cars (OneOffCars.h): the light model above, and where the full one is read from when
    // you're near.
    bool oneOff = false;
    // How far each version is drawn (metres): the full car, the body with its cabin, the lighter mid body.
    float fullDistance = 15.0f, bodyDistance = 14.0f, midDistance = 32.0f;
    redline::MeshData wheelMid, wheelRearMid; // reworked cars: the wheels between bodyDistance and midDistance
    std::string nearPack;
    std::vector<PieceHinge> hinges;
    std::array<redline::MeshData, size_t(BoomPiece::Count)> boomPieces; // a reworked line truck: its boom, drawn by city/CityView.cpp
    BoomFit boom;
    std::vector<GearPiece> gear;                                 // reworked service vehicles: what works on them
    struct LightGear {
        int gear = 0; // which of `gear`
        bool glass = false;
        redline::MeshData mesh;
    };
    struct LitLamp { // lamps a crew switches, lit: "bus_red", "bus_amber", "arm" (on the stop arm), "arrow" (an arrow board)
        std::string kind;
        bool right = false; // (which of the two that take turns)
        int gear = -1;      // rides on
        redline::MeshData mesh;
    };
    std::vector<LitLamp> litLamps;
    std::vector<LightGear> gearPieces; // the light model's: what is seen working from down the street
    redline::MeshData legs; // reworked trailers: the landing legs, wound up (they slide down to stand the trailer on)
    redline::MeshData wheelRear, wheelRearFar, caliperRear; // back wheels of their own (empty: same as the front)
    // A hurt tyre (physics TyreCondition): the bare rim on its own (spins), and
    // the tyre gone flat, its sidewall folded and bulging at the bottom (drawn
    // without the spin: the flat spot stays where the road is).
    redline::MeshData wheelRim, wheelRimFar, tyreFlat, tyreFlatFar;
    redline::physics::VehicleSettings physics;
    std::string tyre = "street";         // its tyres' name in the handling file (curves in physics)
    // Crash structure (vehicles/softbody/CarStructure.h), as multipliers on the built-in beams:
    // how hard the crumple zones are to fold, and how well the cabin (the safety cell: floor,
    // pillars, sills, roof) holds its shape. Set in the handling file.
    float crumpleStrength = 1.0f;
    float cabinStrength = 1.0f;
    glm::vec3 driverSeat{0.0f};          // car frame: where the driver's hips are
    bool paintedWheels = false;          // its wheels are the car's own colour (drawn with its paint)
    std::vector<glm::vec3> seats;        // car frame: every seat's hips (0 = the driver's, 1 front passenger, then the back)
    glm::vec3 driverDoor{0.0f};          // car frame: where to stand to get in (outside the door)
    glm::vec3 halfExtents{0.0f};         // of the body box (car frame, around its centre)
    glm::vec3 center{0.0f};
    // Tailpipe tips (car frame), where the exhaust leaves (winter S6: it steams in the cold). None: electric.
    std::vector<glm::vec3> exhausts;
    // Emergency vehicles: the light bar's centre on the roof (car frame) and its half width.
    bool hasLightBar = false;
    glm::vec3 lightBar{0.0f};
    float lightBarHalfWidth = 0.0f;
    redline::MeshData beacons[2]; // reworked cars: what flashes, left and right (empty: a plain bar of lenses)
    bool beacon = false;                 // not a bar but one turning red beacon (a 1940s or 50s car): lightBar is the foot of its dome
    // Semis (see CarDesign): the coupling point (car frame: the fifth wheel's pivot on a tractor, the
    // kingpin on a trailer), how the rear wheels are drawn, and a tanker's load for the slosh.
    bool scissorDoors = false;           // the doors swing up and forward (CarDesign::scissorDoors)
    bool tractor = false, trailer = false;
    glm::vec3 coupling{0.0f};
    float tandemSpread = 0.0f;
    bool duals = false;
    float tankFill = 0.0f, tankLoad = 0.0f, tankWidth = 0.0f;
    glm::vec3 tankCentre{0.0f};
};

// Blender-built cars (tools/cars/build_car.py): a model's folder name under assets/cars/
// ("toyoyo-calmly"), and every measurement the builder needs, as JSON (the body's lines, axles,
// shut lines, seats), so that the modelled body lines up with the crash structure and the drivers.
// RedlineSandbox --export-car-designs DIR writes them.
std::string carSlug(const CarDesign& design);
// The catalogue index of a model by its "Make Model" name, or -1.
int findCarModel(const std::string& makeAndModel);
std::string carDesignJson(const CarDesign& design);
// Reads assets/cars/<slug>/<slug>.carpack into the model (body, glass, mid and far bodies). False if
// there is none (the lofted body stays). buildCarModel calls it for every everyday car.
// Where road grime collects on a body's paint (uv.y of its Paint vertices; see the car shaders).
void addGrime(redline::MeshData& m, const CarShape& shape, float wheelRadius);
bool loadCarPack(const std::string& slug, CarModelData& model);

// Which catalogue entries are the emergency services' (not sold, not in everyday traffic): -1 if none.
int carModelWithLivery(Livery livery);
// What it does for a living: its livery, or a period car's duty.
Livery serviceOf(const CarDesign& design);
// The car a service drove in a year (0: today): a period one before 1980 where there is one, else today's.
int serviceCarModel(Livery service, int year);

CarModelData buildCarModel(const CarDesign& design);
// A semi-trailer (trailerLivery): panels, rails and running gear; buildCarModel calls it.
CarModelData buildTrailerModel(const CarDesign& design);

// One of the model's paint colours (linear, ready for MeshInstance::params)
// and whether it is metallic.
struct CarPaint {
    glm::vec3 linear{1.0f};
    bool metallic = false;
};
CarPaint carPaint(const CarDesign& design, uint32_t pick);

} // namespace sandbox
