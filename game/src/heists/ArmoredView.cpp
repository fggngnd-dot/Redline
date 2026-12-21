#include "heists/ArmoredView.h"

#include "Cars.h"

#include <glm/gtc/quaternion.hpp>

namespace sandbox::heists {

ArmoredView::ArmoredView()
{
    const vehicles::ArmoredParts& p = vehicles::armoredParts();
    if (!p.loaded)
        return;
    for (int s = 0; s < 2; ++s) {
        m_door[s] = std::make_unique<redline::Mesh>(p.door[s]);
        m_far[s] = std::make_unique<redline::Mesh>(p.doorFar[s]);
        if (!p.doorGlass[s].indices.empty())
            m_glass[s] = std::make_unique<redline::Mesh>(p.doorGlass[s]);
    }
}

void ArmoredView::draw(const ArmoredTrucks& trucks, float blend, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out) const
{
    if (!m_door[0] || !m_door[1])
        return;
    for (const ArmoredTruckState& t : trucks.trucks()) {
        if (!t.car)
            continue;
        const Car& c = *t.car;
        const glm::vec3 pos = glm::mix(c.previous.position, c.current.position, blend);
        const glm::quat rot = glm::slerp(c.previous.rotation, c.current.rotation, blend);
        const float dist = glm::length(pos - viewPos);
        if (dist > 400.0f)
            continue;
        const bool near = dist < 32.0f;
        const glm::vec4 paint(c.paint.linear, c.paint.metallic ? 8.0f : 0.0f);
        const glm::mat3 r = glm::mat3_cast(rot);
        for (int s = 0; s < 2; ++s) {
            const glm::mat4 f = vehicles::armoredDoorFrame(s, t.angle[s]);
            const glm::mat3 dr = r * glm::mat3(f);
            const glm::vec3 dp = pos + rot * glm::vec3(f[3]);
            out.push_back({(near ? m_door[s] : m_far[s]).get(), dr, dp, paint});
            if (near)
                out.back().shadowMesh = m_far[s].get();
            if (near && m_glass[s])
                out.push_back({m_glass[s].get(), dr, dp, glm::vec4(0.0f, 0.0f, 0.0f, 32.0f)});
        }
    }
}

} // namespace sandbox::heists
