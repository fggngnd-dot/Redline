#include "nuclear/Reactor.h"

#include "Random.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <istream>
#include <ostream>
#include <sstream>

namespace sandbox::nuclear {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kFullPowerMW = 600.0f;   // thermal: a small early reactor
constexpr float kOperatingSeconds = 3.15e7f; // a year at power before the scram
constexpr float kBoilJPerKg = 1.5e6f;    // latent heat at ~7 MPa
constexpr float kCoreWaterT = 12.0f;     // tonnes of water in the core region itself (0 = top of fuel, -12 = all uncovered)
constexpr float kFuelHeatCap = 6.0e6f;   // J/K, fuel + cladding
constexpr float kFuelLoss = 3.0e3f;      // W/K, steam and radiation carrying heat off uncovered fuel
constexpr float kZrJoules = 1.3e11f;     // all the cladding's zirconium burned (20 t x 6.5 MJ/kg)
constexpr float kZrH2Kg = 880.0f;        // hydrogen from all of it (0.044 kg per kg Zr)
constexpr float kPeakRelease = 2.5e10f;  // Bq/s at full core damage (dose-weighted mix; ~Fukushima's hourly peaks)
// Dose conversion: breathing the plume (adult, 3.3e-4 m3/s x ~7e-9 Sv/Bq for the
// iodine/caesium mix) plus its gamma shine; and fallout on the ground
// (Cs-137: 1 MBq/m2 ~ 2 uSv/h).
constexpr float kCloudSvPerBqS = 2.3e-12f;
constexpr float kGroundSvPerBqM2S = 5.6e-16f;
constexpr float kDepositionVelocity = 0.003f; // m/s, dry deposition of iodine/caesium aerosol
constexpr float kShineSvHM2 = 900.0f;    // the open core's direct shine: Sv/h x m2 (1 Sv/h at 30 m)

// Pasquill-Gifford class D (neutral, the commonest), Briggs' rural fits.
float sigmaY(float x) { return 0.08f * x / std::sqrt(1.0f + 0.0001f * x); }
float sigmaZ(float x) { return 0.06f * x / std::sqrt(1.0f + 0.0015f * x); }

// Air concentration (Bq/m3) at `at` from a release Q (Bq/s) at `src`, height h, in wind `wind`.
float plume(const glm::vec3& src, float h, float q, const glm::vec3& wind, const glm::vec3& at)
{
    if (q <= 0.0f)
        return 0.0f;
    glm::vec2 w(wind.x, wind.z);
    const float u = std::max(1.0f, glm::length(w));
    w /= std::max(1e-3f, glm::length(w));
    const glm::vec2 d(at.x - src.x, at.z - src.z);
    const float x = glm::dot(d, w);
    if (x < -30.0f)
        return 0.0f;
    const float xx = std::max(x, 30.0f); // in the building's wake, mixed through it
    const float y = d.x * -w.y + d.y * w.x;
    const float sy = sigmaY(xx), sz = sigmaZ(xx);
    const float z = std::max(0.0f, at.y - src.y) + 1.5f; // breathing height
    const float cross = std::exp(-0.5f * (y * y) / (sy * sy));
    if (cross < 1e-6f)
        return 0.0f;
    const float vert = std::exp(-0.5f * (z - h) * (z - h) / (sz * sz)) + std::exp(-0.5f * (z + h) * (z + h) / (sz * sz));
    return q / (2.0f * kPi * u * sy * sz) * cross * vert;
}

} // namespace

const char* eclName(Ecl e)
{
    switch (e) {
    case Ecl::None: return "none";
    case Ecl::UnusualEvent: return "Unusual Event";
    case Ecl::Alert: return "Alert";
    case Ecl::SiteAreaEmergency: return "Site Area Emergency";
    case Ecl::GeneralEmergency: return "General Emergency";
    }
    return "?";
}

const char* phaseName(Phase p)
{
    switch (p) {
    case Phase::Sealed: return "sealed";
    case Phase::Running: return "running";
    case Phase::OffsitePowerLost: return "offsite power lost";
    case Phase::StationBlackout: return "station blackout";
    case Phase::CoreUncovering: return "core uncovering";
    case Phase::CoreDamage: return "core damage";
    case Phase::Stabilised: return "stabilised";
    }
    return "?";
}

Reactor::Reactor(const World& world) : m_world(world), m_plant(plantLayout(world))
{
    m_gridOrigin = m_plant.unit0 - glm::vec2(float(kGrid) * kCell * 0.5f);
    m_ground.assign(size_t(kGrid * kGrid), 0.0f);
    Random r(hashOf(world.settings().seed, 0x0A0));
    m_boomAt = r.range(40.0f, 90.0f);
}

glm::vec3 Reactor::unit0Position() const { return {m_plant.unit0.x, m_plant.ground, m_plant.unit0.y}; }

void Reactor::advance(float reactorSeconds)
{
    const float keep = timeScale, sirens = m_sirens;
    const bool sounded[2] = {m_sirensDone[0], m_sirensDone[1]};
    timeScale = 1.0f;
    for (float t = 0.0f; t < reactorSeconds; t += 1.0f)
        step(1.0f, m_wind);
    timeScale = keep;
    // The siren run is real time: skipping doesn't use it up.
    m_sirens = (sounded[0] != m_sirensDone[0] || sounded[1] != m_sirensDone[1]) ? 180.0f : sirens;
    if (m_blastClock >= 0.0f)
        m_blastClock = -1.0f; // a blast skipped over isn't replayed
}

void Reactor::setPhase(Phase p)
{
    m_phase = p;
}

void Reactor::raise(Ecl e, const std::string& why)
{
    if (int(e) <= int(m_ecl))
        return;
    m_ecl = e;
    ReactorEvent ev{ReactorEvent::Kind::Classification, int(e), why, unit0Position()};
    m_events.push_back(ev);
    // The sirens: 3 minutes steady for the Site Area Emergency and again for the General Emergency.
    const int s = e == Ecl::SiteAreaEmergency ? 0 : e == Ecl::GeneralEmergency ? 1 : -1;
    if (s >= 0 && !m_sirensDone[s]) {
        m_sirensDone[s] = true;
        m_sirens = 180.0f;
        m_events.push_back({ReactorEvent::Kind::Sirens, int(e), "", unit0Position()});
    }
    if (e == Ecl::GeneralEmergency) {
        glm::vec2 w(m_wind.x, m_wind.z);
        m_evacDir = glm::length(w) > 0.1f ? glm::normalize(w) : glm::vec2(1.0f, 0.0f);
        // Wireless Emergency Alert: 90 characters, like the real ones.
        m_events.push_back({ReactorEvent::Kind::PhoneAlert, 0, "Emergency Alert: Kaskaw Point nuclear emergency. Evacuate 2 mi & 5 mi downwind now.",
                            unit0Position()});
    } else if (e == Ecl::SiteAreaEmergency) {
        m_events.push_back({ReactorEvent::Kind::PhoneAlert, 0, "Emergency Alert: Kaskaw Point nuclear plant emergency. Stay tuned to local news.",
                            unit0Position()});
    }
}

void Reactor::unseal()
{
    if (m_phase != Phase::Sealed)
        return;
    setPhase(Phase::Running);
    m_toLoop = 120.0f;
    m_events.push_back({ReactorEvent::Kind::Awake, 0, "Kaskaw Point Unit 0 has started itself up. Its control room is empty.", unit0Position()});
}

void Reactor::startAccident()
{
    if (int(m_phase) >= int(Phase::OffsitePowerLost))
        return;
    setPhase(Phase::OffsitePowerLost);
    m_clock = 0.0f;
    m_sinceScram = 0.0f;
    Random r(hashOf(m_seed++, 0x0A1));
    m_dieselsFor = r.range(300.0f, 900.0f);
    m_events.push_back({ReactorEvent::Kind::Scram, 0, "Unit 0 scrammed: offsite power lost. Emergency diesels running.", unit0Position()});
    raise(Ecl::UnusualEvent, "UNUSUAL EVENT at Kaskaw Point: Unit 0 has lost offsite power. No danger to the public.");
}

void Reactor::blast(const glm::vec3& centre, float radius, float strength)
{
    if (!m_plant.valid || strength < 6.0f)
        return;
    const glm::vec2 c(centre.x, centre.z);
    // Knocking out the switchyard cuts the plant off the grid.
    const glm::vec2 sy = glm::clamp(c, m_plant.switchyardMin, m_plant.switchyardMax);
    const bool switchyard = glm::length(sy - c) < radius;
    const glm::vec2 dz = glm::clamp(c, m_plant.diesel - m_plant.dieselHalf, m_plant.diesel + m_plant.dieselHalf);
    const bool diesels = glm::length(dz - c) < radius;
    if (m_phase == Phase::Running && switchyard)
        startAccident();
    if (m_phase == Phase::OffsitePowerLost && diesels)
        m_dieselsFor = std::min(m_dieselsFor, 1.0f);
}

void Reactor::inject(int who)
{
    if (int(m_phase) < int(Phase::StationBlackout) || m_phase == Phase::Stabilised || m_injecting)
        return;
    m_injecting = who;
    m_events.push_back({ReactorEvent::Kind::Injection, who,
                        who == 1 ? "Emergency cooling valve open: water is going back into Unit 0."
                                 : "Firefighters are pumping lake water into Unit 0.",
                        unit0Position()});
}

float Reactor::decayHeatMW() const
{
    if (int(m_phase) < int(Phase::OffsitePowerLost))
        return m_phase == Phase::Running ? kFullPowerMW : 0.0f;
    const float t = std::max(1.0f, m_sinceScram);
    // Way-Wigner: P/P0 = 0.066 (t^-0.2 - (t + T)^-0.2).
    return kFullPowerMW * 0.066f * (std::pow(t, -0.2f) - std::pow(t + kOperatingSeconds, -0.2f));
}

void Reactor::step(float dt, const glm::vec3& wind)
{
    if (!m_plant.valid)
        return;
    m_wind = wind;
    if (glm::length(glm::vec2(m_wind.x, m_wind.z)) < 0.5f)
        m_wind = glm::vec3(1.0f, 0.0f, 0.3f);
    m_sirens = std::max(0.0f, m_sirens - dt);
    const float sdt = dt * std::max(0.01f, timeScale);
    if (m_phase == Phase::Sealed)
        return;
    if (m_phase == Phase::Running) {
        if (m_toLoop > 0.0f) {
            m_toLoop -= sdt;
            if (m_toLoop <= 0.0f)
                startAccident();
        }
        return;
    }
    m_clock += sdt;
    m_sinceScram += sdt;
    const float pW = decayHeatMW() * 1.0e6f;

    if (m_phase == Phase::OffsitePowerLost) {
        m_dieselsFor -= sdt;
        if (m_dieselsFor <= 0.0f) {
            setPhase(Phase::StationBlackout);
            m_events.push_back({ReactorEvent::Kind::DieselsFailed, 0, "Unit 0's emergency diesels have failed: station blackout.", unit0Position()});
            raise(Ecl::Alert, "ALERT at Kaskaw Point: Unit 0 has lost all AC power. Nothing is cooling the reactor.");
        }
    } else {
        // No pumps: the decay heat boils the water away. Injection puts it back (~20 kg/s).
        m_water -= pW / kBoilJPerKg * sdt * 0.001f;
        if (m_injecting)
            m_water += 20.0f * sdt * 0.001f + pW / kBoilJPerKg * sdt * 0.001f * 0.6f;
        m_water = std::min(m_water, 40.0f);
        if (m_phase != Phase::Stabilised) {
            m_sboFor += sdt;
            if (m_sboFor > 900.0f)
                raise(Ecl::SiteAreaEmergency,
                      "SITE AREA EMERGENCY at Kaskaw Point: Unit 0 has been without cooling for 15 minutes. Sirens sounding near the plant.");
        }
        if (m_phase == Phase::StationBlackout && m_water < 0.0f) {
            setPhase(Phase::CoreUncovering);
            m_events.push_back({ReactorEvent::Kind::CoreUncovered, 0, "Unit 0's water level is below the top of the fuel.", unit0Position()});
            raise(Ecl::SiteAreaEmergency,
                  "SITE AREA EMERGENCY at Kaskaw Point: Unit 0's fuel is uncovered. Sirens sounding near the plant.");
        }
        // The fuel: covered, it sits at the water's boiling point; uncovered, it heats.
        const float u = std::clamp(-m_water / kCoreWaterT, 0.0f, 1.0f);
        float pOx = 0.0f;
        if (m_fuelT > 1200.0f && m_oxidised < 1.0f)
            pOx = 30.0e6f * std::min(1.0f, (m_fuelT - 1200.0f) / 300.0f) * (1.0f - m_oxidised) * std::max(u, 0.2f);
        if (u > 0.0f) {
            m_fuelT += (pW * u + pOx - kFuelLoss * (m_fuelT - 290.0f)) / kFuelHeatCap * sdt;
        } else {
            m_fuelT += (290.0f - m_fuelT) * std::min(1.0f, sdt * (m_injecting ? 0.01f : 0.05f));
            pOx = 0.0f;
        }
        m_fuelT = std::clamp(m_fuelT, 280.0f, 2900.0f);
        m_oxidised = std::min(1.0f, m_oxidised + pOx * sdt / kZrJoules);
        m_h2Vessel += pOx * sdt / kZrJoules * kZrH2Kg;
        if (m_fuelT > 1850.0f)
            m_damage = std::min(1.0f, m_damage + std::clamp((m_fuelT - 1850.0f) / 950.0f, 0.0f, 1.0f) * sdt / 3000.0f);
        if (m_fuelT > 1200.0f && m_phase == Phase::CoreUncovering) {
            setPhase(Phase::CoreDamage);
            m_damage = std::max(m_damage, 0.02f); // the gap release as the cladding bursts
            m_events.push_back({ReactorEvent::Kind::CoreDamage, 0, "Unit 0's fuel cladding has failed. Radioactivity is getting out.", unit0Position()});
            raise(Ecl::GeneralEmergency, "GENERAL EMERGENCY at Kaskaw Point: fuel damage at Unit 0. Evacuate within 2 miles and 5 miles downwind.");
        }
        // Hydrogen works its way out of the vessel into the reactor building, and finds a spark.
        if (m_h2Vessel > 0.0f && int(m_phase) >= int(Phase::CoreDamage)) {
            const float leak = m_h2Vessel * std::min(1.0f, sdt / 1800.0f);
            m_h2Vessel -= leak;
            if (!m_blown)
                m_h2Building += leak;
        }
        if (!m_blown && m_h2Building > m_boomAt) {
            m_blown = true;
            m_blastClock = m_clock;
            m_puff = 6.0f;
            m_h2Building = 0.0f;
            m_events.push_back({ReactorEvent::Kind::HydrogenExplosion, 0, "Hydrogen explosion: Unit 0's reactor building has been blown open.",
                                unit0Position() + glm::vec3(0.0f, m_plant.unit0H, 0.0f)});
        }
        // Stable again: water over the fuel, the fuel cooled.
        if (m_injecting && m_phase != Phase::Stabilised && m_water > 2.0f && m_fuelT < 400.0f) {
            setPhase(Phase::Stabilised);
            m_events.push_back({ReactorEvent::Kind::Stabilised, 0,
                                m_damage > 0.0f ? "Unit 0 is covered and cooling. The leak is easing; the fallout stays."
                                                : "Unit 0 is covered and cooling. No fuel was damaged.",
                                unit0Position()});
        }
    }
    // What gets out (real seconds).
    if (m_damage > 0.0f) {
        float q = kPeakRelease * (0.15f + 0.85f * m_damage) * (m_blown ? 2.5f : 1.0f) * (1.0f + m_puff);
        if (m_phase == Phase::Stabilised) {
            m_stableFor += dt;
            q *= 0.1f * std::exp(-m_stableFor / 600.0f); // covered: what's left leaks out and dwindles
        }
        m_release = q;
    } else {
        m_release = 0.0f;
    }
    m_puff *= std::exp(-dt / 90.0f);
    m_releasedTotal += m_release * dt;
    m_depositTimer += dt;
    if (m_depositTimer >= 2.0f) {
        deposit(m_depositTimer);
        m_depositTimer = 0.0f;
    }
}

void Reactor::deposit(float dt)
{
    if (m_release <= 0.0f)
        return;
    const glm::vec3 src = unit0Position();
    const float h = m_blown ? 15.0f : 30.0f;
    for (int z = 0; z < kGrid; ++z)
        for (int x = 0; x < kGrid; ++x) {
            const glm::vec2 c = m_gridOrigin + (glm::vec2(float(x), float(z)) + 0.5f) * kCell;
            const float chi = plume(src, h, m_release, m_wind, {c.x, m_plant.ground, c.y});
            if (chi > 0.0f)
                m_ground[size_t(z * kGrid + x)] += chi * kDepositionVelocity * dt;
        }
}

float Reactor::groundActivity(glm::vec2 p) const
{
    const glm::vec2 g = (p - m_gridOrigin) / kCell - 0.5f;
    const int x0 = int(std::floor(g.x)), z0 = int(std::floor(g.y));
    const float fx = g.x - float(x0), fz = g.y - float(z0);
    auto at = [&](int x, int z) {
        if (x < 0 || z < 0 || x >= kGrid || z >= kGrid)
            return 0.0f;
        return m_ground[size_t(z * kGrid + x)];
    };
    return (at(x0, z0) * (1 - fx) + at(x0 + 1, z0) * fx) * (1 - fz) + (at(x0, z0 + 1) * (1 - fx) + at(x0 + 1, z0 + 1) * fx) * fz;
}

float Reactor::doseRate(const glm::vec3& p) const
{
    float svs = 0.0f;
    if (m_release > 0.0f)
        svs += plume(unit0Position(), m_blown ? 15.0f : 30.0f, m_release, m_wind, p) * kCloudSvPerBqS;
    svs += groundActivity({p.x, p.z}) * kGroundSvPerBqM2S;
    float svh = svs * 3600.0f;
    // Straight from the damaged core: through the open roof once blown, through the walls (much less) before.
    if (m_damage > 0.0f) {
        const float r2 = std::max(25.0f, glm::dot(p - unit0Position(), p - unit0Position()));
        svh += kShineSvHM2 * std::min(1.0f, m_damage * 4.0f) * (m_blown ? 1.0f : 0.02f) / r2;
    }
    return svh + kBackground;
}

bool Reactor::inEvacuationZone(glm::vec2 p) const
{
    if (m_ecl != Ecl::GeneralEmergency)
        return false;
    const glm::vec2 d = p - m_plant.unit0;
    const float r = glm::length(d);
    if (r < evacuationRadius())
        return true;
    // The keyhole: the three 22.5-degree sectors downwind.
    return r < evacuationDownwind() && glm::dot(d / r, m_evacDir) > std::cos(33.75f * kPi / 180.0f);
}

std::vector<ReactorEvent> Reactor::takeEvents()
{
    std::vector<ReactorEvent> out;
    out.swap(m_events);
    return out;
}

void Reactor::save(std::ostream& out) const
{
    if (m_phase == Phase::Sealed)
        return;
    out << "reactor " << int(m_phase) << ' ' << int(m_ecl) << ' ' << m_clock << ' ' << m_sinceScram << ' ' << m_toLoop << ' ' << m_dieselsFor
        << ' ' << m_sboFor << ' ' << m_water << ' ' << m_fuelT << ' ' << m_damage << ' ' << m_oxidised << ' ' << m_h2Vessel << ' '
        << m_h2Building << ' ' << int(m_blown) << ' ' << m_injecting << ' ' << m_releasedTotal << ' ' << m_evacDir.x << ' ' << m_evacDir.y
        << ' ' << int(m_sirensDone[0]) << ' ' << int(m_sirensDone[1]) << ' ' << m_boomAt << ' ' << m_release << ' ' << m_puff << ' '
        << m_stableFor << ' ' << m_wind.x << ' ' << m_wind.y << ' ' << m_wind.z << ' ' << m_seed << '\n';
    // The fallout, cell by cell where there's any to speak of (1 kBq/m2).
    std::ostringstream cells;
    int n = 0;
    for (size_t i = 0; i < m_ground.size(); ++i)
        if (m_ground[i] > 1000.0f) {
            cells << ' ' << i << ':' << m_ground[i];
            ++n;
        }
    if (n)
        out << "fallout" << cells.str() << '\n';
}

bool Reactor::loadLine(const std::string& line)
{
    std::istringstream s(line);
    std::string what;
    s >> what;
    if (what == "reactor") {
        int phase = 0, ecl = 0, blown = 0, s0 = 0, s1 = 0;
        if (!(s >> phase >> ecl >> m_clock >> m_sinceScram >> m_toLoop >> m_dieselsFor >> m_sboFor >> m_water >> m_fuelT >> m_damage >>
              m_oxidised >> m_h2Vessel >> m_h2Building >> blown >> m_injecting >> m_releasedTotal >> m_evacDir.x >> m_evacDir.y >> s0 >> s1))
            return true;
        m_phase = Phase(std::clamp(phase, 0, int(Phase::Stabilised)));
        m_ecl = Ecl(std::clamp(ecl, 0, int(Ecl::GeneralEmergency)));
        m_blown = blown != 0;
        m_sirensDone[0] = s0 != 0;
        m_sirensDone[1] = s1 != 0;
        float boom = 0.0f, rel = 0.0f, puff = 0.0f, stable = 0.0f;
        glm::vec3 wind(0.0f);
        uint64_t seed = 0;
        if (s >> boom >> rel >> puff >> stable >> wind.x >> wind.y >> wind.z >> seed) { // (older saves end before these)
            m_boomAt = boom;
            m_release = rel;
            m_puff = puff;
            m_stableFor = stable;
            m_wind = wind;
            m_seed = seed;
        }
        return true;
    }
    if (what == "fallout") {
        std::string cell;
        while (s >> cell) {
            const size_t colon = cell.find(':');
            if (colon == std::string::npos)
                continue;
            const size_t i = size_t(std::stoul(cell.substr(0, colon)));
            if (i < m_ground.size())
                m_ground[i] = std::stof(cell.substr(colon + 1));
        }
        return true;
    }
    return false;
}

void Reactor::clear()
{
    m_phase = Phase::Sealed;
    m_ecl = Ecl::None;
    m_clock = -1.0f;
    m_sinceScram = m_sboFor = m_dieselsFor = 0.0f;
    m_toLoop = -1.0f;
    m_water = 40.0f;
    m_fuelT = 290.0f;
    m_damage = m_oxidised = m_h2Vessel = m_h2Building = 0.0f;
    m_blown = false;
    m_blastClock = -1.0f;
    m_injecting = 0;
    m_release = m_releasedTotal = m_puff = m_stableFor = 0.0f;
    m_sirens = 0.0f;
    m_sirensDone[0] = m_sirensDone[1] = false;
    m_depositTimer = 0.0f;
    std::fill(m_ground.begin(), m_ground.end(), 0.0f);
    m_events.clear();
}

} // namespace sandbox::nuclear
