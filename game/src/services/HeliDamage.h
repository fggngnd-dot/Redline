#pragma once
// Damage to the code-drawn helicopters (Air One, Guard Six, the news helicopter): the same rules as the
// packed aircraft (aircraft/AircraftDamage.cpp), for machines with no physics body of their own.
//
// Bullets are tested against the airframe (a capsule down the fuselage and tail boom), the main rotor's
// disc and the tail rotor; blasts by distance. They are a lot tougher than a car: a light turbine
// helicopter takes about a dozen rifle rounds in the airframe before it goes up. The rotor sheds a blade
// after enough hits there, or in a big enough blast, and the blade flies off at the speed it was turning
// (about 100 m/s at mid-span) and lands where it lands: a blade gone, no lift, it falls. The tail rotor
// shot off and it spins round its mast all the way down. At full damage the fuel goes up in the air and
// every blade lets go. On the ground it explodes, then burns.

#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace sandbox::heli {

struct Hurt {
    float airframe = 0.0f;   // 0..1: at 1 the fuel goes up
    float rotor = 0.0f;      // hits on the main rotor toward the next blade letting go
    float tail = 0.0f;       // 0..1 the tail rotor (at 1 it's shot off)
    unsigned blades = 7u;    // the main blades still on (one bit each, three of them)
    bool tailOn = true;
    bool down = false;       // out of control: falling
    bool wrecked = false;    // on the ground, burning
    float downAt = -1.0f, wreckedAt = -1.0f;
    float spin = 0.0f;       // yaw rate going down (rad/s)
    bool boom = false;       // went up this step (the owner takes it: a blast where it is)
    bool inWater = false;    // came down in the lake (no fire)
    bool told = false;       // the crew's mayday has gone out

    bool flying() const { return !down && !wrecked; }
    int bladeCount() const { return int((blades & 1u) + ((blades >> 1) & 1u) + ((blades >> 2) & 1u)); }
};

// A blade or a tail rotor torn off, flying and then lying where it fell.
struct Piece {
    glm::vec3 position{0.0f}, velocity{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 spin{0.0f}; // rad/s, world
    bool tail = false;    // a whole tail rotor (else one main blade, root at its origin along +X)
    float born = 0.0f;
    bool lying = false;
};

class Debris {
public:
    std::vector<Piece> pieces;
    // groundAt(x, z) -> the height to land on.
    template <class Ground>
    void step(float dt, float time, Ground groundAt);
    void clear() { pieces.clear(); }
};

// The rotor's angle when drawn: blade i points along (cos a, 0, sin a) turned by -turn about +Y.
float rotorTurn(float time, float rotorSpeed);

// A round from `muzzle` toward `end`: true if it hit the helicopter standing at `pos` turned by `r`.
bool bulletHit(Hurt& h, const glm::vec3& pos, const glm::mat3& r, const glm::vec3& velocity, float rotorSpeed,
               const glm::vec3& muzzle, const glm::vec3& end, float damage, float time, Debris& debris, uint32_t seed);
// A blast at `centre`.
void blast(Hurt& h, const glm::vec3& pos, const glm::mat3& r, const glm::vec3& velocity, float rotorSpeed,
           const glm::vec3& centre, float radius, float strength, float time, Debris& debris, uint32_t seed);
// Out of control: falls (with a blade gone there's nothing holding it up; with the tail rotor gone it
// spins), until it reaches `floorY` (the skids): then true, once, and it's a wreck. `water`: the lake's there.
bool stepDown(Hurt& h, glm::vec3& pos, glm::vec3& velocity, float& yaw, float& pitch, float& roll, float& rotorSpeed,
              float floorY, bool water, float dt, float time, Debris& debris);
// The helicopter's turn as drawn: yaw about +Y, then pitch (nose down) and roll (right side down).
glm::mat3 frame(float yaw, float pitch, float roll);
// The blast a helicopter goes up in (radius, strength), as the aircraft's: sized to a light helicopter.
inline constexpr float kBoomRadius = 10.0f, kBoomStrength = 18.0f;

template <class Ground>
void Debris::step(float dt, float time, Ground groundAt)
{
    for (Piece& p : pieces) {
        if (p.lying)
            continue;
        p.velocity.y -= 9.81f * dt;
        p.velocity *= 1.0f - std::min(1.0f, 0.06f * dt * (1.0f + 0.02f * (p.velocity.x * p.velocity.x + p.velocity.y * p.velocity.y + p.velocity.z * p.velocity.z) / 100.0f));
        p.position += p.velocity * dt;
        const float sp = std::sqrt(p.spin.x * p.spin.x + p.spin.y * p.spin.y + p.spin.z * p.spin.z);
        if (sp > 1e-4f)
            p.rotation = glm::normalize(glm::angleAxis(sp * dt, p.spin / sp) * p.rotation);
        const float g = groundAt(p.position.x, p.position.z);
        if (p.position.y <= g + 0.05f) {
            p.position.y = g + 0.05f;
            if (std::abs(p.velocity.y) > 3.0f) {
                p.velocity.y = -p.velocity.y * 0.25f;
                p.velocity.x *= 0.5f, p.velocity.z *= 0.5f;
                p.spin *= 0.5f;
            } else {
                // Down flat on the ground, the way it came to rest.
                p.lying = true;
                glm::vec3 fwd = p.rotation * glm::vec3(1.0f, 0.0f, 0.0f);
                fwd.y = 0.0f;
                const float l = std::sqrt(fwd.x * fwd.x + fwd.z * fwd.z);
                const float yaw = l > 1e-4f ? std::atan2(-fwd.z, fwd.x) : 0.0f;
                p.rotation = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f)) * (p.tail ? glm::angleAxis(1.5708f, glm::vec3(0.0f, 0.0f, 1.0f)) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
            }
        }
    }
    // A few minutes lying about, at most 60 of them.
    while (!pieces.empty() && (pieces.size() > 60 || time - pieces.front().born > 600.0f))
        pieces.erase(pieces.begin());
}

} // namespace sandbox::heli
