#pragma once
// Batting cages (gigs J8): a pitching machine, a bat, and real ball flight.
//
//   * The pitch: a regulation baseball (145 g, 73 mm) out of a wheel machine
//     14 m from the plate at the cage's speed (40 to 75 mph), released 1.3 m
//     up, aimed at the strike zone with the scatter a machine has; drag
//     (Cd 0.35) and gravity all the way in. At 75 mph Teo has about 0.43 s
//     from release to the plate.
//   * The swing: Space starts it and the barrel reaches the contact point
//     0.16 s later (a quick amateur swing); W/S sets where Teo looks for the
//     pitch (up, middle, down in the zone). Early pulls it, late pushes it
//     the other way (about 12 degrees per 10 ms); ball over the barrel's
//     middle is a ground ball, under it a fly, a miss by more than the
//     radii (3.3 + 3.7 cm) is a whiff.
//   * Contact: exit speed = q v_pitch + (1 + q) v_bat (A. M. Nathan's
//     collision efficiency, q ~ 0.2 at the sweet spot, less off it); 31 m/s
//     (70 mph) of bat. The ball then flies with drag and backspin lift
//     (Cl ~ 0.18): the net stops it, the board says how far it would have
//     gone.

#include <glm/vec3.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::activities {

struct BattingSpec {
    float mass = 0.145f, radius = 0.0366f, cd = 0.35f, cl = 0.18f, air = 1.2f;
    float machineDistance = 14.0f, releaseHeight = 1.3f;
    float swingTime = 0.16f;   // trigger to contact
    float batSpeed = 31.0f;    // m/s at the sweet spot
    float q = 0.20f;           // collision efficiency at the sweet spot
    float batR = 0.033f;
    float contactAhead = 0.35f; // the contact point: this far out in front of the plate's centre
};

// Frame: the plate at the origin, +z toward the machine, y up, +x the batter's pull side (a right-handed hitter's left field).
struct Pitch {
    glm::vec3 release{0.0f}, velocity{0.0f};
    float speed = 0.0f; // mph, for the board
};

enum class HitKind { Whiff, Foul, Grounder, LineDrive, FlyBall, PopUp };
const char* hitName(HitKind k);

struct Hit {
    HitKind kind = HitKind::Whiff;
    float exitSpeed = 0.0f;  // m/s
    float launch = 0.0f;     // degrees above level
    float spray = 0.0f;      // degrees, + pull side, 0 straight back at the machine
    float carry = 0.0f;      // metres it would have flown before landing (no net)
    float timing = 0.0f;     // s, + early
    float height = 0.0f;     // m, + the ball above the barrel's middle
};

struct BattingBallState {
    glm::vec3 pos{0.0f}, vel{0.0f};
};

// The pitch's flight: where the ball is `t` seconds after release (drag + gravity).
class Batting {
public:
    explicit Batting(BattingSpec spec = {}) : m_spec(spec) {}
    const BattingSpec& spec() const { return m_spec; }
    Pitch pitch(float mph, uint32_t seed) const;
    // Steps a ball in flight (drag, gravity, and lift from backspin if `spin` > 0 along `spinAxis`).
    void fly(BattingBallState& b, float dt, bool lift) const;
    // When (s after release) and at what height the pitch crosses the contact plane.
    bool arrival(const Pitch& p, float& t, float& height, float& x) const;
    // The swing triggered `trigger` s after release, looking for the ball at `aimHeight`.
    Hit swing(const Pitch& p, float trigger, float aimHeight) const;
    // The batted ball's flight from contact, no net, until it lands: the carry.
    float carry(float exitSpeed, float launchDeg) const;

private:
    BattingSpec m_spec;
};

} // namespace sandbox::activities
