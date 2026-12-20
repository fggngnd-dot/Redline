#pragma once
// Trees T13: grass, crops and brush pushed aside and pressed down by feet,
// bodies and tyres, then standing back up. The simulation reports what is
// touching the ground near the player each step (live pushers) and leaves a
// trail of pressed spots behind each one that fade as the stems spring back:
// trodden grass in about half a minute, a tyre's flattened strip over a few
// minutes, a body's hollow longer. The renderer gets the nearest few each
// frame (Environment::pushers) and the plant shaders bend away from them.

#include <glm/glm.hpp>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace redline {
struct Environment;
}

namespace sandbox::trees {

enum class PushKind : uint8_t { Foot, Paw, Tyre, Body };

class Trample {
public:
    // Something on the ground this step: `key` names it (for its trail), `at`
    // its contact with the ground, `radius` m.
    void touch(uint32_t key, const glm::vec3& at, float radius, PushKind kind);
    // Advance the trails (springing back) and start this step's live set.
    void step(float dt);
    // The nearest pushers to `view` into env.pushers / env.pusherInfo.
    void pack(const glm::vec3& view, redline::Environment& env) const;
    void clear();

    // A pressed stretch: from `at` to `to` (the same for a single spot), `radius` either side.
    struct Spot {
        glm::vec3 at{0.0f};
        glm::vec3 to{0.0f};
        float radius = 0.3f;
        float strength = 1.0f; // 1 just pressed .. 0 standing again
        float recover = 30.0f; // seconds to stand back up
    };
    const std::vector<Spot>& live() const { return m_live; }
    const std::vector<Spot>& trail() const { return m_trail; }

private:
    static constexpr size_t kMaxTrail = 1500;
    std::vector<Spot> m_live, m_trail;
    // Each pusher's trail stretch still being laid: where it started and its kind.
    struct Open {
        Spot spot;
        glm::vec3 last{0.0f};
        float recover = 30.0f, strength = 1.0f;
        float seen = 0.0f; // seconds since it last touched
    };
    std::unordered_map<uint32_t, Open> m_open;
};

} // namespace sandbox::trees
