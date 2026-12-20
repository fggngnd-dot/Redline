#include "infra/RiverTraffic.h"

#include "roads/RoadNetwork.h"

#include "Random.h"
#include "infra/Bridges.h"
#include "water/BoatMeshes.h"
#include "water/Boats.h"

#include <algorithm>
#include <cmath>

namespace sandbox::infra {

namespace {

std::vector<glm::vec2> resample(const std::vector<glm::vec2>& in, float step)
{
    std::vector<glm::vec2> out;
    if (in.empty())
        return out;
    out.push_back(in.front());
    for (size_t i = 1; i < in.size(); ++i) {
        const glm::vec2 a = in[i - 1], b = in[i];
        const int n = std::max(1, int(std::ceil(glm::distance(a, b) / step)));
        for (int k = 1; k <= n; ++k)
            out.push_back(glm::mix(a, b, float(k) / float(n)));
    }
    return out;
}

} // namespace

glm::vec2 RiverRoute::at(float d, glm::vec2* dir) const
{
    d = std::clamp(d, 0.0f, length());
    const auto it = std::upper_bound(s.begin(), s.end(), d);
    const size_t i = std::clamp(size_t(it - s.begin()), size_t(1), points.size() - 1);
    const float seg = std::max(s[i] - s[i - 1], 1e-4f);
    if (dir)
        *dir = glm::normalize(points[i] - points[i - 1]);
    return glm::mix(points[i - 1], points[i], (d - s[i - 1]) / seg);
}

float RiverRoute::project(glm::vec2 p, float near, float window) const
{
    float best = 1e30f, bestS = near;
    for (size_t i = 1; i < points.size(); ++i) {
        if (s[i] < near - window || s[i - 1] > near + window)
            continue;
        const glm::vec2 a = points[i - 1], ab = points[i] - a;
        const float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
        const float d = glm::distance(a + ab * t, p);
        if (d < best) {
            best = d;
            bestS = s[i - 1] + t * (s[i] - s[i - 1]);
        }
    }
    return bestS;
}

// Is p under a deck that doesn't open: a street strip over the water outside
// every opening channel, or an expressway less than ~2.5 m above the water.
static bool underFixedDeck(const World& world, glm::vec2 p)
{
    for (const MovableBridge& b : world.movableBridges()) {
        const glm::vec2 lo = b.axis == 0 ? glm::vec2(b.a0, b.across - b.halfWidth) : glm::vec2(b.across - b.halfWidth, b.a0);
        const glm::vec2 hi = b.axis == 0 ? glm::vec2(b.a1, b.across + b.halfWidth) : glm::vec2(b.across + b.halfWidth, b.a1);
        if (p.x > lo.x - 1.0f && p.x < hi.x + 1.0f && p.y > lo.y - 1.0f && p.y < hi.y + 1.0f)
            return false;
    }
    if (world.roads().inStreetStrip(p))
        return true;
    const roads::RoadNetwork::Edge e = world.roads().nearestEdge(p);
    return e.distance < 0.0f && e.deck < 1.5f;
}

RiverTraffic::RiverTraffic(const World& world, const BridgeSystem& bridges) : m_world(world)
{
    // The walled Kessick in Island order: [0] main stem (lake mouth -> the
    // fork), [1] north branch, [2] south branch (both from the fork). Out of
    // the lake: lake -> north, lake -> south; and north <-> south through the fork.
    const auto& rivers = world.island().rivers();
    if (rivers.size() < 3 || !rivers[0].walled)
        return;
    // Start the lake run a little out in the lake, in front of the mouth.
    std::vector<glm::vec2> stem = rivers[0].points;
    if (stem.size() >= 2) {
        const glm::vec2 out = glm::normalize(stem[0] - stem[1]);
        stem.insert(stem.begin(), stem[0] + out * 220.0f);
    }
    auto join = [](std::vector<glm::vec2> a, const std::vector<glm::vec2>& b) {
        a.insert(a.end(), b.begin() + 1, b.end());
        return a;
    };
    std::vector<glm::vec2> north = rivers[1].points, south = rivers[2].points;
    std::vector<glm::vec2> northBack(north.rbegin(), north.rend());
    const std::vector<std::vector<glm::vec2>> lines = {join(stem, north), join(stem, south), join(northBack, south)};
    for (const auto& l : lines) {
        RiverRoute r;
        r.points = resample(l, 8.0f);
        // Run only as far as the river is open: stop short of the first fixed
        // low deck (a street over the water that doesn't open, or a low
        // expressway), where a boat would hit its head.
        for (size_t k = 0; k < r.points.size(); ++k) {
            if (underFixedDeck(world, r.points[k])) {
                r.points.resize(k > 12 ? k - 10 : 0);
                break;
            }
        }
        if (r.points.size() < 60) // under ~500 m of open water: no run here (yet)
            continue;
        r.s.resize(r.points.size(), 0.0f);
        for (size_t i = 1; i < r.points.size(); ++i)
            r.s[i] = r.s[i - 1] + glm::distance(r.points[i - 1], r.points[i]);
        // The bridges it passes under, in order.
        for (int b = 0; b < bridges.count(); ++b) {
            const glm::vec2 c = bridges.spec(b).centre();
            const float along = r.project(c, r.length() * 0.5f, 1e9f);
            if (glm::distance(r.at(along), c) < 40.0f)
                r.bridges.push_back({along, b});
        }
        std::sort(r.bridges.begin(), r.bridges.end());
        m_routes.push_back(std::move(r));
    }
}

void RiverTraffic::clear(water::BoatSystem& boats)
{
    for (RiverBoat& r : m_boats)
        boats.remove(r.boat);
    m_boats.clear();
}

water::Boat* RiverTraffic::launch(water::BoatSystem& boats, int route, float along, bool forward, int model)
{
    if (route < 0 || route >= int(m_routes.size()))
        return nullptr;
    const RiverRoute& r = m_routes[size_t(route)];
    glm::vec2 dir;
    const glm::vec2 p = r.at(along, &dir);
    if (!forward)
        dir = -dir;
    const float draft = water::boatRestWaterline(model);
    water::Boat* b = boats.spawn(model, {p.x, kWaterLevel - draft, p.y}, std::atan2(dir.x, dir.y));
    if (!b)
        return nullptr;
    b->driven = true;
    RiverBoat rb;
    rb.boat = b;
    rb.route = route;
    rb.forward = forward;
    rb.along = along;
    m_boats.push_back(rb);
    return b;
}

void RiverTraffic::step(float dt, water::BoatSystem& boats, BridgeSystem& bridges, glm::vec3 focus, bool enabled,
                        const water::Boat* playerBoat)
{
    const glm::vec2 here(focus.x, focus.z);
    // Gone far off, run to the end, taken by the player or stuck: away.
    for (size_t i = 0; i < m_boats.size();) {
        RiverBoat& r = m_boats[i];
        const glm::vec2 at(r.boat->current.position.x, r.boat->current.position.z);
        const RiverRoute& route = m_routes[size_t(r.route)];
        const bool done = r.forward ? r.along > route.length() - 30.0f : r.along < 30.0f;
        if (r.boat == playerBoat) {
            m_boats[i] = m_boats.back();
            m_boats.pop_back();
            continue;
        }
        if (!enabled || glm::length(at - here) > 1400.0f || done || r.stuck > 60.0f || r.boat->sunk) {
            boats.remove(r.boat);
            m_boats[i] = m_boats.back();
            m_boats.pop_back();
            continue;
        }
        ++i;
    }
    if (!enabled || m_routes.empty())
        return;

    // Now and then a new one, out of sight on the river round the player.
    m_timer -= dt;
    if (m_timer <= 0.0f && int(m_boats.size()) < maxBoats) {
        m_timer = 25.0f;
        Random rng(hashOf(m_seed++, 0x12F));
        const int route = int(rng.next() % uint64_t(m_routes.size()));
        const RiverRoute& r = m_routes[size_t(route)];
        // Somewhere 350..900 m away along the route.
        for (int tries = 0; tries < 16; ++tries) {
            const float along = rng.range(40.0f, r.length() - 40.0f);
            const float d = glm::length(r.at(along) - here);
            if (d < 350.0f || d > 900.0f)
                continue;
            bool roomy = true;
            for (const auto& b : boats.boats())
                roomy = roomy && glm::length(glm::vec2(b->current.position.x, b->current.position.z) - r.at(along)) > 80.0f;
            if (!roomy)
                break;
            // Mostly tour boats and water taxis; tugs, cruisers and the odd centre console.
            using M = water::BoatModel;
            static const std::pair<M, float> picks[] = {{M::WaterTaxi, 3.0f}, {M::OreDog, 2.0f}, {M::GoldCoast42, 1.5f},
                                                        {M::BigShoulders25, 1.0f}, {M::LazySusan22, 0.8f}, {M::Brannigan, 0.2f}};
            float total = 0.0f;
            for (const auto& p : picks)
                total += p.second;
            float roll = rng.range(0.0f, total);
            M model = M::WaterTaxi;
            for (const auto& p : picks) {
                if (roll < p.second) {
                    model = p.first;
                    break;
                }
                roll -= p.second;
            }
            launch(boats, route, along, rng.range(0.0f, 1.0f) < 0.5f, int(model));
            break;
        }
    }
    for (RiverBoat& r : m_boats)
        steer(r, boats, bridges, dt);
}

void RiverTraffic::steer(RiverBoat& r, water::BoatSystem& boats, BridgeSystem& bridges, float dt)
{
    water::Boat& b = *r.boat;
    const RiverRoute& route = m_routes[size_t(r.route)];
    const glm::vec2 at(b.current.position.x, b.current.position.z);
    r.along = route.project(at, r.along, 60.0f);
    const float sign = r.forward ? 1.0f : -1.0f;
    const float v = boats.speed(b);

    // Steer for a point a few lengths ahead on the river's middle (to the right of it: keep right).
    const float lead = 30.0f + 3.0f * std::abs(v);
    glm::vec2 dir;
    glm::vec2 target = route.at(r.along + sign * lead, &dir);
    dir *= sign;
    target += glm::vec2(-dir.y, dir.x) * 7.0f; // right of the middle (rightOf)

    float want = speed;
    // The next bridge: ask, then wait short of it until it's fully up; keep it up going through.
    r.askAgain = std::max(0.0f, r.askAgain - dt);
    r.waiting = false;
    for (const auto& [s, bi] : route.bridges) {
        const float ahead = (s - r.along) * sign;
        if (ahead < -25.0f)
            continue; // behind us
        if (ahead > 260.0f)
            break; // too far yet
        if (ahead < 220.0f && (r.askedFor != bi || (r.askAgain <= 0.0f && !bridges.closedToTraffic(bi)))) {
            const bool accepted = bridges.request(bi, b.current.position);
            r.askedFor = bi;
            r.askAgain = accepted ? 1e9f : 25.0f;
        }
        bridges.hold(bi);
        if (!bridges.openForBoats(bi) && ahead > 0.0f) {
            // Hold station 60 m short: come down to a stop by then.
            const float room = std::max(ahead - 60.0f, 0.0f);
            want = std::min(want, std::sqrt(2.0f * 0.15f * room));
            r.waiting = true;
        }
        break; // only the next one matters
    }
    // Someone ahead on the river: ease off.
    const glm::vec3 fwd3 = b.current.rotation * glm::vec3(0, 0, 1);
    const glm::vec2 fwd = glm::normalize(glm::vec2(fwd3.x, fwd3.z) + glm::vec2(1e-6f, 0.0f));
    for (const auto& o : boats.boats()) {
        if (o.get() == &b)
            continue;
        const glm::vec2 rel(o->current.position.x - at.x, o->current.position.z - at.y);
        const float ahead = glm::dot(rel, fwd), side = std::abs(fwd.x * rel.y - fwd.y * rel.x);
        if (ahead > 0.0f && ahead < 70.0f && side < 14.0f)
            want = std::min(want, std::max(0.0f, (ahead - 30.0f) * 0.06f));
    }

    // Wheel: toward the target. Throttle: hold the speed we want (astern to stop).
    const glm::vec2 to = glm::normalize(target - at + glm::vec2(1e-4f, 0.0f));
    const float cross = fwd.x * to.y - fwd.y * to.x;
    const float dot = glm::dot(fwd, to);
    b.controls.steer = std::clamp(2.0f * std::atan2(cross, dot), -1.0f, 1.0f);
    const float forwardSpeed = glm::dot(glm::vec2(b.velocity.x, b.velocity.z), fwd);
    b.controls.throttle = std::clamp(0.25f + 0.35f * (want - forwardSpeed), -0.6f, 0.75f) * (want <= 0.05f ? 1.0f : 1.0f);
    if (want <= 0.05f)
        b.controls.throttle = std::clamp(-0.5f * forwardSpeed, -0.5f, 0.1f);
    const bool trying = want > 0.5f && !r.waiting;
    r.stuck = (trying && std::abs(forwardSpeed) < 0.3f) ? r.stuck + dt : 0.0f;
}

} // namespace sandbox::infra
