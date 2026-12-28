#pragma once
// How a seat holds whoever sits in it: how far its back leans and where its face is, how high the cushion and the
// roof lining are over the hips. Read from the car's own cabin (the near pack of a handed-over or one-off car, the
// body of a Blender-built one) by casting a few rays from the seat's hip point, once per model; a car with no cabin
// to measure gets the lean its .parts file gives (CarDesign::seatBackDegrees), else one for its kind.
// Occupants::fitSeat sits a body back against it and keeps the head under the lining.
#include <array>
#include <vector>

#include <glm/glm.hpp>

namespace redline { struct MeshData; }

namespace sandbox {

struct CarModelData;

struct SeatFit {
    bool measured = false;     // from the cabin (else a stand-in for the kind of vehicle)
    float backDegrees = 15.0f; // the back's lean from upright
    float backZ = -0.12f;      // its face at the hips' height, car frame z from the hips (- = behind them)
    float cushion = 0.08f;     // the cushion's top, below the hips (m)
    // The cushion's top over the hips' height (m, + up: - when below) at z from the hips 0, +0.1, +0.2, +0.3 (under the
    // thighs); a stand-in's is level, 8 cm under the hips. seatTopAt(dz) between them.
    std::array<float, 4> seatTop{-0.08f, -0.08f, -0.08f, -0.08f};
    float seatTopAt(float dz) const;
    // The roof lining's height over the hips at z from the hips -0.3, -0.2 ... +0.3 (m; 0: none found: open top)
    std::array<float, 7> lining{};
    // The driver's seat: the middles of the pedals' pads (car frame), where the cabin has them as pieces.
    bool pedals = false;
    glm::vec3 throttle{0.0f}, brake{0.0f};
    // The back's face, car frame z from the hips, `dy` over the hips.
    float backAt(float dy) const;
    // The lining over the hips at `dz` (z from the hips; 0: open).
    float liningAt(float dz) const;
};

// Casts the rays (car-frame meshes, positions + origin) from a seat's hips.
SeatFit measureSeat(const std::vector<const redline::MeshData*>& meshes, const glm::vec3& hips, float givenDegrees);
// The middle of a pedal's pad: the bottom of its piece (car frame).
glm::vec3 pedalPad(const redline::MeshData& pedal);

// The fit of seat `seat` (0 the driver's, 1 the front passenger's, then the back) of a model. The first ask for a
// model starts reading its cabin on a worker thread and answers with the stand-in until it's there; with
// `seatFitsWait` (the checks: Simulation::deterministic) it reads at once.
const SeatFit& seatFitOf(const CarModelData& model, int seat);
extern bool seatFitsWait;

} // namespace sandbox
