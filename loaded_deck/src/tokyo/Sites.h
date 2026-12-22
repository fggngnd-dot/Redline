#pragma once
// The sums behind the building sites: how a pile goes down, what a hot rivet
// does in the wind, what falls off a lorry. Nothing here draws or knows about
// the player. docs/RACES.md has where the numbers come from.
#include "../Core.h"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <string>

namespace deck::tokyo {

// Tokyo's soft ground over firmer: the pile walks through the mud and then has
// to be beaten in. All of one night's piles share the ground, more or less.
struct Ground {
    float mud = 3.4f;     // metres of soft clay under the start of the drive
    float skin = 14.0f;   // kN of drag per metre driven
    float firm = 190.0f;  // kN at the toe when it meets the sand
    static Ground night(Rng& rng);     // what the site is like tonight
    Ground here(Rng& rng) const;       // under this one pile
};
class Pile {
public:
    static constexpr float kDrive = 5.0f;    // metres from resting on the ground to the paint mark
    static constexpr float kPeriod = 1.32f;  // seconds a blow: a diesel hammer, about 45 a minute
    explicit Pile(const Ground& g) : m_ground(g) {}
    float blow();                            // one; metres it went down
    bool home() const { return m_depth >= kDrive; }
    float depth() const { return m_depth; }
    int blows() const { return m_blows; }
    static int count(const Ground& g);       // how many it takes
private:
    Ground m_ground;
    float m_depth = 0.0f;
    int m_blows = 0;
};
// The gang's book on it: five answers to "how many blows?", at prices worked out
// for a stranger to the site. Whoever has watched the last two knows more.
struct PileBook {
    static constexpr int kLines = 5;
    static constexpr float kShare = 0.15f;
    std::array<int, 4> upTo{};               // the last blow count of each line but the last
    std::array<float, kLines> chance{}, odds{};
    static PileBook chalk(uint64_t seed);    // from 4,000 piles on 4,000 nights
    int line(int blows) const;
    std::string name(int line) const;
};

// 22 mm by 90 mm, a third of a kilo, thrown from the tongs.
struct Rivet {
    glm::vec3 at{0.0f}, v{0.0f};
    float hot = 1.0f; // 1 cherry red .. 0 black
    bool live = false;
    static constexpr float kRadius = 0.018f;
    void step(float dt, const glm::vec3& wind);
    // The throw that would reach `to` after `seconds` in still air.
    static glm::vec3 toss(const glm::vec3& from, const glm::vec3& to, float seconds);
};

// Spoil heaped on an open bed: it shifts when you corner, brake or bounce harder than it can lie.
struct Load {
    float left = 0.0f; // 0..1
    void take() { left = 1.0f; }
    // sideways, along, up: what the bed is doing, m/s2. wet: rain makes it run. Returns how much went over the side.
    float shift(float dt, float sideways, float along, float up, float wet);
};

} // namespace deck::tokyo
