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
    std::string drive;
    glm::vec3 paint{-1.0f}; // the colour it was handed over in (sRGB); -1 = none given
    std::map<std::string, glm::vec3> wheels, seats, points;
    std::vector<PiecePart> parts;
    std::vector<CarModelData::Beacon> beacons; // "beacon red|blue lo hi": its red and blue lamps
    // The heavy trucks and trailers (tools/cars/newset/heavy.py):
    bool rearSteer = false;            // steered by the back wheels (a street sweeper)
    float kneel = 0.0f;                // how far a bus's front kerb-side corner comes down at a stop (m)
    bool heavy = false, towed = false; // a truck or trailer; a trailer (no steer axle: its two axles are the pairs)
    float load = 0.0f;                 // a full load, kg
    float tandem = 0.0f;               // a truck's driven tandem: the spread of its two axles (the back pair stands for both)
    std::vector<std::string> workNames; // the job controls its Work pieces follow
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

// vvslov's city service vehicles (tools/cars/newset/service.py, the city service handoff): vans, box trucks,
// buses and city trucks. New entries appended after the supercars (so no model id moves), each started from the
// closest old truck's handling and then given its own; one whose packs aren't in yet is left out.
void addCityServiceVehicles(std::vector<CarDesign>& list);


} // namespace sandbox
