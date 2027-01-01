#pragma once

// Hail (storm damage SD3): how big, how fast, how many, and what it does to
// a car, a person and the ground.
//
// Numbers: stones fall at about their terminal speed, which the NWS puts at
// ~11 m/s for 1" (25 mm), ~18 m/s for 1.75" golf balls and ~45 m/s for 4"
// softballs: roughly linear in size here. Solid ice ~0.9 g/cm^3. Fewer stones
// the bigger they are: tens per square metre a minute of quarters, about one
// of golf balls. Car panels start to dent at about half a joule (1" hail);
// golf balls (7-8 J) dent every panel they hit and start breaking
// windscreens; baseballs go through them.

#include <redline/Mesh.h>

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace sandbox::weather {

float hailFallSpeed(float diameterMm);  // m/s
float hailMassKg(float diameterMm);
float hailEnergy(float diameterMm);     // J at impact
// Stones (of about the biggest size falling) per square metre per second.
float hailStonesPerM2s(float diameterMm);
// All the stones falling (every size, up to `maxDiameterMm`) per square metre per second.
float hailFallPerM2s(float maxDiameterMm);
// A stone's size given the biggest falling (most are smaller), from a uniform 0..1.
float hailStoneSize(float maxDiameterMm, float u);
// How deep a dent a stone of `energy` J leaves in a car's sheet metal (m); 0 below the threshold.
float hailDentDepth(float energy);
// The chance a stone of `energy` J hitting a windscreen or window breaks it (a star or a hole).
float hailGlassBreak(float energy);

// The top of a car body, for where stones land on it: a grid over its plan
// (car frame) of the highest surface and whether that surface is glass.
struct CarTop {
    glm::vec2 min{0.0f}, max{0.0f}; // x and z extent (car frame)
    int nx = 10, nz = 22;
    std::vector<float> y;           // NaN where nothing is there
    std::vector<uint8_t> glass;
    bool valid() const { return !y.empty(); }
};
CarTop carTopOf(const redline::MeshData& body);
// A point on the top (car frame) at grid fraction (u, v) in 0..1; false if empty there.
bool carTopPoint(const CarTop& top, float u, float v, glm::vec3& out, bool& glass);

} // namespace sandbox::weather
