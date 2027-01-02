#include "water/BoatPackView.h"

#include "VehicleMemory.h"

#include "water/Boats.h"

#include <redline/Mesh.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>

namespace sandbox::water {

namespace {

using Pack = std::vector<std::pair<std::string, redline::MeshData>>;

constexpr double kForget = 60.0;        // s a model stays in memory after it was last drawn
constexpr double kForgetNear = 20.0;    // s its full model stays after it was last wanted
constexpr double kUploadBudget = 0.003; // s of mesh uploads a frame
constexpr float kDeg = 3.14159265f / 180.0f;
constexpr float kTwoPi = 6.2831853f;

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

bool startsWith(const std::string& n, const char* w) { return n.rfind(w, 0) == 0; }

// What the pieces show for one boat (or none: at rest).
struct PoseState {
    float steer = 0.0f;    // the drive's angle (rad, + = turning right)
    float maxSteer = 0.5f; // its full lock
    float throttle = 0.0f; // -1..1
    float speed = 0.0f;    // m/s over the water
    float topSpeed = 20.0f;
    float revs = 0.0f;     // 0..1 of the engine's top
    float prop = 0.0f;     // the propellers' angle (rad)
    bool tilted = false;   // outboard up out of the water (beached, or tied up with nobody at the helm)
};

// How far each piece is turned (radians) or slid (0..1 of its travel).
float pieceValue(const BoatPiece& p, const PoseState& s)
{
    const std::string& n = p.name;
    auto clampDeg = [&](float deg) { return std::clamp(deg, std::min(p.lo, p.hi), std::max(p.lo, p.hi)) * kDeg; };
    if (p.kind == BoatPiece::Kind::Spin)
        return startsWith(n, "propeller") ? s.prop : 0.0f;
    if (p.kind != BoatPiece::Kind::Turn)
        return 0.0f;
    if (n == "outboard_C" || startsWith(n, "drive_steer_"))
        return clampDeg(s.steer / kDeg);
    if (n == "outboard_tilt_C")
        return s.tilted ? clampDeg(p.hi) : 0.0f;
    if (n == "steering_wheel") // a turn and a half each way, lock to lock
        return clampDeg(-s.steer / std::max(s.maxSteer, 0.05f) * 360.0f);
    if (n == "throttle" || startsWith(n, "throttle_L") || startsWith(n, "throttle_R"))
        return clampDeg(s.throttle >= 0.0f ? s.throttle * p.hi : -s.throttle * p.lo);
    if (n == "throttle_grip")
        return clampDeg(std::abs(s.throttle) * p.hi);
    if (n == "gear_lever" || startsWith(n, "gear_L") || startsWith(n, "gear_R"))
        return s.throttle > 0.02f ? clampDeg(p.hi) : s.throttle < -0.02f ? clampDeg(p.lo) : 0.0f;
    if (n == "speed_needle")
        return clampDeg(p.lo + (p.hi - p.lo) * std::clamp(s.speed / std::max(s.topSpeed * 1.25f, 1.0f), 0.0f, 1.0f));
    if (n == "rev_needle" || n == "boost_needle" || n == "air_needle")
        return clampDeg(p.lo + (p.hi - p.lo) * std::clamp(s.revs, 0.0f, 1.0f));
    return 0.0f; // lids, hatches, doors, seats, tabs: shut and at rest
}

} // namespace

struct BoatPackView::Slot {
    std::string slug;
    std::future<Pack> light, near;
    bool lightReady = false, nearReady = false;
    // Its light or full pack read and waiting to go onto the card, a few meshes a frame. It isn't asked for again
    // meanwhile: a second read landing after the first upload put every mesh up again over the ones drawn that
    // frame and freed them (the showroom crash on vvslov's PC, 12-26: "a mesh was drawn after it had been destroyed",
    // then the Direct3D 12 renderer read the freed mesh).
    bool uploading(bool forNear) const { return (!pending.empty() || pendingAt > 0) && pendingNear == forNear; }
    Pack pending;
    size_t pendingAt = 0;
    bool pendingNear = false;
    std::map<std::string, std::unique_ptr<redline::Mesh>> meshes;
    // Per piece (BoatPackInfo::pieces order), its meshes by level: [piece][lod][glass]; and the body's.
    std::vector<std::array<std::array<const redline::Mesh*, 2>, 4>> byPiece;
    const redline::Mesh* body[4][2]{};
    double lastUsed = 0.0, nearUsed = 0.0;

    const redline::Mesh* mesh(const std::string& name) const
    {
        auto it = meshes.find(name);
        return it == meshes.end() ? nullptr : it->second.get();
    }
    bool upload(double budget)
    {
        const auto start = std::chrono::steady_clock::now();
        redline::MeshKind kind("boats");
        while (pendingAt < pending.size()) {
            auto& e = pending[pendingAt++];
            if (!e.second.indices.empty())
                if (!meshes.count(e.first)) // one already up stays: it may be in this frame's draw list
                    meshes[e.first] = std::make_unique<redline::Mesh>(e.second);
            e.second = {};
            if (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() > budget)
                break;
        }
        if (pendingAt < pending.size())
            return false;
        pending.clear();
        pendingAt = 0;
        return true;
    }
    void index(const BoatPackInfo& info)
    {
        byPiece.assign(info.pieces.size(), {});
        for (size_t i = 0; i < info.pieces.size(); ++i)
            for (int lod = 0; lod < 4; ++lod)
                for (int g = 0; g < 2; ++g)
                    byPiece[i][size_t(lod)][size_t(g)] = mesh(info.pieces[i].name + (g ? "_glass@" : "@") + std::to_string(lod));
        for (int lod = 0; lod < 4; ++lod)
            for (int g = 0; g < 2; ++g)
                body[lod][g] = mesh(std::string(g ? "body_glass@" : "body@") + std::to_string(lod));
    }
};

BoatPackView::BoatPackView() = default;
BoatPackView::~BoatPackView() { finishLoads(); }

BoatPackView::Slot* BoatPackView::slot(const std::string& slug, bool wantNear)
{
    if (!boatPackInfo(slug))
        return nullptr;
    std::unique_ptr<Slot>& s = m_slots[slug];
    if (!s) {
        s = std::make_unique<Slot>();
        s->slug = slug;
    }
    s->lastUsed = m_clock;
    if (m_memory)
        m_memory->use(m_memoryGroup, std::hash<std::string>{}(slug));
    if (!s->lightReady && !s->light.valid() && !s->uploading(false))
        s->light = std::async(std::launch::async, [slug] { return readBoatPack(slug, false); });
    if (wantNear) {
        s->nearUsed = m_clock;
        if (!s->nearReady && !s->near.valid() && !s->uploading(true))
            s->near = std::async(std::launch::async, [slug] { return readBoatPack(slug, true); });
    }
    return s.get();
}

void BoatPackView::update(float seconds) { update(seconds, kUploadBudget); }

bool BoatPackView::fullWanted(const std::string& slug, float dist, bool aboard)
{
    if (!aboard && dist >= kPreload)
        return false;
    const float d = aboard ? -1.0f : dist;
    auto [it, fresh] = m_wantFull.emplace(slug, d);
    if (!fresh)
        it->second = std::min(it->second, d);
    return aboard || m_allowFull.count(slug) > 0;
}

void BoatPackView::update(float seconds, double budget)
{
    // What the last update let go of: the frame since has been drawn without it, so it can go now. Never freed in
    // the update that lets it go, which runs after the boats were put in this frame's draw list (a mesh freed there
    // is read by the renderer later in the frame: the 12-26 showroom crash).
    m_retired.clear();
    m_clock += double(seconds);
    if (seconds > 0.0f) {
        // Which full models may be in for the next frame: the nearest kMaxFull of those wanted this one.
        std::vector<std::pair<float, std::string>> byDist;
        for (const auto& [slug, d] : m_wantFull)
            byDist.emplace_back(d, slug);
        std::sort(byDist.begin(), byDist.end());
        m_allowFull.clear();
        for (size_t i = 0; i < byDist.size() && (int(i) < kMaxFull || byDist[i].first < 0.0f); ++i)
            m_allowFull.insert(byDist[i].second);
        m_wantFull.clear();
    }
    for (auto it = m_slots.begin(); it != m_slots.end();) {
        Slot& s = *it->second;
        using namespace std::chrono_literals;
        bool changed = false;
        if (s.pending.empty()) {
            if (s.light.valid() && s.light.wait_for(0s) == std::future_status::ready) {
                s.pending = s.light.get();
                s.pendingNear = false;
            } else if (s.lightReady && s.near.valid() && s.near.wait_for(0s) == std::future_status::ready) {
                s.pending = s.near.get();
                s.pendingNear = true;
            }
        }
        if (!s.pending.empty() || s.pendingAt > 0) {
            const bool near = s.pendingNear;
            if (s.upload(budget)) {
                (near ? s.nearReady : s.lightReady) = true;
                changed = true;
            }
        }
        // Out of the nearest kMaxFull for 2 s, or not looked at for kForgetNear: the full model goes (through
        // m_retired, as it may have been drawn this frame).
        if (s.nearReady && (m_clock - s.nearUsed > kForgetNear || (seconds > 0.0f && !m_allowFull.count(s.slug) && m_clock - s.nearUsed > 2.0))) {
            for (auto m = s.meshes.begin(); m != s.meshes.end();) {
                if (m->first.size() > 2 && m->first.compare(m->first.size() - 2, 2, "@0") == 0) {
                    m_retired.push_back(std::move(m->second)); // (drawn this frame, maybe: freed at the next update)
                    m = s.meshes.erase(m);
                } else {
                    ++m;
                }
            }
            s.nearReady = false;
            changed = true;
        }
        if (changed) {
            if (const BoatPackInfo* info = boatPackInfo(s.slug))
                s.index(*info);
            if (m_memory) {
                size_t bytes = 0;
                for (const auto& [name, mesh] : s.meshes)
                    bytes += mesh ? mesh->gpuBytes() : 0;
                m_memory->hold(m_memoryGroup, std::hash<std::string>{}(s.slug), bytes);
            }
        }
        if (m_clock - s.lastUsed > kForget && !s.light.valid() && !s.near.valid() && s.pending.empty()) {
            for (auto& [name, mesh] : s.meshes)
                m_retired.push_back(std::move(mesh));
            if (m_memory)
                m_memory->release(m_memoryGroup, std::hash<std::string>{}(s.slug));
            it = m_slots.erase(it);
        }
        else
            ++it;
    }
}

void BoatPackView::useMemory(VehicleMemory* memory)
{
    m_memory = memory;
    if (!memory)
        return;
    // Asked to go: forgotten at the next update (through m_retired, as ever), as if not drawn for kForget.
    m_memoryGroup = memory->addGroup("boats", [this](uint64_t key) {
        for (auto& [slug, s] : m_slots)
            if (std::hash<std::string>{}(slug) == key)
                s->lastUsed = s->nearUsed = m_clock - 1e9;
    });
}

void BoatPackView::prefetch(const std::string& slug)
{
    if (slot(slug, true))
        finishLoads();
}

bool BoatPackView::fullModelReady(const std::string& slug) const
{
    auto it = m_slots.find(slug);
    return it != m_slots.end() && it->second->nearReady;
}

void BoatPackView::finishLoads()
{
    for (int pass = 0; pass < 4; ++pass) {
        for (auto& e : m_slots) {
            if (e.second->light.valid())
                e.second->light.wait();
            if (e.second->near.valid())
                e.second->near.wait();
        }
        update(0.0f, 1.0e9);
    }
}

int BoatPackView::resident() const
{
    int n = 0;
    for (const auto& e : m_slots)
        n += e.second->lightReady ? 1 : 0;
    return n;
}

void BoatPackView::put(std::vector<redline::MeshInstance>& out, Slot& s, const BoatPackInfo& info, const BoatDesign& d,
                       const Boat* b, const glm::vec3& pos, const glm::quat& rot, float dist, bool aboard, float propAngle)
{
    const int lod = (aboard || dist < kNear) && s.nearReady ? 0 : dist < kLod1 ? 1 : dist < kLod2 ? 2 : 3;
    PoseState st;
    st.prop = propAngle;
    st.maxSteer = d.maxSteer;
    st.topSpeed = d.topSpeed;
    if (b) {
        st.steer = b->steer;
        st.throttle = b->throttle;
        st.speed = glm::length(b->velocity);
        st.revs = d.maxRpm > 0.0f ? b->rpm / d.maxRpm : 0.0f;
        st.tilted = b->aground && !b->driven;
    }
    const size_t n = info.pieces.size();
    std::vector<Xf> xf(n);
    std::vector<char> done(n, 0);
    std::function<const Xf&(size_t)> solve = [&](size_t i) -> const Xf& {
        if (done[i])
            return xf[i];
        done[i] = 1;
        const BoatPiece& p = info.pieces[i];
        const float v = pieceValue(p, st);
        const Xf local = p.kind == BoatPiece::Kind::Slide ? Xf{{1, 0, 0, 0}, p.slide * v} : about(p.pivot, p.axis, v);
        xf[i] = p.parentIndex >= 0 ? solve(size_t(p.parentIndex)) * local : local;
        return xf[i];
    };
    // The pack frame in the hull frame (BoatPacks.h): the model's keel on the hull's, centred along its length.
    const Xf toHull{{1, 0, 0, 0}, info.packToHull(d.keel)};
    auto place = [&](const redline::Mesh* m, const Xf& x, bool glass, const redline::Mesh* shadow) {
        if (!m)
            return;
        const Xf w = toHull * x;
        redline::MeshInstance inst;
        inst.mesh = m;
        inst.rotation = glm::mat3_cast(rot * w.q);
        inst.position = pos + rot * w.t;
        inst.params = glass ? glm::vec4(0.0f, 0.0f, 0.0f, 32.0f) : glm::vec4(0.0f, 0.0f, -2.0f, 0.0f);
        if (lod <= 1 && !glass && shadow) {
            inst.shadowMesh = shadow;
            inst.shadowMeshEverywhere = true;
        }
        out.push_back(inst);
    };
    place(s.body[lod][0], {}, false, s.body[2][0]);
    place(s.body[lod][1], {}, true, nullptr);
    for (size_t i = 0; i < n; ++i) {
        const Xf& x = solve(i);
        place(s.byPiece[i][size_t(lod)][0], x, false, s.byPiece[i][2][0]);
        place(s.byPiece[i][size_t(lod)][1], x, true, nullptr);
    }
}

namespace {

// How far a boat is for its detail: metres over its size. The distances above are a runabout's (12 m); a ship five
// times as long fills the screen from five times as far, so she keeps her full model and near versions that much
// further off (a ferry's full model from ~175 m, a laker's from ~210), capped at six times.
float detailDistance(const BoatDesign& d, float dist)
{
    return dist / std::clamp(d.hull.length / 12.0f, 1.0f, 6.0f);
}

} // namespace

bool BoatPackView::draw(std::vector<redline::MeshInstance>& out, const Boat& b, const BoatDesign& d, const glm::vec3& pos,
                        const glm::quat& rot, float dist, bool aboard, float time)
{
    if (d.pack.empty())
        return false;
    dist = detailDistance(d, dist);
    Slot* s = slot(d.pack, fullWanted(d.pack, dist, aboard));
    if (!s || !s->lightReady)
        return false;
    const BoatPackInfo* info = boatPackInfo(d.pack);
    if (!info)
        return false;
    // The propellers turn with the engine: the revs through the lower unit's gears (~2:1), ahead or astern.
    auto& prop = m_props[b.id];
    const float dt = std::clamp(time - prop.second, 0.0f, 0.1f);
    prop.second = time;
    const float shaft = b.rpm / 60.0f * kTwoPi * 0.5f * (b.throttle < -0.02f ? -1.0f : 1.0f);
    prop.first = std::fmod(prop.first + shaft * dt, kTwoPi);
    put(out, *s, *info, d, &b, pos, rot, dist, aboard, prop.first);
    return true;
}

bool BoatPackView::drawStill(std::vector<redline::MeshInstance>& out, const BoatDesign& d, const glm::vec3& pos, const glm::quat& rot,
                             float dist)
{
    if (d.pack.empty())
        return false;
    dist = detailDistance(d, dist);
    Slot* s = slot(d.pack, fullWanted(d.pack, dist, false));
    if (!s || !s->lightReady)
        return false;
    const BoatPackInfo* info = boatPackInfo(d.pack);
    if (!info)
        return false;
    put(out, *s, *info, d, nullptr, pos, rot, dist, false, 0.0f);
    return true;
}

} // namespace sandbox::water
