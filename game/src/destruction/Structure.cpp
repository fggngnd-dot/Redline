#include "destruction/Structure.h"
#include "destruction/Blast.h"

#include "Random.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <glm/geometric.hpp>
#include <utility>

namespace sandbox::destruction {

const MaterialInfo& materialInfo(StructMat m)
{
    // Bearing (vertical) is generous: real walls carry many times their load.
    // Sideways and hanging bonds are what fail when support goes, so they set
    // how much of a building can be knocked out before it comes down.
    static const std::array<MaterialInfo, size_t(StructMat::Count)> k = {{
        {"wood frame", 520.0f, 3.0e6f, 2.2e5f, 260.0f, {0.62f, 0.58f, 0.52f}, {0.55f, 0.42f, 0.28f}},
        {"brick", 1800.0f, 8.0e6f, 4.0e5f, 420.0f, {0.66f, 0.55f, 0.47f}, {0.62f, 0.38f, 0.30f}},
        {"concrete", 2300.0f, 2.5e7f, 7.0e5f, 900.0f, {0.70f, 0.69f, 0.66f}, {0.58f, 0.57f, 0.55f}},
        {"roof", 160.0f, 3.0e6f, 2.0e5f, 220.0f, {0.50f, 0.48f, 0.45f}, {0.45f, 0.34f, 0.24f}},
    }};
    return k[size_t(m)];
}

namespace {

constexpr float kGravity = 9.81f;

// Area where two faces facing each other overlap (0 if they don't touch).
float contactArea(const Face& fa, const Face& fb, glm::vec3& centre)
{
    if (glm::dot(fa.n, fb.n) > -0.97f)
        return 0.0f;
    const float pa = glm::dot(fa.n, fa.points[0]);
    const float pb = glm::dot(fa.n, fb.points[0]);
    if (std::abs(pa - pb) > 0.02f)
        return 0.0f;
    // Both outlines in fa's plane, counter-clockwise round fa.n.
    const glm::vec3 helper = std::abs(fa.n.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 u = glm::normalize(glm::cross(helper, fa.n));
    const glm::vec3 v = glm::cross(fa.n, u);
    std::vector<glm::vec2> a, b;
    for (const glm::vec3& p : fa.points)
        a.push_back({glm::dot(p, u), glm::dot(p, v)});
    for (auto it = fb.points.rbegin(); it != fb.points.rend(); ++it) // fb winds the other way
        b.push_back({glm::dot(*it, u), glm::dot(*it, v)});
    // Clip a by every edge of b (both convex).
    auto cross2 = [](glm::vec2 p, glm::vec2 q) { return p.x * q.y - p.y * q.x; };
    for (size_t i = 0; i < b.size() && !a.empty(); ++i) {
        const glm::vec2 e0 = b[i], e1 = b[(i + 1) % b.size()];
        const glm::vec2 e = e1 - e0;
        std::vector<glm::vec2> out;
        for (size_t k = 0; k < a.size(); ++k) {
            const glm::vec2 p = a[k], q = a[(k + 1) % a.size()];
            const float sp = cross2(e, p - e0), sq = cross2(e, q - e0);
            const bool inp = sp >= -1e-6f, inq = sq >= -1e-6f;
            if (inp)
                out.push_back(p);
            if (inp != inq)
                out.push_back(p + (q - p) * (sp / (sp - sq)));
        }
        a = std::move(out);
    }
    if (a.size() < 3)
        return 0.0f;
    float area = 0.0f;
    glm::vec2 c(0.0f);
    for (size_t i = 0; i < a.size(); ++i) {
        const float cr = cross2(a[i], a[(i + 1) % a.size()]);
        area += cr;
        c += (a[i] + a[(i + 1) % a.size()]) * cr;
    }
    area *= 0.5f;
    if (area <= 1e-6f)
        return 0.0f;
    c /= (6.0f * area);
    centre = u * c.x + v * c.y + fa.n * pa;
    return area;
}

} // namespace

Structure::Structure(StructureSpec spec) : m_spec(std::move(spec))
{
    fracture();
    findBonds();
    settle();
    m_events = {}; // a fresh building stands: nothing to report
}

void Structure::fracture()
{
    for (size_t e = 0; e < m_spec.elements.size(); ++e) {
        const Element& el = m_spec.elements[e];
        glm::vec3 lo, hi;
        el.shape.bounds(lo, hi);
        const auto seeds = jitteredSeeds(lo, hi, el.cellSize, 0.3f, hashOf(m_spec.id, 401, int(e)));
        std::vector<ConvexCell> cells = voronoiFracture(el.shape, seeds);
        const MaterialInfo& mi = materialInfo(el.mat);
        for (ConvexCell& c : cells) {
            const float vol = c.volume();
            if (c.empty() || vol < 2e-4f)
                continue;
            Chunk ch;
            ch.centroid = c.centroid();
            ch.volume = vol;
            ch.mass = vol * mi.density;
            ch.radius = c.radiusFrom(ch.centroid);
            ch.element = int(e);
            ch.mat = el.mat;
            for (const Face& f : c.faces)
                if (f.n.y < -0.9f && f.centre().y < m_spec.baseY + 0.06f)
                    ch.anchor = true;
            ch.cell = std::move(c);
            m_chunks.push_back(std::move(ch));
        }
    }
    for (const Chunk& c : m_chunks)
        m_totalMass += c.mass;
}

void Structure::findBonds()
{
    const size_t n = m_chunks.size();
    std::vector<glm::vec3> lo(n), hi(n);
    for (size_t i = 0; i < n; ++i) {
        m_chunks[i].cell.bounds(lo[i], hi[i]);
        lo[i] -= 0.025f;
        hi[i] += 0.025f;
    }
    // Sweep along X so only neighbours are compared.
    std::vector<size_t> order(n);
    for (size_t i = 0; i < n; ++i)
        order[i] = i;
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return lo[a].x != lo[b].x ? lo[a].x < lo[b].x : a < b; });
    for (size_t oi = 0; oi < n; ++oi) {
        const size_t i = order[oi];
        for (size_t oj = oi + 1; oj < n; ++oj) {
            const size_t j = order[oj];
            if (lo[j].x > hi[i].x)
                break;
            if (lo[j].y > hi[i].y || hi[j].y < lo[i].y || lo[j].z > hi[i].z || hi[j].z < lo[i].z)
                continue;
            const size_t a = std::min(i, j), b = std::max(i, j);
            float area = 0.0f;
            glm::vec3 point(0.0f), normal(0.0f);
            for (const Face& fa : m_chunks[a].cell.faces)
                for (const Face& fb : m_chunks[b].cell.faces) {
                    glm::vec3 c;
                    const float ar = contactArea(fa, fb, c);
                    if (ar > 0.0f) {
                        point += c * ar;
                        normal += fa.n * ar;
                        area += ar;
                    }
                }
            if (area < 0.004f)
                continue;
            Bond bond;
            bond.a = int(a);
            bond.b = int(b);
            bond.area = area;
            bond.point = point / area;
            bond.normal = glm::length(normal) > 1e-6f ? glm::normalize(normal) : glm::vec3(0, 1, 0);
            m_chunks[a].bonds.push_back(int(m_bonds.size()));
            m_chunks[b].bonds.push_back(int(m_bonds.size()));
            m_bonds.push_back(bond);
        }
    }
    // Masonry bearing walls run up through the floors: the joists (here the
    // slab) pocket into them. Tie each storey's brick or concrete wall to the
    // one under it across the slab, so a burnt-out floor leaves the shell up.
    for (size_t oi = 0; oi < n; ++oi) {
        const size_t i = order[oi];
        const Chunk& ci = m_chunks[i];
        if (ci.mat == StructMat::WoodFrame || ci.mat == StructMat::Roof || m_spec.elements[size_t(ci.element)].role != "wall")
            continue;
        for (size_t oj = oi + 1; oj < n; ++oj) {
            const size_t j = order[oj];
            if (lo[j].x > hi[i].x)
                break;
            const Chunk& cj = m_chunks[j];
            if (cj.mat == StructMat::WoodFrame || cj.mat == StructMat::Roof || m_spec.elements[size_t(cj.element)].role != "wall")
                continue;
            const size_t up = lo[j].y > lo[i].y ? j : i, down = up == j ? i : j;
            const float gap = lo[up].y - hi[down].y;
            if (gap < 0.1f || gap > 0.45f)
                continue;
            const float ox = std::min(hi[i].x, hi[j].x) - std::max(lo[i].x, lo[j].x) - 0.05f;
            const float oz = std::min(hi[i].z, hi[j].z) - std::max(lo[i].z, lo[j].z) - 0.05f;
            if (ox <= 0.05f || oz <= 0.05f)
                continue;
            Bond bond;
            bond.a = int(std::min(i, j));
            bond.b = int(std::max(i, j));
            bond.area = ox * oz * 0.6f;
            bond.tie = true;
            bond.point = glm::vec3((std::max(lo[i].x, lo[j].x) + std::min(hi[i].x, hi[j].x)) * 0.5f, (lo[up].y + hi[down].y) * 0.5f,
                                   (std::max(lo[i].z, lo[j].z) + std::min(hi[i].z, hi[j].z)) * 0.5f);
            bond.normal = size_t(bond.a) == down ? glm::vec3(0, 1, 0) : glm::vec3(0, -1, 0);
            m_chunks[i].bonds.push_back(int(m_bonds.size()));
            m_chunks[j].bonds.push_back(int(m_bonds.size()));
            m_bonds.push_back(bond);
        }
    }
    // Same order on every platform (sort above is total), but keep each chunk's list tidy.
    for (Chunk& c : m_chunks)
        std::sort(c.bonds.begin(), c.bonds.end());
}

size_t Structure::attachedCount() const
{
    size_t n = 0;
    for (const Chunk& c : m_chunks)
        n += c.attached ? 1 : 0;
    return n;
}

float Structure::standingFraction() const
{
    float m = 0.0f;
    for (const Chunk& c : m_chunks)
        if (c.attached)
            m += c.mass;
    return m_totalMass > 0.0f ? m / m_totalMass : 0.0f;
}

void Structure::smash(int i, const glm::vec3& velocity, bool crushed)
{
    if (i < 0 || size_t(i) >= m_chunks.size() || !m_chunks[size_t(i)].attached)
        return;
    Chunk& c = m_chunks[size_t(i)];
    c.attached = false;
    for (int b : c.bonds)
        m_bonds[size_t(b)].broken = true;
    m_events.smashed.push_back({i, velocity, crushed});
    m_dirty = true;
}

void Structure::blast(const glm::vec3& centre, float radius, float strength)
{
    if (radius <= 0.0f || strength <= 0.0f)
        return;
    for (size_t i = 0; i < m_chunks.size(); ++i) {
        Chunk& c = m_chunks[i];
        if (!c.attached)
            continue;
        const glm::vec3 d = c.centroid - centre;
        const float dist = std::max(0.0f, glm::length(d) - c.radius * 0.5f);
        if (dist >= radius)
            continue;
        const float f = 1.0f - dist / radius;
        const float pressure = strength * f * f;
        c.damage += pressure * std::pow(c.volume, 2.0f / 3.0f) * 40.0f;
        if (c.damage > materialInfo(c.mat).toughness * c.volume) {
            const glm::vec3 dir = glm::normalize(d + glm::vec3(0.0f, 0.4f, 0.0f) + glm::vec3(1e-4f));
            smash(int(i), dir * strength * f * 0.7f);
        }
    }
    if (m_dirty) {
        settle();
        m_dirty = false;
    }
}

int Structure::blastCharge(const glm::vec3& centre, float tntKg)
{
    if (tntKg <= 0.0f)
        return 0;
    const float reach = rangeForKpa(tntKg, kPlasterCracks);
    int smashed = 0;
    for (size_t i = 0; i < m_chunks.size(); ++i) {
        Chunk& c = m_chunks[i];
        if (!c.attached)
            continue;
        const glm::vec3 d = c.centroid - centre;
        const float dist = std::max(0.0f, glm::length(d) - c.radius * 0.5f);
        if (dist >= reach)
            continue;
        const float kpa = overpressureKpa(tntKg, dist);
        // Below what cracks plaster nothing gives; above it the load builds on
        // the chunk's face (a brick wall shrugs off a grenade a few metres off,
        // a stud wall beside it doesn't).
        c.damage += (kpa - kPlasterCracks) * std::pow(c.volume, 2.0f / 3.0f) * kBlastDamagePerKpa;
        if (c.damage > materialInfo(c.mat).toughness * c.volume) {
            const glm::vec3 dir = glm::normalize(d + glm::vec3(0.0f, 0.4f, 0.0f) + glm::vec3(1e-4f));
            // Thrown at a speed that grows with the pressure (tens of m/s close to a charge).
            smash(int(i), dir * std::min(30.0f, 2.0f + kpa * 0.04f));
            ++smashed;
        }
    }
    if (m_dirty) {
        settle();
        m_dirty = false;
    }
    return smashed;
}

void Structure::impact(const glm::vec3& point, float energy, const glm::vec3& direction)
{
    constexpr float kReach = 1.6f;
    for (size_t i = 0; i < m_chunks.size(); ++i) {
        Chunk& c = m_chunks[i];
        if (!c.attached)
            continue;
        const float dist = std::max(0.0f, glm::length(c.centroid - point) - c.radius * 0.5f);
        if (dist >= kReach)
            continue;
        const float f = 1.0f - dist / kReach;
        c.damage += energy / 1000.0f * f;
        if (c.damage > materialInfo(c.mat).toughness * c.volume) {
            const float speed = std::min(12.0f, std::sqrt(2.0f * energy / std::max(c.mass, 50.0f)) * 0.3f);
            smash(int(i), direction * speed * f);
        }
    }
    if (m_dirty) {
        settle();
        m_dirty = false;
    }
}

void Structure::restore(const std::vector<bool>& attached)
{
    for (size_t i = 0; i < m_chunks.size() && i < attached.size(); ++i)
        if (!attached[i] && m_chunks[i].attached) {
            m_chunks[i].attached = false;
            for (int b : m_chunks[i].bonds)
                m_bonds[size_t(b)].broken = true;
        }
    settle();
    // Whatever a saved ruin can't hold up is already on the ground.
    for (Bond& b : m_bonds)
        if (b.timer >= 0.0f) {
            b.broken = true;
            b.timer = -1.0f;
        }
    settle();
    m_events = {};
}

void Structure::step(float dt)
{
    for (Bond& b : m_bonds) {
        if (b.broken || b.timer < 0.0f)
            continue;
        b.timer -= dt;
        if (b.timer <= 0.0f) {
            b.broken = true;
            b.timer = -1.0f;
            m_events.snapped.push_back(b.point);
            m_dirty = true;
        }
    }
    if (m_dirty) {
        settle();
        m_dirty = false;
    }
}

void Structure::weaken(int i, float strength)
{
    if (i < 0 || size_t(i) >= m_chunks.size())
        return;
    Chunk& c = m_chunks[size_t(i)];
    strength = std::clamp(strength, 0.0f, 1.0f);
    if (strength >= c.strength - 1e-4f)
        return;
    // Only a real change re-runs the load pass (fire lowers it every step).
    const bool worth = c.strength - strength > 0.02f || strength <= 0.0f;
    if (!worth)
        return;
    c.strength = strength;
    if (c.attached)
        m_dirty = true;
}

void Structure::setCharred(int i, float charred)
{
    if (i >= 0 && size_t(i) < m_chunks.size())
        m_chunks[size_t(i)].charred = std::clamp(charred, 0.0f, 1.0f);
}

StructureEvents Structure::takeEvents() { return std::exchange(m_events, {}); }

void Structure::settle()
{
    detachUnsupported();
    computeLoads();
}

void Structure::detachUnsupported()
{
    const size_t n = m_chunks.size();
    std::vector<uint8_t> reached(n, 0);
    std::deque<int> queue;
    for (size_t i = 0; i < n; ++i)
        if (m_chunks[i].attached && m_chunks[i].anchor) {
            reached[i] = 1;
            queue.push_back(int(i));
        }
    auto other = [&](const Bond& b, int i) { return b.a == i ? b.b : b.a; };
    while (!queue.empty()) {
        const int i = queue.front();
        queue.pop_front();
        for (int bi : m_chunks[size_t(i)].bonds) {
            const Bond& b = m_bonds[size_t(bi)];
            const int j = other(b, i);
            if (b.broken || reached[size_t(j)] || !m_chunks[size_t(j)].attached)
                continue;
            reached[size_t(j)] = 1;
            queue.push_back(j);
        }
    }
    // What's left hanging falls: one island per connected group.
    for (size_t s = 0; s < n; ++s) {
        if (!m_chunks[s].attached || reached[s])
            continue;
        std::vector<int> island;
        reached[s] = 1;
        queue.push_back(int(s));
        while (!queue.empty()) {
            const int i = queue.front();
            queue.pop_front();
            island.push_back(i);
            for (int bi : m_chunks[size_t(i)].bonds) {
                const Bond& b = m_bonds[size_t(bi)];
                const int j = other(b, i);
                if (b.broken || reached[size_t(j)] || !m_chunks[size_t(j)].attached)
                    continue;
                reached[size_t(j)] = 1;
                queue.push_back(j);
            }
        }
        std::sort(island.begin(), island.end());
        for (int i : island)
            m_chunks[size_t(i)].attached = false;
        // Bonds from the island to the standing building are gone with it (it fell away).
        for (int i : island)
            for (int bi : m_chunks[size_t(i)].bonds) {
                Bond& b = m_bonds[size_t(bi)];
                if (m_chunks[size_t(other(b, i))].attached)
                    b.broken = true;
            }
        m_events.islands.push_back(std::move(island));
    }
}

void Structure::computeLoads()
{
    const size_t n = m_chunks.size();
    // Hops to the ground along intact bonds.
    std::vector<int> dist(n, -1);
    std::deque<int> queue;
    for (size_t i = 0; i < n; ++i)
        if (m_chunks[i].attached && m_chunks[i].anchor) {
            dist[i] = 0;
            queue.push_back(int(i));
        }
    auto other = [&](const Bond& b, int i) { return b.a == i ? b.b : b.a; };
    int maxDist = 0;
    while (!queue.empty()) {
        const int i = queue.front();
        queue.pop_front();
        for (int bi : m_chunks[size_t(i)].bonds) {
            const Bond& b = m_bonds[size_t(bi)];
            const int j = other(b, i);
            if (b.broken || dist[size_t(j)] >= 0 || !m_chunks[size_t(j)].attached)
                continue;
            dist[size_t(j)] = dist[size_t(i)] + 1;
            maxDist = std::max(maxDist, dist[size_t(j)]);
            queue.push_back(j);
        }
    }
    std::vector<float> load(n, 0.0f);
    for (size_t i = 0; i < n; ++i)
        load[i] = m_chunks[i].mass * kGravity;
    for (Bond& b : m_bonds)
        b.stress = 0.0f;

    // Highest first: each chunk passes its weight (and what it carries) to
    // the neighbours below it (or level with it but nearer the ground),
    // shared by how much each contact can take (stiffer paths carry more, as
    // in a real frame). So every support bond of a chunk sees the same
    // stress: the chunk's load over everything holding it up. A chunk with
    // nothing under it hangs from whatever is nearer the ground.
    std::vector<int> order;
    for (size_t i = 0; i < n; ++i)
        if (dist[i] > 0)
            order.push_back(int(i));
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        const float ya = m_chunks[size_t(a)].centroid.y, yb = m_chunks[size_t(b)].centroid.y;
        if (ya != yb)
            return ya > yb;
        if (dist[size_t(a)] != dist[size_t(b)])
            return dist[size_t(a)] > dist[size_t(b)];
        return a < b;
    });
    constexpr float kLevel = 0.05f;
    constexpr float kCantilever = 0.5f;
    for (int i : order) {
        const Chunk& c = m_chunks[size_t(i)];
        struct Path { int bond; float capacity; int to; };
        Path paths[48];
        // Pass 0: resting on what's under it; 1: the same through masonry ties
        // (once the floor between has burnt out); 2: hanging from the side.
        for (int pass = 0; pass < 3; ++pass) {
            int count = 0;
            float total = 0.0f;
            for (int bi : c.bonds) {
                const Bond& b = m_bonds[size_t(bi)];
                const int j = other(b, i);
                if (b.broken || dist[size_t(j)] < 0 || count >= 48)
                    continue;
                if (b.tie != (pass == 1))
                    continue;
                const float dy = m_chunks[size_t(j)].centroid.y - c.centroid.y;
                const bool below = dy < -kLevel || (std::abs(dy) <= kLevel && dist[size_t(j)] < dist[size_t(i)]);
                if (pass < 2 ? !below : dist[size_t(j)] >= dist[size_t(i)])
                    continue;
                const glm::vec3 n2 = b.a == i ? b.normal : -b.normal; // from i toward j
                const MaterialInfo& mi = materialInfo(c.mat);
                const MaterialInfo& mj = materialInfo(m_chunks[size_t(j)].mat);
                float cap;
                if (n2.y < -0.6f)      // resting on it
                    cap = std::min(mi.vertical, mj.vertical);
                else if (n2.y > 0.6f)  // hanging from it
                    cap = std::min(mi.lateral, mj.lateral) * 0.6f;
                else                   // held at the side
                    cap = std::min(mi.lateral, mj.lateral);
                cap *= std::min(c.strength, m_chunks[size_t(j)].strength);
                if (pass == 2)
                    cap *= kCantilever; // nothing under it at all: it bends, not just shears
                paths[count++] = {bi, cap * b.area, j};
                total += cap * b.area;
            }
            if (total <= 0.0f && count > 0) {
                // Its supports are burnt through: they carry nothing at all.
                for (int k = 0; k < count; ++k)
                    m_bonds[size_t(paths[k].bond)].stress = 10.0f;
                if (pass == 0)
                    continue; // a masonry wall may still stand on the one below
                break;
            }
            if (total <= 0.0f)
                continue; // nothing below: try hanging (second pass)
            const float stress = load[size_t(i)] / total;
            for (int k = 0; k < count; ++k) {
                load[size_t(paths[k].to)] += load[size_t(i)] * paths[k].capacity / total;
                Bond& b = m_bonds[size_t(paths[k].bond)];
                b.stress = std::max(b.stress, stress);
            }
            break;
        }
    }

    // Over-stressed bonds creak, then snap; the rest relax.
    for (size_t bi = 0; bi < m_bonds.size(); ++bi) {
        Bond& b = m_bonds[bi];
        if (b.broken)
            continue;
        if (b.stress >= 1.0f) {
            if (b.timer < 0.0f) {
                Random r(hashOf(m_spec.id, 409, int(bi)));
                b.timer = std::max(0.05f, (0.15f + 1.05f * r.unit()) / std::sqrt(b.stress));
                m_events.creaking.push_back(b.point);
            }
        } else if (b.stress < 0.9f) {
            b.timer = -1.0f;
        }
    }
}

std::string Structure::saveState() const
{
    static const char* hex = "0123456789abcdef";
    std::string out;
    for (size_t i = 0; i < m_chunks.size(); i += 4) {
        int v = 0;
        for (size_t k = 0; k < 4 && i + k < m_chunks.size(); ++k)
            if (m_chunks[i + k].attached)
                v |= 1 << k;
        out.push_back(hex[v]);
    }
    return out;
}

bool Structure::loadState(const std::string& h)
{
    if (h.size() != (m_chunks.size() + 3) / 4)
        return false;
    std::vector<bool> attached(m_chunks.size(), true);
    for (size_t i = 0; i < m_chunks.size(); ++i) {
        const char ch = h[i / 4];
        const int v = ch >= 'a' ? ch - 'a' + 10 : ch - '0';
        attached[i] = (v >> (i % 4)) & 1;
    }
    restore(attached);
    return true;
}

} // namespace sandbox::destruction
