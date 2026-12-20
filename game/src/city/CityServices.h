#pragma once
// Shy Town's city services: the crews that keep the city running, out on
// the streets around the player like the police and the paramedics.
//
//   * Streets & Sanitization garbage trucks work their weekly routes from
//     5 AM: a driver and two laborers riding the back step, who hop off at
//     each stop, wheel the black carts from the kerb to the truck, hook them
//     on the tipper, and wheel them back empty.
//   * Street sweepers brush the kerb lane of each side of a street on its
//     day (orange "no parking" signs the day before). The Dept. of
//     Fine-ance's parking aides walk the block writing $60 tickets, and
//     Untied Road Towing hauls the cars still there off to the city impound,
//     yours included: pay the tow and storage at the impound to get it back.
//   * Snow Command (winter S4): when it snows, Streets & San's plow-spreaders
//     work the streets round the clock, salting ahead of the snow and
//     plowing the lanes down to wet asphalt, piling the snow into ridges
//     along the kerbs.
//
// The world goes on whether you're there or not: away from the player the
// work happens on the clock (each block's garbage is picked up at its own
// time of the morning); near the player it's acted out by real trucks and
// people, so nothing changes while you watch.
//
// Pure simulation: nothing in here draws (CityView does) or plays sound.

#include "Boom.h"
#include "CitySchedule.h"

#include "../CarModels.h"
#include "../Cars.h"
#include "../Pedestrians.h"
#include "../PowerLines.h"
#include "../Traffic.h"

#include <cmath>
#include <cstdint>
#include <glm/vec3.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace sandbox::construction {
class ConstructionSystem;
struct Site;
} // namespace sandbox::construction

namespace sandbox::weather {
class WeatherSystem;
class SnowTracks;
class StormDamage;
class FloodField;
struct StormJob;
struct GroundWater;
} // namespace sandbox::weather

namespace sandbox::city {

enum class CrewKind : uint8_t {
    Garbage,     // Streets & Sanitization packer + two laborers
    Sweeper,     // a street sweeper on its route
    ParkingAide, // writing tickets on foot along a sweeping-day block
    Tow,         // Untied Road Towing's rollback, after one car
    Pothole,     // Dept. of Transportation: a hot-patch truck and two workers, cones and a flagger
    AnimalControl, // Animal Scare & Control: a kennel van and an officer, for a dog left on its own
    LineCrew,    // ComEdy Electric: a bucket truck, a lineman up the pole and a groundman
    Rodent,      // Bureau of Rodent Relations: a pickup and a baiter, for a block with rats
    Construction, // a building site's trucks and trades: dump truck, mixer, boom truck, builders' pickup
    Coroner,     // the Crook County Medical Examiner: a removal van and two investigators, for a body
    Mail,        // the U.S. Postal Disservice: a delivery truck and its carrier, walking a block's houses
    SchoolBus,   // a yellow school bus on its morning or afternoon run: stop arm out at each stop
    Landscaper,  // a landscaping crew: pickup and trailer, mowing, trimming and blowing a house's yard
    SnowPlow,    // Snow Command: a plow-spreader, blade down on the snow, salt flying off its spinner
    Vendor,      // a street vendor (city/StreetVendors.cpp): a cart, a cooler, a stack of papers or the ice cream truck
    News,        // a TV news live truck (city/NewsCrews.cpp): reporter and photographer, live shots near a big story
    // After a storm (city/StormCrews.cpp): the jobs weather::StormDamage lists. Line work (live
    // wires down, a pole to stand back up, a blown transformer) goes to the LineCrew's bucket truck.
    Forestry,    // the Bureau of Forgetry: a chip truck towing a brush chipper, two sawyers and a feeder, for a fallen tree
    WaterPump,   // Dept. of Water Mismanagement: a pump truck, hoses into the floodwater and out to a sewer inlet
    Sewer,       // Dept. of Water Mismanagement: a pickup and a sewer worker with a lid hook, for a manhole lid thrown off
    Count
};
// The street vendors (city/StreetVendors.cpp).
enum class VendorKind : uint8_t {
    Paletero,  // pushes a paleta cart round the blocks, ringing its handlebar bells (warm afternoons)
    Elotero,   // an elote cart with an umbrella on a corner: elote and esquites (afternoon into the evening)
    TamaleMan, // a cooler of hot tamales, block to block past the bars and diners at night
    HotDog,    // a steel hot dog cart under an umbrella downtown at lunch (weekdays)
    StreetWiser, // sells the StreetWiser on a busy downtown corner, holding this week's issue up
    IceCream,  // Mister Melty's ice cream truck, playing its tune round the house blocks (hot days)
    Count
};
const char* vendorName(VendorKind k);

// The city's TV news (city/NewsCrews.cpp): four stations, each with live trucks; one helicopter.
enum class NewsStation : uint8_t {
    Wgnope9,     // WGN-ope Channel 9 (the station on the map): navy and white, a red pinstripe
    Eyewitless7, // Eyewitless News 7: white, a big red 7 on a blue tile
    NBSee5,      // NBSee 5: white, a fan of six coloured stripes, a gold 5
    Faux32,      // FAUX 32: black over red, the white numerals; a satellite truck (no mast)
    Count
};
const char* stationName(NewsStation s); // "WGN-ope Channel 9"
const char* stationShort(NewsStation s); // "Channel 9"

// Something newsworthy, as the game hands it over every step (Simulation::stepCity): an open
// call (a building fire, shots fired, an explosion...) or a body, with how big a story it is.
struct NewsLead {
    uint32_t id = 0;          // the incident's id (or a body's with the top bit set)
    glm::vec3 position{0.0f};
    std::string what;         // "a house on fire"
    float age = 0.0f;         // seconds since it started
    int weight = 0;           // 0 not news .. 2 a live truck .. 4 the helicopter too
};

// The news helicopter (one, shared by the stations: a pool helicopter, as they often are).
// It flies out from the station's direction, circles high over a chase or a big fire with its
// nose camera on it, and goes home when the story's over or its fuel is low.
struct NewsChopper {
    enum class Phase : uint8_t { Away, Inbound, Orbit, Outbound };
    Phase phase = Phase::Away;
    NewsStation station = NewsStation::Wgnope9;
    glm::vec3 position{0.0f}, previousPosition{0.0f}, velocity{0.0f};
    float yaw = 0.0f, previousYaw = 0.0f, pitch = 0.0f, roll = 0.0f;
    float orbit = 0.0f;        // where round its circle
    float onStation = 0.0f;    // seconds over the story
    float fuel = 0.0f;         // seconds it can still stay
    glm::vec3 aim{0.0f}, previousAim{0.0f}; // where the nose camera points
    glm::vec3 story{0.0f};     // what it's covering
    bool chase = false;        // a police chase (follows the wanted player), else a fixed scene
    bool live = false;         // on the air right now
    bool seesPlayer = false;   // the player's in its shot
    float footageSaidAt = -1e9f; // the last time the police were told what the footage showed
    bool saidOnAir = false;    // the player's been told they're on TV this sortie
    float nextAt = 0.0f;       // can't go up again before this
    int sorties = 0;
    std::string what;
    static constexpr float kHeight = 260.0f;   // above the ground (about 850 ft: over the police helicopter)
    static constexpr float kRadius = 300.0f;   // its circle
    static constexpr float kFuel = 900.0f;     // on station
};
const char* crewName(CrewKind k);

// Where a garbage cart is right now, while a crew has it (the rest of the
// time it's at CartSpot::kerb or ::home).
struct CartLive {
    glm::vec2 position{0.0f};
    float yaw = 0.0f;
    float tip = 0.0f;      // 0 on its wheels .. 1 upside down over the hopper
    glm::vec3 tipAt{0.0f}; // where the tipper holds it (while tip > 0)
    float tipYaw = 0.0f;   // the way the truck faces
    bool wheeling = false; // tilted back on its wheels, being pushed
};

struct Crew {
    enum class Phase { Driving, Working, Leaving };
    uint32_t id = 0;
    CrewKind kind = CrewKind::Garbage;
    Phase phase = Phase::Driving;
    float phaseTime = 0.0f;
    uint32_t agent = 0;           // its truck (a traffic agent); 0 = on foot
    std::vector<uint32_t> people; // pedestrian ids
    float lostCrew = 0.0f;        // seconds nobody's been left to do the work (scared off)
    float waitTime = 0.0f;        // seconds the truck's waited for its crew to get back on

    // Garbage: the block it's working, its stops (carts grouped where the truck halts).
    struct Stop {
        Face face;
        float along = 0.0f;           // where the truck's back end stops
        std::vector<uint64_t> carts;
    };
    int bx = 0, bz = 0;
    std::vector<Stop> stops;
    size_t stop = 0;
    bool atStop = false;
    // Each laborer's job (index matches `people`).
    struct Job {
        enum class Step { Riding, ToCart, Wheel, Tip, Return, ToTruck };
        Step step = Step::Riding;
        int stage = 0; // road and animal crews: where they are in their own job
        int count = 0; // ... and how many times round (cones placed, loads shovelled)
        uint64_t cart = 0;
        float time = 0.0f;
        float held = 0.0f;        // seconds settled in place (the coroner's camera up before each shot)
        glm::vec2 cartHome{0.0f}; // where to put it back
        float cartYaw = 0.0f;
    };
    std::vector<Job> jobs;

    // Sweeper / parking aide: the face being worked and how far along it.
    Face face;
    float along = 0.0f;
    std::vector<Face> faces; // the next ones (sweeper)

    // Tow: the car it's after, and the car on its bed once loaded.
    uint32_t carId = 0;
    bool playerCar = false;
    bool loaded = false;
    float hook = 0.0f; // seconds hooking up
    int towModel = -1;
    uint32_t towPaint = 0;
    float towDamage = 0.0f;

    // Pothole: the hole, the cones out on the road (in the order they go down), how
    // far the patch has got (0 open .. 1 filled and tamped).
    uint64_t pothole = 0;
    uint64_t potholeKey = 0;
    glm::vec2 holeAt{0.0f};
    float holeRadius = 0.35f;
    std::vector<glm::vec2> coneSpots; // where they go
    int conesOut = 0;                 // how many of coneSpots are standing
    float patch = 0.0f;
    glm::vec2 flagSpot{0.0f}, flagFace{0.0f};

    // Animal control: the dog's owner (the dog is drawn with them), whether it's in the van.
    uint32_t dogOwner = 0;
    bool dogAboard = false;

    // Line crew: the pole, the bucket's place up there (world), how far the boom's up
    // (0 stowed .. 1 at the pole), its pose now (truck-local, for CityView), and the
    // outriggers (0 stowed .. 1 down on the road).
    PoleSite pole;
    uint64_t poleJobKey = 0;
    glm::vec3 bucketAt{0.0f};
    BoomPose boomUp, boom = boomStowed();
    float lift = 0.0f, outriggers = 0.0f;
    bool boomSet = false; // boomUp worked out (once the truck's parked)

    // Rodent crew: the burrows on the block, and how many are baited.
    std::vector<glm::vec2> burrows;
    int burrowsDone = 0;

    // Construction: the site (construction::Site::id), what this truck brings (a construction::Need
    // bit: Haul dump truck, Pour mixer, Lift boom truck, Crew the builders' pickup), its place in
    // the line of trucks at the gate, and how its work's going: buckets of debris in the dump body
    // (0..kTruckLoads), the dump body tipped (0..1), the mixer's chute out (0..1), the crane's slew
    // (radians, truck-local), rise (0..1) and the load on its hook.
    uint32_t site = 0;
    uint8_t bring = 0;
    int slot = 0;
    int loads = 0;
    float tip = 0.0f, chute = 0.0f;
    float slew = 0.0f, rise = 0.0f;
    bool hookLoaded = false;
    bool marked = false; // its need marked done at the site

    // Coroner: the body, the cot (world: the middle of its mattress, while out of the van) and
    // whether the body's bagged on it.
    uint32_t body = 0;
    glm::vec3 cot{0.0f};
    float cotYaw = 0.0f;
    bool cotOut = false, bagged = false;

    // Mail: the houses on the block's loop (where the carrier stands at each door, and the door),
    // and how far round.
    std::vector<glm::vec2> mailStops, mailDoors;
    size_t mailAt = 0;

    // School bus: its stops (in the kerb lane) and the way it faces at each, which one it's on,
    // the stop arm (0 folded .. 1 out), and the 8-way lights (amber approaching, red stopped).
    std::vector<glm::vec2> busStops, busFacing;
    size_t busAt = 0;
    float stopArm = 0.0f;
    bool ambers = false, reds = false;

    // Landscapers: the yard (its lawn's corners, the house side and the street side), the mower
    // on it (where, which way, running?), and the trailer's ramp (0 up .. 1 down).
    // Street vendors: what kind, the cart (where, which way; walkers push it ahead of them), the
    // way round the block they walk, how long they stand selling at each stop, the customers in
    // line (pedestrian ids, first is being served), what's been sold, and the ice cream
    // truck's tune (playing?).
    VendorKind vendor = VendorKind::Paletero;
    glm::vec2 cartAt{0.0f};
    float cartYaw = 0.0f;
    std::vector<glm::vec2> route;
    size_t routeAt = 0;
    float pause = 0.0f, nextCustomer = 0.0f, serving = 0.0f, closeAt = 0.0f;
    std::vector<uint32_t> queue;
    std::vector<float> queueTime;
    int sold = 0;
    bool selling = false, tune = false;
    glm::vec2 servePoint{0.0f}, serveFacing{0.0f, 1.0f}; // where a customer stands, and the way they face

    uint64_t yard = 0; // the lot (Lot::seed)
    glm::vec2 lawnA{0.0f}, lawnB{0.0f}, lawnC{0.0f}, lawnD{0.0f};
    glm::vec2 mowerAt{0.0f};
    float mowerYaw = 0.0f, ramp = 0.0f, mowed = 0.0f;
    bool mowerOff = false, mowing = false;

    // Snow plow: the blade (0 up .. 1 down on the road) and the spinner throwing salt (0 off .. 1 full).
    float blade = 0.0f, spread = 0.0f;
    bool plowing = false, salting = false; // what this face needs
    bool passStarted = false; // blade down / salt flying on this face
    float scraped = 0.0f;     // mm (water) on the lane when the blade started this face

    // News: the station, the story (lead id, where, what), the truck's mast (0 stowed .. 1 up
    // at full height) or the satellite dish (0 stowed .. 1 up and aimed), the way the dish on top
    // points (world yaw), power lines over the truck (no mast: the photographer's backpack
    // transmitter instead), where the camera stands and where the reporter stands, the live
    // shot (seconds into it, or < 0), how many have been done.
    NewsStation station = NewsStation::Wgnope9;
    uint32_t lead = 0;
    glm::vec3 scene{0.0f};
    std::string story;
    float mast = 0.0f, dishYaw = 0.0f, dishTilt = 0.0f;
    bool overhead = false, satellite = false;
    glm::vec2 cameraSpot{0.0f}, reporterSpot{0.0f};
    float liveTime = -1.0f, nextLive = 0.0f, storyOver = -1.0f;
    int liveShots = 0, brollAt = 0;
    bool tripod = false; // the camera's up on its sticks (else on the shoulder or in the truck)
    bool playerOnAir = false; // the player's walked into this live shot

    // Storm damage (city/StormCrews.cpp): the job it's on (weather::StormJob id and kind), what
    // that's about (the fallen tree's or pole's Downed id; the span or the pole key), where, how
    // far the work's got (0..1), and whether it's been signed off (StormDamage::finishJob).
    uint32_t stormJob = 0;
    uint8_t stormKind = 0;
    uint32_t stormTarget = 0;
    uint64_t stormSpan = 0;
    glm::vec3 stormAt{0.0f};
    float work = 0.0f;
    bool stormDone = false;
    bool relocate = false; // line crew: done here, drive on to the fallen pole's end of the span
    int jobsDone = 0;            // storm jobs this crew's finished on this trip (a line crew stays on for the restring)
    // Forestry: the tree's trunk lying along the ground (foot, top), the chipper running and
    // being fed (brush in its infeed: 0..1, chewed through in a few seconds), chips blowing into
    // the truck's box (how full: 0..1), and the brush each feeder is dragging (index = people).
    glm::vec3 treeFoot{0.0f}, treeTop{0.0f};
    float treeRadius = 0.2f;
    bool chipperOn = false;
    float infeed = 0.0f, chipBox = 0.0f;
    std::vector<uint8_t> dragging;
    // Line crew on storm work: a pole being stood back up (Downed id, its foot, which way it lies).
    uint32_t poleDowned = 0;
    // Pump truck: the suction hose's end in the water, the discharge hose's end at a sewer
    // inlet, how much of each is laid (0..1), the pump running.
    glm::vec2 suctionEnd{0.0f}, dischargeEnd{0.0f};
    float suctionOut = 0.0f, dischargeOut = 0.0f;
    bool pumping = false;
    float pumped = 0.0f; // seconds the pump's run
    // Sewer: the lid (where it lies, thrown off; set back = the hole's covered).
    glm::vec2 lidAt{0.0f}; // (the hole: holeAt, as the pothole crews)
    bool lidSet = false;
};

// A round of trunk a tree crew sawed off and left at the kerb for the log loader (Chicago's
// crews do: a knuckle-boom truck comes for them later).
struct LogRound {
    glm::vec3 at{0.0f};       // the middle of its underside
    float radius = 0.2f, length = 0.6f;
    float yaw = 0.0f;         // its axis lies along this (rolled to the kerb)
    double placed = 0.0;      // game hours
};

// What the plows have done to one side of a street (Snow Command, winter S4).
struct FaceWinter {
    float plowedFallen = -1.0f; // the tile's GroundWater::fallen when its blade went by (-1: never)
    float plowedTo = 0.0f;      // metres along the face the blade has got to on its latest pass
    double plowedAt = -1e9;     // game hours
    double saltedAt = -1e9;     // game hours
    float saltedTo = 0.0f;
    float berm = 0.0f;          // mm (water) of snow the blade has pushed onto this kerb (on top of the tile's)
};

// An excavator on a building site (it came on a lowboy; it stays while the site needs digging).
// Pose angles (radians, in the arm's vertical plane): boom and stick measured up from level,
// the bucket's teeth likewise; swing turns the house on the tracks.
struct Excavator {
    enum class Phase : uint8_t { Idle, Reach, Scoop, Lift, Swing, Dump, Return };
    uint32_t site = 0;
    glm::vec2 position{0.0f};
    float yaw = 0.0f;         // the tracks
    float swing = 0.0f;       // the house, relative to the tracks
    float boom = 0.5f, stick = -1.3f, bucket = -2.2f;
    Phase phase = Phase::Idle;
    float timer = 0.0f;
    int cycles = 0;           // buckets dug
    glm::vec2 digAt{0.0f};    // where it digs (inside the fence)
    glm::vec2 dumpAt{0.0f};   // where the bucket goes: the spoil heap or a dump truck's body
    uint32_t truck = 0;       // the crew whose dump body it's loading (0: the spoil heap)
    float ready = 0.0f;       // seconds the arm has been still
    // ---- Anyone can climb in and drive it (city/Excavators.cpp) ----
    uint32_t id = 0;          // 1, 2, ... (never reused)
    uint32_t from = 0;        // the site it was working before the player took it
    bool parked = false;      // set down: not working the site, bucket resting on the ground
    bool kept = false;        // the player's been at the controls: it stays exactly as they left it
    bool operated = false;    // the player's at the controls now
    float door = 0.0f;        // the cab door, 0 shut .. 1 swung right out (about 90 degrees on its rear hinge)
    float doorTarget = 0.0f;
    float ground = 0.0f;      // terrain height under the middle of the tracks
    float speed = 0.0f;       // m/s along the tracks (+: the way the tracks face)
    float turn = 0.0f;        // rad/s, the tracks counter-rotating (+: turning left)
    float trackL = 0.0f, trackR = 0.0f;                     // metres each track's shoes have run (drawing, the clank)
    float boomRate = 0.0f, stickRate = 0.0f, bucketRate = 0.0f, swingRate = 0.0f; // rad/s, this step
    float engine = 0.0f;      // 0 idle .. 1 working hard (the governor, the sound)
    float load = 0.0f;        // earth in the bucket, 0 .. 1 (a heaped bucket)
    float bite = 0.0f;        // how far the teeth are in the ground (m; below 0: above it)
    bool digging = false;     // this step, the bucket is being dragged or curled through the dirt
};
// What the operator asks of it, each -1..1: the tracks (+ forward), turning (+ left), the
// house slewing (+ left), the boom (+ up), the stick (+ out, away from the cab), the bucket
// (+ curling in, - opening to dump).
struct ExcavatorControls {
    float tracks = 0.0f, turn = 0.0f, slew = 0.0f, boom = 0.0f, stick = 0.0f, bucket = 0.0f;
    bool blockedAhead = false, blockedBehind = false; // something solid in front of / behind the tracks
};
// The arm's working range and speeds (a 20-tonne machine: a Cattypillar 320's numbers).
struct ExcavatorLimits {
    float boomMin = -0.42f, boomMax = 1.33f;       // absolute, up from level (folded .. near vertical)
    float stickMin = -2.75f, stickMax = -0.5f;     // relative to the boom (tucked in .. reached out)
    float bucketMin = -0.35f, bucketMax = 2.7f;    // relative to the stick (wide open, dumped .. curled right in)
    float boomSpeed = 0.47f;                       // rad/s at full lever: about 27 degrees a second
    float stickSpeed = 0.62f, bucketSpeed = 0.95f, slewSpeed = 0.95f;
    float accel = 2.2f;                            // rad/s^2: how fast the spools open and close (no jerk, no overshoot)
    float trackSpeed = 1.55f;                      // m/s (5.6 km/h, high range)
    float turnSpeed = 0.38f;                       // rad/s counter-rotating
};
// A heap of earth the player dug and dropped.
struct SpoilHeap {
    glm::vec2 position{0.0f};
    float size = 0.0f; // buckets in it
};
// The arm's joints in the excavator's own frame (origin on the ground under the middle of the
// tracks, +Z the way the house faces): the boom foot, the boom tip, the stick tip (the bucket's
// pivot) and the bucket's teeth.
struct ExcavatorShape {
    float footY = 1.85f, footZ = 0.95f, boomLen = 5.7f, stickLen = 2.9f, bucketLen = 1.45f;
};
void excavatorJoints(const ExcavatorShape& s, const Excavator& e, glm::vec3& foot, glm::vec3& boomTip, glm::vec3& stickTip,
                     glm::vec3& teeth);

// A rat (Norway rat: the city's), out foraging near the garbage carts or running for its burrow.
struct Rat {
    enum class State : uint8_t { Forage, Pause, Run, Hidden };
    uint32_t id = 0;
    uint64_t block = 0;      // blockKey of the block it lives on
    int bx = 0, bz = 0;
    glm::vec2 position{0.0f}, goal{0.0f}, burrow{0.0f};
    float yaw = 0.0f, speed = 0.0f, timer = 0.0f;
    State state = State::Forage;
    float stride = 0.0f;     // run cycle (radians)
};

// A car of yours in the city impound.
struct ImpoundedCar {
    int model = 0;
    uint32_t paint = 0;
    float damage = 0.0f;
    int lot = 0;      // index into impoundLots()
    int dayTowed = 0; // dayIndex
};

struct ImpoundLot {
    std::string name;
    glm::vec2 gate{0.0f}; // where you walk up and pay
};
// The city's auto pounds (from the map draft's impounds).
const std::vector<ImpoundLot>& impoundLots(const World& world);

// Things the rest of the game hears about.
struct CityEvent {
    enum class Kind {
        Ticket,   // a ticket on your car (amount: the fine, charged to your wallet)
        Towed,    // your car's been towed (text: where to)
        Paid,     // you paid at the impound (amount)
        Released, // your car is waiting outside the impound gate
        Message,  // something for the screen
        Bought,   // you bought something from a street vendor (amount: its price; item: body::ItemId)
        OnTheNews, // you're on TV (text: which station; position: where): a live shot or the helicopter
        Footage,  // the news helicopter's live pictures show where you are (position): the police watch too
    };
    Kind kind = Kind::Message;
    int amount = 0;
    glm::vec3 position{0.0f};
    std::string text;
    int item = -1; // (Bought)
};

// A stretch of lane closed by a crew's cones (traffic drives round it).
struct WorkZone {
    glm::vec2 centre{0.0f}, forward{0.0f, 1.0f};
    float halfLength = 4.0f, halfWidth = 1.4f;
    bool stop = false; // traffic stops and waits at it (a school bus's stop arm), it doesn't go round
};

struct CityInput {
    double clock = 8.0;         // game hours (body::Body::clock)
    glm::vec3 player{0.0f};     // feet (or the car, when driving)
    bool onFoot = true;
    const Car* playerCar = nullptr; // the car the player is in, if any
    bool interact = false;      // E pressed (the impound gate)
    int cash = 0;               // in the wallet (what the impound can take)
    construction::ConstructionSystem* construction = nullptr; // building sites to send trucks and trades to
    const weather::WeatherSystem* weather = nullptr; // snow on the roads (Snow Command)
    weather::StormDamage* storm = nullptr;           // what the storms brought down, and the jobs to put it right
    const weather::FloodField* floods = nullptr;     // standing water (pump trucks)
    weather::SnowTracks* tracks = nullptr;           // where the plows leave their scraped lanes and salt
    float time = 0.0f;                               // game seconds (for the marks)
    float temperature = 20.0f;  // C, at the player (the weather)
    float rain = 0.0f;          // mm/h of rain or snow at the player
    bool browse = false;        // N pressed (a vendor's menu: the next thing on it)
    // The news (city/NewsCrews.cpp): stories and the police's interest in you.
    std::vector<NewsLead> leads;
    int wantedStars = 0;
    glm::vec3 wantedAt{0.0f};   // where the police last knew you were
    bool policeSeeYou = false;  // an officer or the police helicopter has eyes on you now
};

class CityServices {
public:
    explicit CityServices(const std::vector<CarModelData>& models);
    ~CityServices();

    // Drops every crew and their trucks and people (a new world, a reset).
    void clear(TrafficSystem* traffic, PedestrianSystem* people);
    void step(const World& world, const CityInput& in, TrafficSystem* traffic, PedestrianSystem* people, CarSystem& cars,
              float dt);
    std::vector<CityEvent> takeEvents();

    // ---- What CityView draws ----
    const std::vector<std::unique_ptr<Crew>>& crews() const { return m_crews; }
    // A block's garbage carts (cached).
    const std::vector<CartSpot>& carts(const World& w, int bx, int bz) const;
    // Is this cart at the kerb right now (collection day), and has it been emptied?
    bool cartOut(const World& world, const CartSpot& c) const;
    bool cartEmptied(const World& world, const CartSpot& c) const;
    const CartLive* cartLive(uint64_t id) const;
    bool ticketed(uint32_t carId) const { return m_tickets.count(carId) != 0; }
    bool swept(const World& world, const Face& f) const; // swept today already
    // The impound prompt ("E: pay $175 and take your Toyoyo Calmly"), or empty.
    const std::string& prompt() const { return m_prompt; }
    bool keysTaken() const { return !m_prompt.empty(); }
    const std::vector<ImpoundedCar>& impounded() const { return m_impounded; }
    double clock() const { return m_clock; }

    // The last car the player drove (towed if they leave it on a sweeping-day block).
    void setPlayerCar(uint32_t carId) { m_playerCarId = carId; }

    // ---- Dev menu and tests ----
    // A garbage truck (with its crew) to the nearest served block to `near`, now. False if none in reach.
    bool sendGarbageTruck(const World& world, TrafficSystem& traffic, PedestrianSystem& people, glm::vec2 near);
    // A sweeper to the nearest street faces to `near` (force: whether or not they're due today).
    bool sendSweeper(const World& world, TrafficSystem& traffic, glm::vec2 near, bool force = true);
    // Is a tow truck already on its way for this car?
    bool towComing(uint32_t carId) const
    {
        for (const auto& t : m_pendingTows)
            if (t.carId == carId)
                return true;
        return m_towClaimed.count(carId) != 0;
    }
    // A parking aide walking the face nearest `near`.
    bool sendParkingAide(const World& world, PedestrianSystem& people, glm::vec2 near);
    // A tow truck for this car.
    bool sendTowTruck(const World& world, TrafficSystem& traffic, PedestrianSystem& people, const Car& car, bool playerCar);
    // Arrested out of your own car: the police have it towed straight to the nearest auto pound
    // (Chicago's rule for a DUI or an arrest at a stop). The car is taken off the street.
    void impoundAfterArrest(const World& world, CarSystem& cars, Car& car);
    // ---- Road crews ----
    const std::vector<Pothole>& potholes(const World& w, int bx, int bz) const;
    // Is this pothole open right now (else: a patch of newer asphalt)?
    bool potholeOpen(const World& world, const Pothole& p) const;
    // An open pothole under `p` (its depth, and how close to its middle 0..1). False if none.
    bool potholeUnder(const World& world, glm::vec2 p, float& depth) const;
    // A pothole crew to the nearest open pothole to `near` (due or not). False if none in reach.
    bool sendPotholeCrew(const World& world, TrafficSystem& traffic, PedestrianSystem& people, glm::vec2 near);
    const std::vector<WorkZone>& workZones() const { return m_workZones; }
    int potholesFilled() const { return m_potholesFilled; }
    // ---- Animal control ----
    // The kennel van for the dog of `ownerId` (its owner dead or down). False if it can't come.
    bool sendAnimalControl(const World& world, TrafficSystem& traffic, PedestrianSystem& people, uint32_t ownerId);
    int dogsTaken() const { return m_dogsTaken; }
    // ---- ComEdy line crews ----
    // A block's street poles (cached).
    const std::vector<PoleSite>& poles(const World& w, int bx, int bz) const;
    // Does this pole have line work booked today, and has it been done?
    bool poleJobToday(const PoleSite& p, float* hour = nullptr) const;
    bool poleJobDone(const PoleSite& p) const;
    // A line crew to the nearest street pole to `near` (booked or not). False if none in reach.
    bool sendLineCrew(const World& world, TrafficSystem& traffic, PedestrianSystem& people, glm::vec2 near);
    int lineJobsDone() const { return m_lineJobsDone; }
    // ---- Rats and the Bureau of Rodent Relations ----
    // The rat burrows on a block (beside its garbage carts) and how ratty it is (0..1).
    const std::vector<glm::vec2>& ratBurrows(const World& w, int bx, int bz) const;
    float rattiness(const World& w, int bx, int bz) const;
    // Baited in the last three weeks (the rats are dying off)? Burrows baited on this visit.
    bool blockBaited(int bx, int bz) const;
    bool burrowBaited(glm::vec2 burrow) const { return m_burrowsBaited.count(burrowKey(burrow)) != 0; }
    // The rats out now (near the player), and how many have squeaked (CityAudio).
    const std::vector<Rat>& rats() const { return m_rats; }
    int ratSqueaks() const { return m_ratSqueaks; }
    glm::vec2 lastSqueak() const { return m_squeakAt[(m_ratSqueaks + kSqueakRing - 1) % kSqueakRing]; }
    // Squeak number n (counting from 0), while it is still among the last kSqueakRing.
    static constexpr int kSqueakRing = 16;
    glm::vec2 squeakAt(int n) const { return m_squeakAt[n % kSqueakRing]; }
    // A baiter to the rattiest block near `near` that has burrows. False if none.
    bool sendRodentCrew(const World& world, TrafficSystem& traffic, PedestrianSystem& people, glm::vec2 near);
    int burrowsBaitedTotal() const { return m_burrowsBaitedTotal; }
    // Pretend it's been `days` since the block was baited (tests).
    void ageBaiting(int days)
    {
        for (auto& b : m_blockBaited)
            b.second -= days;
    }
    // ---- Building sites (construction/: rebuilding what was wrecked, the city's own work) ----
    // In working hours, the nearest sites in sight get real trucks and trades for what their
    // stage needs; sites out of sight serve themselves (ConstructionSystem::selfServe).
    const std::vector<Excavator>& excavators() const { return m_excavators; }
    // ---- Excavators anyone can drive (city/Excavators.cpp) ----
    // Sets one down on the ground at `position` (bucket resting in front of it), not working any
    // site: the dev menu, --excavator, tests. Returns its id.
    uint32_t parkExcavator(const World& world, glm::vec2 position, float yaw);
    Excavator* excavator(uint32_t id);
    const Excavator* excavator(uint32_t id) const;
    // The one whose cab door is nearest `feet`, within `reach` (0 if none): what F climbs into.
    uint32_t excavatorAtDoor(glm::vec3 feet, float reach) const;
    // The player climbs in / out: it stops working the site and stays exactly as they leave it.
    void takeExcavator(uint32_t id);
    void leaveExcavator(uint32_t id);
    // Runs the controls for one step (the player's machine).
    void operateExcavator(const World& world, uint32_t id, const ExcavatorControls& in, float dt);
    const ExcavatorLimits& excavatorLimits() const { return m_exLimits; }
    const std::vector<SpoilHeap>& spoilHeaps() const { return m_spoil; }
    // Where the cab's door, its sill and the operator's seat are, in the world (for climbing in).
    static glm::quat excavatorHouse(const Excavator& e);
    static glm::vec3 excavatorBase(const Excavator& e) { return {e.position.x, e.ground, e.position.y}; }
    // A truck (or the builders, or the excavator) for one need of a site's current stage, now,
    // working hours or not. False if it can't come (no such site, no road at its gate).
    bool sendSiteCrew(const World& world, TrafficSystem& traffic, PedestrianSystem& people, construction::ConstructionSystem& sites,
                      uint32_t siteId, uint8_t need);
    int siteLoadsHauled() const { return m_siteLoads; }   // dump trucks driven off full
    int sitePours() const { return m_sitePours; }         // mixers emptied
    int siteLifts() const { return m_siteLifts; }         // boom truck lifts finished
    int siteNeedsMet() const { return m_siteNeedsMet; }   // needs marked done by real crews
    int siteNeedsForced() const { return m_siteForced; }  // ... and by a crew that couldn't (logged why)
    int bucketsDumped() const { return m_bucketsDumped; } // excavator buckets into a dump body (CityAudio)
    static constexpr int kTruckLoads = 4;                 // buckets that fill a dump body
    int maxSites = 2;                                     // sites acted out at once

    // ---- The Crook County Medical Examiner ----
    // A body that's lain a while near the player (or one the paramedics called and covered) gets
    // the removal van: photographed, bagged, lifted onto the cot and driven to the morgue.
    bool sendCoroner(const World& world, TrafficSystem& traffic, PedestrianSystem& people, uint32_t bodyId);
    int bodiesRemoved() const { return m_bodiesRemoved; }
    int photosTaken() const { return m_photos; }   // camera shutters (CityAudio)
    int bagsZipped() const { return m_bagsZipped; } // body bag zips (CityAudio)
    float coronerAfter = 150.0f;        // seconds a body lies before the van's called
    float coronerAfterCovered = 40.0f;  // ... once paramedics have called it and covered it
    // ---- Mail ----
    // Monday to Saturday, 10 AM - 4:30 PM, each house block near the player gets its carrier once
    // a day: the truck parks, the carrier walks the houses with the satchel and drives on.
    bool sendMailCarrier(const World& world, TrafficSystem& traffic, PedestrianSystem& people, glm::vec2 near);
    bool mailToday(const World& world, int bx, int bz, float* hour = nullptr) const;
    int mailDelivered() const { return m_mailDelivered; } // houses
    // ---- School buses ----
    // School days (Monday to Friday), 6:30-8:30 AM and 2:15-4:15 PM: a yellow bus runs a few stops
    // on the house blocks near the player. At each stop it flashes ambers, stops, swings the stop
    // arm out with the reds flashing, and traffic behind it (both lanes its way) waits. (The
    // children are aboard or meet it out of sight: like other games of this kind, Redline has no
    // children in its streets.)
    bool sendSchoolBus(const World& world, TrafficSystem& traffic, glm::vec2 near);
    bool schoolBusHours() const;
    int busStopsMade() const { return m_busStops; }
    int busDoors() const { return m_busDoors; } // the doors folding open (CityAudio)
    // ---- Landscapers ----
    // Weekdays 8 AM - 5 PM, a crew mows, edges and blows a house's front yard now and then.
    bool sendLandscapers(const World& world, TrafficSystem& traffic, PedestrianSystem& people, glm::vec2 near);
    int yardsDone() const { return m_yardsDone; }
    // What a landscaper (c.people[i]) has in hand: 0 nothing, 1 a string trimmer, 2 a leaf blower;
    // and whether that tool's running.
    static int landscaperTool(const Crew& c, size_t i, bool* running = nullptr);
    int mailboxesShut() const { return m_mailboxLids; }   // mailbox lids (CityAudio)
    // ---- Snow Command (winter S4) ----
    // When snow is falling or lying on the streets near the player, up to two
    // plow-spreaders work the street faces round them, any hour: salt goes
    // down as soon as it snows (and on ice), the blade comes down once about
    // an inch has built up on the lane. Each face remembers how much snow
    // had fallen when it was plowed, so the lane stays clearer than the rest
    // of the tile until new snow builds up again.
    bool sendSnowPlow(const World& world, TrafficSystem& traffic, glm::vec2 near, bool force = true);
    // The road at `p` as the plows left it: the tile's snow `g` (from the weather) with what's
    // been plowed off or salted on the near face's lane taken into account. Unchanged off the city's streets.
    void winterRoad(const World& world, glm::vec2 p, weather::GroundWater& g) const;
    const FaceWinter* faceWinter(const Face& f) const;
    const std::unordered_map<uint64_t, FaceWinter>& facesWinter() const { return m_faceWinter; }
    int plowPasses() const { return m_plowPasses; } // faces plowed by a truck you could see
    int saltPasses() const { return m_saltPasses; }
    float plowMetres() const { return m_plowMetres; }
    // ---- Snow bans and dibs (winter S4b; city/SnowBans.cpp) ----
    // Which ban, if any, is on for this face right now.
    SnowBan banNow(const World& world, const Face& f) const;
    bool twoInchBan() const { return m_twoInchBan; }
    // Dibs chairs out on the side streets (a big snow lying).
    bool dibsOut() const { return m_dibs; }
    int day() const { return m_day; }
    int banTows() const { return m_banTows; }
    int dibsNotes() const { return m_dibsNotes; }
    // Hold the ban and dibs state as set (tests): skip the weather's say.
    bool holdSnowRules = false;
    void setSnowRules(bool twoInchBan, bool dibs, float dayOfYear)
    {
        m_twoInchBan = twoInchBan;
        m_dibs = dibs;
        m_dayOfYear = dayOfYear;
    }
    // ---- Street vendors ----
    // Paleteros, eloteros, the tamale man, hot dog carts, StreetWiser sellers and Mister Melty's
    // ice cream truck, each in its own hours, weather and kind of district near the player.
    // People walk over and buy; walk up yourself and E buys (N: the other thing on the menu).
    bool sendVendor(const World& world, TrafficSystem& traffic, PedestrianSystem& people, VendorKind kind, glm::vec2 near);
    // Is it this vendor's time and weather? (hour 0..24, weekday 0 Monday, degrees C, rain mm/h.)
    static bool vendorOut(VendorKind kind, float hour, int weekday, float temperature, float rain);
    int vendorSales() const { return m_vendorSales; }   // to people on the street
    int playerPurchases() const { return m_playerPurchases; }
    int bellRings() const { return m_bellRings; }       // a paletero's bells (CityAudio)
    // Something on a vendor's menu: what it is and what it costs.
    struct VendorItem {
        int item = 0; // body::ItemId
        const char* label = "";
        int price = 0;
    };
    static std::vector<VendorItem> vendorMenu(VendorKind kind);

    // ---- The news ----
    // A live truck from one of the stations parks back from a big story (a building fire, shots
    // fired, a body, an explosion) once it's been going a minute: the photographer sets up the
    // camera, the reporter does live shots with the scene behind, onlookers gather behind them.
    // The helicopter comes out for police chases (three stars) and the biggest stories.
    bool sendNewsVan(const World& world, TrafficSystem& traffic, PedestrianSystem& people, const glm::vec3& scene,
                     const std::string& what, uint32_t lead = 0, int station = -1);
    void sendNewsChopper(const glm::vec3& story, const std::string& what, bool chase, int station = -1);
    const NewsChopper& newsChopper() const { return m_chopper; }
    // What a reporter's saying on the air right now (CityAudio/main speak it near them).
    struct NewsLine {
        std::string who, text;
        glm::vec3 at{0.0f};
        int voice = 0;       // MissionVoice's voices: 0/1 a man, 2/6 a woman
        uint32_t serial = 0; // new line = new serial
    };
    const NewsLine& newsLine() const { return m_newsLine; }
    // Everything that went out on the air (for the phone's news app).
    struct NewsStory {
        NewsStation station = NewsStation::Wgnope9;
        std::string headline;
        double clock = 0.0;  // game hours
        glm::vec3 at{0.0f};
        bool player = false; // the player was in the pictures
    };
    const std::vector<NewsStory>& newsStories() const { return m_newsStories; }
    int liveShots() const { return m_liveShots; }
    int onlookersWaving() const { return m_onlookers; }
    int masts() const { return m_mastsRaised; }    // masts and dishes put up (CityAudio: the air and the motor)
    int playerOnAir() const { return m_playerOnAir; } // times the player walked into a live shot
    bool newsCrews = true; // trucks and the helicopter go out by themselves (off in the checks that aren't about them)
    float newsAfter = 60.0f; // seconds a story runs before a truck is sent

    // ---- After a storm (city/StormCrews.cpp) ----
    // Any hour, any weather once the wind's down: the jobs weather::StormDamage lists near the
    // player get a crew, live wires first, then roads, then yards. ComEdy's bucket truck makes
    // live wires safe (cuts them clear at the pole), stands a snapped pole back up with its winch
    // and strings the line again, and hangs a new transformer where lightning blew one; the
    // Bureau of Forgetry saws fallen trees up, chips the crown and leaves the trunk in rounds at
    // the kerb; Water Mismanagement pumps out flooded streets and puts back manhole lids.
    bool sendStormCrew(const World& world, TrafficSystem& traffic, PedestrianSystem& people, weather::StormDamage& storm,
                       uint32_t jobId);
    bool stormCrews = true;      // crews go out to storm jobs by themselves
    int maxStormCrews = 4;       // at once, all kinds
    float stormWindCap = 17.0f;  // m/s: crews don't go up in a bucket or fell in a gale (they wait it out)
    int treesCleared() const { return m_treesCleared; }
    int wiresMadeSafe() const { return m_wiresMadeSafe; }
    int linesRestrung() const { return m_linesRestrung; }
    int polesStood() const { return m_polesStood; }
    int transformersHung() const { return m_transformersHung; }
    int floodsPumped() const { return m_floodsPumped; }
    int lidsReplaced() const { return m_lidsReplaced; }
    int lidClanks() const { return m_lidClanks; }    // a lid dropped back in its frame (CityAudio)
    int logDrops() const { return m_logDrops; }      // a round sawn off and dropped (CityAudio)
    const std::vector<LogRound>& logRounds() const { return m_logRounds; }
    // What a tree crew member (c.people[i]) has in hand: 0 nothing, 1 a chainsaw (running?),
    // 2 an armful of brush being dragged to the chipper.
    static int forestryTool(const Crew& c, size_t i, bool* running = nullptr);
    // The chipper's infeed and its spout over the truck's box, in the world (truck pose given).
    static glm::vec3 chipperInfeed(const glm::vec3& truckPos, const glm::quat& truckRot, float halfLength);

    int crewsOut(CrewKind k) const;
    int cartsEmptied() const { return m_cartsEmptied; }
    int ticketsWritten() const { return m_ticketsWritten; }
    int carsTowed() const { return m_carsTowed; }

    // Tuning.
    bool enabled = true;
    // School buses, landscaping crews and street vendors set off by themselves in their hours
    // (busDirector, landscapeDirector, vendorDirector). RedlineCityServicesChecks and
    // RedlineFightChecks turn this off so they do not wander into scenes about something else.
    bool scheduledRuns = true;
    float crewRange = 220.0f;   // crews are acted out within this of the player
    float noticeRange = 180.0f; // blocks this close count as "watched": their work waits for a real truck
    float ratRange = 50.0f;     // rats are out within this of the player
    // The parking filter (Cars.h): on sweeping day only scofflaws' cars stay parked.
    static bool parkingFilter(const void* context, const ParkedSlot& slot);
    void setWorld(const World* world) { m_world = world; }

private:
    Crew& newCrew(CrewKind kind);
    void removeCrew(Crew& c, TrafficSystem* traffic, PedestrianSystem* people);
    void director(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people, CarSystem& cars);
    void watchBlocks(const World& w, const CityInput& in);
    void stepGarbage(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt);
    void stepSweeper(const World& w, Crew& c, TrafficSystem& traffic, float dt);
    void stepAide(const World& w, Crew& c, PedestrianSystem& people, CarSystem& cars, float dt);
    void stepTow(const World& w, const CityInput& in, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, CarSystem& cars,
                 float dt);
    void stepImpound(const World& w, const CityInput& in, CarSystem& cars);
    void stepPothole(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt);
    void stepAnimal(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt);
    void watchPotholes(const World& w, const CityInput& in);
    void roadDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people);
    void animalDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people);
    bool startPotholeCrew(const World& w, TrafficSystem& traffic, PedestrianSystem& people, const Pothole& hole);
    void stepLine(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt);
    void lineDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people);
    bool startLineCrew(const World& w, TrafficSystem& traffic, const PoleSite& pole);
    void stepRodent(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt);
    void rodentDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people);
    bool startRodentCrew(const World& w, TrafficSystem& traffic, int bx, int bz);
    void stepRats(const World& w, const CityInput& in, const PedestrianSystem* people, const TrafficSystem* traffic, float dt);
    void siteDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people);
    bool startSiteTruck(const World& w, TrafficSystem& traffic, const construction::Site& site, uint8_t need);
    bool startExcavator(const World& w, const construction::Site& site);
    void stepSite(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt);
    void stepExcavators(const World& w, TrafficSystem& traffic, float dt);
    void markSite(uint32_t siteId, uint8_t need, const char* forcedWhy = nullptr);
    void coronerDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people);
    void stepCoroner(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt);
    void mailDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people);
    bool startMail(const World& w, TrafficSystem& traffic, int bx, int bz);
    void stepMail(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt);
    void busDirector(const World& w, const CityInput& in, TrafficSystem& traffic);
    void snowDirector(const World& w, const CityInput& in, TrafficSystem& traffic);
    void banDirector(const World& w, const CityInput& in, CarSystem& cars);
    void stepSnowPlow(const World& w, const CityInput& in, Crew& c, TrafficSystem& traffic, float dt);
    bool faceNeedsPlow(const World& w, const Face& f, bool* salt) const;
    void finishPlowFace(const World& w, Crew& c, const Face& f, bool sawIt);
    bool startBus(const World& w, TrafficSystem& traffic, const std::vector<std::pair<glm::vec2, glm::vec2>>& stops);
    void stepBus(const World& w, Crew& c, TrafficSystem& traffic, float dt);
    void landscapeDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people);
    void vendorDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people);
    void stepVendor(const World& w, const CityInput& in, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt);
    void stepIceCream(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt);
    void vendorCustomers(const World& w, Crew& c, PedestrianSystem& people, float dt);
    void vendorPlayer(const CityInput& in);
    void newsDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people);
    void stepNews(const World& w, const CityInput& in, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt);
    void newsOnlookers(const World& w, Crew& c, PedestrianSystem& people, float dt);
    void stepNewsChopper(const World& w, const CityInput& in, float dt);
    void newsSays(const Crew& c, const Pedestrian& reporter, const std::string& text);
    bool startLandscapers(const World& w, TrafficSystem& traffic, int bx, int bz);
    void stepLandscapers(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt);
    void stormDirector(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people);
    bool startForestry(const World& w, TrafficSystem& traffic, const weather::StormDamage& storm, const weather::StormJob& job);
    bool parkStormLine(const World& w, Crew& c, TrafficSystem& traffic, TrafficAgent* a, glm::vec3 base);
    bool startStormLine(const World& w, TrafficSystem& traffic, const weather::StormDamage& storm, const weather::StormJob& job);
    bool startWaterCrew(const World& w, TrafficSystem& traffic, const weather::StormJob& job);
    void stepForestry(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt);
    void stepStormLine(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt);
    void stepWaterPump(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt);
    void stepSewer(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt);
    // Signs off a storm crew's job (StormDamage::finishJob), or hands it back uncrewed.
    void stormFinish(Crew& c);
    void stormRelease(Crew& c);
    void releaseSites(); // every site back to serving itself
    const construction::Site* siteById(uint32_t id) const;
    static uint64_t burrowKey(glm::vec2 b) { return (uint64_t(uint32_t(int32_t(std::floor(b.x * 4.0f)))) << 32) | uint32_t(int32_t(std::floor(b.y * 4.0f))); }
    // Crew members scared off or hurt: drop them, bring the calm ones back. Returns how many are on the job.
    size_t tendCrew(Crew& c, PedestrianSystem& people, glm::vec2 base);
    void impoundRecord(const World& w, CarSystem& cars, const Car& car, const std::string& what);
    void checkPlayerCar(const World& w, const CityInput& in, TrafficSystem* traffic, PedestrianSystem* people, CarSystem& cars);
    bool planGarbage(const World& w, Crew& c, int bx, int bz);
    bool blockDone(const World& w, int bx, int bz) const;
    void ticket(const World& w, const Car& car, bool playerCar, const char* why = "street cleaning", int amount = kStreetCleaningTicket);
    TrafficAgent* truckOf(TrafficSystem& traffic, const Crew& c) const;

    const std::vector<CarModelData>& m_models;
    int m_garbageModel = -1, m_sweeperModel = -1, m_towModel = -1, m_roadModel = -1, m_animalModel = -1, m_lineModel = -1, m_pickupModel = -1;
    int m_dumpModel = -1, m_mixerModel = -1, m_boomTruckModel = -1;
    int m_coronerModel = -1, m_mailModel = -1, m_busModel = -1, m_plowModel = -1;
    // After a storm.
    int m_chipModel = -1, m_pumpModel = -1;
    weather::StormDamage* m_storm = nullptr;
    const weather::FloodField* m_floods = nullptr;
    float m_wind = 0.0f; // m/s at the player (crews wait out a gale)
    std::unordered_set<uint32_t> m_stormClaimed; // job ids a crew's on
    std::vector<LogRound> m_logRounds;
    int m_treesCleared = 0, m_wiresMadeSafe = 0, m_linesRestrung = 0, m_polesStood = 0, m_transformersHung = 0;
    int m_floodsPumped = 0, m_lidsReplaced = 0, m_lidClanks = 0, m_logDrops = 0;
    // Snow Command: each face's plowing and salting, faces a plow has taken on.
    std::unordered_map<uint64_t, FaceWinter> m_faceWinter;
    std::unordered_set<uint64_t> m_plowClaimed;
    const weather::WeatherSystem* m_weather = nullptr;
    int m_plowPasses = 0, m_saltPasses = 0;
    float m_plowMetres = 0.0f, m_plowCooldown = 0.0f;
    // Snow bans and dibs.
    float m_dayOfYear = 196.0f;
    bool m_twoInchBan = false, m_dibs = false;
    float m_banCooldown = 0.0f, m_myCarOnBan = 0.0f, m_myCarInDibs = 0.0f;
    uint64_t m_dibsTaken = 0; // the dibs spot your car is in (slot id)
    int m_dibsStage = 0;      // 0 nothing yet, 1 the note, 2 the tyre
    int m_banTows = 0, m_dibsNotes = 0;
    // School buses: blocks a bus has stopped at this run (morning or afternoon), stops made.
    std::unordered_set<uint64_t> m_busServed;
    int m_busRun = -1; // dayIndex * 2 + (afternoon)
    int m_busStops = 0, m_busDoors = 0;
    float m_busCooldown = 0.0f;
    // Landscapers: yards done today (by lot), the block a crew's on.
    std::unordered_set<uint64_t> m_yardsToday, m_yardClaimed;
    int m_yardsDone = 0;
    int m_iceCreamModel = -1;
    int m_vendorSales = 0, m_playerPurchases = 0, m_bellRings = 0;
    float m_vendorCooldown[int(VendorKind::Count)] = {};
    int m_vendorPick = 0; // the menu row picked (N)
    uint32_t m_vendorPickCrew = 0; // ... at this vendor
    // The news: a model per station, stories covered (lead ids), the helicopter, what's on the air.
    int m_newsModels[int(NewsStation::Count)] = {-1, -1, -1, -1};
    std::unordered_set<uint32_t> m_newsCovered;
    std::unordered_map<uint32_t, float> m_newsSeen; // lead id -> game seconds it was last handed over
    std::vector<NewsLead> m_leads; // this second's stories: the game's, and bodies lying in the street
    NewsChopper m_chopper;
    NewsLine m_newsLine;
    std::vector<NewsStory> m_newsStories;
    float m_wantedFor = 0.0f, m_newsCooldown = 0.0f, m_chopperQuiet = 0.0f;
    int m_liveShots = 0, m_onlookers = 0, m_mastsRaised = 0, m_playerOnAir = 0;
    uint32_t m_newsSerial = 0;
    float m_yardCooldown = 0.0f;
    // The medical examiner: how long each body near the player has lain (id -> seconds), bodies
    // a van is coming for.
    std::unordered_map<uint32_t, float> m_bodyLying;
    std::unordered_set<uint32_t> m_bodiesClaimed;
    int m_bodiesRemoved = 0, m_photos = 0, m_bagsZipped = 0;
    // Mail: blocks done today, the block a carrier is on.
    std::unordered_set<uint64_t> m_mailDone, m_mailClaimed;
    int m_mailDelivered = 0, m_mailboxLids = 0;
    const World* m_world = nullptr;
    std::vector<std::unique_ptr<Crew>> m_crews;
    uint32_t m_nextCrew = 1;
    double m_clock = 8.0;
    int m_day = 0;
    float m_hour = 8.0f;
    float m_scanTimer = 0.0f;
    glm::vec3 m_player{0.0f};

    // Garbage: blocks done today (by key), carts emptied today, carts out of place.
    std::unordered_set<uint64_t> m_blocksDone;
    std::unordered_set<uint64_t> m_blocksWatched; // in noticeRange (their work waits for a truck)
    std::unordered_set<uint64_t> m_blocksClaimed; // a truck is on it
    std::unordered_set<uint64_t> m_cartsDone;
    std::unordered_map<uint64_t, CartLive> m_live;
    mutable std::unordered_map<uint64_t, std::vector<CartSpot>> m_cartCache;
    // Street sweeping: faces swept today, watched faces.
    std::unordered_set<uint64_t> m_facesSwept;
    std::unordered_set<uint64_t> m_facesWatched;
    std::unordered_set<uint64_t> m_facesClaimed;
    // Tickets on cars (by car id) and towed slots (by slot id, today).
    std::unordered_map<uint32_t, int> m_tickets; // car id -> day ticketed
    std::unordered_set<uint64_t> m_towedSlots;
    std::unordered_set<uint32_t> m_towClaimed;   // cars a tow truck is after
    struct PendingTow {
        uint32_t carId = 0;
        bool playerCar = false;
    };
    std::vector<PendingTow> m_pendingTows;       // ticketed, waiting for the tow truck
    std::unordered_set<uint64_t> m_forcedPickup; // blocks the dev menu sent a truck to (collection day today)
    uint32_t m_playerCarId = 0;
    float m_playerCarParked = 0.0f;              // seconds it's stood on a sweeping block in the no-parking hours
    std::vector<ImpoundedCar> m_impounded;
    std::string m_prompt;
    std::vector<CityEvent> m_events;
    int m_cartsEmptied = 0, m_ticketsWritten = 0, m_carsTowed = 0;
    // Potholes: per block (cached), filled this cycle (by potholeKey), watched, claimed by a crew.
    mutable std::unordered_map<uint64_t, std::vector<Pothole>> m_potholeCache;
    std::unordered_set<uint64_t> m_potholesFixed, m_potholesWatched, m_potholesClaimed;
    std::vector<WorkZone> m_workZones;
    int m_potholesFilled = 0;
    // Animal control: owners whose dog a van has come for (or already taken).
    std::unordered_set<uint32_t> m_dogsClaimed;
    std::unordered_map<uint32_t, float> m_dogAlone; // owner id -> seconds their dog's been on its own
    int m_dogsTaken = 0;
    // Line crews: poles per block (cached), jobs done (by pole id and day).
    mutable std::unordered_map<uint64_t, std::vector<PoleSite>> m_poleCache;
    std::unordered_set<uint64_t> m_poleJobsDone, m_poleJobsClaimed;
    int m_lineJobsDone = 0;
    // Rats: burrows per block (cached), the rats out, blocks baited (day), burrows baited (this visit).
    mutable std::unordered_map<uint64_t, std::vector<glm::vec2>> m_burrowCache;
    std::vector<Rat> m_rats;
    uint32_t m_nextRat = 1;
    std::unordered_map<uint64_t, int> m_blockBaited;
    std::unordered_set<uint64_t> m_burrowsBaited, m_ratBlocksClaimed;
    int m_burrowsBaitedTotal = 0, m_ratSqueaks = 0;
    glm::vec2 m_squeakAt[kSqueakRing]{};
    // Building sites: the sites (this step), excavators on them, sites acted out now, when each
    // need was asked for (site id << 8 | need -> seconds waiting), tallies.
    construction::ConstructionSystem* m_sites = nullptr;
    std::vector<Excavator> m_excavators;
    uint32_t m_nextExcavator = 1;
    ExcavatorLimits m_exLimits;
    std::vector<SpoilHeap> m_spoil;
    void settleExcavator(const World& w, Excavator& e, float dt); // a parked one lowers its bucket to the ground
    std::unordered_set<uint32_t> m_sitesCrewed;
    std::unordered_map<uint64_t, float> m_siteAsked;
    int m_siteLoads = 0, m_sitePours = 0, m_siteLifts = 0, m_siteNeedsMet = 0, m_siteForced = 0, m_bucketsDumped = 0;
};

} // namespace sandbox::city
