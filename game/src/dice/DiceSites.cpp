// Where dice games happen: which walls will do, and when.

#include "dice/DiceSystem.h"

#include "Population.h"
#include "Streets.h"
#include "World.h"

#include <redline/physics/PhysicsWorld.h>

#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::dice {

using redline::physics::PhysicsWorld;
using redline::physics::RayHit;

glm::vec3 Site::toWorld(const glm::vec3& p) const
{
    // x along the wall = up x out, so pit space stays right-handed.
    const glm::vec2 along{out.y, -out.x};
    return {wall.x + along.x * p.x + out.x * p.z, wall.y + p.y, wall.z + along.y * p.x + out.y * p.z};
}

glm::vec3 Site::toPit(const glm::vec3& w) const
{
    const glm::vec2 along{out.y, -out.x}, d{w.x - wall.x, w.z - wall.z};
    return {glm::dot(d, along), w.y - wall.y, glm::dot(d, out)};
}

glm::quat Site::rotation() const { return glm::angleAxis(std::atan2(out.x, out.y), glm::vec3(0, 1, 0)); }

float Site::yawToward(const glm::vec3& from, const glm::vec3& to) const
{
    const glm::vec3 d = toWorld(to) - toWorld(from);
    return std::atan2(d.x, d.z);
}

std::vector<Pit::Box> stoopBoxes()
{
    // Three stone steps up to the wall: 18 cm risers.
    std::vector<Pit::Box> b;
    for (int i = 0; i < 3; ++i) {
        const float h = 0.18f * float(i + 1), depth = 1.05f - 0.35f * float(i);
        b.push_back({{2.35f, h * 0.5f, depth * 0.5f}, {0.72f, h * 0.5f, depth * 0.5f}, 0.0f});
    }
    return b;
}

float gameChance(int district, float hour)
{
    const float h = std::fmod(hour + 24.0f, 24.0f);
    auto between = [&](float a, float b) { return a < b ? h >= a && h < b : h >= a || h < b; };
    float busy = 0.0f;
    switch (PopDistrict(district)) {
    case PopDistrict::Neighbour: busy = between(14.0f, 2.5f) ? 0.75f : 0.0f; break;
    case PopDistrict::Midrise: busy = between(16.0f, 2.5f) ? 0.6f : 0.0f; break;
    case PopDistrict::Bungalow: busy = between(15.0f, 0.5f) ? 0.4f : 0.0f; break;
    case PopDistrict::Industrial: busy = between(12.0f, 13.0f) || between(17.0f, 3.0f) ? 0.5f : 0.0f; break;
    case PopDistrict::Downtown: busy = between(21.0f, 3.5f) ? 0.3f : 0.0f; break; // too many suits, too many cops by day
    case PopDistrict::Town: busy = between(18.0f, 0.0f) ? 0.25f : 0.0f; break;
    default: break;
    }
    return busy * (between(19.0f, 1.0f) ? 1.25f : 1.0f); // it picks up after dark
}

// Measures a stretch of wall with rays: flat pavement, a plain wall, nothing in the way.
struct SiteFinder {
    static bool measure(const PhysicsWorld& physics, Site& s)
    {
        const glm::vec3 up(0, 1, 0);
        const glm::vec3 out(s.out.x, 0.0f, s.out.y), along(s.out.y, 0.0f, -s.out.x);
        const glm::vec3 mid = s.wall + out * 1.0f;
        const RayHit floor = physics.castRay(mid + up * 2.0f, mid - up * 2.0f);
        if (!floor.hit || floor.normal.y < 0.98f)
            return false;
        s.wall.y = floor.point.y;
        // The wall, at shin height and at the waist, right across the pit.
        float nearest = 1e9f, farthest = -1e9f;
        for (const float y : {0.10f, 0.9f})
            for (const float x : {-1.5f, -0.8f, 0.0f, 0.8f, 1.5f}) {
                const glm::vec3 from = s.wall + out * 1.3f + along * x + up * y;
                const RayHit h = physics.castRay(from, from - out * 2.6f);
                if (!h.hit || glm::dot(h.normal, out) < 0.97f)
                    return false;
                const float d = glm::dot(h.point - s.wall, out);
                nearest = std::min(nearest, -d);
                farthest = std::max(farthest, -d);
            }
        if (farthest - nearest > 0.05f)
            return false;
        s.wall -= out * nearest; // the face that sticks out most
        s.kerb += nearest;
        if (s.kerb < 2.9f)
            return false;
        // Flat all over.
        for (const float x : {-1.5f, 0.0f, 1.5f})
            for (const float z : {0.12f, 0.9f, 1.8f, 2.6f}) {
                const glm::vec3 p = s.toWorld({x, 0.0f, z});
                const RayHit h = physics.castRay(p + up * 1.5f, p - up * 0.5f);
                if (!h.hit || std::abs(h.point.y - s.wall.y) > 0.02f)
                    return false;
            }
        // Nobody's bin, planter or lamp post in the middle of it.
        for (const float y : {0.25f, 1.0f})
            for (const float z : {0.4f, 1.1f, 1.8f, 2.4f}) {
                const glm::vec3 a = s.toWorld({-1.6f, y, z}), b = s.toWorld({1.6f, y, z});
                if (physics.castRay(a, b).hit || physics.castRay(b, a).hit)
                    return false;
            }
        if (s.stoop) // room for the steps
            for (const float z : {0.3f, 1.0f})
                if (physics.castRay(s.toWorld({1.5f, 0.4f, z}), s.toWorld({3.3f, 0.4f, z})).hit)
                    return false;
        return true;
    }

    // Candidate spots along a block's four sides. `all`: every one there is, else the
    // one spot this block is known for.
    static void candidates(const World& w, int bx, int bz, bool all, std::vector<Site>& found)
    {
        if (!streets::hasSidewalk(w, bx, bz))
            return;
        const BlockPlan b = w.planBlock(bx, bz);
        if (b.lots.empty())
            return;
        const float sw = w.settings().sidewalkWidth;
        std::vector<Site> here;
        for (int edge = 0; edge < 4; ++edge) {
            const bool alongX = edge < 2;
            const float kerb = edge == 0 ? b.z0 : edge == 1 ? b.z1 : edge == 2 ? b.x0 : b.x1;
            const float sign = (edge == 0 || edge == 2) ? 1.0f : -1.0f;
            const glm::vec2 out = edge == 0 ? glm::vec2(0, -1) : edge == 1 ? glm::vec2(0, 1) : edge == 2 ? glm::vec2(-1, 0) : glm::vec2(1, 0);
            for (size_t k = 0; k < b.lots.size(); ++k) {
                const Lot& lot = b.lots[k];
                if (lot.utility || lot.place != PlaceId::None || (lot.shop != ShopKind::None && lot.facing == edge))
                    continue; // (nobody runs a game in front of a shop window)
                const float face = edge == 0 ? lot.z0 : edge == 1 ? lot.z1 : edge == 2 ? lot.x0 : lot.x1;
                const float gap = (face - kerb) * sign;
                if (gap < sw - 0.7f || gap > 7.0f)
                    continue;
                const float a0 = alongX ? lot.x0 : lot.z0, a1 = alongX ? lot.x1 : lot.z1;
                if (a1 - a0 < 5.0f)
                    continue;
                for (const float u : {0.0f, 0.5f, 1.0f}) {
                    const float at = glm::mix(a0 + 2.4f, a1 - 2.4f, u);
                    Site s;
                    s.key = hashOf(0xD1CEu, legacyBlock(bx), legacyBlock(bz), edge, int(k), int(u * 2.0f)) | 1u;
                    s.out = out;
                    s.kerb = gap;
                    s.wall = alongX ? glm::vec3(at, w.groundHeight({at, face}) + 0.2f, face) : glm::vec3(face, w.groundHeight({face, at}) + 0.2f, at);
                    const PopDistrict d = popDistrict(w, {s.wall.x, s.wall.z});
                    s.district = int(d);
                    // Corners first: near the end of the block. The middle of the block is for stoops.
                    const float lo = alongX ? b.x0 : b.z0, hi = alongX ? b.x1 : b.z1;
                    const bool corner = std::min(at - lo, hi - at) < 14.0f;
                    const bool homes = d == PopDistrict::Neighbour || d == PopDistrict::Bungalow || d == PopDistrict::Midrise;
                    s.stoop = homes && !corner && a1 - at > 3.4f && at - a0 > 3.4f;
                    if (corner || s.stoop || all)
                        here.push_back(s);
                }
            }
        }
        if (here.empty())
            return;
        if (all) {
            found.insert(found.end(), here.begin(), here.end());
            return;
        }
        const uint64_t h = hashOf(w.settings().seed, 0xC0B5, legacyBlock(bx), legacyBlock(bz));
        if (h % 100u < 60u)
            found.push_back(here[size_t((h >> 8) % here.size())]);
    }
};

void DiceSystem::findStoops(DiceContext& ctx, const glm::vec3& near)
{
    // Each block's regular spot, measured once its collision is there; stoops stay put and are solid.
    const World& w = ctx.world;
    const int cx = w.blockX(near.x), cz = w.blockZ(near.z);
    for (int dz = -2; dz <= 2; ++dz)
        for (int dx = -2; dx <= 2; ++dx) {
            std::vector<Site> spots;
            SiteFinder::candidates(w, cx + dx, cz + dz, false, spots);
            for (Site& s : spots) {
                if (m_checked.count(s.key) || glm::length(glm::vec2(s.wall.x - near.x, s.wall.z - near.z)) > 140.0f)
                    continue;
                const glm::vec3 p = s.wall + glm::vec3(s.out.x, 0.0f, s.out.y);
                if (!ctx.physics.castRay(p + glm::vec3(0, 2, 0), p - glm::vec3(0, 2, 0)).hit)
                    continue; // not loaded yet
                Site plain = s; // no room for steps: the wall may still do
                plain.stoop = false;
                const uint64_t key = s.key;
                bool good = SiteFinder::measure(ctx.physics, s);
                if (!good && s.stoop) {
                    s = plain;
                    good = SiteFinder::measure(ctx.physics, s);
                }
                if (!good)
                    s.key = 0;
                m_checked[key] = s;
            }
        }
    // Stoops near enough to see: there. Far ones: gone.
    m_stoops.clear();
    for (const auto& [key, s] : m_checked) {
        const bool close = s.key != 0 && s.stoop && glm::length(glm::vec2(s.wall.x - near.x, s.wall.z - near.z)) < 170.0f;
        auto body = m_stoopBodies.find(key);
        if (close) {
            m_stoops.push_back(s);
            if (body == m_stoopBodies.end()) {
                std::vector<JPH::BodyID> ids;
                for (const Pit::Box& b : stoopBoxes()) {
                    JPH::Ref<JPH::Shape> shape = new JPH::BoxShape(redline::physics::toJolt(b.half), 0.02f);
                    ids.push_back(ctx.physics.addStatic(shape.GetPtr(), s.toWorld(b.centre), s.rotation()));
                }
                m_stoopBodies[key] = ids;
            }
        } else if (body != m_stoopBodies.end()) {
            for (const JPH::BodyID& id : body->second)
                ctx.physics.removeAndDestroy(id);
            m_stoopBodies.erase(body);
        }
    }
    std::sort(m_stoops.begin(), m_stoops.end(), [](const Site& a, const Site& b) { return a.key < b.key; });
}

void DiceSystem::spawnGames(const DiceInput& in, DiceContext& ctx)
{
    findStoops(ctx, in.feet);
    if (!ctx.people || in.rain > 0.4f || in.stars > 0)
        return;
    int running = 0;
    for (const auto& g : m_games)
        running += g->phase != Game::Phase::Over;
    if (running >= maxGames)
        return;
    std::vector<const Site*> ready;
    for (const auto& [key, s] : m_checked) {
        if (s.key == 0)
            continue;
        const float d = glm::length(glm::vec2(s.wall.x - in.feet.x, s.wall.z - in.feet.z));
        if (d < 38.0f || d > 105.0f) // not under the player's nose
            continue;
        if (const auto q = m_quietUntil.find(key); q != m_quietUntil.end() && m_time < q->second)
            continue;
        // Whether there's a game on here this quarter of an hour.
        const uint64_t roll = hashOf(key, int(m_time / 900.0f), int(in.hour));
        if (float(roll % 1000u) / 1000.0f > gameChance(s.district, in.hour))
            continue;
        bool crowded = false;
        for (const auto& g : m_games)
            crowded |= glm::length(g->site.wall - s.wall) < 60.0f;
        if (!crowded)
            ready.push_back(&s);
    }
    if (ready.empty())
        return;
    std::sort(ready.begin(), ready.end(), [](const Site* a, const Site* b) { return a->key < b->key; });
    const Site site = *ready[size_t(m_rng.next() % uint32_t(ready.size()))];
    open(ctx, site, hashOf(site.key, int(m_time)), false);
}

uint32_t DiceSystem::startNear(DiceContext& ctx, const glm::vec3& near, float reach, int wantStoop)
{
    const World& w = ctx.world;
    findStoops(ctx, near);
    std::vector<Site> spots;
    const int cx = w.blockX(near.x), cz = w.blockZ(near.z);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            SiteFinder::candidates(w, cx + dx, cz + dz, true, spots);
    for (const Site& s : m_stoops)
        spots.push_back(s);
    auto far = [&](const Site& s) { return glm::length(glm::vec2(s.wall.x - near.x, s.wall.z - near.z)); };
    std::sort(spots.begin(), spots.end(), [&](const Site& a, const Site& b) { return far(a) < far(b); });
    for (Site s : spots) {
        if (far(s) > reach)
            break;
        if (far(s) < 3.5f)
            continue;
        const auto there = std::find_if(m_stoops.begin(), m_stoops.end(), [&](const Site& o) { return o.key == s.key; });
        const bool standing = there != m_stoops.end();
        if (standing)
            s = *there;
        if (wantStoop == 1 && !standing)
            continue;
        if (!standing) { // only the stoops that are really there
            s.stoop = false;
            if (wantStoop != 1 && std::any_of(m_stoops.begin(), m_stoops.end(), [&](const Site& o) { return glm::length(o.wall - s.wall) < 5.0f; }))
                continue;
            if (!SiteFinder::measure(ctx.physics, s))
                continue;
        } else if (wantStoop == 0) {
            continue;
        }
        if (std::any_of(m_games.begin(), m_games.end(), [&](const auto& g) { return glm::length(g->site.wall - s.wall) < 8.0f; }))
            continue;
        return open(ctx, s, hashOf(s.key, int(m_time * 10.0f), m_nextGame), true);
    }
    return 0;
}

} // namespace sandbox::dice
