#pragma once
// Pool table physics (gigs J7, bar games): a 7 ft bar box, sixteen balls,
// solved the way the billiards physics papers do it (Marlow's "The Physics of
// Pocket Billiards", Alciatore's technical proofs, Mathavan et al. on cushions):
//
//   * A ball slides when the cloth under it moves against it (just after the
//     cue hits it, or a collision), with sliding friction mu_s ~ 0.2 slowing it
//     and turning the slide into roll; then it rolls, with rolling resistance
//     mu_r ~ 0.01. Spin about the vertical (english) wears off on its own.
//     So draw, follow and stun come out of the physics, not out of rules.
//   * Ball on ball: nearly elastic (e ~ 0.95) along the line of centres, with
//     the little friction between the balls that "throws" a cut shot off line
//     (and that english changes), mu_b ~ 0.06.
//   * Cushions: the nose of the rubber is a line a ball bounces off with
//     e ~ 0.85 at walking pace falling to ~0.65 hard; english changes the
//     angle it comes off and the cushion takes spin off it. The pocket jaws are
//     the cushions' ends, so a ball hit at a jaw rattles.
//   * Pockets: corner mouths 4.75", sides 5.25" (WPA bar-box sizes); a ball
//     whose centre gets over the drop is gone.
//
// Pure, deterministic, no allocation in the step: the bar game (Pool.h) and
// the opponent's shot picking (it simulates candidate shots) both run it.
// Table space: metres, origin at the table's centre, x across (the short
// way), y along (the long way: the head string at +y, the foot spot at -y),
// the cloth at z = 0.

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <cstdint>

namespace sandbox::activities {

struct PoolSpec {
    // A 7 ft bar box: 39" x 78" of cloth inside the cushion noses.
    float width = 0.9906f, length = 1.9812f;
    float radius = 0.028575f; // 2.25" balls
    float mass = 0.17f;       // 6 oz (the cue ball in bar boxes is the same size these days)
    float slide = 0.2f;       // mu_s, ball on cloth sliding
    float roll = 0.010f;      // mu_r, rolling resistance
    float spinDecay = 10.0f;  // rad/s^2, english wearing off against the cloth
    float ballFriction = 0.06f; // mu_b, ball on ball (throw)
    float ballRestitution = 0.95f;
    float cornerMouth = 0.1207f; // 4.75" jaw to jaw
    float sideMouth = 0.1334f;   // 5.25"
};

struct PoolBall {
    glm::vec2 pos{0.0f};
    glm::vec2 vel{0.0f};
    glm::vec3 spin{0.0f}; // angular velocity (rad/s), table space (z up)
    bool onTable = true;
    int pocket = -1;      // which pocket it went down (0-5), once it's off the table
};

// What happened during a shot, in order: for the rules (first ball hit, rails after contact, pockets).
struct PoolEvent {
    enum class Kind : uint8_t { BallBall, Cushion, Pocket } kind = Kind::BallBall;
    uint8_t a = 0, b = 0; // balls (b: the other ball, or the pocket)
    float speed = 0.0f;   // m/s of the hit (for the sound)
    float time = 0.0f;
};

struct PoolShot {
    float angle = 0.0f;  // the cue's aim in the table plane (radians, 0 = +y, counter-clockwise)
    float speed = 3.0f;  // the cue ball's speed off the tip (m/s): ~1 soft, ~3 firm, ~7 a break
    float side = 0.0f;   // where the tip hits, across the ball: -1 .. 1 of the half-ball (left/right english)
    float height = 0.0f; // and up and down: -1 draw .. 1 follow (0.5 of the radius at most is safe)
};

class PoolTable {
public:
    static constexpr int kBalls = 16; // 0 the cue ball, 1-15
    static constexpr int kPockets = 6;
    static constexpr int kMaxEvents = 192;

    explicit PoolTable(const PoolSpec& spec = PoolSpec{});

    const PoolSpec& spec() const { return m_spec; }
    std::array<PoolBall, kBalls>& balls() { return m_balls; }
    const std::array<PoolBall, kBalls>& balls() const { return m_balls; }

    // A fresh eight-ball rack on the foot spot (the 8 in the middle, a solid and a stripe in the
    // back corners, the rest shuffled by `seed`), the cue ball behind the head string.
    void rack(uint32_t seed);
    // The cue ball's first instant: its speed and spin off the tip (with a little squirt for english).
    void strike(const PoolShot& shot);
    // Steps the table `dt` seconds (any length: sub-stepped inside at 1 ms). Returns true while anything's moving.
    bool step(float dt);
    bool moving() const;

    // The shot so far.
    const PoolEvent* events() const { return m_events.data(); }
    int eventCount() const { return m_eventCount; }
    float shotTime() const { return m_time; }
    void clearEvents();

    glm::vec2 pocketAt(int i) const { return m_pockets[size_t(i)]; }
    glm::vec2 footSpot() const { return {0.0f, -m_spec.length * 0.25f}; }
    glm::vec2 headSpot() const { return {0.0f, m_spec.length * 0.25f}; }
    // Where a ball can be placed (ball in hand): on the cloth and not on another ball.
    bool clearSpot(glm::vec2 p, int except = -1) const;
    // Respots a ball on the foot spot (or straight behind it, the nearest free point).
    void spot(int ball);

private:
    void substep(float h);
    void cushions(PoolBall& b, int index);
    void collide(int i, int j);
    void event(PoolEvent::Kind kind, int a, int b, float speed);

    PoolSpec m_spec;
    std::array<PoolBall, kBalls> m_balls{};
    std::array<glm::vec2, kPockets> m_pockets{};
    std::array<float, kPockets> m_drop{}; // a ball's centre this close to the pocket's centre falls
    // The cushion noses: segments between the pockets (their ends are the jaws).
    struct Rail {
        glm::vec2 a, b, inward; // inward: the normal pointing onto the cloth
    };
    std::array<Rail, 6> m_rails{};
    std::array<PoolEvent, kMaxEvents> m_events{};
    int m_eventCount = 0;
    float m_time = 0.0f;
    float m_accum = 0.0f;
};

} // namespace sandbox::activities
