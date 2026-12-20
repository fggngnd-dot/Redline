#include "weather/StormDamage.h"

#include "GroundMeshes.h"
#include "Random.h"
#include "World.h"
#include "WorldMeshes.h"
#include "roads/RoadNetwork.h"
#include "trees/TreeSpots.h"
#include "weather/Felled.h"
#include "weather/WeatherSystem.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <ostream>
#include <sstream>

namespace sandbox::weather {

namespace {

constexpr float kGravity = 9.81f;
constexpr float kLn2 = 0.69314718f;
// Wires hang about this high between the poles (the crossarm at ~10 m, sagging).
constexpr float kWireHeight = 9.4f;

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

// A number from about -2 to 2, bell-shaped, the same for the same key.
float bell(uint64_t key)
{
    Random r(key ^ 0xB311ULL);
    return (r.unit() + r.unit() + r.unit() - 1.5f) * 2.0f;
}

// How a species stands up to wind, against the median tree: oak and
// hickory hold a little longer (dense wood, deep roots), cottonwood and
// silver maple go first (weak, brittle wood: the trees every storm in the
// Midwest leaves across the roads), pines a little sooner.
float speciesStrength(trees::Species s)
{
    using trees::Species;
    switch (s) {
    case Species::WhiteOak:
    case Species::BurOak:
    case Species::ShagbarkHickory: return 1.1f;
    case Species::RedOak:
    case Species::SugarMaple: return 1.05f;
    case Species::Cottonwood:
    case Species::SilverMaple: return 0.88f;
    case Species::WhitePine:
    case Species::PaperBirch: return 0.95f;
    default: return 1.0f;
    }
}

// The distance between segments ab and cd (2D), and the parameter along ab of the closest point.
float segmentDistance(glm::vec2 a, glm::vec2 b, glm::vec2 c, glm::vec2 d, float& tab)
{
    auto closest = [](glm::vec2 p, glm::vec2 a, glm::vec2 b, float& t) {
        const glm::vec2 ab = b - a;
        const float len2 = glm::dot(ab, ab);
        t = len2 > 1e-6f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
        return glm::length(p - (a + ab * t));
    };
    // Proper crossing?
    const glm::vec2 r = b - a, s = d - c;
    const float den = r.x * s.y - r.y * s.x;
    if (std::abs(den) > 1e-6f) {
        const float t = ((c.x - a.x) * s.y - (c.y - a.y) * s.x) / den;
        const float u = ((c.x - a.x) * r.y - (c.y - a.y) * r.x) / den;
        if (t >= 0.0f && t <= 1.0f && u >= 0.0f && u <= 1.0f) {
            tab = t;
            return 0.0f;
        }
    }
    float t0, t1, t2, t3;
    const float d0 = closest(c, a, b, t0), d1 = closest(d, a, b, t1);
    const float d2 = closest(a, c, d, t2), d3 = closest(b, c, d, t3);
    float best = d0;
    tab = t0;
    if (d1 < best) { best = d1; tab = t1; }
    if (d2 < best) { best = d2; tab = 0.0f; }
    if (d3 < best) { best = d3; tab = 1.0f; }
    return best;
}

glm::vec2 rotate(glm::vec2 v, float a)
{
    const float c = std::cos(a), s = std::sin(a);
    return {v.x * c - v.y * s, v.x * s + v.y * c};
}

} // namespace

const char* downKindName(DownKind k)
{
    switch (k) {
    case DownKind::StreetTree: return "street tree";
    case DownKind::WildTree: return "tree";
    case DownKind::Pole: return "utility pole";
    }
    return "?";
}

glm::vec3 Downed::top() const
{
    const float len = height - pivot;
    return foot() + glm::vec3(dir.x * std::sin(angle), std::cos(angle), dir.y * std::sin(angle)) * len;
}

StormDamage::StormDamage(std::shared_ptr<const World> world)
    : m_world(std::move(world)), m_tornado(std::make_unique<TornadoSystem>(m_world))
{
}

StormDamage::~StormDamage() = default;

float StormDamage::unit()
{
    m_rng = mixHash(m_rng, 0x9E37);
    return float(m_rng >> 40) * (1.0f / 16777216.0f);
}

float StormDamage::treeFailChance(float speed, float seconds, float soak)
{
    // Median tree: half of them gone after ten minutes of 42 m/s (soaked
    // ground: they go over sooner, root plate and all). Each 3.4 m/s more or
    // less is e times the hazard, so 30 m/s fells about 2% in those ten
    // minutes and 48 m/s nearly all.
    if (speed < 18.0f || seconds <= 0.0f)
        return 0.0f;
    const float w50 = 42.0f - 7.0f * clamp01(soak);
    const float hazard = kLn2 / 600.0f * std::exp((speed - w50) / 3.4f);
    return 1.0f - std::exp(-hazard * seconds);
}

float StormDamage::poleFailChance(float speed, float seconds)
{
    // Wooden distribution poles are built for well over the 40 m/s design
    // gust: on their own they go at about 55 m/s (it's the trees that bring
    // the lines down).
    if (speed < 30.0f || seconds <= 0.0f)
        return 0.0f;
    const float hazard = kLn2 / 600.0f * std::exp((speed - 55.0f) / 4.0f);
    return 1.0f - std::exp(-hazard * seconds);
}

glm::vec2 StormDamage::windAt(const WeatherSystem& weather, const glm::vec3& p) const
{
    const glm::vec3 w = weather.windAt(p);
    glm::vec2 v(w.x, w.z);
    for (const ForcedGust& g : m_gusts) {
        const float d = glm::length(glm::vec2(p.x, p.z) - g.centre);
        if (d >= g.radius)
            continue;
        const float f = 1.0f - (d / g.radius) * (d / g.radius);
        v += g.dir * (g.speed * f);
    }
    return v + m_tornado->windAt(glm::vec2(p.x, p.z));
}

bool StormDamage::onRoad(glm::vec2 p) const
{
    const World& w = *m_world;
    const int bx = w.blockX(p.x), bz = w.blockZ(p.y);
    const int n = w.blocksPerSide();
    if (bx < 0 || bz < 0 || bx >= n || bz >= n)
        return false;
    const float rw = w.roadWidth();
    const float fx = p.x - (w.origin().x + float(bx) * w.pitch());
    const float fz = p.y - (w.origin().y + float(bz) * w.pitch());
    if (fx < rw && fz < rw && w.intersection(bx, bz))
        return true;
    if (fx < rw && w.roadAlongZ(bx, bz))
        return true;
    if (fz < rw && w.roadAlongX(bx, bz))
        return true;
    return w.roads().onCorridor(p, 0.0f);
}

void StormDamage::rebuildAround(glm::vec3 p, float r)
{
    m_rebuilds.push_back({glm::vec2(p.x, p.z) - glm::vec2(r), glm::vec2(p.x, p.z) + glm::vec2(r)});
}

StormDamage::BlockCache& StormDamage::block(int bx, int bz)
{
    BlockCache& b = m_blocks[blockKey(bx, bz)];
    if (b.checkedAt < -0.5f && b.items.empty()) {
        b.bx = bx;
        b.bz = bz;
        fill(b);
        b.checkedAt = m_time;
        if (!m_tornado->track().empty())
            applyTrack(b);
    }
    b.usedAt = m_time;
    return b;
}

void StormDamage::fill(BlockCache& b)
{
    const World& w = *m_world;
    b.items.clear();
    const int n = w.blocksPerSide();
    if (b.bx < 0 || b.bz < 0 || b.bx >= n || b.bz >= n)
        return;
    // The city's own trees: along the sidewalks, in the parks, on the lakefront.
    std::vector<StreetTreeSite> street;
    streetTreesForBlock(w, b.bx, b.bz, street);
    for (const StreetTreeSite& t : street) {
        Candidate c{};
        c.kind = DownKind::StreetTree;
        c.key = t.key;
        c.base = t.base;
        Random r(t.seed);
        c.height = 9.0f * t.size * r.range(0.9f, 1.1f);
        c.radius = 0.17f * t.size;
        c.strength = std::exp(0.12f * bell(t.key));
        c.seed = t.seed;
        c.size = t.size;
        b.items.push_back(c);
    }
    // The woods.
    const BlockPlan plan = w.planBlock(b.bx, b.bz);
    if (plan.kind == BlockKind::Rural) {
        std::vector<trees::TreeSpot> spots;
        trees::wildTreeSpots(w, plan, spots);
        for (const trees::TreeSpot& s : spots) {
            Candidate c{};
            c.kind = DownKind::WildTree;
            c.base = s.base;
            c.key = treeKey(s.base);
            c.height = s.height;
            c.radius = s.trunkRadius;
            c.strength = speciesStrength(s.species) * std::exp(0.12f * bell(c.key));
            c.species = s.species;
            c.variant = s.variant;
            c.scale = s.scale;
            c.yaw = s.yaw;
            c.bx = b.bx;
            c.bz = b.bz;
            c.spot = s.index;
            b.items.push_back(c);
        }
    }
    // The poles along the roads.
    std::vector<PoleSite> poles;
    polesForBlock(w, b.bx, b.bz, poles);
    for (const PoleSite& p : poles) {
        Candidate c{};
        c.kind = DownKind::Pole;
        c.key = p.id;
        c.base = p.base;
        c.height = kPoleHeight;
        c.radius = 0.16f;
        c.strength = std::exp(0.08f * bell(p.id));
        c.transformer = p.transformer;
        c.along = p.along;
        c.site = p;
        b.items.push_back(c);
    }
}

bool StormDamage::standing(DownKind kind, uint64_t key) const
{
    return !felled(kind == DownKind::Pole ? FelledKind::Pole : FelledKind::Tree, key);
}

bool StormDamage::standing(const Candidate& c) const
{
    // Wild trees the woods brought down themselves (trees::TreeField's windthrow, a truck through them) are gone too.
    if (c.kind == DownKind::WildTree && c.spot >= 0 && trees::isFelled(c.bx, c.bz, c.spot))
        return false;
    return standing(c.kind, c.key);
}

void StormDamage::checkBlock(BlockCache& b, const WeatherSystem& weather)
{
    const float dtb = std::min(m_time - b.checkedAt, 3.0f);
    b.checkedAt = m_time;
    if (dtb <= 0.0f || b.items.empty())
        return;
    const World& w = *m_world;
    const glm::vec2 lo = w.origin() + glm::vec2(float(b.bx), float(b.bz)) * w.pitch();
    const glm::vec2 c = lo + glm::vec2(w.pitch() * 0.5f);
    const glm::vec3 centre(c.x, groundAt(w, c) + 10.0f, c.y);
    const glm::vec3 wind3 = weather.windAt(centre);
    const glm::vec2 blockWind(wind3.x, wind3.z);
    // Forced gusts near this block: worked out tree by tree.
    bool gusty = false;
    for (const ForcedGust& g : m_gusts)
        if (glm::length(c - g.centre) < g.radius + w.pitch())
            gusty = true;
    for (const Tornado& t : m_tornado->tornadoes())
        if (glm::length(c - t.pos) < t.damageRadius * 4.0f + w.pitch())
            gusty = true;
    const float speed0 = glm::length(blockWind);
    m_stats.windMax = std::max(m_stats.windMax, speed0);
    if (!gusty && speed0 < 18.0f)
        return; // (the weakest tree needs about 18 m/s to have any chance)
    const float soak = clamp01(weather.groundAt(centre).storage / 20.0f);
    // Falling things this pass (so one doesn't change the list we're reading).
    struct Fall {
        size_t index;
        glm::vec2 dir;
        bool uprooted;
    };
    std::vector<Fall> falls;
    for (size_t i = 0; i < b.items.size(); ++i) {
        const Candidate& k = b.items[i];
        if (!standing(k))
            continue;
        ++m_stats.checked;
        glm::vec2 v = blockWind;
        if (gusty) {
            v = glm::vec2(0.0f);
            const glm::vec3 local = weather.windAt(k.base + glm::vec3(0, 10, 0));
            v = glm::vec2(local.x, local.z);
            for (const ForcedGust& g : m_gusts) {
                const float d = glm::length(glm::vec2(k.base.x, k.base.z) - g.centre);
                if (d < g.radius)
                    v += g.dir * (g.speed * (1.0f - (d / g.radius) * (d / g.radius)));
            }
            v += m_tornado->windAt(glm::vec2(k.base.x, k.base.z));
        }
        const float speed = glm::length(v) / k.strength;
        const float chance = k.kind == DownKind::Pole ? poleFailChance(speed, dtb) : treeFailChance(speed, dtb, soak);
        if (chance <= 0.0f || unit() >= chance)
            continue;
        // Down it goes: with the wind, give or take.
        const glm::vec2 with = glm::length(v) > 0.1f ? glm::normalize(v) : glm::vec2(1.0f, 0.0f);
        const glm::vec2 dir = rotate(with, (unit() - 0.5f) * (k.kind == DownKind::Pole ? 0.5f : 1.1f));
        const bool uprooted = k.kind != DownKind::Pole && unit() < 0.15f + 0.6f * soak;
        falls.push_back({i, dir, uprooted});
    }
    for (const Fall& f : falls) {
        const Candidate k = b.items[f.index];
        if (k.kind == DownKind::Pole)
            fallPole(k.site, f.dir);
        else if (standing(k))
            fall(k, f.dir, f.uprooted);
    }
}

void StormDamage::applyTrack(BlockCache& b)
{
    const TornadoSystem& tor = *m_tornado;
    const size_t events = m_events.size();
    for (size_t i = 0; i < b.items.size(); ++i) {
        const Candidate k = b.items[i];
        if (!standing(k))
            continue;
        const glm::vec2 p(k.base.x, k.base.z);
        float seconds = 0.0f;
        const float peak = tor.trackPeakAt(p, 25.0f * k.strength, &seconds);
        if (peak < 25.0f || seconds <= 0.0f)
            continue;
        const float speed = peak / k.strength;
        const float chance = k.kind == DownKind::Pole ? poleFailChance(speed, seconds) : treeFailChance(speed, seconds);
        if (unit() >= chance)
            continue;
        // Which way: the vortex's wind where it was strongest (round the track, toward its left as it passed).
        glm::vec2 dir(1.0f, 0.0f);
        float best = 1e9f;
        for (const TrackStep& st : tor.track()) {
            const glm::vec2 mid = (st.a + st.b) * 0.5f;
            const float d = glm::length(p - mid);
            if (d < best) {
                best = d;
                Tornado t;
                t.pos = mid;
                t.vel = st.vel;
                t.vmax = st.vmax;
                t.coreRadius = st.coreRadius;
                t.damageRadius = st.radius;
                t.age = 60.0f;
                t.life = 300.0f;
                const glm::vec2 v = t.windAt(p);
                if (glm::length(v) > 0.1f)
                    dir = glm::normalize(v);
            }
        }
        if (k.kind == DownKind::Pole) {
            fallPole(k.site, dir);
        } else {
            fall(k, dir, unit() < 0.3f);
        }
    }
    // It all came down while nobody was here: lying where it fell, nothing heard.
    m_loading = true;
    for (Downed& d : m_downed)
        if (!d.landed && d.since <= 0.0f) {
            d.restChecked = true;
            land(d);
        }
    m_loading = false;
    m_events.resize(events);
    makeJobs();
}

void StormDamage::fall(const Candidate& c, glm::vec2 dir, bool uprooted)
{
    Downed d;
    d.id = m_nextId++;
    d.kind = c.kind;
    d.key = c.key;
    d.base = c.base;
    d.dir = glm::length(dir) > 1e-3f ? glm::normalize(dir) : glm::vec2(1.0f, 0.0f);
    d.height = c.height;
    d.radius = c.radius;
    d.uprooted = uprooted;
    d.seed = c.seed;
    d.size = c.size;
    d.species = c.species;
    d.variant = c.variant;
    d.scale = c.scale;
    d.yaw = c.yaw;
    d.transformer = c.transformer;
    d.along = c.along;
    if (c.kind == DownKind::Pole) {
        d.pivot = 0.0f; // snapped at the ground line (rot there first)
        d.rest = 1.53f;
    } else {
        // A snapped trunk breaks a few metres up; an uprooted tree goes over at its foot.
        d.pivot = uprooted ? 0.0f : std::min(1.4f + unit() * 3.0f, c.height * 0.35f);
        d.rest = 1.47f + 0.06f * unit(); // propped a little on its crown
    }
    d.angle = 0.05f;
    d.spin = 0.15f + 0.2f * unit();
    setFelled(c.kind == DownKind::Pole ? FelledKind::Pole : FelledKind::Tree, c.key, true);
    if (c.kind == DownKind::WildTree && c.spot >= 0)
        trees::markFelled(c.bx, c.bz, c.spot); // the woods' own list too (their windthrow leaves it be)
    // The chunk drops its standing copy (street trees and poles are baked in;
    // wild trees only for their trunk's collision).
    rebuildAround(c.base, 2.0f);
    m_events.push_back({c.kind == DownKind::Pole ? StormEvent::Kind::PoleSnaps : StormEvent::Kind::TreeCrack, d.foot(),
                        c.height / 10.0f, d.id});
    m_downed.push_back(d);
}

void StormDamage::fallPole(const PoleSite& site, glm::vec2 dir)
{
    if (!standing(DownKind::Pole, site.id))
        return;
    Candidate c{};
    c.kind = DownKind::Pole;
    c.key = site.id;
    c.base = site.base;
    c.height = kPoleHeight;
    c.radius = 0.16f;
    c.strength = 1.0f;
    c.transformer = site.transformer;
    c.along = site.along;
    c.site = site;
    fall(c, dir, false);
    downPoleSpans(m_downed.back());
}

bool StormDamage::findPole(uint64_t id, const glm::vec3& near, PoleSite& out)
{
    const World& w = *m_world;
    const int bx = w.blockX(near.x), bz = w.blockZ(near.z);
    std::vector<PoleSite> poles;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            poles.clear();
            polesForBlock(w, bx + dx, bz + dz, poles);
            for (const PoleSite& p : poles)
                if (p.id == id) {
                    out = p;
                    return true;
                }
        }
    return false;
}

bool StormDamage::findCandidate(DownKind kind, uint64_t key, const glm::vec3& near, Candidate& out)
{
    const World& w = *m_world;
    const int bx = w.blockX(near.x), bz = w.blockZ(near.z);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const BlockCache& b = block(bx + dx, bz + dz);
            for (const Candidate& c : b.items)
                if (c.kind == kind && c.key == key) {
                    out = c;
                    return true;
                }
        }
    return false;
}

void StormDamage::downSpan(const PoleSite& s, const glm::vec3& ground)
{
    if (!s.hasNext)
        return;
    for (const DownedSpan& sp : m_spans)
        if (sp.id == s.id)
            return;
    const World& w = *m_world;
    DownedSpan sp;
    sp.id = s.id;
    sp.a = s.base;
    sp.b = s.nextBase;
    sp.topA = s.top;
    sp.topB = s.nextTop;
    sp.along = s.along;
    sp.ground = ground;
    sp.arcIn = 0.2f + unit() * 0.6f;
    // The streets this stretch of line feeds: the blocks either side of the
    // road for a block's length each way (the line is cut here; everything
    // past it, to the next switch, goes dark).
    const glm::vec2 a(s.base.x, s.base.z), b(s.nextBase.x, s.nextBase.z);
    const glm::vec2 along2 = glm::normalize(b - a);
    const glm::vec2 across(-along2.y, along2.x);
    const float reachAcross = w.pitch() * 0.95f, reachAlong = w.pitch() * 0.5f;
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (float sa : {-1.0f, 1.0f})
        for (float sc : {-1.0f, 1.0f}) {
            const glm::vec2 p = (sa < 0.0f ? a : b) + along2 * (sa * reachAlong) + across * (sc * reachAcross);
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
    sp.outMin = lo;
    sp.outMax = hi;
    setFelled(FelledKind::Span, s.id, true);
    rebuildAround((s.base + s.nextBase) * 0.5f, kPoleSpacing * 0.5f + 2.0f);
    m_events.push_back({StormEvent::Kind::WiresDown, ground, 1.0f, 0});
    m_events.push_back({StormEvent::Kind::PowerOut, (s.base + s.nextBase) * 0.5f, 1.0f, 0});
    m_spans.push_back(sp);
    ++m_outageVersion;
}

void StormDamage::downPoleSpans(const Downed& pole)
{
    PoleSite site;
    if (!findPole(pole.key, pole.base, site))
        return;
    // Its own span: the wires come down toward where it fell.
    const glm::vec3 fallen = pole.base + glm::vec3(pole.dir.x, 0.0f, pole.dir.y) * 3.0f;
    if (site.hasNext)
        downSpan(site, glm::mix(fallen, site.nextBase, 0.25f));
    // The span coming in from the pole before.
    PoleSite prev;
    if (site.hasPrev && findPole(site.prevId, site.base - site.along * kPoleSpacing, prev))
        downSpan(prev, glm::mix(prev.base, fallen, 0.75f));
}

void StormDamage::spansHitBy(const Downed d)
{
    // The fallen trunk on the ground (2D), from its foot to its top.
    const glm::vec2 foot(d.foot().x, d.foot().z);
    const float len = d.height - d.pivot;
    const glm::vec2 tip = foot + d.dir * (len * std::sin(d.rest));
    const World& w = *m_world;
    const int bx = w.blockX(foot.x), bz = w.blockZ(foot.y);
    std::vector<PoleSite> poles;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            poles.clear();
            polesForBlock(w, bx + dx, bz + dz, poles);
            for (const PoleSite& p : poles) {
                if (!p.hasNext || felled(FelledKind::Span, p.id))
                    continue;
                float t = 0.0f;
                const float gap = segmentDistance(foot, tip, glm::vec2(p.base.x, p.base.z), glm::vec2(p.nextBase.x, p.nextBase.z), t);
                if (gap > 1.2f)
                    continue;
                // Tall enough to reach the wires where it crosses them?
                const float out = len * std::sin(d.rest) * t;
                const float reach = std::sqrt(out * out + std::max(kWireHeight - d.pivot, 0.0f) * std::max(kWireHeight - d.pivot, 0.0f));
                if (len < reach * 0.92f)
                    continue;
                const glm::vec2 g = foot + (tip - foot) * t;
                downSpan(p, glm::vec3(g.x, groundAt(w, g), g.y));
                // A heavy trunk across the line can drag a pole over too.
                if (d.radius > 0.25f && unit() < 0.2f) {
                    const bool nearA = glm::length(g - glm::vec2(p.base.x, p.base.z)) < glm::length(g - glm::vec2(p.nextBase.x, p.nextBase.z));
                    PoleSite which = p;
                    if (!nearA && !findPole(p.nextId, p.nextBase, which))
                        continue;
                    fallPole(which, d.dir);
                }
            }
        }
}

void StormDamage::land(Downed& d)
{
    d.landed = true;
    d.angle = d.rest;
    d.spin = 0.0f;
    m_events.push_back({d.kind == DownKind::Pole ? StormEvent::Kind::PoleLands : StormEvent::Kind::TreeLands, d.top(),
                        d.height / 10.0f, d.id});
    // Across a road?
    const glm::vec3 a = d.foot(), b = d.top();
    const float len = glm::length(glm::vec2(b.x - a.x, b.z - a.z));
    d.onRoad = false;
    for (float s = 0.0f; s <= len; s += 1.5f) {
        const glm::vec2 p = glm::vec2(a.x, a.z) + d.dir * s;
        if (onRoad(p)) {
            d.onRoad = true;
            break;
        }
    }
    if (m_loading)
        return;
    const Downed me = d; // (what follows can add to m_downed, moving d)
    if (me.kind != DownKind::Pole)
        spansHitBy(me);
    // A pole going over can pull the next one with it, now and then.
    if (me.kind == DownKind::Pole && unit() < 0.25f) {
        PoleSite site, next;
        if (findPole(me.key, me.base, site) && site.hasNext && findPole(site.nextId, site.nextBase, next))
            fallPole(next, me.dir);
    }
}

void StormDamage::clearDowned(size_t i, bool leaveStump)
{
    Downed d = m_downed[i];
    m_downed.erase(m_downed.begin() + std::ptrdiff_t(i));
    m_events.push_back({StormEvent::Kind::Cleared, d.foot(), 1.0f, d.id});
    if (d.kind == DownKind::Pole) {
        setFelled(FelledKind::Pole, d.key, false); // a new pole goes up where it stood
        rebuildAround(d.base, 2.0f);
        return;
    }
    if (leaveStump) {
        // The tree is gone; its stump stays (street trees: the chunk already draws it).
        Stump s;
        s.kind = d.kind;
        s.key = d.key;
        s.base = d.base;
        s.radius = d.radius;
        s.height = d.uprooted ? 0.0f : std::max(d.pivot, 0.4f);
        m_stumps.push_back(s);
    } else {
        setFelled(FelledKind::Tree, d.key, false);
        rebuildAround(d.base, 2.0f);
    }
}

void StormDamage::restoreSpan(size_t i)
{
    DownedSpan sp = m_spans[i];
    m_spans.erase(m_spans.begin() + std::ptrdiff_t(i));
    setFelled(FelledKind::Span, sp.id, false);
    rebuildAround((sp.a + sp.b) * 0.5f, kPoleSpacing * 0.5f + 2.0f);
    // A pole down at either end goes back up with it (the crew sets a new one).
    for (size_t k = m_downed.size(); k-- > 0;) {
        const Downed& d = m_downed[k];
        if (d.kind != DownKind::Pole)
            continue;
        if (glm::length(d.base - sp.a) < 0.5f || glm::length(d.base - sp.b) < 0.5f) {
            // Only when its other span is up too (or it has none).
            bool otherDown = false;
            for (const DownedSpan& o : m_spans)
                if (glm::length(o.a - d.base) < 0.5f || glm::length(o.b - d.base) < 0.5f)
                    otherDown = true;
            if (!otherDown)
                clearDowned(k, false);
        }
    }
    m_events.push_back({StormEvent::Kind::PowerBack, (sp.a + sp.b) * 0.5f, 1.0f, 0});
    ++m_outageVersion;
}

void StormDamage::makeJobs()
{
    std::vector<StormJob> jobs;
    auto keep = [&](StormJob j) {
        for (const StormJob& o : m_jobs)
            if (o.kind == j.kind && o.target == j.target && o.span == j.span) {
                j.id = o.id;
                j.crewed = o.crewed;
            }
        if (j.id == 0)
            j.id = m_nextJob++;
        jobs.push_back(j);
    };
    for (const DownedSpan& sp : m_spans) {
        StormJob j;
        j.kind = sp.live ? StormJob::Kind::MakeSafe : StormJob::Kind::Restring;
        j.at = sp.ground;
        j.span = sp.id;
        j.road = true;
        keep(j);
    }
    for (const BlownTransformer& b : m_blown) {
        StormJob j;
        j.kind = StormJob::Kind::Transformer;
        j.at = glm::vec3(b.at.x, b.at.y, b.at.z);
        j.span = b.pole;
        j.road = true; // the bucket truck works from the street
        keep(j);
    }
    for (const Mess& m : m_messes) {
        StormJob j;
        j.kind = m.kind == Mess::Kind::Floodwater ? StormJob::Kind::PumpOut : StormJob::Kind::Manhole;
        j.at = m.at;
        j.target = m.id;
        j.road = true;
        keep(j);
    }
    for (const Downed& d : m_downed) {
        if (!d.landed || d.kind == DownKind::Pole)
            continue;
        if (d.kind == DownKind::WildTree && !d.onRoad)
            continue; // the woods keep their fallen trees
        StormJob j;
        j.kind = StormJob::Kind::CutTree;
        j.at = (d.foot() + d.top()) * 0.5f;
        j.road = d.onRoad;
        j.target = d.id;
        keep(j);
    }
    // Roads first, live wires before anything.
    std::stable_sort(jobs.begin(), jobs.end(), [](const StormJob& a, const StormJob& b) {
        auto rank = [](const StormJob& j) { return j.kind == StormJob::Kind::MakeSafe ? 0 : (j.road ? 1 : 2); };
        return rank(a) < rank(b);
    });
    m_jobs = std::move(jobs);
}

uint32_t StormDamage::reportMess(Mess::Kind kind, const glm::vec3& at, uint32_t key)
{
    for (const Mess& m : m_messes)
        if (m.kind == kind && (kind == Mess::Kind::ManholeOpen ? m.key == key : glm::length(glm::vec2(m.at.x - at.x, m.at.z - at.z)) < 60.0f))
            return m.id;
    Mess m;
    m.id = m_nextMess++;
    m.kind = kind;
    m.at = at;
    m.key = key;
    m_messes.push_back(m);
    makeJobs();
    return m.id;
}

bool StormDamage::crewedJobFor(uint32_t messId) const
{
    for (const StormJob& j : m_jobs)
        if ((j.kind == StormJob::Kind::PumpOut || j.kind == StormJob::Kind::Manhole) && j.target == messId)
            return j.crewed;
    return false;
}

void StormDamage::resolveMess(uint32_t messId)
{
    for (size_t i = 0; i < m_messes.size(); ++i)
        if (m_messes[i].id == messId) {
            clearMess(i);
            makeJobs();
            return;
        }
}

void StormDamage::clearMess(size_t i)
{
    m_events.push_back({StormEvent::Kind::Cleared, m_messes[i].at, 1.0f, 0});
    m_clearedMesses.push_back(m_messes[i]);
    m_messes.erase(m_messes.begin() + std::ptrdiff_t(i));
}

void StormDamage::setCrewed(uint32_t jobId, bool crewed)
{
    for (StormJob& j : m_jobs)
        if (j.id == jobId)
            j.crewed = crewed;
}

StormDamage::Mess* StormDamage::messById(uint32_t id)
{
    for (Mess& m : m_messes)
        if (m.id == id)
            return &m;
    return nullptr;
}

const StormJob* StormDamage::job(uint32_t jobId) const
{
    for (const StormJob& j : m_jobs)
        if (j.id == jobId)
            return &j;
    return nullptr;
}

Downed* StormDamage::downedById(uint32_t id)
{
    for (Downed& d : m_downed)
        if (d.id == id)
            return &d;
    return nullptr;
}

bool StormDamage::setWorked(uint32_t downedId, float worked)
{
    Downed* d = downedById(downedId);
    if (!d)
        return false;
    d->worked = std::clamp(worked, 0.0f, 1.0f);
    return true;
}

bool StormDamage::raisePole(uint32_t downedId, float angle)
{
    Downed* d = downedById(downedId);
    if (!d || d->kind != DownKind::Pole || !d->landed)
        return false;
    d->angle = std::clamp(angle, 0.0f, d->rest);
    return true;
}

bool StormDamage::finishJob(uint32_t jobId)
{
    for (const StormJob& j : m_jobs) {
        if (j.id != jobId)
            continue;
        switch (j.kind) {
        case StormJob::Kind::CutTree:
            for (size_t i = 0; i < m_downed.size(); ++i)
                if (m_downed[i].id == j.target) {
                    clearDowned(i, true);
                    break;
                }
            break;
        case StormJob::Kind::MakeSafe:
            for (DownedSpan& sp : m_spans)
                if (sp.id == j.span) {
                    sp.live = false;
                    m_events.push_back({StormEvent::Kind::Cleared, sp.ground, 1.0f, 0});
                }
            break;
        case StormJob::Kind::Restring:
            for (size_t i = 0; i < m_spans.size(); ++i)
                if (m_spans[i].id == j.span) {
                    restoreSpan(i);
                    break;
                }
            break;
        case StormJob::Kind::PumpOut:
        case StormJob::Kind::Manhole:
            for (size_t i = 0; i < m_messes.size(); ++i)
                if (m_messes[i].id == j.target) {
                    clearMess(i);
                    break;
                }
            break;
        case StormJob::Kind::Transformer:
            for (size_t i = 0; i < m_blown.size(); ++i)
                if (m_blown[i].pole == j.span) {
                    m_events.push_back({StormEvent::Kind::PowerBack, m_blown[i].at, 1.0f, 0});
                    m_blown.erase(m_blown.begin() + std::ptrdiff_t(i));
                    ++m_outageVersion;
                    break;
                }
            break;
        }
        makeJobs();
        return true;
    }
    return false;
}

std::vector<power::BlackoutZone> StormDamage::outages() const
{
    std::vector<power::BlackoutZone> out;
    out.reserve(m_spans.size());
    for (const DownedSpan& sp : m_spans)
        out.push_back({sp.outMin, sp.outMax, 1.0f});
    for (const BlownTransformer& b : m_blown)
        out.push_back({b.outMin, b.outMax, 1.0f});
    return out;
}

void StormDamage::step(float dt, const WeatherSystem& weather, const glm::vec3& focus, const glm::vec3& viewer)
{
    m_time += dt;
    m_tornado->enabled = enabled;
    m_tornado->step(dt, weather, clockHours);
    m_stats.checked = 0;
    for (ForcedGust& g : m_gusts)
        g.seconds -= dt;
    m_gusts.erase(std::remove_if(m_gusts.begin(), m_gusts.end(), [](const ForcedGust& g) { return g.seconds <= 0.0f; }), m_gusts.end());
    const World& w = *m_world;
    const size_t before = m_downed.size() + m_spans.size() * 7919;

    if (enabled) {
        // A new pass round the focus: every block within reach, nearest first.
        if (m_queue.empty()) {
            m_stats.windMax = 0.0f;
            const float pitch = w.pitch();
            const int r = int(std::ceil(kCheckRadius / pitch));
            const int cx = w.blockX(focus.x), cz = w.blockZ(focus.z);
            std::vector<std::pair<float, uint64_t>> order;
            for (int dz = -r; dz <= r; ++dz)
                for (int dx = -r; dx <= r; ++dx) {
                    const int bx = cx + dx, bz = cz + dz;
                    const glm::vec2 c = w.origin() + (glm::vec2(float(bx), float(bz)) + 0.5f) * pitch;
                    const float d = glm::length(c - glm::vec2(focus.x, focus.z));
                    if (d < kCheckRadius + pitch * 0.7f)
                        order.push_back({d, blockKey(bx, bz)});
                }
            std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
            for (const auto& [d, k] : order)
                m_queue.push_back(k); // (taken from the back: nearest first)
        }
        // A few blocks a step (a block's woods are a few hundred trees).
        for (int i = 0; i < 4 && !m_queue.empty(); ++i) {
            const uint64_t k = m_queue.back();
            m_queue.pop_back();
            const int bx = int(int32_t(uint32_t(k >> 32))), bz = int(int32_t(uint32_t(k & 0xffffffffu)));
            BlockCache& b = block(bx, bz);
            checkBlock(b, weather);
        }
        // Forget blocks left behind.
        for (auto it = m_blocks.begin(); it != m_blocks.end();) {
            if (m_time - it->second.usedAt > 30.0f)
                it = m_blocks.erase(it);
            else
                ++it;
        }
    }
    m_stats.blocksCached = m_blocks.size();
    m_stats.candidates = 0;
    for (const auto& [k, b] : m_blocks)
        m_stats.candidates += b.items.size();

    // Falling: a rigid pole tipping over about its foot (theta'' = 3g / 2L sin theta).
    for (size_t i = 0; i < m_downed.size(); ++i) {
        Downed& d = m_downed[i];
        d.since += dt;
        const bool far = glm::length(glm::vec2(d.base.x - viewer.x, d.base.z - viewer.z)) > kOutOfSight;
        d.outOfSight = far ? d.outOfSight + dt : 0.0f;
        if (d.landed)
            continue;
        const float len = std::max(d.height - d.pivot, 1.0f);
        d.spin += 1.5f * kGravity / len * std::sin(d.angle) * dt;
        d.angle += d.spin * dt;
        if (d.angle >= d.rest)
            land(d); // (may add more: d is not used after this)
    }

    // Live wires arc on the ground until they're made safe.
    for (DownedSpan& sp : m_spans) {
        sp.since += dt;
        const bool far = glm::length(glm::vec2(sp.ground.x - viewer.x, sp.ground.z - viewer.z)) > kOutOfSight;
        sp.outOfSight = far ? sp.outOfSight + dt : 0.0f;
        if (!sp.live)
            continue;
        sp.arcIn -= dt;
        if (sp.arcIn <= 0.0f) {
            m_events.push_back({StormEvent::Kind::Arc, sp.ground, 0.5f + unit(), 0});
            // Bursts: a few quick cracks, then quiet for a while.
            sp.arcIn = unit() < 0.6f ? 0.08f + 0.25f * unit() : 1.0f + 4.0f * unit();
        }
    }

    // Lightning: every ground flash the weather made this step.
    for (const Flash& f : weather.lightningStrikes())
        if (f.ground) {
            const bool near = enabled && glm::length(glm::vec2(f.pos.x - focus.x, f.pos.z - focus.z)) < kStrikeReach;
            strike(weather, f.pos, peakCurrentFor(unit()) * std::clamp(f.strength, 0.5f, 1.5f), near, f.seed);
        }
    // Old bolts go; burning trees burn out.
    m_strikes.erase(std::remove_if(m_strikes.begin(), m_strikes.end(),
                                   [&](const Strike& k) { return m_time - k.time > (k.fire ? k.burnFor : 2.0f); }),
                    m_strikes.end());

    // Nobody came: things are put right on their own, out of sight.
    auto crewed = [&](StormJob::Kind kind, uint32_t target, uint64_t span) {
        for (const StormJob& j : m_jobs)
            if (j.kind == kind && j.target == target && j.span == span)
                return j.crewed;
        return false;
    };
    for (size_t i = m_blown.size(); i-- > 0;) {
        BlownTransformer& b = m_blown[i];
        b.since += dt;
        const bool far = glm::length(glm::vec2(b.at.x - viewer.x, b.at.z - viewer.z)) > kOutOfSight;
        b.outOfSight = far ? b.outOfSight + dt : 0.0f;
        if (b.outOfSight >= transformerAfter && !crewed(StormJob::Kind::Transformer, 0, b.pole)) {
            m_events.push_back({StormEvent::Kind::PowerBack, b.at, 1.0f, 0});
            m_blown.erase(m_blown.begin() + std::ptrdiff_t(i));
            ++m_outageVersion;
            makeJobs();
        }
    }
    for (size_t i = m_messes.size(); i-- > 0;) {
        Mess& m = m_messes[i];
        m.since += dt;
        const bool far = glm::length(glm::vec2(m.at.x - viewer.x, m.at.z - viewer.z)) > kOutOfSight;
        m.outOfSight = far ? m.outOfSight + dt : 0.0f;
        const float after = m.kind == Mess::Kind::Floodwater ? pumpOutAfter : manholeAfter;
        if (m.outOfSight >= after && !crewedJobFor(m.id)) {
            clearMess(i);
            makeJobs();
        }
    }
    for (DownedSpan& sp : m_spans)
        if (sp.live && sp.since >= makeSafeAfter && !crewed(StormJob::Kind::MakeSafe, 0, sp.id)) {
            sp.live = false;
            m_events.push_back({StormEvent::Kind::Cleared, sp.ground, 1.0f, 0});
        }
    for (size_t i = m_spans.size(); i-- > 0;)
        if (!m_spans[i].live && m_spans[i].outOfSight >= restringAfter && !crewed(StormJob::Kind::Restring, 0, m_spans[i].id))
            restoreSpan(i);
    for (size_t i = m_downed.size(); i-- > 0;) {
        const Downed& d = m_downed[i];
        if (!d.landed || d.kind == DownKind::Pole || crewed(StormJob::Kind::CutTree, d.id, 0))
            continue;
        if (d.onRoad && d.outOfSight >= roadClearAfter)
            clearDowned(i, true);
        else if (!d.onRoad && d.kind == DownKind::StreetTree && d.outOfSight >= yardClearAfter)
            clearDowned(i, true);
    }
    // A pole with no wires down either side (or none at all) goes back up out of sight.
    for (size_t i = m_downed.size(); i-- > 0;) {
        const Downed& d = m_downed[i];
        if (d.kind != DownKind::Pole || !d.landed || d.outOfSight < restringAfter)
            continue;
        bool wired = false;
        for (const DownedSpan& sp : m_spans)
            if (glm::length(sp.a - d.base) < 0.5f || glm::length(sp.b - d.base) < 0.5f)
                wired = true;
        if (!wired)
            clearDowned(i, false);
    }

    const size_t after = m_downed.size() + m_spans.size() * 7919;
    bool liveChanged = false;
    for (const StormJob& j : m_jobs)
        if (j.kind == StormJob::Kind::MakeSafe)
            for (const DownedSpan& sp : m_spans)
                if (sp.id == j.span && !sp.live)
                    liveChanged = true;
    bool landedUnjobbed = false;
    for (const Downed& d : m_downed)
        if (d.landed && d.since < 0.5f)
            landedUnjobbed = true;
    if (after != before || liveChanged || landedUnjobbed)
        makeJobs();
}

void StormDamage::checkRests(const std::function<float(const Downed&)>& restAngle)
{
    for (Downed& d : m_downed) {
        if (d.restChecked)
            continue;
        if (d.landed) {
            d.restChecked = true;
            continue;
        }
        const float r = restAngle(d);
        if (std::isnan(r))
            continue; // the game can't tell yet: ask again next step
        d.restChecked = true;
        d.rest = std::clamp(r, std::max(0.35f, d.angle), d.rest);
    }
}

bool StormDamage::fellNearestTree(const glm::vec3& p, float reach, glm::vec2 dir)
{
    const World& w = *m_world;
    const int bx = w.blockX(p.x), bz = w.blockZ(p.z);
    const int r = int(std::ceil(reach / w.pitch()));
    const Candidate* best = nullptr;
    float bestD = reach;
    for (int dz = -r; dz <= r; ++dz)
        for (int dx = -r; dx <= r; ++dx) {
            const BlockCache& b = block(bx + dx, bz + dz);
            for (const Candidate& c : b.items) {
                if (c.kind == DownKind::Pole || !standing(c))
                    continue;
                const float d = glm::length(glm::vec2(c.base.x - p.x, c.base.z - p.z));
                if (d < bestD) {
                    bestD = d;
                    best = &c;
                }
            }
        }
    if (!best)
        return false;
    const Candidate c = *best;
    glm::vec2 v = dir;
    if (glm::length(v) < 1e-3f)
        v = glm::vec2(c.base.x - p.x, c.base.z - p.z);
    if (glm::length(v) < 1e-3f)
        v = {1.0f, 0.0f};
    fall(c, glm::normalize(v), false);
    return true;
}

bool StormDamage::fellNearestPole(const glm::vec3& p, float reach, glm::vec2 dir)
{
    const World& w = *m_world;
    const int bx = w.blockX(p.x), bz = w.blockZ(p.z);
    const int r = int(std::ceil(reach / w.pitch()));
    PoleSite best;
    bool found = false;
    float bestD = reach;
    for (int dz = -r; dz <= r; ++dz)
        for (int dx = -r; dx <= r; ++dx) {
            const BlockCache& b = block(bx + dx, bz + dz);
            for (const Candidate& c : b.items) {
                if (c.kind != DownKind::Pole || !standing(c.kind, c.key))
                    continue;
                const float d = glm::length(glm::vec2(c.base.x - p.x, c.base.z - p.z));
                if (d < bestD) {
                    bestD = d;
                    best = c.site;
                    found = true;
                }
            }
        }
    if (!found)
        return false;
    glm::vec2 v = dir;
    if (glm::length(v) < 1e-3f)
        v = glm::vec2(-best.toRoad.x, -best.toRoad.y); // away from the road, unless told
    fallPole(best, glm::normalize(v));
    return true;
}

void StormDamage::settle()
{
    for (size_t i = 0; i < m_downed.size(); ++i)
        if (!m_downed[i].landed)
            land(m_downed[i]);
    makeJobs();
}

void StormDamage::clear()
{
    for (const Downed& d : m_downed) {
        setFelled(d.kind == DownKind::Pole ? FelledKind::Pole : FelledKind::Tree, d.key, false);
        rebuildAround(d.base, 2.0f);
    }
    for (const DownedSpan& sp : m_spans) {
        setFelled(FelledKind::Span, sp.id, false);
        rebuildAround((sp.a + sp.b) * 0.5f, kPoleSpacing * 0.5f + 2.0f);
    }
    for (const Stump& s : m_stumps) {
        setFelled(FelledKind::Tree, s.key, false);
        rebuildAround(s.base, 2.0f);
    }
    if (!m_spans.empty())
        ++m_outageVersion;
    m_downed.clear();
    m_spans.clear();
    m_stumps.clear();
    m_jobs.clear();
    m_messes.clear();
    m_clearedMesses.clear();
    m_gusts.clear();
    m_queue.clear();
    m_events.clear();
    if (!m_blown.empty())
        ++m_outageVersion;
    m_blown.clear();
    m_strikes.clear();
    m_newStrikes.clear();
    m_tornado->clear();
}

void StormDamage::save(std::ostream& f) const
{
    m_tornado->save(f);
    for (const Downed& d : m_downed)
        f << "sdown " << int(d.kind) << ' ' << d.key << ' ' << d.base.x << ' ' << d.base.y << ' ' << d.base.z << ' ' << d.dir.x << ' '
          << d.dir.y << ' ' << d.pivot << ' ' << d.rest << ' ' << int(d.uprooted) << ' ' << d.since << '\n';
    for (const DownedSpan& sp : m_spans)
        f << "sspan " << sp.id << ' ' << sp.a.x << ' ' << sp.a.y << ' ' << sp.a.z << ' ' << sp.ground.x << ' ' << sp.ground.y << ' '
          << sp.ground.z << ' ' << int(sp.live) << ' ' << sp.since << '\n';
    for (const Stump& s : m_stumps)
        f << "sstump " << int(s.kind) << ' ' << s.key << ' ' << s.base.x << ' ' << s.base.y << ' ' << s.base.z << ' ' << s.radius << ' '
          << s.height << '\n';
    for (const Mess& m : m_messes)
        f << "smess " << int(m.kind) << ' ' << m.at.x << ' ' << m.at.y << ' ' << m.at.z << ' ' << m.key << ' ' << m.since << '\n';
    for (const BlownTransformer& b : m_blown)
        f << "sxfmr " << b.pole << ' ' << b.at.x << ' ' << b.at.y << ' ' << b.at.z << ' ' << b.outMin.x << ' ' << b.outMin.y << ' '
          << b.outMax.x << ' ' << b.outMax.y << ' ' << b.since << '\n';
}

bool StormDamage::loadLine(const std::string& line)
{
    if (m_tornado->loadLine(line))
        return true;
    std::istringstream in(line);
    std::string tag;
    in >> tag;
    if (tag == "smess") {
        int kind = 0;
        Mess m;
        if (in >> kind >> m.at.x >> m.at.y >> m.at.z >> m.key >> m.since) {
            m.kind = Mess::Kind(std::clamp(kind, 0, 1));
            m.id = m_nextMess++;
            m_messes.push_back(m);
            makeJobs();
        }
        return true;
    }
    if (tag == "sxfmr") {
        BlownTransformer b;
        if (in >> b.pole >> b.at.x >> b.at.y >> b.at.z >> b.outMin.x >> b.outMin.y >> b.outMax.x >> b.outMax.y >> b.since) {
            m_blown.push_back(b);
            ++m_outageVersion;
            makeJobs();
        }
        return true;
    }
    if (tag == "sdown") {
        int kind = 0, uprooted = 0;
        uint64_t key = 0;
        glm::vec3 base;
        glm::vec2 dir;
        float pivot = 0.0f, rest = 1.5f, since = 0.0f;
        if (!(in >> kind >> key >> base.x >> base.y >> base.z >> dir.x >> dir.y >> pivot >> rest >> uprooted >> since))
            return true;
        Candidate c{};
        if (!findCandidate(DownKind(kind), key, base, c))
            return true; // (the world changed under the save)
        const size_t events = m_events.size();
        fall(c, dir, uprooted != 0);
        Downed& d = m_downed.back();
        d.pivot = pivot;
        d.rest = rest;
        d.since = since;
        d.restChecked = true;
        m_loading = true;
        land(d);
        m_loading = false;
        m_events.resize(events); // (nothing heard: it fell long ago)
        makeJobs();
        return true;
    }
    if (tag == "sspan") {
        uint64_t id = 0;
        glm::vec3 a, ground;
        int live = 1;
        float since = 0.0f;
        if (!(in >> id >> a.x >> a.y >> a.z >> ground.x >> ground.y >> ground.z >> live >> since))
            return true;
        PoleSite site;
        if (!findPole(id, a, site))
            return true;
        const size_t events = m_events.size();
        downSpan(site, ground);
        m_events.resize(events);
        m_spans.back().live = live != 0;
        m_spans.back().since = since;
        makeJobs();
        return true;
    }
    if (tag == "sstump") {
        Stump s;
        int kind = 0;
        if (!(in >> kind >> s.key >> s.base.x >> s.base.y >> s.base.z >> s.radius >> s.height))
            return true;
        s.kind = DownKind(kind);
        setFelled(FelledKind::Tree, s.key, true);
        rebuildAround(s.base, 2.0f);
        m_stumps.push_back(s);
        return true;
    }
    return false;
}


// ---- Lightning (SD3) ----------------------------------------------------------

void StormDamage::gatherTargets(glm::vec3 p, float radius, std::vector<StrikeTarget>& out, std::vector<Candidate>& cands)
{
    const World& w = *m_world;
    const int bx0 = w.blockX(p.x - radius), bx1 = w.blockX(p.x + radius);
    const int bz0 = w.blockZ(p.z - radius), bz1 = w.blockZ(p.z + radius);
    std::vector<BuildingBox> boxes;
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            // The storm's own lists: trees and poles still standing.
            const BlockCache& b = block(bx, bz);
            for (const Candidate& c : b.items) {
                if (!standing(c) || glm::length(glm::vec2(c.base.x - p.x, c.base.z - p.z)) > radius)
                    continue;
                StrikeTarget t;
                t.kind = c.kind == DownKind::Pole ? StrikeKind::Pole : StrikeKind::Tree;
                t.top = c.base + glm::vec3(0.0f, c.height, 0.0f);
                t.height = c.height;
                t.key = uint64_t(cands.size()); // index into cands, swapped for the real key after the pick
                t.transformer = c.transformer;
                out.push_back(t);
                cands.push_back(c);
            }
            // The buildings: roofs, and towers with lightning rods.
            const BlockPlan plan = w.planBlock(bx, bz);
            for (const Lot& lot : plan.lots) {
                if (lot.utility || lot.fuel || lotRemoved(lot.seed))
                    continue;
                const glm::vec2 mid((lot.x0 + lot.x1) * 0.5f, (lot.z0 + lot.z1) * 0.5f);
                if (glm::length(mid - glm::vec2(p.x, p.z)) > radius + 30.0f)
                    continue;
                boxes.clear();
                buildingShape(lot, plan.density, boxes);
                if (boxes.empty())
                    continue;
                float top = 0.0f;
                glm::vec2 at = mid;
                for (const BuildingBox& bb : boxes)
                    if (bb.y1 > top) {
                        top = bb.y1;
                        at = (bb.min + bb.max) * 0.5f;
                    }
                const float ground = w.groundHeight(at);
                StrikeTarget t;
                // Anything over ~12 storeys has an air-terminal system: it takes the
                // strike and nothing comes of it. Houses and walk-ups can catch fire.
                t.kind = top > 40.0f ? StrikeKind::Tower : StrikeKind::Building;
                t.top = glm::vec3(at.x, ground + top, at.y);
                t.height = top;
                t.key = lot.seed;
                t.transformer = lot.house; // (houses: wood frame, burns more readily)
                out.push_back(t);
            }
        }
    if (extraTargets)
        extraTargets(p, radius, out);
}

Strike& StormDamage::strike(const WeatherSystem& weather, glm::vec3 p, float peakKA, bool near, uint32_t seed)
{
    const World& w = *m_world;
    Strike s;
    s.id = m_nextStrike++;
    s.seed = seed ? seed : uint32_t(unit() * 4294967040.0f) + 1u;
    s.peakKA = peakKA;
    s.strokes = strokesFor(unit());
    // Return strokes 30-90 ms apart (geometric mean ~60 ms).
    s.strokeAt[0] = 0.0f;
    for (int i = 1; i < s.strokes; ++i)
        s.strokeAt[i] = s.strokeAt[i - 1] + 0.025f + 0.07f * unit() * unit() + 0.02f * unit();
    s.time = m_time;
    s.near = near;
    s.ground = glm::vec3(p.x, w.groundHeight(glm::vec2(p.x, p.z)), p.z);
    s.at = s.ground;
    s.kind = s.ground.y < 0.5f && w.groundHeight(glm::vec2(p.x, p.z)) <= 0.05f ? StrikeKind::Water : StrikeKind::Ground;
    const float base = std::clamp(weather.at(s.ground).cloudBase, 400.0f, 2500.0f);
    s.cloud = s.ground + glm::vec3((unit() - 0.5f) * 0.6f * base, base, (unit() - 0.5f) * 0.6f * base);

    if (near) {
        std::vector<StrikeTarget> targets;
        std::vector<Candidate> cands;
        const float reach = attractiveRadius(320.0f, peakKA) + 20.0f; // as far as the tallest tower could pull it
        gatherTargets(s.ground, reach, targets, cands);
        const int pick = pickTarget(targets, s.ground, peakKA);
        if (pick >= 0) {
            const StrikeTarget& t = targets[size_t(pick)];
            s.kind = t.kind;
            s.at = t.top;
            s.ground = glm::vec3(t.top.x, t.top.y - t.height, t.top.z);
            s.key = t.key;
            const float hot = std::clamp(peakKA / 31.0f, 0.3f, 3.0f);
            const float soak = clamp01(weather.groundAt(s.ground).storage / 20.0f);
            if (t.kind == StrikeKind::Tree || t.kind == StrikeKind::Pole) {
                const Candidate c = cands[size_t(t.key)];
                s.key = c.key;
                if (t.kind == StrikeKind::Tree) {
                    // Sap boils, the bark blows off in a strip down the trunk; now and then
                    // the trunk bursts apart. Dry wood smoulders and burns, wet hardly ever.
                    if (unit() < std::min(0.08f + 0.06f * hot, 0.35f)) {
                        s.split = true;
                        glm::vec2 dir(unit() - 0.5f, unit() - 0.5f);
                        fall(c, glm::length(dir) > 1e-3f ? glm::normalize(dir) : glm::vec2(1.0f, 0.0f), false);
                    }
                    if (unit() < 0.10f * hot * (1.0f - 0.85f * soak) * (weather.at(s.ground).rainRate > 20.0f ? 0.4f : 1.0f)) {
                        s.fire = true;
                        s.burnFor = 90.0f + 210.0f * unit();
                    }
                } else {
                    // Surge arresters save most cans; a direct hit blows about half.
                    if (c.transformer && unit() < 0.5f + 0.1f * hot) {
                        s.transformer = true;
                        blowTransformer(c);
                    }
                    if (unit() < 0.06f * hot) { // the crossarm splinters and catches
                        s.fire = true;
                        s.burnFor = 40.0f + 60.0f * unit();
                    }
                }
            } else if (t.kind == StrikeKind::Building) {
                // A house is struck: wiring arcs in the attic, insulation and framing catch.
                // (US: ~4% of lightning-caused fires; a direct hit sets a wood-frame roof going
                // a good part of the time.) The simulation lights the building.
                const float chance = (t.transformer ? 0.30f : 0.12f) * hot * (1.0f - 0.4f * soak);
                s.fire = unit() < chance;
                s.burnFor = 0.0f; // the building's own fire burns (destruction/)
            }
        }
    }
    m_strikes.push_back(s);
    m_newStrikes.push_back(s);
    if (m_newStrikes.size() > 32)
        m_newStrikes.erase(m_newStrikes.begin());
    m_events.push_back({StormEvent::Kind::Strike, s.at, s.peakKA / 31.0f, s.id});
    return m_strikes.back();
}

const Strike& StormDamage::strikeAt(const WeatherSystem& weather, glm::vec3 p, float peakKA)
{
    return strike(weather, p, peakKA > 0.0f ? peakKA : peakCurrentFor(unit()), true, 0);
}

void StormDamage::blowTransformer(const Candidate& c)
{
    for (const BlownTransformer& b : m_blown)
        if (b.pole == c.key)
            return;
    BlownTransformer b;
    b.pole = c.key;
    b.at = c.base + glm::vec3(0.0f, c.height - 1.6f, 0.0f);
    // A can feeds the houses on its stretch of the secondary: about a block's
    // face either way of the pole, both sides of the street.
    const World& w = *m_world;
    const glm::vec2 along = glm::length(glm::vec2(c.along.x, c.along.z)) > 1e-3f ? glm::normalize(glm::vec2(c.along.x, c.along.z))
                                                                                     : glm::vec2(1.0f, 0.0f);
    const glm::vec2 across(-along.y, along.x), at(c.base.x, c.base.z);
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (float sa : {-1.0f, 1.0f})
        for (float sc : {-1.0f, 1.0f}) {
            const glm::vec2 q = at + along * (sa * w.pitch() * 0.35f) + across * (sc * w.pitch() * 0.6f);
            lo = glm::min(lo, q);
            hi = glm::max(hi, q);
        }
    b.outMin = lo;
    b.outMax = hi;
    m_blown.push_back(b);
    ++m_outageVersion;
    m_events.push_back({StormEvent::Kind::TransformerBlows, b.at, 1.0f, 0});
    m_events.push_back({StormEvent::Kind::PowerOut, b.at, 1.0f, 0});
    makeJobs();
}

} // namespace sandbox::weather
