#pragma once
// Two casino dice thrown down a craps table, and a bed of coins on a pusher:
// small rigid bodies in Jolt worlds of their own, many times life size (things
// this small are under the slack Jolt allows between touching bodies) with
// gravity scaled to match, so they move just as real ones would. Gravity comes
// from the ship: when she heels, they slide.
#include "Core.h"

#include <glm/gtc/quaternion.hpp>

#include <array>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace deck {

struct Placed {
    glm::vec3 position{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
};

// Table space: x along the table (-half..half; the shooter throws toward +x),
// y up from the felt, z across it.
class TableDice {
public:
    static constexpr float kSize = 0.0193f; // 0.76 in, between the regulation's 0.750 and 0.775
    static constexpr float kHalfLength = 1.75f, kHalfWidth = 0.62f, kWall = 0.26f; // inside a 12 ft table
    struct Knock { enum class On { Felt, Wall, Die } on; float speed; glm::vec3 position; };

    TableDice();
    ~TableDice();
    // power 0..1 (0.6 is an easy throw to the far wall), aim -1..1.
    void roll(Rng& rng, float power, float aim, const glm::vec3& gravity);
    bool step(float dt, const glm::vec3& gravity); // true while they're moving
    bool rolling() const { return m_rolling; }
    const std::array<Placed, 2>& dice() const { return m_dice; }
    std::array<int, 2> faces() const { return m_faces; }
    bool counts() const { return m_counts; } // both flat on the felt
    int total() const { return m_faces[0] + m_faces[1]; }
    std::vector<Knock> takeKnocks();
    // Pips: opposite faces make 7 (1-6, 2-5, 3-4).
    static glm::vec3 faceNormal(int n);

private:
    struct World;
    std::unique_ptr<World> m;
    std::array<Placed, 2> m_dice;
    std::array<int, 2> m_faces{1, 1};
    bool m_rolling = false, m_counts = false;
    float m_time = 0.0f, m_still = 0.0f, m_left = 0.0f;
};

// The coin pusher. Machine space: x across, y up, +z out toward the player.
// A fixed bed with a win edge at the front and a gap down each side the house
// keeps; above its back half a shelf slides out and in, pushing.
class CoinPusher {
public:
    static constexpr float kCoinR = 0.01905f, kCoinThick = 0.0024f; // a silver dollar, 1.5 in
    static constexpr float kHalfWidth = 0.27f;
    static constexpr float kBedBack = -0.30f, kEdge = 0.10f;
    static constexpr float kShelfTop = 0.022f, kStroke = 0.055f, kPeriod = 5.0f;
    static constexpr float kGutterFrom = 0.03f; // side walls stop here: beyond it coins fall to the house
    static constexpr int kMax = 260;

    explicit CoinPusher(uint64_t seed, int coins = 90);
    // From a bed filled earlier (filling takes half a minute): see save().
    CoinPusher(uint64_t seed, const std::string& file);
    ~CoinPusher();
    bool save(const std::string& file) const;
    bool drop(float x); // a coin in at the top, x -1..1; false if it's jammed full
    void step(float dt, const glm::vec3& gravity);
    const std::vector<Placed>& coins() const { return m_coins; }
    float shelf() const { return m_shelf; } // how far out it is, 0..kStroke
    int takeWon() { return std::exchange(m_won, 0); }
    int takeLost() { return std::exchange(m_lost, 0); }
    int takeClinks() { return std::exchange(m_clinks, 0); }

private:
    struct World;
    bool add(const glm::vec3& at, const glm::quat& turn);
    std::unique_ptr<World> m;
    std::vector<Placed> m_coins;
    Rng m_rng;
    float m_time = 0.0f, m_shelf = 0.0f, m_left = 0.0f;
    int m_won = 0, m_lost = 0, m_clinks = 0;
};

} // namespace deck
