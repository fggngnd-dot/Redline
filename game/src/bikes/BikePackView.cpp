#include "bikes/BikePackView.h"

#include "bikes/BikePacks.h"
#include "bikes/Bikes.h"

#include <redline/Log.h>
#include <redline/Mesh.h>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace sandbox::bikes {

namespace {

constexpr float kNear = 9.0f;     // the full model inside this
constexpr float kLod1 = 40.0f;    // LOD1 (~145,000 triangles) inside this, LOD2 (~40,000) to kLod2, then LOD3
constexpr float kLod2 = 110.0f;
constexpr double kForget = 60.0;  // s a model stays in memory after it was last drawn
constexpr float kDeg = 3.14159265f / 180.0f;

using Pack = std::vector<std::pair<std::string, redline::MeshData>>;

// A rigid move x -> q x + t.
struct Xf {
    glm::quat q{1, 0, 0, 0};
    glm::vec3 t{0.0f};
    Xf operator*(const Xf& b) const { return {q * b.q, q * b.t + t}; }
};
Xf about(const glm::vec3& pivot, const glm::vec3& axis, float radians)
{
    const glm::quat q = glm::angleAxis(radians, glm::normalize(axis));
    return {q, pivot - q * pivot};
}

const char* const kGroups[] = {"body", "steer", "fork", "wheel_front", "wheel_rear", "swingarm", "stand",
                               "brake_lever", "clutch_lever", "throttle", "brake_pedal", "gear_lever"};

} // namespace

struct BikePackView::Slot {
    const BikePackInfo* info = nullptr;
    std::future<Pack> light, near;
    bool lightReady = false, nearReady = false;
    std::map<std::string, std::unique_ptr<redline::Mesh>> meshes;
    double lastUsed = 0.0, nearUsed = 0.0;
    // Worked out from the pack once it's in.
    float standUp = 0.0f, standDown = 0.0f; // the stand's angle about its axis riding and parked (radians)
    float lean = 0.0f;                      // parked on the stand: the frame's lean toward the stand's side (radians)

    const redline::Mesh* mesh(const std::string& group, int lod) const
    {
        auto it = meshes.find(group + "@" + std::to_string(lod));
        return it == meshes.end() ? nullptr : it->second.get();
    }
    void take(Pack&& p)
    {
        redline::MeshKind kind("motorcycles");
        for (auto& e : p)
            if (!e.second.indices.empty())
                meshes[e.first] = std::make_unique<redline::Mesh>(e.second);
    }
    void settle(const Pack& p)
    {
        // The stand: which end of its swing is down (its foot lowest), and how far the bike leans onto it.
        const BikePackPiece* s = info->piece("side_stand");
        const redline::MeshData* stand = nullptr;
        for (const auto& e : p)
            if (e.first == "stand@1")
                stand = &e.second;
        if (!s || !stand || stand->vertices.empty())
            return;
        auto foot = [&](float a, glm::vec3* at) {
            const Xf x = about(s->pivot, s->axis, a);
            float lo = 1e9f;
            for (const redline::Vertex& v : stand->vertices) {
                const glm::vec3 w = x.q * v.position + x.t;
                if (w.y < lo) {
                    lo = w.y;
                    if (at)
                        *at = w;
                }
            }
            return lo;
        };
        const float a = s->hi * kDeg, b = s->lo * kDeg, rest = 0.0f;
        const float far = std::abs(a) > std::abs(b) ? a : b; // the other end of its swing from the file's pose
        if (foot(rest, nullptr) < foot(far, nullptr)) {
            standDown = rest;
            standUp = far;
        } else {
            standDown = far;
            standUp = rest;
        }
        glm::vec3 f{0.0f};
        foot(standDown, &f);
        // Upright the foot is f.y off the ground at f.x to the side: leaning the top toward it by t brings it
        // down to the road when tan t = y / |x|.
        if (std::abs(f.x) > 0.05f)
            lean = std::clamp(std::atan2(std::max(f.y, 0.0f), std::abs(f.x)), 2.0f * kDeg, 12.0f * kDeg) * (f.x > 0.0f ? 1.0f : -1.0f);
    }
};

BikePackView::BikePackView() = default;
BikePackView::~BikePackView() { finishLoads(); }

BikePackView::Slot* BikePackView::slot(int model, bool wantNear)
{
    const auto& cat = bikeCatalogue();
    if (model < 0 || size_t(model) >= cat.size())
        return nullptr;
    const BikeDesign& d = cat[size_t(model)];
    const BikePackInfo* info = bikePackInfo(d);
    if (!info)
        return nullptr;
    std::unique_ptr<Slot>& s = m_slots[model];
    if (!s) {
        s = std::make_unique<Slot>();
        s->info = info;
    }
    s->lastUsed = m_clock;
    if (!s->lightReady && !s->light.valid())
        s->light = std::async(std::launch::async, [slug = info->slug] { return readBikePack(slug, false); });
    if (wantNear) {
        s->nearUsed = m_clock;
        if (!s->nearReady && !s->near.valid())
            s->near = std::async(std::launch::async, [slug = info->slug] { return readBikePack(slug, true); });
    }
    return s.get();
}

void BikePackView::update(float seconds)
{
    m_clock += double(seconds);
    for (auto it = m_slots.begin(); it != m_slots.end();) {
        Slot& s = *it->second;
        using namespace std::chrono_literals;
        if (s.light.valid() && s.light.wait_for(0s) == std::future_status::ready) {
            Pack p = s.light.get();
            s.settle(p);
            s.take(std::move(p));
            s.lightReady = true;
        }
        if (s.near.valid() && s.near.wait_for(0s) == std::future_status::ready) {
            s.take(s.near.get());
            s.nearReady = true;
        }
        if (s.nearReady && m_clock - s.nearUsed > kForget) {
            for (auto m = s.meshes.begin(); m != s.meshes.end();)
                m = m->first.size() > 2 && m->first.compare(m->first.size() - 2, 2, "@0") == 0 ? s.meshes.erase(m) : std::next(m);
            s.nearReady = false;
        }
        if (m_clock - s.lastUsed > kForget && !s.light.valid() && !s.near.valid())
            it = m_slots.erase(it);
        else
            ++it;
    }
}

void BikePackView::finishLoads()
{
    for (auto& e : m_slots) {
        if (e.second->light.valid())
            e.second->light.wait();
        if (e.second->near.valid())
            e.second->near.wait();
    }
    update(0.0f);
}

int BikePackView::resident() const
{
    int n = 0;
    for (const auto& e : m_slots)
        n += e.second->lightReady ? 1 : 0;
    return n;
}

bool BikePackView::draw(std::vector<redline::MeshInstance>& out, int model, const glm::vec3& pos, const glm::quat& rot,
                        const BikePackPose& pose, const glm::vec4& params, float dist)
{
    Slot* s = slot(model, dist < kNear * 1.3f);
    if (!s)
        return false;
    if (!s->lightReady)
        return false;
    const BikePackInfo& in = *s->info;
    const int lod = dist < kNear && s->nearReady ? 0 : dist < kLod1 ? 1 : dist < kLod2 ? 2 : 3;
    // The frame: leaning over onto its stand when parked on it.
    Xf frame;
    if (pose.standDown && s->lean != 0.0f)
        frame.q = glm::angleAxis(-s->lean, glm::vec3(0, 0, 1)); // (a turn about +Z by -t takes the top toward +X)
    // The steering, and the fork's lower legs sliding up its axis.
    const BikePackPiece* st = in.piece("steering");
    const Xf steer = about(st->pivot, st->axis, pose.steer);
    glm::vec3 axle[2] = {in.wheelCentre[0], in.wheelCentre[1]};
    if (pose.wheelsKnown) {
        axle[0] = pose.axle[0];
        axle[1] = pose.axle[1];
    }
    Xf fork = steer;
    if (const BikePackPiece* fs = in.piece("fork_slider")) {
        const glm::vec3 a = glm::normalize(fs->axis);
        const glm::vec3 unsteered = glm::inverse(steer.q) * (axle[0] - steer.t);
        const float slide = std::clamp(glm::dot(unsteered - in.wheelCentre[0], a), -0.04f, std::max(fs->hi, 0.02f));
        fork = steer * Xf{{1, 0, 0, 0}, a * slide};
    }
    // The swingarm follows the rear axle about its pivot.
    Xf swing;
    if (const BikePackPiece* sw = in.piece("swingarm")) {
        const glm::vec2 rest(in.wheelCentre[1].y - sw->pivot.y, in.wheelCentre[1].z - sw->pivot.z);
        const glm::vec2 now(axle[1].y - sw->pivot.y, axle[1].z - sw->pivot.z);
        const float a = std::atan2(now.y, now.x) - std::atan2(rest.y, rest.x);
        swing = about(sw->pivot, glm::vec3(1, 0, 0), std::isfinite(a) ? a : 0.0f);
    }
    auto piece = [&](const char* name, float amount) {
        const BikePackPiece* p = in.piece(name);
        if (!p)
            return Xf{};
        const float end = std::abs(p->hi) >= std::abs(p->lo) ? p->hi : p->lo;
        return about(p->pivot, p->axis, std::clamp(amount, -1.0f, 1.0f) * end * kDeg);
    };
    const BikePackPiece* standPiece = in.piece("side_stand");
    const Xf stand = standPiece ? about(standPiece->pivot, standPiece->axis, pose.standDown ? s->standDown : s->standUp) : Xf{};
    const Xf wheelF{pose.wheel[0], axle[0]}, wheelR{pose.wheel[1], axle[1]};

    auto put = [&](const char* group, const Xf& local) {
        for (int glass = 0; glass < 2; ++glass) {
            const std::string g = glass ? std::string(group) + "_glass" : std::string(group);
            const redline::Mesh* m = s->mesh(g, lod);
            if (!m)
                continue;
            const Xf x = frame * local;
            redline::MeshInstance inst;
            inst.mesh = m;
            inst.rotation = glm::mat3_cast(rot * x.q);
            inst.position = pos + rot * x.t;
            inst.params = glass ? glm::vec4(0.0f, 0.0f, 0.0f, 32.0f) : params;
            if (lod <= 1 && !glass) {
                // The close-up model casts the same shadow as the mid one.
                inst.shadowMesh = s->mesh(g, 2);
                inst.shadowMeshEverywhere = inst.shadowMesh != nullptr;
            }
            out.push_back(inst);
        }
    };
    put("body", {});
    put("steer", steer);
    put("fork", fork);
    put("brake_lever", steer * piece("brake_lever", pose.frontBrake));
    put("clutch_lever", steer * piece("clutch_lever", pose.clutch));
    put("throttle", steer * piece("throttle", pose.throttle));
    put("wheel_front", wheelF);
    put("swingarm", swing);
    put("wheel_rear", wheelR);
    put("stand", stand);
    put("brake_pedal", piece("brake_pedal", pose.rearBrake));
    put("gear_lever", piece("gear_lever", pose.gearLever));
    return true;
}

} // namespace sandbox::bikes
