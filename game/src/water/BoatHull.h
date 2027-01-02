#pragma once
// A boat's hull in the water (water milestone 2): its shape as a mesh of
// triangles, and the forces the water puts on it each step.
//
// The method is the one Jacques Kerner described for Just Cause 3's boats
// (Game Developer, 2015): every hull triangle is cut by the water surface
// where the waves actually are, and only the wet part feels the water:
//   - hydrostatic pressure (rho g depth) on the wet part: the boat floats at
//     the draft its weight needs, rolls back upright, and a wave lifting one
//     end pitches it;
//   - skin friction along the wet surface (ITTC 1957 line);
//   - pressure drag where a panel pushes into the water (and a little suction
//     where it pulls away). On a V bottom at speed this is what lifts the boat
//     onto the plane: nobody scripts planing, it comes out of the panels;
//   - slamming: a panel that suddenly goes from dry to wet at speed (dropping
//     off a wave) takes a hard knock.
// Everything is measured against the water's own motion (wave orbits), so a
// breaking sea shoves the boat about. Research: "Redline water and boats:
// research and build plan" (project doc), part 3.

#include "water/Wakes.h"

#include <glm/gtc/quaternion.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <vector>

#include <cstdint>
#include <vector>

namespace sandbox::water {

class WaterSystem;

constexpr float kWaterDensity = 1000.0f;  // kg/m³ (fresh lake water)
constexpr float kWaterViscosity = 1.0e-6f; // m²/s, kinematic, ~18 C
constexpr float kAirDensity = 1.225f;

// The shape of a planing / displacement hull, from a few numbers a boat
// builder would give. Hull frame: +Z toward the bow, +Y up, +X to port (the
// helmsman's right is -X, as for cars);
// origin on the centreline at midships, level with the keel's lowest point.
struct HullShape {
    float length = 7.6f;          // overall, transom to stem (m)
    float beam = 2.6f;            // widest, at the gunwale (m)
    float chineBeam = 2.2f;       // across the chines, where the bottom meets the sides (m)
    float deadrise = 21.0f;       // V of the bottom at the transom (degrees; 0 = flat jon boat)
    float bowDeadrise = 50.0f;    // V up at the forefoot (sharp entry cuts waves)
    float depth = 1.45f;          // keel to gunwale at the transom (m)
    float sheerRise = 0.35f;      // the gunwale rises this much toward the bow
    float stemRise = 0.75f;       // the keel sweeps up this much at the stem (rocker)
    float parallel = 0.45f;       // fraction of the length (from the transom) at full beam
    float bowFullness = 0.55f;    // 0 knife bow .. 1 blunt (pontoon/barge) bow
    float transomBeam = 1.0f;     // the transom's width as a fraction of full beam (1 square stern)
    float flare = 1.0f;           // how the topsides flare outward above the chine (1 = to full beam)
    int stations = 22;            // lengthwise slices
    int hulls = 1;                // 2 a catamaran, 3 a tritoon's pontoons (each `beam` wide)
    float hullSpacing = 0.0f;     // centre to centre between hulls (m)
};

struct HullTriangle {
    uint16_t a = 0, b = 0, c = 0;
    float area = 0.0f;
    glm::vec3 normal{0.0f}; // outward
    bool transom = false;   // the flat stern: at speed the water breaks clean away from it (dry transom)
    // Across the top, gunwale to gunwale: closes the shell so its sums hold with the boat on its side,
    // upside down or under (water milestone 4). Feels only the water's weight, never its drag.
    bool lid = false;
};

// The hull as the water sees it: the shell, the transom, and a lid across the gunwales.
struct HullModel {
    std::vector<glm::vec3> vertices;
    std::vector<HullTriangle> triangles;
    float length = 0.0f, beam = 0.0f, depth = 0.0f;
    // The gunwale's height above the keel at each end (for the deck, the mesh).
    float sheerAft = 0.0f, sheerFore = 0.0f;
    // Points for the solid collision shape (the convex hull of the shell).
    std::vector<glm::vec3> collisionPoints;

    // Half-beam at the chine and at the gunwale, keel height and gunwale
    // height at a fraction t of the length (0 transom .. 1 stem).
    struct Station {
        float z = 0.0f, chine = 0.0f, sheer = 0.0f, keelY = 0.0f, chineY = 0.0f, sheerY = 0.0f;
    };
    Station station(float t) const;
    // The hull's half-width at height y in a station (y clamped to keel..gunwale).
    static float halfWidthAt(const Station& st, float y);
    HullShape shape;
};

HullModel buildHull(const HullShape& shape);
// Across the whole boat (all hulls).
inline float overallBeam(const HullShape& s) { return s.beam + s.hullSpacing * float((s.hulls > 1 ? s.hulls : 1) - 1); }

// How the water acts on a hull (tuning per boat; defaults suit a planing hull).
struct HydroTuning {
    // Pressure drag on panels pushing into the water: (linear * v + quadratic * v²) * area * cos^pressureFalloff.
    float pressureLinear = 260.0f;
    float pressureQuadratic = 250.0f;   // ~0.35 rho: Savitsky-like planing lift per unit area
    float pressureFalloff = 1.0f;
    // Suction on panels pulling away (smaller: water lets go).
    float suctionLinear = 120.0f;
    float suctionQuadratic = 130.0f;
    float suctionFalloff = 1.0f;
    // Slamming: a panel going from dry to wet fast takes this extra share of the stopping force.
    float slam = 1.6f;
    float slamPower = 2.0f;
    // The share of the panels' push and pull that acts fore and aft (1: all of it). A ship's long, fair entry and run
    // part the water round her and close it in behind instead of piling it on flat panels, so her pressure resistance
    // is a small part of the total; the up-and-down and sideways push (what damps her heave and roll) stays whole.
    float fairShare = 1.0f;
    // Form factor (1 + k) on the ITTC friction line.
    float formFactor = 1.25f;
    // Wave-making: resistance / displaced weight = waveMaking * Fn^4 * exp(-(Fn / 0.55)^4), Fn on the
    // waterline length. The "hull speed" wall a displacement boat can't push past; planing hulls climb
    // over its hump and leave it behind.
    float waveMaking = 3.0f;
};

// Where the hull is and how it moves (world). `centreOfMass` is world too.
struct HullPose {
    glm::vec3 position{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 velocity{0.0f};       // at the centre of mass
    glm::vec3 angularVelocity{0.0f};
    glm::vec3 centreOfMass{0.0f};
};

// What the water is doing: its surface height and how the surface water moves.
struct WaterSampler {
    virtual ~WaterSampler() = default;
    virtual float height(glm::vec2 xz) = 0;
    virtual glm::vec3 velocity(glm::vec2 xz) = 0;
};

// Reads a WaterSystem (the real sea).
// With `wakes` set, the boats' wakes come from that list (the other boats'
// rings near this one, gathered once a step) instead of the whole field.
struct SeaSampler final : WaterSampler {
    explicit SeaSampler(WaterSystem& w) : water(w) {}
    float height(glm::vec2 xz) override;
    glm::vec3 velocity(glm::vec2 xz) override;
    WaterSystem& water;
    const std::vector<WakeRing>* wakes = nullptr;
};

// The sea under one hull, sampled once a step on a grid that follows the hull (boats milestone
// B2 cost fix): every hull corner and every substep then reads the grid instead of summing every
// wave again (the sums cost ~4 us a point). Heights and the water's own motion are bilinear between
// grid points no more than 0.5 m apart on boats up to ~10 m (the shortest swell, 1.7 m long and 1 cm
// high, comes through within a few mm); a point off the grid asks the sea itself.
struct SeaPatch final : WaterSampler {
    explicit SeaPatch(WaterSampler& sea) : base(sea) {}
    // Cover a box `halfLength` x `halfWidth` round `centre`, its long side along `forward`.
    void build(glm::vec2 centre, glm::vec2 forward, float halfLength, float halfWidth, int maxPoints = 220);
    float height(glm::vec2 xz) override;
    glm::vec3 velocity(glm::vec2 xz) override;
    WaterSampler& base;
    glm::vec2 origin{0.0f}, along{0.0f, 1.0f}, across{1.0f, 0.0f};
    float spacing = 0.5f;
    int nu = 0, nv = 0;           // grid points along and across
    std::vector<float> heights;   // nu * nv, row by row along
    std::vector<glm::vec3> flows; // the same points' water velocity

private:
    bool cell(glm::vec2 xz, int& i, int& j, float& fu, float& fv) const;
};

// Flat water at one height (tests, a pond).
struct FlatWater final : WaterSampler {
    float level = 0.0f;
    glm::vec3 current{0.0f};
    float height(glm::vec2) override { return level; }
    glm::vec3 velocity(glm::vec2) override { return current; }
};

// Carried from step to step (one per boat).
struct HydroMemory {
    std::vector<float> wetArea; // each triangle's wet area last step (slamming)
};

struct HydroForces {
    glm::vec3 force{0.0f};          // total, world
    glm::vec3 torque{0.0f};         // about the centre of mass, world
    glm::vec3 buoyancy{0.0f};       // the hydrostatic part alone
    glm::vec3 buoyancyCentre{0.0f}; // where it acts (world)
    float displaced = 0.0f;         // m³ of water pushed aside (buoyancy / rho g)
    float wetArea = 0.0f;           // m² of hull in the water
    float slam = 0.0f;              // N: impact load on panels the water is only now reaching (camera shake, thump)
    float dynamicLift = 0.0f;       // N: the upward part of the pressure forces (planing)
    float waterSpeed = 0.0f;        // m/s through the water at the centre of mass
};

// The water's forces on the hull this step.
HydroForces hullForces(const HullModel& hull, const HullPose& pose, WaterSampler& water, const HydroTuning& tuning,
                       HydroMemory& memory, float dt);

// ITTC 1957 friction line: Cf = 0.075 / (log10 Rn - 2)².
float ittcFriction(float reynolds);

} // namespace sandbox::water
