#pragma once
// vvslov's new set of cars, handed over whole (tools/cars/newset/convert.py): each is drawn from the
// one-offs' kind of packs (OneOffCars.h: a light pack always loaded, the full car piece by piece up close),
// and its sizes, wheels, seats and moving pieces come from assets/cars/<slug>/<slug>.parts.

#include "CarModels.h"

#include <map>
#include <string>
#include <vector>

namespace sandbox {

struct NewSetSpec {
    glm::vec3 size{0.0f};
    float wheelbase = 0.0f, frontAxleZ = 0.0f, rearAxleZ = 0.0f, frontTrack = 0.0f, rearTrack = 0.0f;
    float tyreRadius = 0.0f, tyreWidth = 0.0f, rimRadius = 0.0f;
    float rearTyreRadius = 0.0f, rearTyreWidth = 0.0f, rearRimRadius = 0.0f;
    float lock = 34.0f, travel = 0.0f, mass = 0.0f;
    float droop = 0.0f; // how far a wheel hangs below rest, when the file says (a rigid axle: a few cm)
    std::string drive;
    glm::vec3 paint{-1.0f}; // the colour it was handed over in (sRGB); -1 = none given
    std::map<std::string, glm::vec3> wheels, seats, points;
    std::vector<PiecePart> parts;
    std::vector<CarModelData::Beacon> beacons; // "beacon red|blue lo hi": its red and blue lamps
    // The heavy trucks and trailers (tools/cars/newset/heavy.py):
    bool rearSteer = false;            // steered by the back wheels (a street sweeper)
    bool worn = false;                 // `wear 1`: wear and dirt baked in (tools/cars/newset/wear.py): keep its paint's grime mask
    bool tracked = false;              // a crawler: on tracks (VehicleSettings::tracked), its wheels not drawn
    bool wheelsHidden = false;         // `wheels_hidden`: its own wheels are pieces (a loader's on its front frame)
    float topSpeed = 0.0f;             // km/h, a machine's own (its tracks' governed speed); 0 = not given
    std::string seatOn;                // the piece the driver's seat turns with (an excavator's upper), "" = the body
    std::vector<std::pair<std::string, glm::vec3>> tips; // `tip piece x y z`: a tool's corners that meet the world first
    // A machine's levers (lift, swing, reach, tilt, swing2, reach2): `lever N name`, `lever_range N lo hi`, `swing_wraps`.
    std::array<float, 6> leverLow{-1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f};
    std::array<float, 6> leverHigh{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    std::array<std::string, 6> leverNames;
    bool swingWraps = false;
    float trackLength = 0.0f;          // a tank's: once round its loop of shoes (m); given, it's skid steered (VehicleSettings::skidSteer)
    float kneel = 0.0f;                // how far a bus's front kerb-side corner comes down at a stop (m)
    int hitch = 0;                     // a caravan's coupler: 1 a ball, 2 a fifth wheel in a pickup's bed (CarDesign::hitch)
    bool singleAxle = false;           // one real axle (CarDesign::singleAxle)
    bool heavy = false, towed = false; // a truck or trailer; a trailer (no steer axle: its two axles are the pairs)
    float load = 0.0f;                 // a full load, kg
    float kingpin = 0.0f;              // the front wheels steer about a pin this far inboard of their centres (m)
    float tandem = 0.0f;               // a truck's driven tandem: the spread of its two axles (the back pair stands for both)
    std::vector<std::string> workNames; // the job controls its Work pieces follow
    // Quads, trikes and side-by-sides (tools/cars/newset/small.py): which pairs have a knuckle or upright to draw
    // as their brake (`brakes F R`; a quad's solid rear axle has none, a trike's fork and swingarm carry theirs).
    bool frontBrakes = true, rearBrakes = true;
};

// Reads assets/cars/<slug>/<slug>.parts. False if the car has none (it keeps its old body).
bool readNewSetSpec(const std::string& slug, NewSetSpec& out);

// Puts the handed-over car's measurements on its catalogue entry (size, axles, tracks, tyres, seats,
// tailpipes, lock, travel) and marks it piecePack. Its handling stays the entry's own. False if there's no pack.
bool applyNewSetCar(CarDesign& d);

// vvslov's supercars (tools/cars/newset, the supercars handoff): new catalogue entries appended after The
// Collection, so no model id moves. Each needs its packs in assets/cars/<slug>; one whose packs aren't in yet is
// left out.
void addSupercars(std::vector<CarDesign>& list);
// vvslov's city service cars (city-service-models-1: the Checkered Metro Cab, the Serene and Haven cabs, the
// Trailmaster Pursuit) and the Regent Laureate limousine: after the supercars. vvslov's picks (12-23): the cabs are
// everyday traffic beside the civilian Serene; the Pursuit is a police car (duty Police: never civilian traffic),
// out on patrol beside the Brawler Pursuit (EmergencyServices::modelOf); the Collection's Tangle Taxi 1974 stays
// the one-of-a-kind checkered cab.
void addCityCars(std::vector<CarDesign>& list);
// vvslov's realistic set (first-24-cars, Round 1: 23 of them; its Regent is the Laureate above): after the city
// cars. Original designs sized from real classes. The supercars and racers among them are exotic (rare, only in
// the rich districts); the rest are everyday traffic.
void addRealisticCars(std::vector<CarDesign>& list);
// vvslov's true-to-life cars, group 1 (tools/cars/newset/handover.py + convert.py): catalogue numbers 133-152.
void addTrueToLifeCars(std::vector<CarDesign>& list);
// vvslov's luxury pack: 20 saloons, limousines, tourers, SUVs and a van, catalogue numbers 220-239.
void addLuxuryCars(std::vector<CarDesign>& list);
// vvslov's true-to-life cars, group 2: catalogue numbers 280-299 (after the trucks thread's 240-279).
void addTrueToLifeCars2(std::vector<CarDesign>& list);
// vvslov's true-to-life cars, group 3, the last 20: catalogue numbers 300-319.
void addTrueToLifeCars3(std::vector<CarDesign>& list);
// vvslov's airport set: its four everyday cars and the follow-me car at 320-324 (its ground vehicles after).
void addAirportSetCars(std::vector<CarDesign>& list);
// Its ground machines: catalogue numbers 325-334.
void addAirportSetMachines(std::vector<CarDesign>& list);
// vvslov's "any kind" set, its cars and buses: catalogue numbers 340-345 (the set's boats, machines and rail go to
// their own threads).
void addAnyKindVehicles(std::vector<CarDesign>& list);
// vvslov's RVs and campers (tools/cars/newset/anykind.py, then convert.py, or service.py and heavy.py for the six
// with a third axle): catalogue numbers 360-379, the fifteen that drive themselves in (360-374).
void addRvs(std::vector<CarDesign>& list);
// vvslov's "any kind" working machines and the rest of that set's trucks (12-27): catalogue 380-409. The crawlers go
// on tracks (VehicleSettings::tracked); their working gear is on the player's levers (CarModelData::levers).
void addAnyKindMachines(std::vector<CarDesign>& list);

// vvslov's Round 1 trike, quads and side-by-side (tools/cars/newset/small.py, the bikes handoff): catalogue numbers
// 165-169, kept here in one place. Ridden astride (CarDesign::astride) but driven like any car. The numbers before
// them that no model has yet are hidden placeholders (CarDesign::placeholder), so these never move.
void addSmallVehicles(std::vector<CarDesign>& list);
// Where an astride rider's hands and feet go on one of them, from its pack's pieces and points (car frame at rest).
CarModelData::Astride astrideFromPack(const CarDesign& d, const NewSetSpec& s);
// vvslov's city service vehicles (tools/cars/newset/service.py, the city service handoff): vans, box trucks,
// buses and city trucks. New entries appended after the supercars (so no model id moves), each started from the
// closest old truck's handling and then given its own; one whose packs aren't in yet is left out.
void addCityServiceVehicles(std::vector<CarDesign>& list);
// vvslov's 24 pickups, off-roaders and utility trucks (numbers 240-263; tools/cars/newset/trucks.py converts them):
// everyday pickups in traffic, the off-road, race and show trucks only to buy or find. Pads up to 240 first.
void addTruckSet(std::vector<CarDesign>& list);
// vvslov's semi tractors (180-199) and their trailers (200-206), in their numbers' placeholders.
void addSemiSet(std::vector<CarDesign>& list);
// vvslov's military vehicles: catalogue 264-272 wheeled, 273-279 tracked (tools/cars/newset/military_prep.py, military.py).
void addMilitarySet(std::vector<CarDesign>& list);


} // namespace sandbox
