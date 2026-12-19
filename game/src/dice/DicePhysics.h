#pragma once
// Two real dice, thrown by hand at a wall.
//
// Nothing picks the result: the dice are rigid bodies that fall, spin, knock
// into the wall, the pavement, people's shoes and each other, and what they
// show is read off whichever faces end up on top.
//
// A die is 17 mm across, smaller than the slack the game's own physics world
// allows between touching things, so the dice get a little world of their own,
// 25 times life size (gravity too, so they move exactly as real ones would).
// The pit comes from the real street: the wall, the pavement and the kerb
// where the game is.
//
// Everything here is in "pit space", in metres: x along the wall, y up from
// the pavement, z out from the wall (the wall's face is z = 0).

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace sandbox {
class Random;
}

namespace sandbox::dice {

constexpr float kDieSize = 0.017f;

struct Pit {
    float halfWidth = 2.4f;  // along the wall
    float kerb = 3.4f;       // how far out the pavement ends
    float kerbDrop = 0.15f;  // down to the road
    struct Box {
        glm::vec3 centre{0.0f}, half{0.0f};
        float yaw = 0.0f;
    };
    std::vector<Box> boxes;  // shoes, a stoop's steps
};

struct DieState {
    glm::vec3 position{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
};

struct ThrowSpec {
    std::array<DieState, 2> from;
    std::array<glm::vec3, 2> velocity{}; // m/s
    std::array<glm::vec3, 2> spin{};     // rad/s
    // Loaded dice: the face (1..6) each is weighted to bring up, 0 = a fair die.
    std::array<int, 2> load{0, 0};
};

// A throw from the shooter's hand. `power` 0..1 (about 0.6 reaches the wall
// nicely), `aim` -1..1 sideways. The dice come out of a shaken fist any way up.
ThrowSpec handThrow(Random& rng, const glm::vec3& hand, float power, float aim);

// Which face (1..6) points up, and how squarely (1 = flat).
int faceUp(const glm::quat& rotation, float* square = nullptr);
// The way face `n` points on an unturned die. Opposite faces add up to 7.
glm::vec3 faceNormal(int n);

// Something a die knocked into (for the sound).
struct Knock {
    enum class On : uint8_t { Ground, Wall, Die, Shoe } on = On::Ground;
    glm::vec3 position{0.0f};
    float speed = 0.0f; // m/s, into the surface
};

struct ThrowResult {
    bool settled = false;
    bool counts = false;          // both flat, on the pavement, and at least one reached the wall
    std::array<int, 2> faces{0, 0};
    enum class Why : uint8_t { Good, Short, Cocked, OffKerb, Lost } why = Why::Good;
    int total() const { return faces[0] + faces[1]; }
};

class DicePhysics {
public:
    DicePhysics();
    ~DicePhysics();
    DicePhysics(const DicePhysics&) = delete;
    DicePhysics& operator=(const DicePhysics&) = delete;

    void throwDice(const Pit& pit, const ThrowSpec& spec);
    // Moves the dice on by `dt` seconds (the game's 1/60). True while they're still going.
    bool step(float dt);
    bool rolling() const { return m_rolling; }
    const std::array<DieState, 2>& dice() const { return m_dice; }
    const ThrowResult& result() const { return m_result; } // once settled
    float time() const { return m_time; }
    std::vector<Knock> takeKnocks();

private:
    struct World;
    void clearBodies();
    void finish();
    std::unique_ptr<World> m_world;
    std::array<DieState, 2> m_dice;
    ThrowResult m_result;
    bool m_rolling = false;
    float m_time = 0.0f, m_still = 0.0f, m_pitKerb = 3.4f;
};

} // namespace sandbox::dice
