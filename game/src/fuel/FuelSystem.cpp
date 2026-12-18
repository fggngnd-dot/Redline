#include "fuel/FuelSystem.h"

#include "Random.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <ostream>
#include <sstream>

namespace sandbox::fuel {

namespace {

constexpr float kSpillDepth = 0.003f;     // m: gasoline on concrete spreads ~3 mm thick
constexpr float kMaxPoolArea = 280.0f;    // m²: the forecourt's drains and kerbs keep it to this
constexpr float kBurnLitres = 0.074f;     // L/m²/s: 0.055 kg/m²/s at 0.74 kg/L
constexpr float kPoolKwPerM2 = 1680.0f;   // 0.055 kg/m²/s x 43.7 MJ/kg x 0.7 combustion efficiency
constexpr float kRadiantFraction = 0.25f; // gasoline: a smoky flame
constexpr float kPi = 3.14159265f;

float flameHeight(float kw, float diameter)
{
    // Heskestad: L = 0.235 Q^(2/5) - 1.02 D (Q in kW, metres).
    return std::max(0.6f, 0.235f * std::pow(std::max(kw, 1.0f), 0.4f) - 1.02f * diameter);
}

} // namespace

float Pool::area() const { return std::min(kMaxPoolArea, litres * 0.001f / kSpillDepth); }
float Pool::radius() const { return std::sqrt(area() / kPi); }
float Pool::flameHeight() const
{
    if (!burning)
        return 0.0f;
    const float a = area() * (1.0f - foam);
    return a < 0.05f ? 0.0f : fuel::flameHeight(kPoolKwPerM2 * a, 2.0f * std::sqrt(a / kPi));
}

FuelSystem::FuelSystem(const World& world) : m_world(world) {}

glm::vec3 FuelSystem::toWorld(const Station& s, const glm::vec3& local) const
{
    return forecourtToWorld(m_world, m_world.fuelSites()[size_t(s.site)], local);
}

glm::vec3 FuelSystem::toLocal(const Station& s, const glm::vec3& world) const
{
    return worldToForecourt(m_world, m_world.fuelSites()[size_t(s.site)], world);
}

int FuelSystem::siteNear(const glm::vec3& p, float margin) const
{
    const auto& sites = m_world.fuelSites();
    for (size_t i = 0; i < sites.size(); ++i)
        if (onForecourt(m_world, sites[i], p, margin))
            return int(i);
    return -1;
}

bool FuelSystem::wrecked(const Station& s) const
{
    if (s.alarm > 0 || s.kioskBurning || s.since < 60.0f)
        return false; // still burning (or only just out)
    for (const Pool& p : s.pools)
        if (p.flameHeight() > 0.0f)
            return false;
    for (const Cylinder& c : s.cylinders)
        if (c.venting && !c.gone)
            return false;
    bool hurt = s.canopyDown || s.kioskBurnt || s.bleve || s.bulk.gone;
    for (const Dispenser& d : s.dispensers)
        hurt |= d.broken || d.burnt;
    for (const Cylinder& c : s.cylinders)
        hurt |= c.gone;
    return hurt;
}

void FuelSystem::setRebuildStage(int site, int stage)
{
    if (site < 0)
        return;
    if (m_rebuild.size() <= size_t(site))
        m_rebuild.resize(size_t(site) + 1, -1);
    m_rebuild[size_t(site)] = int8_t(stage);
}

int FuelSystem::rebuildStage(int site) const
{
    return site >= 0 && size_t(site) < m_rebuild.size() ? m_rebuild[size_t(site)] : -1;
}

void FuelSystem::restore(int site)
{
    m_stations.erase(std::remove_if(m_stations.begin(), m_stations.end(), [&](const Station& s) { return s.site == site; }),
                     m_stations.end());
    setRebuildStage(site, -1);
}

Station& FuelSystem::station(int site)
{
    for (Station& s : m_stations)
        if (s.site == site)
            return s;
    Station s;
    s.site = site;
    s.layout = forecourtLayout(m_world.fuelSites()[size_t(site)]);
    s.dispensers.resize(s.layout.dispensers.size());
    // The cage's cylinders, where buildForecourt puts them. Some will rupture
    // if the fire gets them long enough; most just vent until they're empty.
    const glm::vec3 c = s.layout.propaneCage, h = s.layout.propaneHalf;
    for (int i = 0; i < s.layout.propaneCylinders; ++i) {
        Cylinder cy;
        const int shelf = i / 6, slot = i % 6;
        cy.local = {c.x - h.x + 0.15f + float(slot) * ((2.0f * h.x - 0.3f) / 5.0f), shelf == 0 ? 0.2f : 0.95f, c.z};
        Random r(hashOf(uint64_t(site), 311, uint64_t(i)));
        cy.fateAt = r.chance(0.4f) ? r.range(50.0f, 200.0f) : 1e9f;
        s.cylinders.push_back(cy);
    }
    Random r(hashOf(uint64_t(site), 313));
    s.bulk.kg = s.layout.bulkPropaneKg;
    s.bulk.fateAt = r.range(480.0f, 1200.0f); // 8-20 minutes of flame on the shell (Kingman: 19, Albert City: 8)
    s.bulk.gone = !s.layout.bulkTank;
    m_stations.push_back(std::move(s));
    return m_stations.back();
}

void FuelSystem::spill(Station& s, const glm::vec3& local, float litres, bool lit)
{
    if (litres <= 0.0f)
        return;
    Pool* into = nullptr;
    for (Pool& p : s.pools)
        if (glm::length(glm::vec2(p.centre.x - local.x, p.centre.z - local.z)) < p.radius() + 1.0f)
            into = &p;
    if (!into) {
        Pool p;
        p.centre = {local.x, 0.03f, local.z};
        s.pools.push_back(p);
        into = &s.pools.back();
    }
    into->litres += litres;
    if (lit && !into->burning) {
        into->burning = true;
        m_events.push_back({FuelEvent::Kind::Ignite, int(&s - m_stations.data()), toWorld(s, into->centre), into->area()});
    }
    s.since = 0.0f;
}

void FuelSystem::breakDispenser(Station& s, int i, bool lit, uint64_t salt)
{
    Dispenser& d = s.dispensers[size_t(i)];
    if (d.broken)
        return;
    d.broken = true;
    ++s.version;
    // The shear valve under it snaps shut ~85 % of the time: only what was in
    // the dispenser and its hoses comes out. Otherwise the pump keeps going.
    Random r(hashOf(uint64_t(s.site), 317, uint64_t(i), salt));
    const bool held = r.chance(0.85f);
    const glm::vec3 at = s.layout.dispensers[size_t(i)] + glm::vec3(r.range(-0.8f, 0.8f), 0.0f, r.range(-1.2f, 1.2f));
    spill(s, at, r.range(15.0f, 30.0f), lit);
    if (!held && !s.estop) {
        d.leak = 0.8f;
        if (s.estopIn < 0.0f)
            s.estopIn = r.range(15.0f, 45.0f); // the clerk sees it and hits the button
    }
    m_events.push_back({FuelEvent::Kind::PumpBroken, int(&s - m_stations.data()), toWorld(s, s.layout.dispensers[size_t(i)]),
                        held ? 1.0f : 0.0f});
    if (!held)
        m_events.push_back({FuelEvent::Kind::Leak, int(&s - m_stations.data()), toWorld(s, at), d.leak});
}

void FuelSystem::blast(const glm::vec3& centre, float radius, float strength)
{
    const int site = siteNear(centre, radius);
    if (site < 0)
        return;
    const FuelSite& fs = m_world.fuelSites()[size_t(site)];
    const ForecourtLayout L = forecourtLayout(fs);
    const glm::vec3 local = worldToForecourt(m_world, fs, centre);
    // Only wake the station if the blast reaches something.
    bool reaches = false;
    for (const glm::vec3& d : L.dispensers)
        reaches = reaches || glm::length(d - local) < radius * 0.6f;
    if (L.bulkTank && glm::length(L.bulkCentre - local) < radius * 0.6f)
        reaches = true;
    for (const Station& st : m_stations)
        if (st.site == site)
            reaches = true;
    if (!reaches)
        return;
    Station& s = station(site);
    for (size_t i = 0; i < s.dispensers.size(); ++i)
        if (glm::length(s.layout.dispensers[i] - local) < radius * 0.6f && strength > 4.0f)
            breakDispenser(s, int(i), true, m_seed++);
    for (Pool& p : s.pools)
        if (glm::length(p.centre - local) < radius + p.radius())
            if (!p.burning) {
                p.burning = true;
                m_events.push_back({FuelEvent::Kind::Ignite, int(&s - m_stations.data()), toWorld(s, p.centre), p.area()});
            }
    // A charge right on the bulk tank: it fails at once, and the release lights.
    if (!s.bulk.gone && L.bulkTank && glm::length(L.bulkCentre - local) < std::max(2.5f, radius * 0.25f) && strength >= 12.0f)
        bleve(s);
}

void FuelSystem::bulletHit(const glm::vec3& point, float damage)
{
    const int site = siteNear(point, 0.5f);
    if (site < 0)
        return;
    const FuelSite& fs = m_world.fuelSites()[size_t(site)];
    const ForecourtLayout L = forecourtLayout(fs);
    const glm::vec3 local = worldToForecourt(m_world, fs, point);
    // A dispenser: no spark, no explosion. A hole in the hydraulics drips.
    for (size_t i = 0; i < L.dispensers.size(); ++i) {
        const glm::vec3 d = local - L.dispensers[i];
        if (std::abs(d.x) < L.dispenserHalf.x + 0.1f && d.y > -0.1f && d.y < L.dispenserHalf.y * 2.0f + 0.1f &&
            std::abs(d.z) < L.dispenserHalf.z + 0.1f) {
            Station& s = station(site);
            s.dispensers[i].drip = std::min(0.06f, s.dispensers[i].drip + 0.02f);
            s.since = 0.0f;
            return;
        }
    }
    // A propane cylinder: the bullet goes through, the gas roars out (cold, unlit, unless there's fire about).
    if (glm::length(local - L.propaneCage) < 1.4f) {
        Station& s = station(site);
        Cylinder* best = nullptr;
        float bd = 0.45f;
        for (Cylinder& c : s.cylinders)
            if (!c.gone && c.fill > 0.0f && glm::length(c.local + glm::vec3(0.0f, 0.22f, 0.0f) - local) < bd) {
                bd = glm::length(c.local + glm::vec3(0.0f, 0.22f, 0.0f) - local);
                best = &c;
            }
        if (best && !best->venting) {
            best->venting = true;
            best->temp = std::min(best->temp, 40.0f); // punctured: it empties fast and cold
            m_events.push_back({FuelEvent::Kind::Venting, int(&s - m_stations.data()), toWorld(s, best->local), 0.5f});
        }
        return;
    }
    // The bulk tank: a rifle round can hole it. A jet of propane, no fire by itself.
    if (L.bulkTank && damage >= 25.0f && glm::length(local - L.bulkCentre) < L.bulkLength * 0.5f + 0.3f) {
        Station& s = station(site);
        if (!s.bulk.gone && !s.bulk.holed) {
            s.bulk.holed = true;
            s.bulk.venting = true;
            m_events.push_back({FuelEvent::Kind::Venting, int(&s - m_stations.data()), toWorld(s, L.bulkCentre), 2.0f});
        }
    }
}

void FuelSystem::carImpact(const glm::vec3& point, float speed)
{
    if (speed < 4.0f)
        return;
    const int site = siteNear(point, 1.0f);
    if (site < 0)
        return;
    const FuelSite& fs = m_world.fuelSites()[size_t(site)];
    const ForecourtLayout L = forecourtLayout(fs);
    const glm::vec3 local = worldToForecourt(m_world, fs, point);
    for (size_t i = 0; i < L.dispensers.size(); ++i)
        if (glm::length(glm::vec2(local.x - L.dispensers[i].x, local.z - L.dispensers[i].z)) < 1.7f) {
            Station& s = station(site);
            // Sparks from the crash light the spill now and then (a hot exhaust, a shorted wire).
            Random r(hashOf(uint64_t(site), 331, m_seed++));
            breakDispenser(s, int(i), r.chance(speed > 12.0f ? 0.45f : 0.2f), m_seed++);
            return;
        }
}

void FuelSystem::flameAt(const glm::vec3& point, float reach)
{
    const int site = siteNear(point, reach + 2.0f);
    if (site < 0)
        return;
    bool known = false;
    for (const Station& st : m_stations)
        known = known || st.site == site;
    const FuelSite& fs = m_world.fuelSites()[size_t(site)];
    const ForecourtLayout L = forecourtLayout(fs);
    const glm::vec3 local = worldToForecourt(m_world, fs, point);
    int nearPump = -1;
    for (size_t i = 0; i < L.dispensers.size(); ++i)
        if (glm::length(glm::vec2(local.x - L.dispensers[i].x, local.z - L.dispensers[i].z)) < reach + 1.5f)
            nearPump = int(i);
    // Right against the bulk tank's shell (a car burning under it), or the cylinder cage.
    const glm::vec3 alongTank(std::clamp(local.x, L.bulkCentre.x - L.bulkLength * 0.5f, L.bulkCentre.x + L.bulkLength * 0.5f), L.bulkCentre.y,
                              L.bulkCentre.z);
    const bool onTank = L.bulkTank && glm::length(glm::vec2(local.x - alongTank.x, local.z - alongTank.z)) < reach + L.bulkRadius + 0.5f;
    const bool onCage = glm::length(glm::vec2(local.x - L.propaneCage.x, local.z - L.propaneCage.z)) < reach + L.propaneHalf.x;
    if (!known && nearPump < 0 && !onTank && !onCage)
        return;
    Station& s = station(site);
    if (onTank && !s.bulk.gone)
        s.flameOnTank = 2.5f;
    if (onCage)
        s.flameOnCage = 2.5f;
    for (Pool& p : s.pools)
        if (!p.burning && glm::length(glm::vec2(p.centre.x - local.x, p.centre.z - local.z)) < p.radius() + reach) {
            p.burning = true;
            m_events.push_back({FuelEvent::Kind::Ignite, int(&s - m_stations.data()), toWorld(s, p.centre), p.area()});
        }
    // A car burning against a dispenser melts its hoses and panels in a minute or so.
    if (nearPump >= 0) {
        Dispenser& d = s.dispensers[size_t(nearPump)];
        d.exposure += 1.0f;
        if (d.exposure > 45.0f && !d.broken)
            breakDispenser(s, nearPump, true, m_seed++);
    }
}

int FuelSystem::pumpFireNear(const glm::vec3& point, float reach)
{
    const auto& sites = m_world.fuelSites();
    int best = -1;
    float bestD = reach;
    for (size_t i = 0; i < sites.size(); ++i) {
        const float d = glm::length(glm::vec2(point.x, point.z) - sites[i].centre) - std::max(sites[i].half.x, sites[i].half.y);
        if (d < bestD) {
            bestD = d;
            best = int(i);
        }
    }
    if (best < 0)
        return -1;
    Station& s = station(best);
    const glm::vec3 local = toLocal(s, point);
    int pump = 0;
    float pd = 1e9f;
    for (size_t i = 0; i < s.layout.dispensers.size(); ++i)
        if (!s.dispensers[i].broken && glm::length(s.layout.dispensers[i] - local) < pd) {
            pd = glm::length(s.layout.dispensers[i] - local);
            pump = int(i);
        }
    // The bad case: the shear valve stuck open, fuel pouring out and alight.
    Dispenser& d = s.dispensers[size_t(pump)];
    d.broken = true;
    d.leak = 0.8f;
    s.estopIn = 30.0f;
    spill(s, s.layout.dispensers[size_t(pump)] + glm::vec3(0.6f, 0.0f, 0.8f), 40.0f, true);
    ++s.version;
    m_events.push_back({FuelEvent::Kind::PumpBroken, int(&s - m_stations.data()), toWorld(s, s.layout.dispensers[size_t(pump)]), 0.0f});
    return best;
}

void FuelSystem::hose(int stationIndex, const glm::vec3& point, float dt)
{
    if (stationIndex < 0 || size_t(stationIndex) >= m_stations.size())
        return;
    Station& s = m_stations[size_t(stationIndex)];
    const glm::vec3 local = toLocal(s, point);
    const float sdt = dt * std::max(0.01f, timeScale);
    // Foam on the nearest burning pool (water alone would spread it).
    Pool* best = nullptr;
    float bd = 1e9f;
    for (Pool& p : s.pools)
        if (p.burning) {
            const float d = glm::length(glm::vec2(p.centre.x - local.x, p.centre.z - local.z)) - p.radius();
            if (d < bd) {
                bd = d;
                best = &p;
            }
        }
    if (best && bd < 10.0f)
        best->foam = std::min(1.0f, best->foam + sdt * 0.02f * 40.0f / std::max(40.0f, best->area()));
    // Cooling streams on the propane.
    if (s.layout.bulkTank && glm::length(local - s.layout.bulkCentre) < 9.0f)
        s.bulk.cooled = 4.0f;
    for (Cylinder& c : s.cylinders)
        if (glm::length(c.local - local) < 6.0f)
            c.temp = std::max(20.0f, c.temp - sdt * 1.5f);
}

float FuelSystem::stationHeat(const Station& s, const glm::vec3& local) const
{
    float q = 0.0f;
    for (const Pool& p : s.pools) {
        if (!p.burning)
            continue;
        const float a = p.area() * (1.0f - p.foam);
        if (a <= 0.05f)
            continue;
        const float kw = kPoolKwPerM2 * a;
        const float d = 2.0f * std::sqrt(a / kPi);
        const float h = flameHeight(kw, d);
        const float horiz = glm::length(glm::vec2(local.x - p.centre.x, local.z - p.centre.z));
        if (horiz < d * 0.5f + 0.3f && local.y < h) {
            q += 110.0f; // in the flames
            continue;
        }
        const glm::vec3 src = p.centre + glm::vec3(0.0f, h * 0.33f, 0.0f);
        const float r2 = std::max(1.0f, glm::dot(local - src, local - src));
        q += std::min(100.0f, kRadiantFraction * kw / (4.0f * kPi * r2));
    }
    for (const Cylinder& c : s.cylinders)
        if (c.lit && !c.gone) {
            const float r2 = std::max(0.25f, glm::dot(local - c.local, local - c.local));
            q += std::min(90.0f, 0.3f * 350.0f / (4.0f * kPi * r2));
        }
    if (s.layout.bulkTank && s.bulk.lit && !s.bulk.gone) {
        const glm::vec3 jet = s.layout.bulkCentre + glm::vec3(0.0f, s.layout.bulkRadius + 4.0f, 0.0f);
        const float r2 = std::max(1.0f, glm::dot(local - jet, local - jet));
        q += std::min(100.0f, 0.3f * 6000.0f / (4.0f * kPi * r2));
    }
    return std::min(q, 160.0f);
}

float FuelSystem::heatAt(const glm::vec3& p) const
{
    float q = 0.0f;
    for (const Station& s : m_stations) {
        const FuelSite& fs = m_world.fuelSites()[size_t(s.site)];
        if (glm::length(glm::vec2(p.x, p.z) - fs.centre) > 150.0f)
            continue;
        q += stationHeat(s, toLocal(s, p));
    }
    for (const Fireball& f : m_fireballs) {
        if (f.age > f.duration)
            continue;
        const float grow = std::min(1.0f, f.age / (f.duration * 0.25f));
        const float r = f.radius * (0.5f + 0.5f * grow);
        const glm::vec3 c = f.centre + glm::vec3(0.0f, f.rise() + r * 0.5f, 0.0f);
        const float d = glm::length(p - c);
        // Inside: ~300 kW/m². Outside: a surface emitting ~350 kW/m² seen at distance.
        q += d < r ? 300.0f : 350.0f * (r * r) / (d * d);
    }
    return q;
}

bool FuelSystem::burningSpillAt(const glm::vec3& p, float margin) const
{
    for (const Station& s : m_stations) {
        const glm::vec3 local = toLocal(s, p);
        for (const Pool& pool : s.pools)
            if (pool.burning && pool.foam < 0.9f &&
                glm::length(glm::vec2(local.x - pool.centre.x, local.z - pool.centre.z)) < pool.radius() + margin)
                return true;
    }
    return false;
}

void FuelSystem::rupture(Station& s, Cylinder& c)
{
    c.gone = true;
    c.venting = c.lit = false;
    ++s.version;
    const glm::vec3 at = toWorld(s, c.local + glm::vec3(0.0f, 0.25f, 0.0f));
    const float kg = std::max(0.5f, 9.0f * c.fill);
    Fireball f;
    f.centre = at;
    f.radius = 2.9f * std::cbrt(kg); // CCPS: diameter 5.8 m^(1/3)
    f.duration = 0.45f * std::cbrt(kg);
    m_fireballs.push_back(f);
    Random r(hashOf(uint64_t(s.site), 337, m_seed++));
    const float ang = r.range(0.0f, 6.2831853f);
    Flyer fl;
    fl.position = at;
    fl.velocity = glm::vec3(std::cos(ang) * r.range(8.0f, 22.0f), r.range(15.0f, 32.0f), std::sin(ang) * r.range(8.0f, 22.0f));
    fl.spin = glm::vec3(r.range(-12.0f, 12.0f), r.range(-6.0f, 6.0f), r.range(-12.0f, 12.0f));
    fl.cylinder = true;
    m_flyers.push_back(fl);
    m_blasts.push_back({at, 6.0f, 6.0f});
    m_events.push_back({FuelEvent::Kind::CylinderRocket, int(&s - m_stations.data()), at, f.radius});
    c.fill = 0.0f;
}

void FuelSystem::bleve(Station& s)
{
    if (s.bulk.gone)
        return;
    s.bulk.gone = true;
    s.bulk.venting = false;
    s.bleve = true;
    ++s.version;
    const float kg = std::max(50.0f, s.bulk.kg);
    const glm::vec3 at = toWorld(s, s.layout.bulkCentre);
    Fireball f;
    f.centre = at;
    f.radius = 2.9f * std::cbrt(kg);     // CCPS: the fireball's diameter is 5.8 m^(1/3) (~33 m radius for 1,500 kg)
    f.duration = 0.45f * std::cbrt(kg);
    m_fireballs.push_back(f);
    m_blasts.push_back({at, std::clamp(f.radius * 1.2f, 15.0f, 45.0f), 30.0f});
    m_events.push_back({FuelEvent::Kind::Bleve, int(&s - m_stations.data()), at, f.radius});
    // The tank comes apart: the heads rocket off along its axis, the shell tears into a few pieces.
    Random r(hashOf(uint64_t(s.site), 341));
    const glm::mat3 R = forecourtRotation(m_world.fuelSites()[size_t(s.site)]);
    for (int k = 0; k < 4; ++k) {
        Flyer fl;
        fl.position = at + glm::vec3(0.0f, 0.5f, 0.0f);
        const glm::vec3 axis = R * glm::vec3(k == 0 ? 1.0f : k == 1 ? -1.0f : r.range(-0.6f, 0.6f), 0.0f, k < 2 ? 0.0f : r.range(-1.0f, 1.0f));
        const float speed = k < 2 ? r.range(40.0f, 65.0f) : r.range(15.0f, 30.0f);
        fl.velocity = glm::normalize(axis + glm::vec3(0.0f, r.range(0.2f, 0.7f), 0.0f)) * speed;
        fl.spin = glm::vec3(r.range(-5.0f, 5.0f), r.range(-3.0f, 3.0f), r.range(-5.0f, 5.0f));
        fl.cylinder = false;
        m_flyers.push_back(fl);
    }
    // Everything on the forecourt: pumps torn off and alight, the canopy down, the kiosk burning.
    for (size_t i = 0; i < s.dispensers.size(); ++i)
        if (glm::length(s.layout.dispensers[i] - s.layout.bulkCentre) < f.radius * 1.5f)
            breakDispenser(s, int(i), true, 7);
    if (!s.canopyDown) {
        s.canopyDown = true;
        m_events.push_back({FuelEvent::Kind::CanopyDown, int(&s - m_stations.data()), toWorld(s, (s.layout.canopyMin + s.layout.canopyMax) * 0.5f), 1.0f});
    }
    s.kioskBurning = true;
    for (Cylinder& c : s.cylinders)
        if (!c.gone && c.fill > 0.1f && r.chance(0.5f))
            rupture(s, c);
}

void FuelSystem::stepStation(Station& s, float dt)
{
    const int si = int(&s - m_stations.data());
    s.since += dt;
    // The emergency stop.
    if (s.estopIn > 0.0f && !s.estop) {
        s.estopIn -= dt;
        if (s.estopIn <= 0.0f) {
            s.estop = true;
            m_events.push_back({FuelEvent::Kind::Shutoff, si, toWorld(s, s.layout.kioskDoor), 1.0f});
        }
    }
    // Fuel coming out.
    for (size_t i = 0; i < s.dispensers.size(); ++i) {
        Dispenser& d = s.dispensers[i];
        if (s.estop)
            d.leak = 0.0f;
        const float out = (d.leak + d.drip) * dt;
        if (out > 0.0f)
            spill(s, s.layout.dispensers[i] + glm::vec3(0.4f, 0.0f, 0.6f), out, false);
        d.drip = std::max(0.0f, d.drip - dt * 0.001f);
    }
    // Pools: burn down (or evaporate), foam blanket breaks up unless it's kept topped up.
    bool burning = false;
    float burningArea = 0.0f;
    for (size_t i = 0; i < s.pools.size();) {
        Pool& p = s.pools[i];
        const float a = p.area();
        if (p.litres * 0.001f / kSpillDepth > kMaxPoolArea)
            p.litres = kMaxPoolArea * kSpillDepth * 1000.0f; // the rest runs into the drains
        if (p.burning) {
            const float eff = a * (1.0f - p.foam);
            p.litres -= eff * kBurnLitres * dt;
            p.foam = std::max(0.0f, p.foam - dt * 0.004f);
            if (p.foam > 0.97f) {
                p.burning = false; // smothered
                p.foam = 1.0f;
            }
            burning = burning || p.burning;
            burningArea += p.burning ? eff : 0.0f;
        } else {
            p.litres -= a * 0.0015f * dt;
        }
        if (p.litres < 0.3f) {
            s.pools.erase(s.pools.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
    // Anything lit that a leak is running into keeps burning: a new spill at a burning pool joins it lit.
    for (size_t i = 0; i < s.dispensers.size(); ++i) {
        Dispenser& d = s.dispensers[i];
        const float q = stationHeat(s, s.layout.dispensers[i] + glm::vec3(0.0f, 1.0f, 0.0f));
        if (q > 60.0f) {
            d.exposure += dt;
            if (d.exposure > 90.0f && !d.burnt) {
                d.burnt = true;
                ++s.version;
                if (!d.broken)
                    breakDispenser(s, int(i), true, 2);
            }
        }
    }
    for (Pool& p : s.pools)
        if (!p.burning)
            for (const Pool& o : s.pools)
                if (o.burning && glm::length(glm::vec2(p.centre.x - o.centre.x, p.centre.z - o.centre.z)) < p.radius() + o.radius() + 0.5f) {
                    p.burning = true;
                    break;
                }
    // The canopy: steel over a big fire sags and falls in ~10 minutes.
    if (!s.canopyDown) {
        for (const Pool& p : s.pools) {
            if (!p.burning || p.centre.x < s.layout.canopyMin.x || p.centre.x > s.layout.canopyMax.x || p.centre.z < s.layout.canopyMin.z ||
                p.centre.z > s.layout.canopyMax.z)
                continue;
            const float a = p.area() * (1.0f - p.foam);
            const float h = flameHeight(kPoolKwPerM2 * a, 2.0f * std::sqrt(a / kPi));
            s.canopyHeat += dt * std::clamp((h - 2.5f) / 5.0f, 0.0f, 1.5f);
        }
        if (s.canopyHeat > 600.0f) {
            s.canopyDown = true;
            ++s.version;
            const glm::vec3 mid = toWorld(s, (s.layout.canopyMin + s.layout.canopyMax) * 0.5f);
            m_events.push_back({FuelEvent::Kind::CanopyDown, si, mid, 1.0f});
            m_blasts.push_back({mid - glm::vec3(0.0f, 4.0f, 0.0f), 8.0f, 3.0f});
        }
    }
    // The kiosk catches from the heat at its front.
    if (!s.kioskBurnt) {
        const float q = stationHeat(s, s.layout.kioskDoor + glm::vec3(0.0f, 1.5f, 0.3f));
        if (q > 15.0f)
            s.kioskHeat += dt;
        if (!s.kioskBurning && s.kioskHeat > 60.0f) {
            s.kioskBurning = true;
            ++s.version;
        }
        if (s.kioskBurning) {
            s.kioskHeat += dt;
            if (s.kioskHeat > 1500.0f) {
                s.kioskBurning = false;
                s.kioskBurnt = true;
                ++s.version;
            }
        }
    }
    // Propane cylinders in the cage.
    for (Cylinder& c : s.cylinders) {
        if (c.gone || c.fill <= 0.0f) {
            c.venting = c.lit = false;
            continue;
        }
        const float q = std::max(stationHeat(s, c.local + glm::vec3(0.0f, 0.25f, 0.0f)), s.flameOnCage > 0.0f ? 100.0f : 0.0f);
        c.temp += (q * 0.012f - (c.temp - 20.0f) * 0.004f) * dt;
        if (q > 60.0f)
            c.contact += dt;
        if (!c.venting && c.temp > 65.0f) {
            c.venting = true;
            m_events.push_back({FuelEvent::Kind::Venting, si, toWorld(s, c.local), 0.5f});
        }
        if (c.venting) {
            c.temp = std::min(c.temp, 72.0f); // boiling off through the valve holds it there
            c.fill -= dt * (c.temp < 60.0f ? 0.05f : 0.006f);
            const bool lit = q > 3.0f;
            if (lit && !c.lit)
                m_events.push_back({FuelEvent::Kind::JetFire, si, toWorld(s, c.local), 0.5f});
            c.lit = lit;
            if (c.fill <= 0.0f) {
                c.fill = 0.0f;
                c.venting = c.lit = false;
            }
        }
        if (c.contact > c.fateAt && c.fill > 0.1f)
            rupture(s, c);
    }
    // The bulk propane tank.
    if (s.layout.bulkTank && !s.bulk.gone) {
        BulkTank& b = s.bulk;
        const glm::vec3 c = s.layout.bulkCentre;
        float q = 0.0f;
        for (float e : {-0.4f, 0.0f, 0.4f})
            q = std::max(q, stationHeat(s, c + glm::vec3(e * s.layout.bulkLength, 0.0f, s.layout.bulkRadius)));
        // Fire right under it: a car burning against it, or its own leak alight.
        if (s.flameOnTank > 0.0f || (b.holed && b.lit))
            q = std::max(q, 100.0f);
        b.temp += (q * 0.004f - (b.temp - 20.0f) * 0.002f) * dt;
        if (b.cooled > 0.0f) {
            b.cooled -= dt;
            b.contact = std::max(0.0f, b.contact - dt * 1.5f); // water on the shell carries the heat off
            b.temp = std::max(20.0f, b.temp - dt * 0.5f);
        } else if (q > 60.0f) {
            b.contact += dt;           // flame impinging on the shell
        } else if (q > 20.0f) {
            b.contact += dt * 0.25f;   // radiant heat only: slower
        }
        if (!b.venting && b.temp > 55.0f) {
            b.venting = true;
            m_events.push_back({FuelEvent::Kind::Venting, si, toWorld(s, c), 2.0f});
        }
        if (b.venting) {
            b.kg = std::max(0.0f, b.kg - dt * (b.holed ? 2.0f : 0.9f));
            const bool lit = (q > 3.0f || b.lit) && b.kg > 0.0f;
            if (lit && !b.lit)
                m_events.push_back({FuelEvent::Kind::JetFire, si, toWorld(s, c + glm::vec3(0.0f, s.layout.bulkRadius, 0.0f)), 2.0f});
            b.lit = lit;
        }
        if (b.contact > b.fateAt && b.kg > 100.0f)
            bleve(s);
    }
    // Vent pipes: vapour pushed out of the buried tanks lights over a big fire.
    if (!s.ventsLit && s.burningFor > 240.0f && burningArea > 30.0f) {
        s.ventsLit = true;
        ++s.version;
    }
    if (s.ventsLit && !burning)
        s.ventsLit = false;

    bool jets = s.flameOnTank > 0.0f || s.flameOnCage > 0.0f || (s.layout.bulkTank && !s.bulk.gone && s.bulk.lit);
    for (const Cylinder& c : s.cylinders)
        jets = jets || c.lit;
    s.flameOnTank = std::max(0.0f, s.flameOnTank - dt);
    s.flameOnCage = std::max(0.0f, s.flameOnCage - dt);
    const bool alight = burning || jets || s.kioskBurning;
    if (alight) {
        s.burningFor += dt;
        s.everBurned = true;
    }
    const int before = s.alarm;
    int alarm = 0;
    if (alight) {
        alarm = burningArea >= 10.0f ? 2 : 1;
        if (s.canopyHeat > 300.0f || (s.layout.bulkTank && !s.bulk.gone && s.bulk.contact > 0.0f))
            alarm = 3;
        for (const Cylinder& c : s.cylinders)
            if (c.gone)
                alarm = std::max(alarm, 3);
        if (s.bleve)
            alarm = 4;
    }
    s.alarm = alarm;
    if (before > 0 && alarm == 0)
        m_events.push_back({FuelEvent::Kind::Out, si, toWorld(s, {0.0f, 0.0f, 0.0f}), 1.0f});
}

void FuelSystem::step(float dt)
{
    const float sdt = dt * std::max(0.01f, timeScale);
    for (Station& s : m_stations)
        stepStation(s, sdt);
    for (size_t i = 0; i < m_fireballs.size();) {
        m_fireballs[i].age += dt;
        if (m_fireballs[i].age > m_fireballs[i].duration + 30.0f) { // (its smoke hangs on)
            m_fireballs.erase(m_fireballs.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
    for (size_t i = 0; i < m_flyers.size();) {
        Flyer& f = m_flyers[i];
        f.age += dt;
        if (!f.landed) {
            f.velocity += glm::vec3(0.0f, -9.81f, 0.0f) * dt;
            f.velocity *= std::exp(-0.05f * dt);
            f.position += f.velocity * dt;
            const float ang = glm::length(f.spin);
            if (ang > 1e-3f)
                f.rotation = glm::normalize(glm::angleAxis(ang * dt, f.spin / ang) * f.rotation);
            const float ground = std::max(m_world.groundHeight({f.position.x, f.position.z}), forecourtGround(m_world) - 0.2f);
            if (f.position.y < ground + 0.15f) {
                f.position.y = ground + 0.15f;
                if (std::abs(f.velocity.y) < 3.0f) {
                    f.landed = true;
                    f.velocity = glm::vec3(0.0f);
                } else {
                    f.velocity = glm::vec3(f.velocity.x * 0.4f, -f.velocity.y * 0.25f, f.velocity.z * 0.4f);
                    f.spin *= 0.5f;
                }
            }
        }
        if (f.age > (f.cylinder ? 12.0f : 25.0f))
            f.burning = false;
        if (f.age > 600.0f) {
            m_flyers.erase(m_flyers.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
}

std::vector<FuelEvent> FuelSystem::takeEvents() { return std::exchange(m_events, {}); }
std::vector<FuelBlast> FuelSystem::takeBlasts() { return std::exchange(m_blasts, {}); }

std::vector<FuelFireSite> FuelSystem::fireSites() const
{
    std::vector<FuelFireSite> out;
    for (size_t i = 0; i < m_stations.size(); ++i) {
        const Station& s = m_stations[i];
        if (s.alarm <= 0 && !(s.bulk.venting && !s.bulk.gone))
            continue;
        const FuelSite& fs = m_world.fuelSites()[size_t(s.site)];
        FuelFireSite f;
        f.station = int(i);
        f.name = fs.name;
        f.centre = toWorld(s, {0.0f, 0.0f, 0.0f});
        f.halfSize = fs.half;
        f.alarm = std::max(1, s.alarm);
        f.burning = s.alarm > 0;
        f.bulkExposed = s.layout.bulkTank && !s.bulk.gone && s.bulk.contact > 0.0f;
        // Where the water goes: the bulk tank if the fire's on it (cool it first), else the biggest fire.
        const Pool* big = nullptr;
        for (const Pool& p : s.pools)
            if (p.burning && (!big || p.area() > big->area()))
                big = &p;
        f.hottest = f.bulkExposed ? toWorld(s, s.layout.bulkCentre)
                  : big ? toWorld(s, big->centre + glm::vec3(0.0f, 0.5f, 0.0f))
                        : toWorld(s, s.layout.propaneCage + glm::vec3(0.0f, 0.8f, 0.0f));
        out.push_back(f);
    }
    return out;
}

void FuelSystem::save(std::ostream& out) const
{
    for (const Station& s : m_stations) {
        uint32_t pumps = 0, cyl = 0;
        for (size_t i = 0; i < s.dispensers.size(); ++i)
            pumps |= (s.dispensers[i].burnt || s.dispensers[i].broken) ? (1u << i) : 0u;
        for (size_t i = 0; i < s.cylinders.size(); ++i)
            cyl |= (s.cylinders[i].gone || s.cylinders[i].fill <= 0.0f) ? (1u << i) : 0u;
        const bool damaged = pumps || cyl || s.canopyDown || s.kioskBurnt || s.kioskBurning || s.bleve;
        if (!damaged)
            continue;
        out << "fuel " << s.site << ' ' << pumps << ' ' << cyl << ' ' << int(s.canopyDown) << ' ' << int(s.kioskBurnt || s.kioskBurning)
            << ' ' << int(s.bleve) << '\n';
    }
}

bool FuelSystem::loadLine(const std::string& line)
{
    std::istringstream in(line);
    std::string tag;
    int site = -1, canopy = 0, kiosk = 0, bleveGone = 0;
    uint32_t pumps = 0, cyl = 0;
    if (!(in >> tag >> site >> pumps >> cyl >> canopy >> kiosk >> bleveGone) || tag != "fuel")
        return false;
    if (site < 0 || size_t(site) >= m_world.fuelSites().size())
        return false;
    Station& s = station(site);
    for (size_t i = 0; i < s.dispensers.size(); ++i)
        if (pumps & (1u << i))
            s.dispensers[i].broken = s.dispensers[i].burnt = true;
    for (size_t i = 0; i < s.cylinders.size(); ++i)
        if (cyl & (1u << i)) {
            s.cylinders[i].gone = true;
            s.cylinders[i].fill = 0.0f;
        }
    s.canopyDown = canopy != 0;
    s.kioskBurnt = kiosk != 0;
    s.bleve = bleveGone != 0;
    if (s.bleve)
        s.bulk.gone = true;
    s.estop = true;
    ++s.version;
    return true;
}

void FuelSystem::clear()
{
    m_stations.clear();
    m_events.clear();
    m_blasts.clear();
    m_fireballs.clear();
    m_flyers.clear();
    m_rebuild.clear();
}

} // namespace sandbox::fuel
