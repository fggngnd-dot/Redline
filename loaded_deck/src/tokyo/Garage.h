#pragma once
// The nine vehicles of docs/VEHICLES.md, ready to draw and to drive.
#include "../Core.h"

#include <redline/Mesh.h>
#include <redline/Renderer.h>
#include <redline/Textures.h>
#include <redline/physics/Vehicle.h>

#include <glm/gtc/quaternion.hpp>

#include <memory>
#include <string>
#include <vector>

namespace deck {

enum class Model : uint8_t { Taxi, Sedan, KeiVan, ThreeWheeler, Lorry, Bus, Tram, Scooter, Launch, Count };

// How one stands now: what the drawing needs to know.
struct Motion {
    glm::vec3 at{0.0f};
    glm::mat3 turn{1.0f};
    float steer = 0.0f; // radians, + = to its left
    float spin = 0.0f;  // radians the wheels have rolled
    bool lamps = false, braking = false, reversing = false;
    int signal = 0;     // -1 left, 1 right
    int scheme = 0;
};

class Garage {
public:
    struct Spec {
        const char* name;
        const char* title; // on screen
        glm::vec3 size;    // width, height, length
        std::vector<std::pair<const char*, glm::vec3>> wheels;
        glm::vec3 steering{0.0f}, axis{0.0f};
        std::vector<glm::vec3> heads;
        glm::vec3 driver{0.0f}; // hip
        int schemes = 1;
        float mass = 1000.0f;
    };
    static const Spec& spec(Model m);

    bool load(redline::TextureLibrary& lib); // before TextureLibrary::build
    void upload();
    void draw(Model m, const Motion& s, const glm::vec3& eye, float seconds, float nightLights, std::vector<redline::MeshInstance>& out,
              std::vector<redline::LocalLight>& lights) const;
    redline::physics::VehicleSettings driving(Model m) const;

private:
    struct Part {
        redline::MeshData data;
        std::unique_ptr<redline::Mesh> mesh;
    };
    struct Wheel {
        Part near, far;
        glm::vec3 at{0.0f};
        float radius = 0.3f;
        bool steers = false;
    };
    struct Set {
        Part body[3], farBody[3], glass, lamps, glow, steering;
        std::vector<Part> extras;
        std::vector<Wheel> wheels;
    };
    std::vector<Set> m_sets;
};

} // namespace deck
