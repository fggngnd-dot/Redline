#pragma once
// The HUD's sums, kept apart from drawing so they can be tested: which way
// something is from where the camera looks, how strongly each part of the
// screen's edge glows for the police, for people calling them and for anyone
// shooting at you (only for threats you can't see: off screen or behind), and the
// damage arrows (who hit you, from where, with what, fading out).
//
// Directions: angle 0 is straight ahead (the top of the screen), growing
// clockwise, so +pi/2 is to your right and pi is right behind you (the
// bottom edge). World x is east, z is south.

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <vector>

namespace sandbox::hud {

// Which way `to` is from `from`, measured from `forward` (both flat, world x/z).
float relativeAngle(glm::vec2 from, glm::vec2 forward, glm::vec2 to);
// That angle as a direction on screen (pixels: +x right, +y down).
glm::vec2 screenDirection(float angle);
// Wraps an angle into -pi..pi.
float wrapPi(float a);

// Where a ray from the screen's centre leaves the screen (pixels), `inset`
// pixels inside the edge.
glm::vec2 edgePoint(glm::vec2 screen, glm::vec2 dir, float inset = 0.0f);

enum class ThreatKind : uint8_t {
    Police, // officers and patrol cars: steady blue near you; red and blue like a light bar once you're wanted
    Caller, // witnesses, anyone suspicious of you or on the phone to 911, anyone squaring up to fight you: yellow
    Shooter, // someone firing at you right now: solid red, over the others
};

struct Threat {
    glm::vec2 position{0.0f}; // world x/z
    ThreatKind kind = ThreatKind::Police;
    float strength = 1.0f;    // 0..1 before distance (a half-noticing bystander is weaker)
};

// How far each kind is felt (metres): nothing beyond, full strength up close.
inline constexpr float kPoliceRange = 85.0f;
inline constexpr float kCallerRange = 60.0f;
inline constexpr float kShooterRange = 160.0f;
// Strength at a distance: 1 within a quarter of the range, then down to 0.
float falloff(float distance, float range);

// The glow round the screen's edge, sampled at `samples` angles (sample i
// is at angle 2 pi i / samples). Things in front of you (inside the
// camera's view) glow less: you can see them anyway. Each value is 0..1.
struct EdgeSample {
    float police = 0.0f;
    float caller = 0.0f;
    float shooter = 0.0f;
};
// How much a threat at `angle` (relativeAngle) shows on the edge: nothing while
// it is on screen (you can see it), fading up just past the view's edge, full
// off to the side and behind.
float hiddenWeight(float angle);
// Surrounded on every side, only the directions that stand out above the
// rest glow, and each channel's average over the rim stays under this.
inline constexpr float kMaxEdgeCover = 0.15f;
void edgeGlow(const std::vector<Threat>& threats, glm::vec2 me, glm::vec2 forward, int samples,
              std::vector<EdgeSample>& out);

// --- Damage arrows ---

enum class AttackKind : uint8_t {
    Gun,   // red
    Melee, // fists, bats, bites: yellow
};

struct Attack {
    glm::vec3 from{0.0f};   // where it came from (a muzzle, a fist)
    AttackKind kind = AttackKind::Gun;
    float damage = 0.0f;
    uint32_t source = 0;    // who (0 = unknown): repeated hits from one attacker refresh one arrow
};

class DamageIndicators {
public:
    static constexpr float kLife = 2.2f;   // seconds an arrow stays (fading over the last part)
    static constexpr size_t kMax = 8;

    struct Arrow {
        Attack attack;
        float time = 0.0f;  // when it last hit
        float hits = 1.0f;  // grows with repeated hits (a thicker arrow)
    };
    void add(const Attack& a, float now);
    void prune(float now);
    void clear() { m_arrows.clear(); }
    const std::vector<Arrow>& arrows() const { return m_arrows; }
    // 0..1: full for a moment after the hit, then fading.
    static float alpha(const Arrow& a, float now);

private:
    std::vector<Arrow> m_arrows;
};

} // namespace sandbox::hud
