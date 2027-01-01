#pragma once
// Shared mesh kit for two-wheelers (BikeMeshes.cpp bicycles and scooters, MotoMeshes.cpp motorbikes):
// tubes, lofts, rings, boxes, sprockets, chains, calipers, saddles and spoked wheels.
// Bike frame: +Z forward, +Y up, +X to the rider's left, ground at y = 0.

#include <redline/MeshBuilder.h>

#include <glm/vec3.hpp>

#include <cstddef>
#include <vector>

namespace sandbox::bikes::kit {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;

inline constexpr float kPi = 3.14159265f;
inline const glm::vec3 kRubber{0.035f, 0.035f, 0.037f};
inline const glm::vec3 kTanwall{0.55f, 0.4f, 0.24f};
inline const glm::vec3 kAlloy{0.72f, 0.73f, 0.75f};
inline const glm::vec3 kSteel{0.6f, 0.61f, 0.63f};
inline const glm::vec3 kBlackAlloy{0.07f, 0.07f, 0.08f};
inline const glm::vec3 kChain{0.28f, 0.28f, 0.3f};
inline const glm::vec3 kSaddle{0.05f, 0.05f, 0.055f};
inline const glm::vec3 kWhite{1.0f, 1.0f, 1.0f};

struct WheelLook {
    float radius = 0.35f;    // outside of the tyre
    float width = 0.04f;     // tyre width
    int spokes = 32;
    bool knobbly = false;    // off-road knobs
    bool slick = false;      // road slick (a centre line only)
    bool tanwall = false;
    bool disc = false;       // a brake rotor on the left of the hub
    float discRadius = 0.08f;
    bool rear = false;       // a cassette (or hub gear) on the right
    int cogs = 0;            // 0 = internal hub gear
    bool deepRim = false;    // an aero rim
    glm::vec3 rimColour = kAlloy;
    float hubWidth = 0.1f;
    bool reflector = false;  // spoke reflectors (town bikes)
    bool hubMotor = false;   // an e-bike's hub motor: a wide drum the spokes are laced to
};

void finish(MeshBuilder& mb, size_t first, float value);

void basis(const glm::vec3& dir, glm::vec3& a, glm::vec3& b);

void tube(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float r0, float r1, const glm::vec3& colour, Material m,
          int seg = 10, bool caps = true);

void tube(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float r, const glm::vec3& colour, Material m, int seg = 10);

void bentTube(MeshBuilder& mb, const std::vector<glm::vec3>& pts, float r, const glm::vec3& colour, Material m, int seg = 10);

void torusX(MeshBuilder& mb, const glm::vec3& c, float R, float ra, float rb, const glm::vec3& colour, Material m, int around = 64,
            int section = 10, float sectionFrom = 0.0f, float sectionTo = 2.0f * kPi);

void ringX(MeshBuilder& mb, const glm::vec3& c, float r0, float r1, float thick, const glm::vec3& colour, Material m, int around = 48);

void obox(MeshBuilder& mb, const glm::vec3& c, const glm::vec3& ax, const glm::vec3& ay, const glm::vec3& az, const glm::vec3& colour,
          Material m);

void sprocket(MeshBuilder& mb, const glm::vec3& c, float r, int teeth, float thick, const glm::vec3& colour, Material m, float inner);

MeshData wheelMesh(const WheelLook& w);

void chain(MeshBuilder& mb, const glm::vec3& bb, float ringR, const glm::vec3& axle, float cogR, float x);

void caliper(MeshBuilder& mb, const glm::vec3& at, const glm::vec3& radial, const glm::vec3& colour);

void saddle(MeshBuilder& mb, const glm::vec3& top, float width, float length, bool comfort);

} // namespace sandbox::bikes::kit
