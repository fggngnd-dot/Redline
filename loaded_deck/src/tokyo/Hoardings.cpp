#include "Hoardings.h"

#include "Wall.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <atomic>
#include <thread>

namespace deck::tokyo {
namespace neon = redline::neon;

namespace {
// How much of each kind a district wears: name boards, projecting signs, rooftops.
struct Taste { float fascia, blade, roof; };
Taste tasteOf(District d)
{
    switch (d) {
    case District::Ginza: return {0.75f, 0.80f, 0.55f};
    case District::Offices: return {0.22f, 0.22f, 0.22f};
    case District::Shimbashi: return {0.70f, 0.90f, 0.30f};
    case District::Tsukiji: return {0.40f, 0.30f, 0.06f};
    case District::Shiba: return {0.28f, 0.22f, 0.05f};
    case District::Docks: return {0.08f, 0.05f, 0.03f};
    default: return {0.32f, 0.26f, 0.08f};
    }
}

// A weighted pick among the signs of a shape that fit; -1 if none does.
int pick(Rng& rng, District d, SignShape shape, glm::vec2 most)
{
    const auto& all = signCatalogue();
    float total = 0.0f;
    auto each = [&](auto&& f) {
        for (size_t i = 0; i < all.size(); ++i)
            if (const SignEntry& e = all[i]; e.shape == shape && e.weight > 0.0f && (e.districts >> int(d) & 1u) && e.size.x <= most.x && e.size.y <= most.y)
                if (!f(int(i), e.weight))
                    return;
    };
    each([&](int, float w) { total += w; return true; });
    if (total <= 0.0f)
        return -1;
    float at = rng.unit() * total;
    int found = -1;
    each([&](int i, float w) { found = i; return (at -= w) > 0.0f; });
    return found;
}

glm::mat4 frameAt(const glm::vec3& x, const glm::vec3& z, const glm::vec3& at)
{
    return glm::mat4(glm::vec4(x, 0), glm::vec4(0, 1, 0, 0), glm::vec4(z, 0), glm::vec4(at, 1));
}

// The glow without the glass: a flat ribbon along every lit run, facing the way
// the sign does. A fortieth of the triangles, and the same from across a street.
void ribbons(const neon::Sign& s, float skip, float widen, redline::MeshData& out)
{
    const glm::mat3 turn(s.transform);
    const glm::vec3 front = glm::normalize(turn[2]);
    for (const neon::Tube& t : s.tubes) {
        if (t.points.size() < 2 || t.painted || t.state == neon::State::Dead)
            continue;
        const glm::vec3 gas = t.colorOverride.r < 0.0f ? neon::gasColor(t.gas) : t.colorOverride;
        const glm::vec2 code{float(uint32_t(t.state)) + (neon::phosphor(t.gas) ? 16.0f : 0.0f) + float(t.seed % 997u) / 997.0f * 0.99f, neon::blinkCode(s, t.group)};
        const float radius = std::max(t.radius, 0.002f) * widen;
        std::vector<glm::vec3> run;
        auto flush = [&] {
            const uint32_t base = uint32_t(out.vertices.size());
            for (size_t i = 0; run.size() > 1 && i < run.size(); ++i) {
                const glm::vec3 along = run[std::min(i + 1, run.size() - 1)] - run[i ? i - 1 : 0];
                const glm::vec3 side = glm::length(along) > 1e-5f ? glm::normalize(glm::cross(front, along)) : turn[0];
                for (float k : {-1.0f, 1.0f}) {
                    redline::Vertex v;
                    v.position = run[i] + side * (k * radius);
                    v.normal = glm::normalize(side * k + front * 0.8f);
                    v.color = gas * t.brightness;
                    v.material = float(redline::Material::Neon);
                    v.uv = code;
                    v.layer = -(1.0f + radius * 10.0f);
                    out.vertices.push_back(v);
                }
                if (i) {
                    const uint32_t q = base + uint32_t(i) * 2;
                    out.indices.insert(out.indices.end(), {q - 2, q, q + 1, q - 2, q + 1, q - 1});
                }
            }
            run.clear();
        };
        for (size_t i = 0; i < t.points.size(); ++i) {
            const glm::vec3 p(s.transform * glm::vec4(t.points[i], 1.0f));
            const bool last = i + 1 == t.points.size() || t.paintedAt(i);
            bool bend = false;
            if (!run.empty() && !last) {
                const glm::vec3 a = p - run.back(), b = turn * (t.points[i + 1] - t.points[i]);
                bend = glm::length(a) > 1e-4f && glm::length(b) > 1e-4f && glm::dot(glm::normalize(a), glm::normalize(b)) < 0.92f;
            }
            if (run.empty() || last || bend || glm::distance(p, run.back()) > skip)
                run.push_back(p);
            if (last)
                flush();
        }
    }
}
} // namespace

std::vector<Hung> signsOn(const Lot& l)
{
    if (l.height <= 0.0f)
        return {};
    std::vector<Hung> out;
    Rng rng(l.seed * 2654435761u + 11u);
    const Taste taste = tasteOf(l.district);
    const auto& all = signCatalogue();
    auto hang = [&](int sign, const glm::mat4& place) { out.push_back({sign, int(rng.below(kSignVariants)), place}); };
    size_t front = l.points.size();
    for (size_t i = 0; i < l.points.size(); ++i) {
        if (l.street[i] <= 0.0f)
            continue;
        const Frame f = wallOf(l, i);
        if (front == l.points.size() || l.street[i] * std::min(f.length, 12.0f) > l.street[front] * std::min(wallOf(l, front).length, 12.0f))
            front = i;
        if (f.length < 3.0f || l.kind == 2)
            continue;
        const float busy = l.street[i] > 9.0f ? 1.0f : 0.8f; // main streets shout loudest
        const bool concrete = l.kind == 0;
        const float over = concrete ? 3.85f : 3.95f; // clear of the shopfront, or of its pent roof
        const float top = concrete ? l.height - 0.6f : 5.1f;
        if (rng.unit() < taste.fascia * busy)
            if (const int s = pick(rng, l.district, SignShape::Fascia, {f.length - 0.3f, concrete ? 2.0f : 1.05f}); s >= 0)
                hang(s, frameAt(f.t, f.n, f.at(f.length * 0.5f, over + all[size_t(s)].size.y * 0.5f, concrete ? 0.13f : 0.10f)));
        // Projecting signs climb the corner of the wall, one tenant over another.
        const float u = rng.below(2) ? 0.35f : f.length - 0.35f;
        float v = concrete ? 4.5f : 3.6f;
        for (int k = 0; k < (concrete ? 4 : 1) && rng.unit() < taste.blade * busy; ++k) {
            const int s = pick(rng, l.district, SignShape::Blade, {1.7f, top + (concrete ? 0.0f : 1.4f) - v});
            if (s < 0)
                break;
            const glm::vec2 size = all[size_t(s)].size;
            hang(s, frameAt(f.n, glm::cross(f.n, glm::vec3(0, 1, 0)), f.at(u, v + size.y * 0.5f, size.x * 0.5f + kBladeGap)));
            v += size.y + rng.range(0.4f, 1.2f);
        }
        if (concrete && rng.unit() < taste.fascia * 0.5f && f.length > 4.0f)
            if (const int s = pick(rng, l.district, SignShape::Window, {std::min(1.6f, f.length * 0.3f), 1.4f}); s >= 0)
                hang(s, frameAt(f.t, f.n, f.at(f.length * rng.range(0.25f, 0.75f), 1.9f, -0.20f)));
    }
    if (l.kind == 0 && l.height > 13.0f && front < l.points.size() && rng.unit() < taste.roof * (l.street[front] > 14.0f ? 1.0f : 0.45f)) {
        const Frame f = wallOf(l, front);
        if (const int s = pick(rng, l.district, SignShape::Rooftop, {f.length - 0.4f, 12.0f}); s >= 0)
            hang(s, frameAt(f.t, f.n, f.at(f.length * 0.5f, l.height - 0.9f + kRooftopLegs + all[size_t(s)].size.y * 0.5f, -1.9f)));
    }
    return out;
}

SignLights::SignLights(const City& city) : m_designs(signCatalogue().size() * kSignVariants)
{
    std::vector<bool> used(m_designs.size(), false);
    for (const Lot& l : city.lots)
        for (const Hung& h : signsOn(l)) {
            m_hung[{int(std::floor(l.middle.x / kChunk)), int(std::floor(l.middle.y / kChunk))}].push_back(h);
            used[size_t(h.sign * kSignVariants + h.variant)] = true;
            ++m_total;
        }
    std::atomic<size_t> next{0};
    std::vector<std::thread> crew;
    for (unsigned k = 0; k < std::clamp(std::thread::hardware_concurrency(), 1u, 8u); ++k)
        crew.emplace_back([&] {
            for (size_t i; (i = next++) < m_designs.size();) {
                if (!used[i])
                    continue;
                Design& d = m_designs[i];
                const SignEntry& e = signCatalogue()[i / kSignVariants];
                redline::MeshBuilder near, mid, body;
                addSignBody(near, e, glm::mat4(1.0f));
                addSignBody(body, e, glm::mat4(1.0f), false);
                d.near = std::move(near.data());
                d.body = std::move(body.data());
                d.mid = d.far = d.body;
                for (const neon::Sign& s : placeSign(e, uint32_t(i * 7919 + 3), glm::mat4(1.0f))) {
                    neon::buildMesh(s, d.near);
                    ribbons(s, 0.05f, 1.1f, d.mid);
                    ribbons(s, 0.25f, 1.6f, d.far);
                    for (const neon::TubeLight& t : neon::tubeLights(s, e.shape == SignShape::Rooftop ? 2 : 1))
                        d.lights.push_back(t);
                    d.hours.onHour = s.onHour;
                    d.hours.offHour = s.offHour;
                }
                d.reach = glm::length(e.size) * 0.5f;
            }
        });
    for (std::thread& t : crew)
        t.join();
}

void SignLights::upload()
{
    for (Design& d : m_designs) {
        if (d.near.empty())
            continue;
        for (int k = 0; k < 4; ++k) {
            redline::MeshData& from = k == 0 ? d.near : k == 1 ? d.mid : k == 2 ? d.far : d.body;
            d.mesh[k] = std::make_unique<redline::Mesh>(from);
            from = {};
        }
    }
}

void SignLights::draw(const glm::vec3& eye, float hour, float seconds, float nightLights, std::vector<redline::MeshInstance>& instances,
                      std::vector<redline::LocalLight>& lights) const
{
    constexpr float kNear = 26.0f, kMid = 110.0f, kGlass = 420.0f, kRoofs = 1500.0f, kLight = 110.0f;
    const int cx = int(std::floor(eye.x / kChunk)), cz = int(std::floor(eye.z / kChunk)), reach = int(kRoofs / kChunk) + 1;
    for (int x = cx - reach; x <= cx + reach; ++x)
        for (int z = cz - reach; z <= cz + reach; ++z) {
            const auto it = m_hung.find({x, z});
            if (it == m_hung.end())
                continue;
            for (const Hung& h : it->second) {
                const Design& d = m_designs[size_t(h.sign * kSignVariants + h.variant)];
                const auto torn = moved.empty() ? moved.end() : moved.find(&h);
                if (torn != moved.end() && torn->second.lit < 0.0f)
                    continue;
                const glm::mat4& place = torn != moved.end() ? torn->second.place : h.place;
                const glm::vec3 at(place[3]);
                const float far = glm::distance(at, eye) - d.reach;
                if (!d.mesh[0] || far > (signCatalogue()[size_t(h.sign)].shape == SignShape::Rooftop ? kRoofs : kGlass))
                    continue;
                const float on = neon::switchedOn(d.hours, std::fmod(hour, 24.0f)) * (torn != moved.end() ? torn->second.lit : 1.0f);
                redline::MeshInstance i;
                i.mesh = d.mesh[far < kNear ? 0 : far < kMid ? 1 : 2].get();
                i.shadowMesh = d.mesh[3].get();
                i.shadowMeshEverywhere = true;
                i.rotation = glm::mat3(place);
                i.position = at;
                i.params.x = on;
                instances.push_back(i);
                if (on <= 0.0f || nightLights < 0.1f || far > kLight)
                    continue;
                const float fade = glm::smoothstep(kLight, kLight * 0.7f, far) * std::min(1.0f, nightLights * 1.5f);
                for (const neon::TubeLight& t : d.lights) {
                    redline::LocalLight l;
                    l.position = glm::vec3(place * glm::vec4(t.centre, 1.0f));
                    l.lineHalf = i.rotation * t.half;
                    l.radius = std::min(t.radius, 10.0f);
                    l.color = t.color * (0.28f * on * fade * neon::level(t.state, t.seed, t.blink, seconds));
                    lights.push_back(l);
                }
            }
        }
}

} // namespace deck::tokyo
