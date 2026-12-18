#pragma once
// A node-and-beam structure: point masses (nodes) joined by beams that
// spring back when bent a little, stay bent when bent a lot (plastic
// deformation) and tear when stretched too far. This is the same idea
// soft-body car simulators use: the car is a lattice of a few hundred
// beams, and crumple zones, bent frames, crushed roofs and doors hanging off
// their hinges all come out of it rather than being animated.
//
// The solver is position based (XPBD, many small substeps, one pass each),
// so it is unconditionally stable however stiff a beam is, and it is fully
// deterministic: same structure, same inputs, same numbers, bit for bit, on
// any thread. Nothing here knows about Jolt or drawing.

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <vector>

namespace sandbox::softbody {

// What a beam is part of. Decides how stiff, how bendy and how tough it is.
enum class BeamKind : uint8_t {
    Crumple,  // front and rear rails: built to fold up and soak up a crash
    Cabin,    // the safety cell: floor, sills, bulkheads (very strong)
    Side,     // door rings and sills between the pillars (medium)
    Roof,     // pillars and roof rails (gives way in a rollover)
    Skin,     // a panel resting on the frame: follows it, tears off easily
    Mount,    // engine, fuel tank and suspension mounts
    Axle,     // a wheel's hub to its knuckle (stiff, never bends)
    Part,     // inside a hood, door, trunk lid or bumper
    Hinge,    // a part's hinge pin (zero length: a pivot)
    Latch,    // a part's latch (zero length: holds it shut until it pops)
    Limit,    // a check strap: only pulls, once stretched past its length (how far a door opens)
};

struct Node {
    glm::vec3 rest{0.0f};  // where it was built (car frame)
    glm::vec3 pos{0.0f};   // where it is now
    glm::vec3 prev{0.0f};
    glm::vec3 vel{0.0f};
    float mass = 1.0f;
    float invMass = 1.0f;  // 0 = held in place (kinematic) for this solve
    int16_t part = -1;     // -1 = the body shell, else an index into Structure::parts
    bool gone = false;     // left with a part that fell off
};

struct Beam {
    uint16_t a = 0, b = 0;
    BeamKind kind = BeamKind::Cabin;
    bool broken = false;
    float original = 0.0f;   // length as built
    float rest = 0.0f;       // length it springs back to now (changes when it bends for good)
    float compliance = 0.0f; // 1 / stiffness (m/N)
    float yieldStrain = 0.0f;  // how far (fraction of its length) it can be squashed or stretched and spring back
    float breakStrain = 0.0f;  // stretched this far past its original length it tears (0 = never)
    float breakForce = 0.0f;   // pulled this hard (N) it tears (0 = never): pins and latches
    float minRest = 0.0f;      // squashed solid: it can't fold shorter than this
    float fatigue = 0.0f;      // 0..1 from repeated yanks (a hinge flapping in the wind); 1 = tears
    float force = 0.0f;        // the last substep's pull (+) or push (-), N
    // Crushed metal stacks up, it doesn't pass through itself: the far end
    // stays at least minRest ahead of the near one along the beam's original
    // direction (car frame). Shell beams only.
    glm::vec3 axis{0.0f};
    bool solid = false;
};

// A flat stop a node can't pass (car frame): dot(normal, pos) >= offset.
// Keeps a loose door from swinging into the cabin and a hood from dropping into the engine bay.
struct Stop {
    uint16_t node = 0;
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    float offset = 0.0f;
    bool active = false;
};

// Something pushing into the structure during a crash: a slab whose face
// passes through `point` with `normal` pointing into the car. Nodes in front
// of the face, within the footprint, are pushed back onto it.
struct Impactor {
    glm::vec3 point{0.0f};
    glm::vec3 normal{0.0f, 0.0f, -1.0f};
    glm::vec3 tangentU{1.0f, 0.0f, 0.0f}, tangentV{0.0f, 1.0f, 0.0f};
    float halfU = 10.0f, halfV = 10.0f; // footprint (a wall is huge, a lamp post is narrow)
    float friction = 0.3f;              // how much it drags nodes sideways along it
    // What it is, if it's smaller than a building: a box (car frame); only
    // nodes in front of it (across the normal) are stopped. A wall's end, a post.
    bool boxed = false;
    glm::vec3 boxCenter{0.0f};
    glm::vec3 boxAxis[3]{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    glm::vec3 boxHalf{1.0f};
};

struct SolveStats {
    int substeps = 0;
    float plasticWork = 0.0f;  // energy soaked up by bending for good (J, roughly)
    float maxPin = 0.0f;       // hardest pull on a hinge or latch (N)
    int brokeBeams = 0;
};

class Lattice {
public:
    std::vector<Node> nodes;
    std::vector<Beam> beams;
    std::vector<Stop> stops;
    float maxSpeed = 80.0f; // m/s, a node's top speed in a solve

    uint16_t addNode(const glm::vec3& p, float mass, int16_t part = -1);
    // Returns the beam's index. Stiffness in N/m.
    size_t addBeam(uint16_t a, uint16_t b, BeamKind kind, float stiffness, float yieldStrain, float breakStrain,
                   float breakForce = 0.0f, float minRestFraction = 0.25f);

    // One substep of `h` seconds: integrate (with `accel` on every free node
    // and per-node extra acceleration if given), solve every beam once, the
    // stops, an optional impactor, then work out velocities.
    void substep(float h, const glm::vec3& accel, const std::vector<glm::vec3>* nodeAccel, const Impactor* impactor,
                 float damping, SolveStats& stats);

    // Best rigid motion (rotation, translation) of `ids` from rest to now (shape matching).
    void rigidFit(const std::vector<uint16_t>& ids, glm::mat3& rotation, glm::vec3& translation, bool fromRest = true) const;

    // Total mass and momentum of the free nodes.
    glm::vec3 momentum() const;
    float totalMass() const;
};

// The rotation part of a matrix (polar decomposition), robust for nearly
// flat or degenerate inputs. `guess` is the starting point (warm start).
glm::mat3 extractRotation(const glm::mat3& a, glm::mat3 guess = glm::mat3(1.0f), int iterations = 12);

} // namespace sandbox::softbody
