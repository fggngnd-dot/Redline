#include "CoverPoints.h"

#include "../World.h"
#include "../WorldMeshes.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::ai {

namespace {

uint64_t keyOf(int bx, int bz) { return (uint64_t(uint32_t(bx)) << 32) | uint32_t(bz); }

glm::vec2 rightOf(glm::vec2 f) { return {f.y, -f.x}; }

} // namespace

void CoverField::carPoints(const CoverCar& c, std::vector<CoverPoint>& out)
{
    const glm::vec2 f = glm::length(c.forward) > 1e-3f ? glm::normalize(c.forward) : glm::vec2(0.0f, 1.0f);
    const glm::vec2 r = rightOf(f);
    auto add = [&](glm::vec2 at) {
        CoverPoint p;
        p.at = at;
        const glm::vec2 in = c.centre - at;
        p.shield = glm::length(in) > 1e-3f ? glm::normalize(in) : -r;
        p.peek = glm::vec2(0.0f); // rise up over the bonnet or the boot
        p.height = c.height;
        p.ground = c.ground;
        p.kind = CoverPoint::Kind::Car;
        p.car = c.id;
        out.push_back(p);
    };
    const float side = c.halfWidth + 0.6f, end = c.halfLength + 0.55f;
    // Both sides, by the front and rear wheels (the engine and the axles stop
    // more than the doors), and both ends.
    for (float s : {-1.0f, 1.0f}) {
        add(c.centre + r * (side * s) + f * (c.halfLength * 0.45f));
        add(c.centre + r * (side * s) - f * (c.halfLength * 0.45f));
        add(c.centre + f * (end * s));
    }
}

const CoverField::BlockCover& CoverField::block(const World& world, int bx, int bz)
{
    const uint64_t key = keyOf(bx, bz);
    auto it = m_blocks.find(key);
    if (it != m_blocks.end())
        return it->second;
    BlockCover& bc = m_blocks[key];
    const glm::vec2 lo = world.blockMin(bx, bz);
    bc.centre = lo + glm::vec2(world.settings().blockSize * 0.5f);
    if (bx < 0 || bz < 0 || bx >= world.blocksPerSide() || bz >= world.blocksPerSide() || world.blockKind(bx, bz) != BlockKind::Urban)
        return bc;
    const BlockPlan plan = world.planBlock(bx, bz);
    std::vector<BuildingBox> shapes;
    for (const Lot& lot : plan.lots) {
        if (lot.utility || lot.place != PlaceId::None)
            continue;
        shapes.clear();
        buildingShape(lot, plan.density, shapes);
        if (shapes.empty())
            continue;
        // The ground floor's box (the widest one starting at the ground).
        const BuildingBox* base = nullptr;
        for (const BuildingBox& b : shapes)
            if (b.y0 < 0.5f && (!base || (b.max.x - b.min.x) * (b.max.y - b.min.y) > (base->max.x - base->min.x) * (base->max.y - base->min.y)))
                base = &b;
        if (!base || base->y1 - base->y0 < 2.2f)
            continue;
        bc.boxes.push_back({base->min, base->max});
        // Each corner: a spot along each of its two faces, half a metre back
        // from the edge, stepping out past the corner to peek.
        const glm::vec2 corners[4] = {{base->min.x, base->min.y}, {base->max.x, base->min.y}, {base->max.x, base->max.y}, {base->min.x, base->max.y}};
        const glm::vec2 nx[4] = {{-1, 0}, {1, 0}, {1, 0}, {-1, 0}}; // the corner's face along Z: its outward normal
        const glm::vec2 nz[4] = {{0, -1}, {0, -1}, {0, 1}, {0, 1}}; // the corner's face along X
        for (int k = 0; k < 4; ++k) {
            const glm::vec2 c = corners[k];
            // Only corners on a street or an alley: not jammed against the next building.
            const glm::vec2 probe = c + (nx[k] + nz[k]) * 1.2f;
            bool blocked = false;
            for (const Lot& other : plan.lots)
                if (&other != &lot && !other.utility && probe.x > other.x0 && probe.x < other.x1 && probe.y > other.z0 && probe.y < other.z1)
                    blocked = true;
            if (blocked)
                continue;
            for (int face = 0; face < 2; ++face) {
                const glm::vec2 out = face == 0 ? nx[k] : nz[k];   // the face we stand against
                const glm::vec2 round = face == 0 ? nz[k] : nx[k]; // the way round the corner
                CoverPoint p;
                p.at = c + out * 0.6f - round * 0.5f;
                p.shield = glm::normalize(round - out);
                p.peek = round;
                p.height = base->y1 - base->y0;
                p.ground = m_groundAt(p.at);
                p.kind = CoverPoint::Kind::Corner;
                bc.points.push_back(p);
            }
        }
    }
    return bc;
}

void CoverField::gather(const World& world, glm::vec2 centre, float radius, std::vector<CoverPoint>& out)
{
    const float pitch = world.pitch();
    const glm::vec2 o = world.origin();
    const int bx0 = int(std::floor((centre.x - radius - o.x) / pitch)), bx1 = int(std::floor((centre.x + radius - o.x) / pitch));
    const int bz0 = int(std::floor((centre.y - radius - o.y) / pitch)), bz1 = int(std::floor((centre.y + radius - o.y) / pitch));
    const float r2 = radius * radius;
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx)
            for (const CoverPoint& p : block(world, bx, bz).points) {
                const glm::vec2 d = p.at - centre;
                if (glm::dot(d, d) < r2)
                    out.push_back(p);
            }
    std::vector<CoverPoint> carCover;
    for (const CoverCar& c : m_cars) {
        const glm::vec2 d = c.centre - centre;
        if (glm::dot(d, d) > (radius + 4.0f) * (radius + 4.0f))
            continue;
        carCover.clear();
        carPoints(c, carCover);
        for (const CoverPoint& p : carCover) {
            // Not a spot that's inside another car (two parked bumper to bumper).
            bool inside = false;
            for (const CoverCar& o2 : m_cars) {
                if (o2.id == c.id)
                    continue;
                const glm::vec2 rel = p.at - o2.centre;
                const glm::vec2 f = glm::normalize(o2.forward);
                if (std::abs(glm::dot(rel, f)) < o2.halfLength + 0.3f && std::abs(glm::dot(rel, rightOf(f))) < o2.halfWidth + 0.3f)
                    inside = true;
            }
            const glm::vec2 dp = p.at - centre;
            if (!inside && glm::dot(dp, dp) < r2)
                out.push_back(p);
        }
    }
}

void CoverField::buildingsNear(const World& world, glm::vec2 centre, float radius, std::vector<Box>& out)
{
    const float pitch = world.pitch();
    const glm::vec2 o = world.origin();
    const int bx0 = int(std::floor((centre.x - radius - o.x) / pitch)), bx1 = int(std::floor((centre.x + radius - o.x) / pitch));
    const int bz0 = int(std::floor((centre.y - radius - o.y) / pitch)), bz1 = int(std::floor((centre.y + radius - o.y) / pitch));
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx)
            for (const Box& b : block(world, bx, bz).boxes)
                out.push_back(b);
}

void CoverField::forgetFar(glm::vec2 centre, float radius)
{
    for (auto it = m_blocks.begin(); it != m_blocks.end();) {
        const glm::vec2 d = it->second.centre - centre;
        if (glm::dot(d, d) > radius * radius)
            it = m_blocks.erase(it);
        else
            ++it;
    }
}

} // namespace sandbox::ai
