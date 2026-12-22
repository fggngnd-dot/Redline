#pragma once
// A hand-fed pachinko machine of the early sixties: one steel ball at a time, flicked up
// the rail with a spring lever, down through brass nails. Nothing is decided but by the
// nails. What differs from machine to machine is how the nail man left the pair over each
// pocket, and that can be seen with a sharp eye: find a loose one.
//
// The nails follow Masamura Takeichi's gauge of 1948: "heaven" nails under the top of the
// rail, slanting eights with a windmill under each, the "skirt" down the middle, and the
// "life" nails over every pocket. A pocket pays fifteen ("all 15"). A tulip opens its petals
// when a ball goes in and shuts them on the next.
#include "Core.h"

#include <vector>

namespace deck {

class Pachinko {
public:
    static constexpr float kBall = 0.0055f, kNail = 0.00095f; // radii, metres
    static constexpr float kField = 0.190f;                   // the round field; its middle is (0, 0), y up
    static constexpr int kPays = 15, kYenABall = 2;
    static constexpr float kEvery = 0.6f; // seconds between shots: 100 a minute at the most

    struct Pocket {
        glm::vec2 at;     // middle of its mouth
        bool tulip = false, open = false;
        float gap = 0.0f; // between the life nails, metres; a ball is 0.011
        float petal = 0.0f; // half its mouth when it's open
        int won = 0;
        float half() const { return tulip && open ? petal : 0.0075f; }
    };
    struct Windmill { glm::vec2 at; float angle = 0.0f, rate = 0.0f; };
    struct Ball { glm::vec2 at, v; float spin = 0.0f; bool rail = true; float still = 0.0f; };
    enum class What { Nail, Glass, Mill, Pocket, Lost, Back };
    struct Event { What what; glm::vec2 at; float speed; int pocket = -1; };

    // loose: how the nail man left this one, -1 tight .. 1 generous.
    explicit Pachinko(uint64_t seed, float loose = 0.0f);

    // power 0..1 of the lever's travel. False if the last ball has only just gone.
    bool shoot(float power);
    void step(float dt);
    void drain(std::vector<Event>& out) { out.insert(out.end(), m_events.begin(), m_events.end()); m_events.clear(); }

    const std::vector<glm::vec2>& nails() const { return m_nails; }
    const std::vector<Pocket>& pockets() const { return m_pockets; }
    const std::vector<Windmill>& mills() const { return m_mills; }
    const std::vector<Ball>& balls() const { return m_balls; }
    float loose() const { return m_loose; }

    static constexpr float kRailFrom = 3.80f, kRailTo = 2.35f; // the inner rail, by angle from +x, anticlockwise
    static constexpr float kLane = 0.0135f;                    // between the rails
    static constexpr float kStop = 0.62f;                      // the rubber at the far end of the top

private:
    void tick(float dt);
    bool bounce(Ball& b, glm::vec2 centre, float radius, float restitution, float* tangent = nullptr);

    Rng m_rng;
    float m_loose, m_since = 10.0f, m_left = 0.0f;
    std::vector<glm::vec2> m_nails;
    std::vector<std::vector<int>> m_grid; // nails by square of the field
    std::vector<Pocket> m_pockets;
    std::vector<Windmill> m_mills;
    std::vector<Ball> m_balls;
    std::vector<Event> m_events;
};

} // namespace deck
