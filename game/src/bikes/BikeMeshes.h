#pragma once
// What a bike looks like (fleet F1): built in code from the same numbers the
// physics rides on (wheelbase, wheel sizes, rake, saddle, bars, cranks), so
// the drawn bike is the one on the road. Every part that moves is its own
// mesh: the fork and bars turn with the steering, the rear stays swing with
// the rear wheel, the wheels spin, the cranks turn and the pedals stay level.
//
// Bike frame: +Z forward, +Y up, +X to the rider's left, ground at y = 0.

#include <redline/Mesh.h>

#include <glm/vec3.hpp>

namespace sandbox::bikes {

struct BikeMeshes {
    redline::MeshData frame;  // main frame, saddle, rack, basket, chain guard, lamps, kickstand
    redline::MeshData front;  // fork, stem, bars, front fender: turns about `steerAxis` through `steerPivot`
    glm::vec3 steerPivot{0.0f}, steerAxis{0.0f, 1.0f, 0.0f};
    redline::MeshData bars;   // a cargo bike's bars, on their own headset (empty: the bars are in `front`)
    glm::vec3 barPivot{0.0f}, barAxis{0.0f, 1.0f, 0.0f};
    redline::MeshData rear;   // chain stays, seat stays, derailleur, cassette, rear fender: swing about
                              // `rearPivot` (around X) to follow the rear wheel up and down
    glm::vec3 rearPivot{0.0f};
    glm::vec3 rearAxleRest{0.0f}; // where the rear axle is at rest (the swing is measured from here)
    redline::MeshData wheelFront, wheelRear; // centred on the axle, the axle along X
    redline::MeshData crank;  // both arms, chainring and spider: centred on the bottom bracket, turns about X
    redline::MeshData pedal;  // one pedal, centred on its spindle (drawn at each crank end, kept level)
    glm::vec3 bottomBracket{0.0f};
    float crankLength = 0.17f;
    float pedalOffset = 0.09f; // how far out from the frame's centre each pedal sits (x)
    // A police bike's lamps (fleet F3): two sets (red, blue) on the frame that flash in turn.
    redline::MeshData beaconA, beaconB;
};

struct BikeDesign;
// The middle of a drawn bicycle's grip (side +1 = left, -1 = right), in the bike's frame with the bars straight:
// the rubber sleeve's centre on flat and riser bars, the brake hood on drop bars. The rider's fists close there.
glm::vec3 bicycleGrip(const BikeDesign& d, float side);
BikeMeshes bikeMeshes(int model);

// A motorbike, moped or dirt bike (fleet F3, MotoMeshes.cpp): bikeMeshes() hands engine bikes to it.
BikeMeshes motoMeshes(const BikeDesign& d);

// A share-bike dock (Simulation::BikeDock): one bay's post on its slice of base plate, drawn at every bay,
// and the kiosk (pay screen, map board, solar roof) standing at the dock's low-x end. Dock frame: the bay's
// bike stands with its middle at the origin, nose +Z, so the post is ahead of its front wheel.
struct BikeDockMeshes {
    redline::MeshData bay, kiosk;
};
BikeDockMeshes bikeDockMeshes();
// A scooter corral (F2): `bay` is one space's share of the painted box and lock-to rail; `kiosk` is an end
// (drawn at both ends: the box's end line, the rail's end post, the sign and a delineator post).
BikeDockMeshes corralMeshes(float spacing);

} // namespace sandbox::bikes
