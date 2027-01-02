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

#include <redline/Mesh.h>
#include <redline/physics/Vehicle.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/geometric.hpp>
#include <string>
#include <memory>
#include <vector>

namespace sandbox {

enum class BodyStyle { Sedan, Hatchback, Muscle, SUV, Pickup, Coupe };

// What kind of vehicle it is, the way a player would look for it: the dev menu's VEHICLES tab has a list for
// each (tests/VehicleClassChecks.cpp fails when a catalogue entry has none). Set it on every new CarDesign.
// Bikes/scooters and boats have their own catalogues (bikes/Bikes.h, water/Boats.h) and their own lists.
enum class VehicleClass {
    None,          // not set yet: the check fails
    Compact,       // small hatchbacks and city cars
    Sedan,         // sedans and wagons
    Sports,        // sports cars, coupes and race cars
    Muscle,        // muscle cars
    Supercar,      // supercars and hypercars
    Classic,       // old cars (about 1975 and before), the time travel game's period cars
    Luxury,        // limousines, luxury saloons and luxury SUVs
    OffRoad,       // SUVs and off-roaders
    Pickup,        // pickups
    Van,           // vans and minibuses
    Emergency,     // police, ambulances, fire engines
    Transit,       // taxis and buses
    CityService,   // the city's trucks and vans (garbage, sweepers, tows, mail, news, ice cream...)
    Work,          // construction and work trucks (dump, mixer, boom, box trucks)
    Military,      // the National Guard's trucks, carriers and tanks
    SemiTractor,   // semi tractors
    Trailer,       // what they pull
    Collection,    // The Collection's one-offs (OneOffCars.h)
    Motorcycle,    // motorbikes, trikes, mopeds
    Quad,          // quads and side-by-sides
    Aircraft,      // planes and helicopters
    Special,       // the time car, show trucks, anything else
    Airport,       // the airport's ground machines: tugs, loaders, stairs, catering, fuel, de-icing, apron buses
    Camper,        // motorhomes, camper vans, pickup campers (and, when they come, the caravans they tow)
    Count
};
// Its name in menus ("Sedans & wagons"); "" for None.
const char* vehicleClassName(VehicleClass c);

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
enum class EngineSound { Inline4, V6, V8, Flat6, Inline6, Electric, Diesel, V10, V12, Steam };

// A hinged piece of a modelled car: which piece ("door_front", "hood", "steering"), a point on its hinge,
// the way it turns and how far it opens. Left-hand side; the right is its mirror image.
struct PieceHinge {
    std::string piece;
    glm::vec3 pivot{0.0f}, axis{0.0f, 1.0f, 0.0f};
    float degrees = 60.0f;
    // A sliding door instead: how far it moves fully open (out off its seal first, then back along its rails).
    glm::vec3 slide{0.0f};
};

// A piece of a car handed over whole (tools/cars/newset/convert.py, <slug>.parts): what moves it,
// about which pivot and axis, how far, and the piece it rides on.
enum class PieceDriver : uint8_t {
    Fixed, Door, Window, Hood, Trunk, Steer, Needle, Pedal, Gear, Flap, Spoiler, Wiper, WiperHinge, WiperClip, Arm, Axle, PopUp,
    // The heavy trucks and trailers (tools/cars/newset/heavy.py):
    SteerSlide, // a drag link or tie rod: slides with the steering (its whole travel at full lock)
    Spin,       // turns round and round: which 0 = with the engine (a fan), 1 = with the drive (prop shafts)
    Beam,       // a trailer's trailing arm: follows the mean rise of physics wheel pair `which` (0 front, 2 back)
    Work,       // a job control of its own (CarModelData::workNames[which], 0..1): landing legs, dump body, chute...
    Aim,        // a ram's barrel or rod: turns on its own pin to point at its partner's pin (part `which`), wherever
                // the parts they're pinned to have gone
    Level,      // hangs level about its axis however its parents turn (a bucket truck's bucket)
    // Walk-in vehicles (vehicles/WalkIn.h): a locker, drawer, the fridge or a door inside, opened by hand;
    // `which` its place in the model's walk-in plan (Car::use).
    Use,
    // A steam engine's motion (a crosshead, its connecting rod, the valve gear): by its table over one turn of the
    // engine (the table's 0..1), turning (degrees) or sliding (share of its slide).
    Crank,
    // A linkage (PiecePart::reach*): turns about its axis as far as it takes to hold one pin a set distance from
    // another: a ram set to its length with what it works following (a loader's bellcrank), a link that keeps its
    // length (the bucket it pulls). So a ram never comes out of its barrel: it only runs its own stroke.
    Reach,
    // A rope, a strap or a length of hose (PiecePart::line): stretched from one fitting to the other, each on the
    // piece it's bolted to; a hose bends between them as long as it is (PieceLine).
    Strap,
    // A hook or a load on its rope: hangs from its pivot the way the car's sway says (OneOffPose::sway: swung by the
    // machine's moves, the wind and knocks, CarSystem), plumb below it when there is none.
    Dangle,
    // A track shoe, a link of a crawler's track: runs round its loop (PiecePart::tread) with the drive.
    Tread
};

// A rope or a hose (PieceDriver::Strap): its two ends, each on its own piece, and for a hose the way it leaves each
// fitting and its length, so it bows, sags and straightens as the ends move. Its pieces are its segments in order
// (PiecePart::lineSeg), each modelled straight at rest from its pivot along its axis, `slide` metres long.
struct PieceLine {
    int from = -1, to = -1;                        // the pieces the ends are on (-1 the body)
    glm::vec3 fromAt{0.0f}, toAt{0.0f};            // the ends, car frame at rest
    glm::vec3 fromOut{0.0f}, toOut{0.0f};          // a hose: the way it leaves each end (unit; 0 = a straight rope)
    float length = 0.0f;                           // a hose's own length (m); a rope runs straight end to end
    int segments = 1;
    bool hose() const { return glm::dot(fromOut, fromOut) > 0.0f; }
};

// A crawler's track (PieceDriver::Tread): the loop its shoes run round, (height, forward) in the car's frame at
// rest, and how far they run for each degree the drive turns.
struct TreadLoop {
    std::vector<glm::vec2> path; // closed: the last point runs on to the first
    std::vector<float> at;       // each point's distance round (path.size() + 1, the last the whole loop)
    float perDegree = 0.0f;      // metres per degree of OneOffPose::wheelTurn (its sprocket's pitch radius in each degree)
    // Where it is at distance s round (any s, it wraps), and the way it runs there (unit, smoothed over the corners).
    glm::vec2 point(float s, glm::vec2* along = nullptr) const;
};

// The bend of a hose from its ends (posed: their points and the ways out, car frame) and its length, as
// `segments + 1` points from one end to the other: bowed out along the ways out and sagging toward `down`
// just far enough to take up its length (straight, and stretched, when the ends are farther apart).
void hoseBend(const glm::vec3& a, const glm::vec3& aOut, const glm::vec3& b, const glm::vec3& bOut, float length,
              const glm::vec3& down, int segments, std::vector<glm::vec3>& points);
struct PiecePart {
    std::string name;
    int parent = -1;              // index in the list, -1 = the car itself
    PieceDriver driver = PieceDriver::Fixed;
    int which = 0;                // the door or window (0..3), the needle (0 speed, 1 tach), the pedal (0 throttle, 1 brake), the arm's wheel (0..3), the axle (0 front, 2 rear)
    glm::vec3 pivot{0.0f}, axis{0.0f, 1.0f, 0.0f};
    float degrees = 0.0f;         // how far it turns at full travel
    float slide = 0.0f;           // or how far it slides along the axis (windows), metres
    float reach = 0.0f;           // an arm: from its pivot out to the wheel's centre (signed: + lifts with + turn)
    std::vector<glm::vec2> table; // a wiper's arm or blade: (the sweep's degrees, its own degrees)
    // A piece that stretches (a tarp paying off its roll, a heap of gravel filling the body): along stretchDir (its
    // own frame, before it turns), by the table (job control stretchControl's 0..1, how many times its length).
    int stretchControl = -1;
    glm::vec3 stretchDir{0.0f}, stretchCentre{0.0f}; // (the point it stretches from, car frame at rest)
    std::vector<glm::vec2> stretch;
    float ease = 0.0f;            // a door that swings up: how far it first moves out sideways (+x, metres), over the first 18%
    // A sliding piece's track (car frame offsets from where it sits shut, the first 0): a sliding door steps out
    // before it runs back along the body. It follows the track by distance; empty = straight along the axis.
    std::vector<glm::vec3> path;
    // A piece moved by a track instead (a roll-up door's slats, a sliding door's pop-out then slide, a ram that
    // follows what it lifts): rows in equal steps of its control from shut to open, each a move (x, y, z metres,
    // car frame) and a turn about +x through the pivot (degrees). The city service set's files give them.
    std::vector<glm::vec4> track;
    // Door, Hood, Trunk and Work pieces with a table: (the control's 0..1, the share of this piece's travel), so a
    // lock rod turns out before its door swings, a ram's stages follow the body they lift.
    // A linkage (PieceDriver::Reach): pin reachMine (that part's pivot, riding on this one) is held reachTable(its
    // job control reachControl, -1..1) metres from pin reachOther (that part's pivot where its parent carries it).
    // reachControl -1: always the table's first length (a link).
    int reachMine = -1, reachOther = -1, reachControl = -1;
    std::vector<glm::vec2> reachTable;
    // A Work piece that two levers move together (a loader's bucket: its tilt lever, and its arm's, which it
    // levels against up to where its linkage lets it): degrees by a grid over its own control (gridX) and
    // gridControl's (gridY), row by row of gridY. Empty: its table.
    int gridControl = -1;
    std::vector<float> gridX, gridY, gridV;
    // A rope's or hose's segment (PieceDriver::Strap): its line, and which segment (from the `from` end).
    std::shared_ptr<const PieceLine> line;
    int lineSeg = 0;
    // A hook (PieceDriver::Dangle): the point its weight hangs at, car frame at rest; `which` its place in
    // OneOffPose::sway.
    glm::vec3 hang{0.0f};
    // A track shoe (PieceDriver::Tread): its loop and where round it the shoe sits at rest (m).
    std::shared_ptr<const TreadLoop> tread;
    float treadAt = 0.0f;
};

struct CarDesign {
    std::string make, model; // the names shown (plain made-up names: no puns on real makers)
    // Its id for good: the asset folder (assets/cars/<slug>), saved collections, design exports. Set once
    // from the name the model first had, so renaming a model never loses its files.
    std::string slug;
    BodyStyle style = BodyStyle::Sedan;
    VehicleClass vehicleClass = VehicleClass::None; // which dev menu list it's on (set on every entry)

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
    bool whistle = false; // its horn is a steam whistle (cars/whistle_*: the traction engine)
    // Its engine's recordings by name (assets/sounds/engines/<name>: a quad's single, a trike's V-twin, the bikes'
    // own tables), in place of `sound`'s. Empty: `sound`'s.
    std::string engineTable;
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
    // A car handed over whole (vvslov's new set: tools/cars/newset): its packs are the one-offs' kind (the full
    // car piece by piece up close), with every piece's motion in assets/cars/<slug>/<slug>.parts. Still an
    // everyday car: traffic, parking, shops and jobs as before.
    bool piecePack = false;
    // A supercar or hypercar (vvslov's supercars: NewSetCars.h addSupercars): rare in traffic, and only seen
    // driving through the wealthy districts (The Mile, The Ring, Gold Shore, Linden Park, Beverly Chills).
    bool exotic = false;
    // How hard the crumple zones are to fold (CarModelData::crumpleStrength); 0 = by body style. A very light car
    // (a kei car, a hot rod) folds as far as a normal one only with softer zones: it brings less energy into the wall.
    float crumple = 0.0f;
    // Where the hood ends at the back (car frame z), for the crash structure's crumple zone; 0 = at the body's
    // windscreen. A tractor's driver sits out back over the rear axle: its whole hood, from the dash on, folds.
    float hoodRear = 0.0f;
    // vvslov's heavy trucks and trailers (`heavy` in their .parts): only a few on the road at once, so their light
    // copy too is read when one is about to appear (CarPacks.h).
    bool heavyPack = false;
    // Its light copy is read when one is about to appear, like a supercar's (CarPacks.h): the later handed-over
    // blocks (true-to-life, luxury), whose 40 light copies would add about 0.6 GB of memory and 0.45 GB of video
    // memory at start, for cars that are each only a small share of traffic.
    bool lazyLight = false;
    // On a drawbar: a cart towed by its drawbar's eye (physics.trailer and physics.dolly; the airport's power cart),
    // or a tug that pulls one at its pin (not a trailer). fifthWheelZ and couplingHeight are the eye or the pin.
    bool drawbar = false;
    // A drawbar cart that pulls the next one in a train by the pin at its tail (the tug's baggage carts): the pin's
    // place (car frame z, height; 0: none), and how many of it a tug brings when one is spawned (`train`).
    float rearPinZ = 0.0f, rearPinHeight = 0.0f;
    int train = 0;
    // A caravan, camper or toy hauler (physics.trailer, `hitch` in its .parts): towed behind a pickup by its coupler on
    // the pickup's ball (1), or by its pin box on a fifth wheel in the pickup's bed (2). fifthWheelZ and couplingHeight
    // are the ball's middle or the kingpin. 0: not one. towPartner() names the pickup.
    int hitch = 0;
    // A trailer on one axle (the Dewdrop, the Pop-Top): its two physics pairs stand either side of it, drawn as one.
    bool singleAxle = false;
    // A crawler (an excavator, a dozer: VehicleSettings::tracked) or a machine whose wheels are pieces of its own (a
    // loader's on its front frame): its four physics wheels never drawn. seatOn: the piece its cab is on (an
    // excavator's upper, which swings), "" = the body.
    bool wheelsHidden = false;
    std::string seatOn;
    // Ridden astride, not sat in (a quad, a trike: CarModelData::Astride): legs either side, hands on the bars.
    // A working machine's own road grime and age (vvslov 12-28: light wear and dirt): -1 = the city's usual mix.
    // dirt 0 washed .. 1 filthy (Car::dirt), age 0 kept .. 3 (Car::age).
    float workDirt = -1.0f;
    int workAge = -1;
    bool astride = false;
    // A quad, trike or side-by-side (NewSetCars.h addSmallVehicles): judged by its own class in the checks (an ATV
    // tops out near 100-120 km/h and would roll in a turn a car takes flat).
    bool powersport = false;
    // A van or truck that works the city's streets (vvslov's city service set: NewSetCars.h addCityServiceVehicles):
    // now and then one in everyday traffic (parcel vans, trades vans, box trucks, movers, buses).
    bool commercial = false;
    // A city transit bus (city/CityBuses.cpp): on its route, stopping at the kerb, kneeling, doors open.
    bool transitBus = false;
    bool aerialLadder = false; // a fire department's aerial ladder truck (EmergencyServices sends it to building fires)
    bool openCockpit = false; // no windscreen or windows at all (the Serafino Aperta, the open Hayate R4): no glass
    int year = 0;                   // the model year, where it matters (an old car is slower and stops longer); 0 = modern
    bool hasRearSeat = false;
    float rearSeatZ = 0.0f;
    std::vector<glm::vec3> tailpipes;
    std::vector<PieceHinge> hinges;
    float tankFill = 0.0f;      // tanker: how full (0..1); a part-full tank sloshes
    float cargoMass = 0.0f;     // trailer: the load (kg), part of physics.mass
    // A truck that carries its load in a body of its own (a dump truck's gravel): with it out, the truck's centre of
    // mass (as physics.centerOfMassHeight/Forward); and the load's own centre (the same frame). cargoMass is the load.
    float emptyComHeight = 0.0f, emptyComForward = 0.0f, loadComHeight = 0.0f, loadComForward = 0.0f;
    // Where a body's load leaves it (a dump body's floor at the tailgate, a mixer's chute lip): a point of piece
    // pourPiece (car frame at rest), what it is (1 gravel, 2 wet concrete) and how much (m3) fills it.
    int pourKind = 0;
    std::string pourPiece;
    glm::vec3 pourPoint{0.0f};
    float pourVolume = 0.0f;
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
    glm::vec3 driverHips{0.0f}; // where he sits, if its own modelled cabin says so (0: worked out from the body's lines)
};

// Every model on the road, in a fixed order (an index is a model id).
const std::vector<CarDesign>& carCatalogue();
// The time travel game's own car (AEON, tools/cars/aeon) and Springfield's period cars go on the end of the
// catalogue. Call it before anything reads the catalogue. The crime game calls it too (its hidden time car,
// timetravel/TimeCarEgg.h): what comes before them keeps its place, and everydayCar() keeps them out of its
// jobs and missions.
void addTimeCarToCatalogue();
// A car anyone in today's city might own: no service livery, not one of the period cars, not the time car.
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
    // A supercar's light copy (its pack's body, glass, mid and far bodies, wheels) is read only when one is about
    // to appear and let go when none is around (CarPacks.h): until then these meshes are empty. packVersion counts
    // each time they come or go, for the renderer's copies.
    bool lazyPack = false;
    int packVersion = 0;
    redline::MeshData glass;             // the near body's windows: drawn see-through (MeshInstance params.w flag 32)
    redline::MeshData wheel, wheelFar;   // one wheel, axle along X, outer face toward +X, centred at 0
    redline::MeshData caliper;           // brake caliper (turns with steering, doesn't spin)
    // One-off cars (OneOffCars.h): the light model above, and where the full one is read from when you're near.
    bool oneOff = false;
    std::string nearPack;
    std::vector<PieceHinge> hinges;
    std::vector<PiecePart> parts;      // a handed-over car's pieces (CarDesign::piecePack); empty for the one-offs
    float steerLockDegrees = 34.0f;    // (its steering wheel turns lock to lock with the road wheels)
    redline::MeshData wheelRear, wheelRearFar, caliperRear; // back wheels of their own (empty: same as the front)
    float rearWheelRadius = 0.0f;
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
    // A handed-over car's own beacons (NewSetCars.h: the box round each group of its red and blue lamps, car
    // frame): where the game flashes them in place of a roof bar. red: the left-hand (red) lamps, else blue.
    struct Beacon { glm::vec3 lo, hi; bool red; };
    std::vector<Beacon> beacons;
    bool beacon = false;                 // not a bar but one turning red beacon (a 1940s or 50s car): lightBar is the foot of its dome
    // Semis (see CarDesign): the coupling point (car frame: the fifth wheel's pivot on a tractor, the
    // kingpin on a trailer), how the rear wheels are drawn, and a tanker's load for the slosh.
    bool scissorDoors = false;           // the doors swing up and forward (CarDesign::scissorDoors)
    bool tractor = false, trailer = false;
    bool drawbar = false;  // CarDesign::drawbar: coupling is the eye of the cart's drawbar or the tug's pin
    glm::vec3 rearPin{0.0f}; // CarDesign::rearPinZ: a cart's pin at its tail, for the next cart (zero: none)
    int train = 0;           // CarDesign::train: carts in the train a tug brings
    int hitch = 0;         // CarDesign::hitch: a trailer on a pickup's ball (1) or bed fifth wheel (2); coupling is its coupler
    bool singleAxle = false; // CarDesign::singleAxle: the two physics pairs drawn as the one axle between them
    bool wheelsHidden = false; // CarDesign::wheelsHidden: no wheels drawn
    bool bakedGrime = false; // the pack carries its own grime mask (a worn machine, wear.py): addGrime keeps it where higher
    int seatPiece = -1;      // CarDesign::seatOn: the part (parts[]) the driver turns with, -1 = the body
    bool levers = false;     // a working machine: arm_ job controls on the player's levers (I/K, Q/E, T/G, Shift+I/K, Shift+Q/E, Shift+T/G)
    // A machine's tool corners (parts[first], a point at rest): a lever stops when one would go into the ground,
    // a wall or a car (CarSystem::stepWork).
    std::vector<std::pair<int, glm::vec3>> toolTips;
    // Each lever's reach (the file's rest is 0; 0 at one end: the rest is as far as it goes that way), what it works
    // ("boom", "swing"...: the hint; "" = none), and whether the swing goes round and round (an excavator's upper).
    std::array<float, 6> leverLow{-1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f};
    std::array<float, 6> leverHigh{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    std::array<std::string, 6> leverNames;
    bool swingWraps = false;
    glm::vec3 coupling{0.0f};
    float tandemSpread = 0.0f;
    bool duals = false;
    float tankFill = 0.0f, tankLoad = 0.0f, tankWidth = 0.0f;
    glm::vec3 tankCentre{0.0f};
    // vvslov's heavy trucks and trailers (NewSetCars.h, `heavy` in their .parts):
    bool heavy = false;
    bool twinWheels = false;             // a twin wheel is one piece with both tyres: drawn once per side, not split
    bool frontBrakes = true, rearBrakes = true; // which physics pairs have a brake/knuckle piece to draw
    std::vector<std::string> workNames;  // the job controls its Work pieces follow (Car::work, same order)
    int dangles = 0;                     // hooks hanging on ropes (PieceDriver::Dangle): Car::sway holds how each hangs
    float kneel = 0.0f;                  // a bus: how far its front kerb-side corner comes down on its "kneel" control (m)
    // Work pieces cut out of the light bodies (lpN:<piece> in the light pack), posed at every distance:
    // level 1 goes with the body, 2 with the mid body, 3 with the far one.
    struct LightPiece { std::string name; int part = -1; int level = 1; redline::MeshData mesh; };
    std::vector<LightPiece> lightPieces;
    // A vehicle you walk about inside (vehicles/WalkIn.h): its plan (null: none).
    std::shared_ptr<struct WalkInPlan> walk;
    // A trike's one front wheel (its physics front pair stands at the middle, track ~0): drawn once, between them.
    bool singleFront = false;
    // Ridden astride (CarDesign::astride; NewSetCars.cpp works it out from the pack's pieces): car frame at rest.
    struct Astride {
        bool on = false;
        glm::vec3 gripL{0.0f}, gripR{0.0f};      // the middle of each hand grip
        glm::vec3 footL{0.0f}, footR{0.0f};      // the balls of the feet (on the pegs or the footboards)
        glm::vec3 steerPivot{0.0f}, steerAxis{0.0f, 1.0f, 0.0f}; // the bars turn about the head stock, one to one
        float crouch = 0.25f;                    // how far the rider leans toward the bars (Player::BikeRide)
    } astride;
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
// A walk-in vehicle's pale cabin (walls, floor, upholstery near white) held a little under white (CarModels.cpp).
void tonePaleCabin(redline::MeshData& m, const CarShape& shape);
void addGrime(redline::MeshData& m, const CarShape& shape, float wheelRadius, bool keepBaked = false);
bool loadCarPack(const std::string& slug, CarModelData& model);

// Which catalogue entries are the emergency services' (not sold, not in everyday traffic): -1 if none.
int carModelWithLivery(Livery livery);
// A tug and its cart on a drawbar (CarDesign::drawbar): the cart a drawbar tractor pulls when it's spawned or
// driven, or the tug that pulls a drawbar cart; -1 when the model isn't either.
int drawbarPartner(int model);
// The pickup that tows a caravan or camper (CarDesign::hitch): -1 for anything else.
int towPartner(int model);
// Where a towing vehicle's ball or bed hitch is for a trailer (car frame): its own coupling for a semi tractor or the
// airport's tug; for a pickup and a hitch trailer, a ball just behind its back bumper or a fifth wheel a little ahead of
// its back axle, at the trailer's coupler height (an adjustable ball mount, a hitch's legs set to the trailer).
glm::vec3 towPoint(const CarModelData& tower, const CarModelData& trailer);
// What it does for a living: its livery, or a period car's duty.
Livery serviceOf(const CarDesign& design);
// The car a service drove in a year (0: today): a period one before 1980 where there is one, else today's.
int serviceCarModel(Livery service, int year);

// lazyPacks: leave a supercar's meshes to be read when one is about to appear (CarPacks.h); the game does,
// the checks read everything at once.
CarModelData buildCarModel(const CarDesign& design, bool lazyPacks = false);
// The meshes of a car whose light copy is read on demand (CarModelData::lazyPack), as buildCarModel would have made
// them: body, glass, mid and far bodies, wheels and their hurt-tyre halves, brakes. Safe on a worker thread.
bool loadCarPackMeshes(const CarDesign& d, const CarShape& shape, CarModelData& out);
// A semi-trailer (trailerLivery): panels, rails and running gear; buildCarModel calls it.
CarModelData buildTrailerModel(const CarDesign& design, bool lazyPacks = false);

// One of the model's paint colours (linear, ready for MeshInstance::params)
// and whether it is metallic.
struct CarPaint {
    glm::vec3 linear{1.0f};
    bool metallic = false;
};
CarPaint carPaint(const CarDesign& design, uint32_t pick);

} // namespace sandbox
