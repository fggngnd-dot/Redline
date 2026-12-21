#include "weather/Runoff.h"

#include "weather/WindShelter.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sandbox::weather {

namespace {

uint32_t hashCell(int x, int z, uint32_t salt)
{
    uint32_t h = uint32_t(x) * 0x8da6b343u ^ uint32_t(z) * 0xd8163841u ^ salt * 0xcb1ab31fu;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    return h ^ (h >> 15);
}

} // namespace

void Runoff::update(const WindShelter& shelter, glm::vec3 camera, float rain, float afterRain)
{
    m_spouts.clear();
    if (!shelter.placed() || (rain < 0.5f && afterRain < 0.05f))
        return;
    const float cell = WindShelter::kCell;
    const glm::vec2 o = shelter.origin();
    const glm::vec2 cam(camera.x, camera.z);
    const auto ground = [&](glm::vec2 p) { return groundHeight ? groundHeight(p) : 0.0f; };
    const auto isGround = [&](glm::vec2 p) { return shelter.known(p) && shelter.heightAt(p) < 0.6f; };
    const int x0 = int(std::floor((cam.x - kRadius - o.x) / cell)), x1 = int(std::floor((cam.x + kRadius - o.x) / cell));
    const int z0 = int(std::floor((cam.y - kRadius - o.y) / cell)), z1 = int(std::floor((cam.y + kRadius - o.y) / cell));
    const glm::vec2 sides[4] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            const glm::vec2 c = o + (glm::vec2(float(x), float(z)) + 0.5f) * cell;
            if (glm::length(c - cam) > kRadius || !shelter.known(c))
                continue;
            const float H = shelter.heightAt(c);
            // Houses, three-flats, shops and mid-rises; towers drain inside.
            if (H < 2.5f || H > 30.0f)
                continue;
            bool open[4];
            for (int s = 0; s < 4; ++s)
                open[s] = isGround(c + sides[s] * cell);
            const float g = ground(c);
            // Pitched roofs: the eave is well below the ridge the rays found.
            const float eave = g + (H < 10.0f ? 0.72f * H : H);
            const bool blocked = (hashCell(x + int(o.x / cell), z + int(o.y / cell), 7u) & 3u) == 0; // one gutter in four
            const float holds = blocked ? kBlockedHolds : kGutterHolds;
            const float catchment = H < 12.0f ? 35.0f : 60.0f; // m2 of roof to each downspout
            // The real walls: a ray in from the open side at shoulder height.
            float wallAt[4]; // distance from c to the wall along each open side
            for (int s = 0; s < 4; ++s) {
                wallAt[s] = cell * 0.5f;
                if (!open[s] || !ray)
                    continue;
                const glm::vec2 from2 = c + sides[s] * cell;
                glm::vec3 hit;
                if (ray({from2.x, g + 1.2f, from2.y}, {c.x, g + 1.2f, c.y}, hit))
                    wallAt[s] = glm::dot(glm::vec2(hit.x, hit.z) - c, sides[s]);
            }
            // What's under a spot just outside the wall: the sidewalk, the lawn, a step.
            const auto floorAt = [&](glm::vec2 p) {
                glm::vec3 hit;
                if (ray && ray({p.x, g + 2.0f, p.y}, {p.x, g - 2.0f, p.y}, hit))
                    return hit.y;
                return ground(p);
            };
            // The eave: down onto the roof's edge just outside the wall (the overhang).
            const auto eaveAt = [&](glm::vec2 p) {
                glm::vec3 hit;
                if (ray && ray({p.x, g + H + 4.0f, p.y}, {p.x, g + 1.8f, p.y}, hit))
                    return hit.y;
                return eave;
            };
            for (int s = 0; s < 4; ++s) {
                if (!open[s])
                    continue;
                const glm::vec2 out = sides[s];
                const glm::vec2 along(-out.y, out.x);
                const glm::vec2 edge = c + out * wallAt[s];
                // A downspout at each outer corner (this side open and the next one round open too).
                const int next = s == 0 ? 3 : s == 1 ? 2 : s == 2 ? 0 : 1; // the side 90 deg on
                if (rain >= 0.5f && open[next]) {
                    RunoffSpout d;
                    d.kind = RunoffSpout::Kind::Downspout;
                    const glm::vec2 corner = c + out * wallAt[s] + sides[next] * wallAt[next];
                    const glm::vec2 foot = corner - sides[next] * 0.15f + out * 0.1f;
                    d.ground = floorAt(foot + out * 0.3f);
                    d.at = glm::vec3(foot.x, d.ground + 0.22f, foot.y); // the shoe at the foot
                    d.out = out;
                    d.flow = rain * catchment / 3600.0f;
                    m_spouts.push_back(d);
                }
                const glm::vec2 lip = edge + out * 0.3f;
                // Over the front of the gutter when it can't carry it all.
                if (rain > holds) {
                    RunoffSpout v;
                    v.kind = RunoffSpout::Kind::Overflow;
                    v.ground = floorAt(lip + out * 0.2f);
                    v.at = glm::vec3(lip.x, eaveAt(lip), lip.y);
                    v.along = glm::vec3(along.x, 0.0f, along.y) * (cell * 0.5f);
                    v.out = out;
                    v.flow = (rain - holds) * cell * 5.0f / 3600.0f; // ~5 m of roof slope behind each metre of eave
                    m_spouts.push_back(v);
                } else if (rain < 2.0f && afterRain > 0.05f && (hashCell(x, z, uint32_t(s)) & 1u)) {
                    // After the rain: the eaves still drip.
                    RunoffSpout d;
                    d.kind = RunoffSpout::Kind::Drip;
                    d.ground = floorAt(lip);
                    d.at = glm::vec3(lip.x, eaveAt(lip), lip.y);
                    d.along = glm::vec3(along.x, 0.0f, along.y) * (cell * 0.5f);
                    d.out = out;
                    d.flow = 0.004f * afterRain;
                    m_spouts.push_back(d);
                }
            }
        }
    // Lamp heads: the rain on the head and arm runs to its lowest edge and drips.
    if (lampsNear) {
        std::vector<glm::vec3> feet;
        lampsNear(cam, kRadius * 0.8f, feet);
        for (const glm::vec3& f : feet) {
            RunoffSpout d;
            d.kind = RunoffSpout::Kind::Drip;
            d.at = f + glm::vec3(0.0f, 3.45f, 0.0f);
            d.along = glm::vec3(0.22f, 0.0f, 0.0f);
            d.ground = f.y;
            d.flow = std::max(rain, 20.0f * afterRain) * 0.35f / 3600.0f; // ~0.35 m2 of head and arm
            m_spouts.push_back(d);
        }
    }
    // Nearest first, and only so many.
    std::sort(m_spouts.begin(), m_spouts.end(), [&](const RunoffSpout& a, const RunoffSpout& b) {
        return glm::length(glm::vec3(a.at) - camera) < glm::length(glm::vec3(b.at) - camera);
    });
    if (m_spouts.size() > 64)
        m_spouts.resize(64);
}

} // namespace sandbox::weather
