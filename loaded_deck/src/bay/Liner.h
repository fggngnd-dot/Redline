#pragma once
// The S.S. Bellwether from outside: hull, decks, funnels, boats and lights.
// Ship frame, the hall's floor at 0 and the waterline at -9.
#include "../ship/Stage.h"

#include <redline/Neon.h>

#include <memory>

namespace deck {

class Liner {
public:
    Liner();
    // inside: you're in the hall, looking out; leave the shades off its windows.
    void draw(const Stage& s, const glm::vec3& eye, float seconds, bool inside) const;
    static constexpr float kWater = -9.0f;
    static constexpr glm::vec3 kPlatform{13.4f, -7.9f, 41.0f}; // the foot of the ladder

private:
    std::unique_ptr<redline::Mesh> m_hull, m_lit, m_shades, m_name, m_nameBody;
    std::vector<redline::neon::TubeLight> m_nameLights;
};

} // namespace deck
