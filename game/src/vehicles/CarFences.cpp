#include "vehicles/CarFences.h"

#include "CarModels.h"
#include "Cars.h"

#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <unordered_set>

namespace sandbox {

namespace {

float cross(const glm::vec2& o, const glm::vec2& a, const glm::vec2& b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); }

// The 2D convex hull (Andrew's monotone chain), counter-clockwise.
std::vector<glm::vec2> hull2d(std::vector<glm::vec2> p)
{
    std::sort(p.begin(), p.end(), [](const glm::vec2& a, const glm::vec2& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    p.erase(std::unique(p.begin(), p.end()), p.end());
    if (p.size() < 3)
        return p;
    std::vector<glm::vec2> h(p.size() * 2);
    size_t k = 0;
    for (size_t i = 0; i < p.size(); ++i) {
        while (k >= 2 && cross(h[k - 2], h[k - 1], p[i]) <= 0.0f)
            --k;
        h[k++] = p[i];
    }
    for (size_t i = p.size() - 1, t = k + 1; i-- > 0;) {
        while (k >= t && cross(h[k - 2], h[k - 1], p[i]) <= 0.0f)
            --k;
        h[k++] = p[i];
    }
    h.resize(k - 1);
    return h;
}

// How far `p` is outside the convex outline (negative inside).
float outside(const std::vector<glm::vec2>& poly, const glm::vec2& p)
{
    float worst = -1e9f;
    for (size_t i = 0; i < poly.size(); ++i) {
        const glm::vec2 a = poly[i], b = poly[(i + 1) % poly.size()];
        const glm::vec2 e = b - a;
        const float len = glm::length(e);
        if (len < 1e-6f)
            continue;
        const glm::vec2 n(e.y / len, -e.x / len); // outward for a counter-clockwise outline
        worst = std::max(worst, glm::dot(p - a, n));
    }
    return worst;
}

} // namespace

CarFences::CarFences(redline::physics::PhysicsWorld& physics) : m_physics(physics) {}

CarFences::~CarFences() { clear(); }

void CarFences::clear()
{
    for (auto& [id, body] : m_fences)
        m_physics.removeAndDestroy(body);
    m_fences.clear();
}

const CarFences::Outline& CarFences::outline(int model, const CarModelData& md)
{
    Outline& o = m_outlines[model];
    if (o.packVersion == md.packVersion && (!o.points.empty() || o.packVersion >= 0))
        return o;
    o = Outline{};
    const redline::MeshData& body = !md.body.vertices.empty() ? md.body : md.bodyFar;
    if (body.vertices.empty())
        return o; // (not in memory yet: asked again next step)
    o.packVersion = md.packVersion;
    float lowest = 1e9f;
    for (const redline::Vertex& v : body.vertices)
        lowest = std::min(lowest, v.position.y + body.origin.y);
    const float top = lowest + kHeight;
    // Every point of the body below the fence's top, seen from above, and the tyres' outer faces at each axle.
    std::vector<glm::vec2> pts;
    pts.reserve(body.vertices.size() / 4 + 16);
    for (const redline::Vertex& v : body.vertices) {
        const glm::vec3 p = v.position + body.origin;
        if (p.y <= top)
            pts.push_back({std::round(p.x * 50.0f) / 50.0f, std::round(p.z * 50.0f) / 50.0f}); // 2 cm grid: fewer to sort
    }
    const redline::physics::VehicleSettings& s = md.physics;
    const float frontZ = s.axleCenter + s.wheelbase * 0.5f, rearZ = s.axleCenter - s.wheelbase * 0.5f;
    const float rearRadius = s.rearWheelRadius > 0.0f ? s.rearWheelRadius : s.wheelRadius;
    const float rearWidth = s.rearWheelWidth > 0.0f ? s.rearWheelWidth : s.wheelWidth;
    for (float side : {-1.0f, 1.0f}) {
        const float fx = side * (s.frontTrack * 0.5f + s.wheelWidth * 0.5f), rx = side * (s.rearTrack * 0.5f + rearWidth * 0.5f);
        pts.push_back({fx, frontZ + s.wheelRadius * 0.8f});
        pts.push_back({fx, frontZ - s.wheelRadius * 0.8f});
        pts.push_back({rx, rearZ + rearRadius * 0.8f});
        pts.push_back({rx, rearZ - rearRadius * 0.8f});
    }
    // And the crash shape itself, 3 cm proud: where it reaches past the paint (a quad's racks, a bumper's corner),
    // a walker leaning on the fence must not touch it, or every bob of the springs reads as the car coming at them.
    for (const glm::vec3& q : s.hullPoints)
        pts.push_back({q.x + std::copysign(0.03f, q.x), q.z + std::copysign(0.03f, q.z)});
    o.points = hull2d(std::move(pts));
    if (o.points.size() < 3) {
        o.points.clear();
        return o;
    }
    o.bottom = lowest - 0.35f; // down past the sills, toward the ground (shins)
    o.top = top;
    JPH::Array<JPH::Vec3> prism;
    for (const glm::vec2& p : o.points) {
        prism.push_back(JPH::Vec3(p.x, o.bottom, p.y));
        prism.push_back(JPH::Vec3(p.x, o.top, p.y));
    }
    JPH::ConvexHullShapeSettings settings(prism, 0.02f);
    const JPH::ShapeSettings::ShapeResult r = settings.Create();
    if (r.IsValid())
        o.shape = r.Get();
    else
        o.points.clear();
    return o;
}

void CarFences::step(const std::vector<std::unique_ptr<Car>>& cars, const std::vector<CarModelData>& models, const glm::vec3& walker,
                     const Car* skip, float dt)
{
    std::unordered_set<uint32_t> wanted;
    // A model's first outline reads every vertex of its body (tens of thousands for a pack's near body): a room of
    // cars all new at once (the first frame, the showroom) would build them all in one step. One new outline a
    // step after the first 2 ms; the others wait a step or two behind their own crash shapes, which still stop
    // a walker.
    const auto start = std::chrono::steady_clock::now();
    bool built = false;
    for (const auto& cp : cars) {
        const Car& c = *cp;
        if (&c == skip || size_t(c.model) >= models.size())
            continue;
        // (A car that has one keeps it a little further and a little faster: one that came and went with every
        // wobble of its springs would be let go just as someone leaned on it, and not come back while they stood
        // there.)
        const bool had = m_fences.count(c.id) != 0;
        const float range = had ? kRange + 3.0f : kRange, fastest = had ? kMaxSpeed * 2.5f : kMaxSpeed;
        const glm::vec3 d = c.current.position - walker;
        if (d.x * d.x + d.z * d.z > range * range || std::abs(d.y) > 6.0f)
            continue;
        const float speed = dt > 0.0f ? glm::length(c.current.position - c.previous.position) / dt : 0.0f;
        if (speed > fastest)
            continue;
        const auto known = m_outlines.find(c.model);
        const bool ready = known != m_outlines.end() && known->second.packVersion == models[size_t(c.model)].packVersion &&
                           (!known->second.points.empty() || known->second.packVersion >= 0);
        if (!ready) {
            if (built && std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count() > 2.0f)
                continue;
            built = true;
        }
        const Outline& o = outline(c.model, models[size_t(c.model)]);
        if (o.shape == nullptr)
            continue;
        if (!had) {
            // Not round someone standing in it (just out of the door, or put there): wait until they're clear.
            const glm::vec3 local = glm::inverse(c.current.rotation) * (walker - c.current.position);
            if (outside(o.points, {local.x, local.z}) < 0.32f && local.y > o.bottom - 1.0f && local.y < o.top + 1.0f)
                continue;
            m_fences[c.id] = m_physics.addKinematic(o.shape.GetPtr(), c.current.position, c.current.rotation,
                                                    redline::physics::Layers::PeopleOnly);
        } else
            m_physics.moveKinematic(m_fences[c.id], c.current.position, c.current.rotation, 0.0f);
        wanted.insert(c.id);
    }
    for (auto it = m_fences.begin(); it != m_fences.end();) {
        if (!wanted.count(it->first)) {
            m_physics.removeAndDestroy(it->second);
            it = m_fences.erase(it);
        } else
            ++it;
    }
}

} // namespace sandbox
