#pragma once
#include <cstdint>
#include <glm/vec3.hpp>
#include <redline/Mesh.h>

namespace sandbox {

struct CitySettings {
    uint64_t seed = 1987;
    int blocksX = 6;            // city blocks along X
    int blocksZ = 6;            // city blocks along Z
    float blockSize = 64.0f;    // metres, kerb to kerb
    float laneWidth = 3.5f;     // two lanes each way per road
    float sidewalkWidth = 4.0f;
    float kerbHeight = 0.18f;
};

struct City {
    redline::MeshData streets;   // roads, sidewalks, buildings, props
    redline::MeshData ground;    // big flat land around the city
    redline::Bounds cityBounds;  // area that casts shadows
    glm::vec3 spawnPosition{0.0f};
    glm::vec3 spawnLookAt{0.0f};
};

// Builds a blocky downtown grid: roads with markings, raised sidewalks,
// buildings that get taller toward the centre, street lamps, trees and
// parked cars. Same seed -> same city.
City generateCity(const CitySettings& settings);

} // namespace sandbox
