#pragma once
// Skateboarding (gigs J8): the Grindhouse skate plaza's concrete and a board
// that rides it. Pure rules and physics, no drawing (SkateView) and no
// session (SkateSession).
//
//   * The board rolls only where its nose points (urethane wheels grip; a
//     board doesn't slide sideways unless you powerslide it). Gravity along
//     that line, 1.2 % rolling resistance, air drag; pushing adds speed up
//     to a pushing pace (~5 m/s), the back foot dragging slows it.
//   * Carving: the trucks turn the board on a radius no tighter than ~1.1 m,
//     and no harder than the grip allows (~0.6 g) at speed.
//   * The plaza: two quarter pipes 1.4 m tall on a 1.6 m radius (nearly vert
//     at the coping, so an air goes up and comes back down onto the ramp;
//     pump the transitions, crouch-and-stand, for speed), a
//     funbox, a flat rail and a waxed ledge. Off an edge you fly; up a ramp
//     and over the coping you fly; a wall at ankle height stops you.
//   * Ollie: crouch (hold Space) and pop (let go): ~3 m/s up for a ~0.45 m
//     ollie at full pop. In the air the board can be spun (A/D) and flipped (Q,
//     one kickflip takes ~0.33 s); land with it pointing where you're going
//     (either end: landing backwards is fakie) and the flip finished, or bail.
//   * Grinds: come down onto a rail or the ledge's edge with the board along
//     it (a 50-50) or across it (a boardslide) and it locks on, slowing with
//     metal or wax friction, until the end or you ollie out.
//   * Tricks and points: ollies and airs by height, spins (180/360/540,
//     frontside or backside for a regular-footed rider), kickflips, grinds
//     by distance; tricks chained within 2.5 s of landing make a combo whose
//     total is multiplied by how many there were. A bail loses the combo.

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace sandbox::activities {

// The plaza's local frame: x across (0..kSkateW), y along (0..kSkateD), heights up from the slab.
constexpr float kSkateW = 36.0f, kSkateD = 26.0f;

struct SkateQuarter {
    float copingY;   // the coping runs along x at this y
    float x0, x1;
    float dir;       // +1: the ramp comes down toward +y; -1: toward -y
    float height = 1.4f, radius = 1.6f, deck = 1.5f; // the deck behind the coping
};

struct SkateBox { // a funbox: ramps up from both y ends to a flat top
    glm::vec2 min, max;
    float height = 0.55f, ramp = 1.6f;
};

struct SkateRail { // a round rail on posts, or a ledge's edge
    glm::vec2 a, b;
    float height;
    bool ledge = false; // a waxed concrete edge with steel angle on it (slicker than a round rail)
};

struct SkateLedge { // a concrete block, its two long top edges are grindable
    glm::vec2 min, max;
    float height = 0.45f;
};

struct SkatePlaza {
    std::vector<SkateQuarter> quarters;
    std::vector<SkateBox> boxes;
    std::vector<SkateLedge> ledges;
    std::vector<SkateRail> rails; // round rails and the ledges' edges
    // The riding surface's height (m) and, if asked, its normal (z up).
    float height(glm::vec2 p, glm::vec3* normal = nullptr) const;
};
const SkatePlaza& skatePlaza();

struct SkateInput {
    float push = 0.0f, brake = 0.0f; // 0..1
    float carve = 0.0f;              // -1 left .. 1 right (in the air: spin)
    bool crouch = false;             // Space held
    bool flip = false;               // Q pressed (in the air)
};

struct SkateEvent {
    enum Kind { Pop, Land, Bail, GrindStart, GrindEnd, Push, Roll, Combo } kind;
    glm::vec3 at{0.0f};
    float strength = 0.0f;
    std::string trick; // Land / GrindEnd: the trick's name; Combo: the combo's description
    int points = 0;    // Land / GrindEnd: the trick's points; Combo: the banked total
};

class Skateboard {
public:
    enum class Mode { Rolling, Air, Grind, Bail };
    explicit Skateboard(glm::vec2 at = {18.0f, 6.0f}, float heading = 0.0f);

    std::vector<SkateEvent> step(const SkateInput& in, float dt);

    Mode mode() const { return m_mode; }
    glm::vec3 position() const { return {m_pos.x, m_pos.y, m_z}; } // the board's underside (wheels on the ground)
    float heading() const { return m_heading; }                    // the nose: forward = (-sin, cos)
    float speed() const { return m_speed; }                        // rolling: along the nose (< 0 fakie)
    glm::vec3 velocity() const;
    glm::vec3 normal() const { return m_normal; }                  // of the ground under it (rolling)
    float flipAngle() const { return m_flip; }                     // the board's roll in a kickflip (rad)
    float crouch() const { return m_crouch; }                      // 0 standing .. 1 loaded for the pop
    float carveLean() const { return m_lean; }                     // -1..1 leaning into a carve
    float bailTime() const { return m_bailT; }
    glm::vec2 bailDirection() const { return m_bailDir; }        // which way the rider's thrown (plaza x, y)
    int rail() const { return m_rail; }
    bool sliding() const { return m_slide; }                       // a boardslide (across the rail)
    bool fakie() const { return m_speed < 0.0f; }
    int comboCount() const { return int(m_combo.size()); }
    int comboPoints() const { return m_comboPoints; }
    const std::vector<std::string>& combo() const { return m_combo; }
    float sinceLanding() const { return m_sinceLand; }
    // Puts the board somewhere, stopped.
    void place(glm::vec2 at, float heading);

private:
    void land(std::vector<SkateEvent>& ev);
    void bail(std::vector<SkateEvent>& ev, const char* why);
    void bank(std::vector<SkateEvent>& ev);
    void addTrick(const std::string& name, int points, std::vector<SkateEvent>& ev, SkateEvent::Kind kind);
    glm::vec3 tangent() const; // the nose's direction along the ground

    Mode m_mode = Mode::Rolling;
    glm::vec2 m_pos;
    float m_z = 0.0f, m_heading = 0.0f, m_speed = 0.0f, m_crouch = 0.0f, m_lean = 0.0f;
    glm::vec3 m_vel{0.0f}, m_normal{0.0f, 0.0f, 1.0f};
    // The air.
    float m_spin = 0.0f, m_flip = 0.0f, m_flipLeft = 0.0f, m_airTime = 0.0f, m_takeoffZ = 0.0f, m_peakZ = 0.0f;
    int m_flips = 0;
    bool m_fromQuarter = false, m_fakieOut = false, m_crouchWas = false;
    // Grinding.
    int m_rail = -1;
    bool m_slide = false;
    float m_railS = 0.0f, m_railV = 0.0f, m_grindStart = 0.0f;
    // Bails, combos.
    glm::vec2 m_bailDir{0.0f, 1.0f};
    float m_bailT = 0.0f, m_sinceLand = 10.0f, m_pushT = 0.0f, m_rollT = 0.0f;
    std::vector<std::string> m_combo;
    int m_comboPoints = 0;
};

} // namespace sandbox::activities
