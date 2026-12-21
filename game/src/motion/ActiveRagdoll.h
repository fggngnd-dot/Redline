#pragma once
// Active ragdolls: a body that is all physics but still alive.
//
// When someone is shoved, shot, clipped by a car or caught by a blast, their
// body becomes a ragdoll whose muscles (joint motors) keep working: it tries
// to stay on its feet by stepping where its weight is going (a capture-point
// balance controller), throws its arms out, clutches the wound, and only
// goes down when it can't catch itself. Falling, it braces with its hands
// toward the ground and tucks its chin; down, it curls up hurt, and later
// gets up (motion/GetUp.h). A fatal hit makes the knees buckle under it.
//
// Pure simulation (no drawing): Player and PedestrianSystem own one per
// knocked-about person and read the bones back from the HumanoidRagdoll.

#include <redline/physics/Humanoid.h>
#include <redline/physics/PhysicsWorld.h>

#include <array>
#include <cstdint>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace sandbox::motion {

// Something that hits a body.
struct Hit {
    enum class Kind : uint8_t {
        Push,    // a shove, someone running into them
        Blow,    // a punch, a bat
        Bullet,
        Vehicle, // hit by a car
        Blast,   // an explosion
    };
    Kind kind = Kind::Push;
    int bone = redline::physics::Chest; // which part took it
    glm::vec3 point{0.0f};              // where (world); zero = the bone's middle
    glm::vec3 impulse{0.0f};            // kg·m/s
    float severity = 0.0f;              // 0..1: how badly it hurts (shakes the balance more, longer on the ground)
    bool fatal = false;                 // the knees buckle and they go down for good
    bool collapse = false;              // alive, but the legs give out after a stagger (badly hurt)
};

class ActiveRagdoll {
public:
    enum class Mode : uint8_t {
        Off,
        Balancing, // on their feet, stepping to keep their balance (staggering)
        Falling,   // lost it: bracing for the ground
        Down,      // on the ground (hurt, curled, catching their breath)
        Dead,      // limp
    };

    explicit ActiveRagdoll(redline::physics::HumanoidRagdoll& ragdoll);

    // Takes over from animation: the ragdoll must already be active() in
    // this pose. `facing`: yaw (radians, 0 = +Z) the person was facing.
    // `stance`: the pose to hold while balancing (e.g. the idle they were in).
    void start(float facing, const redline::physics::HumanoidPose& stance, uint32_t seed);
    // Already down (a hard landing, thrown from a car): straight to falling.
    void startFalling(float facing, uint32_t seed);
    void stop() { m_mode = Mode::Off; }

    // A hit: pushes the body (the impulse is applied here) and shakes the balance.
    void hit(const Hit& impact);
    // Death: muscles let go over a moment (knees first).
    void kill();
    // Badly hurt: stagger a moment, then the legs give out (alive).
    void collapse();
    bool dead() const { return m_mode == Mode::Dead; }

    // Before each physics step.
    void step(redline::physics::PhysicsWorld& world, float dt);

    Mode mode() const { return m_mode; }
    const char* modeName() const;
    float balance() const { return m_balance; }
    // Back in control on their feet: safe to hand back to animation.
    bool recovered() const { return m_mode == Mode::Balancing && m_calm > 0.35f; }
    // Down and still long enough to get up (not dead).
    bool readyToGetUp() const { return m_mode == Mode::Down && m_downTime > m_stayDown && m_still > 0.4f; }
    // Steps taken since start (tests, feel).
    int steps() const { return m_steps; }
    float time() const { return m_time; }
    // The yaw they face now (for handing back to animation).
    float facing() const { return m_facing; }
    // How long to lie there before getting up (seconds; hurt people stay longer).
    void setStayDown(float seconds) { m_stayDown = seconds; }
    // How hard they are to knock off balance (1 = anyone on the street; Teo
    // is tougher): every hit's loss of balance is divided by it.
    void setToughness(float t) { m_toughness = t > 0.1f ? t : 0.1f; }
    // Lying down, does a hit keep them down longer? (Yes for passers-by; not
    // for Teo, who would otherwise never get up under steady fire.)
    void setHitsKeepDown(bool keep) { m_hitsKeepDown = keep; }
    // Where a hand is clutching (a wound): bone and point local to it. -1 = none.
    int woundBone() const { return m_woundBone; }
    // Grabbing for support while staggering or going over: a hand on a rail,
    // a wall, a post or a car's side within reach the way they're being
    // carried. Holding it slows the stumble and buys back balance (a near
    // fall caught); going down, it eases the fall. -1: no hand on anything.
    int grabHand() const { return m_grabTime >= 0.0f ? m_grabSide : -1; }
    glm::vec3 grabPoint() const { return m_grab; }
    int grabs() const { return m_grabs; } // how many times since start (tests)
    // Off for people trading blows (a fight is about the other person, not the
    // wall behind them: fight/FightSystem reads their balance as it is).
    bool allowGrabs = true;
    // A gun in hand: the right arm stays held out at `aimAt` (world) through a
    // stagger, a fall and on the ground, so he can shoot back on the way down.
    bool aiming = false;
    glm::vec3 aimAt{0.0f};

private:
    struct Leg {
        bool planted = true;
        glm::vec3 anchor{0.0f};   // where the planted foot is (ankle, world)
        bool swinging = false;
        glm::vec3 from{0.0f}, to{0.0f};
        float t = 0.0f, duration = 0.3f;
    };

    void readBody(redline::physics::PhysicsWorld& world);
    void balanceStep(redline::physics::PhysicsWorld& world, float dt);
    void fallStep(redline::physics::PhysicsWorld& world, float dt);
    void downStep(float dt);
    void planStep(const glm::vec3& capture);
    // Local rotations for a leg (thigh, shin, foot) that put its ankle at `ankle` (world).
    void legIk(int side, const glm::vec3& ankle, redline::physics::HumanoidPose& pose) const;
    // Local rotations for an arm (upper, fore) reaching its hand toward `hand` (world).
    void armIk(int side, const glm::vec3& hand, redline::physics::HumanoidPose& pose) const;
    void clutchWound(redline::physics::HumanoidPose& pose) const;
    void driveMuscles(const redline::physics::HumanoidPose& pose, float legs, float trunk, float arms, float hz);

    redline::physics::HumanoidRagdoll& m_ragdoll;
    const redline::physics::HumanoidRig& m_rig;
    Mode m_mode = Mode::Off;
    redline::physics::HumanoidPose m_stance;
    uint32_t m_seed = 0;
    float m_time = 0.0f;
    float m_facing = 0.0f;
    float m_balance = 1.0f;    // 1 steady .. 0 going down
    float m_shaken = 0.0f;     // recent hits: arms flail, steps get hurried
    float m_calm = 0.0f;       // seconds steady
    float m_fallTime = 0.0f, m_downTime = 0.0f, m_still = 0.0f, m_stayDown = 1.5f;
    bool m_legsGoing = false;  // a fatal or collapsing hit: the legs are giving way
    float m_dying = 0.0f;      // seconds since they started to (negative: a stagger first)
    bool m_fatal = false;      // m_dying ends in death (else they lie hurt)
    int m_steps = 0;
    int m_lastSwing = 0;
    float m_toughness = 1.0f;
    bool m_hitsKeepDown = true;
    std::array<Leg, 2> m_legs; // 0 left, 1 right
    glm::vec3 m_fallDir{0.0f, 0.0f, 1.0f};
    // The balance model: where the hips are heading (horizontal), and the
    // target body the ragdoll follows.
    glm::vec3 m_root{0.0f}, m_rootVel{0.0f};
    glm::quat m_targetHips{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 m_targetPelvis{0.0f};

    int m_woundBone = -1;
    glm::vec3 m_woundLocal{0.0f};
    int m_woundHand = 1;
    glm::vec3 m_grab{0.0f}, m_grabNormal{0.0f};
    float m_grabTime = -1.0f, m_grabLook = 0.0f;
    int m_grabSide = 0, m_grabs = 0;
    void lookForGrab(redline::physics::PhysicsWorld& world, const glm::vec3& heading);
    void holdGrab(redline::physics::HumanoidPose& pose, float dt, float strength);
    void holdAim(redline::physics::HumanoidPose& pose) const;
    float m_woundTime = 0.0f;

    // The body as of this step.
    std::array<redline::physics::BoneTransform, redline::physics::BoneCount> m_bones{};
    glm::vec3 m_com{0.0f}, m_comVel{0.0f};
    float m_groundY = 0.0f;
    std::array<float, 2> m_footGround{};
    std::array<bool, 2> m_footContact{};
};

} // namespace sandbox::motion
