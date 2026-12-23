#include "weather/Tornadoes.h"

#include "World.h"
#include "weather/WeatherSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <ostream>
#include <sstream>

namespace sandbox::weather {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kMile = 1609.34f, kYard = 0.9144f;
// The radial decay outside the core: v ~ (R/r)^alpha. 0.5-0.7 fits Doppler-radar
// and damage surveys of real tornadoes far better than the classic 1/r.
constexpr float kAlpha = 0.6f;
constexpr float kEf0 = 29.0f;   // m/s: the lowest wind that counts as EF0 damage
constexpr float kStep = 25.0f;  // m between recorded track steps

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

glm::vec2 unitOr(glm::vec2 v, glm::vec2 fallback)
{
    const float l = glm::length(v);
    return l > 1e-3f ? v / l : fallback;
}

float cross2(glm::vec2 a, glm::vec2 b) { return a.x * b.y - a.y * b.x; }

float segmentDistance(glm::vec2 p, glm::vec2 a, glm::vec2 b)
{
    const glm::vec2 ab = b - a;
    const float l2 = glm::dot(ab, ab);
    const float t = l2 > 1e-6f ? std::clamp(glm::dot(p - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * t));
}

// Days before each month (not a leap year).
const int kMonthStart[13] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};

std::string clockText(float hour)
{
    hour = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
    int h = int(hour);
    int m = int((hour - float(h)) * 60.0f + 0.5f);
    // Warnings run to round five minutes, as the real ones do.
    m = (m + 4) / 5 * 5;
    if (m >= 60) {
        m -= 60;
        h = (h + 1) % 24;
    }
    const bool pm = h >= 12;
    const int h12 = h % 12 == 0 ? 12 : h % 12;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%d:%02d %s", h12, m, pm ? "PM" : "AM");
    return buf;
}

} // namespace

// ---- The EF scale and the record -----------------------------------------------------

EfRange efRange(int ef)
{
    // 3-second gusts: EF0 65-85 mph, EF1 86-110, EF2 111-135, EF3 136-165, EF4 166-200, EF5 over 200.
    static const EfRange k[] = {{29.1f, 38.0f}, {38.4f, 49.2f}, {49.6f, 60.4f}, {60.8f, 73.8f}, {74.2f, 89.4f}, {89.8f, 120.0f}};
    return k[std::clamp(ef, 0, 5)];
}

int efOf(float w)
{
    if (w < 29.0f)
        return -1;
    for (int ef = 5; ef >= 0; --ef)
        if (w >= efRange(ef).lo - 0.2f)
            return ef;
    return 0;
}

float efPathLength(int ef)
{
    static const float k[] = {1.14f, 3.2f, 7.13f, 18.8f, 28.6f, 16.4f}; // miles
    return k[std::clamp(ef, 0, 5)] * kMile;
}

float efPathWidth(int ef)
{
    static const float k[] = {43.0f, 89.0f, 148.0f, 360.0f, 682.0f, 600.0f}; // yards
    return k[std::clamp(ef, 0, 5)] * kYard;
}

float efShare(int ef)
{
    static const float k[] = {0.369f, 0.384f, 0.183f, 0.044f, 0.018f, 0.002f};
    return k[std::clamp(ef, 0, 5)];
}

// ---- One tornado ---------------------------------------------------------------------

float Tornado::strength() const
{
    const float t = life > 0.0f ? age / life : 1.0f;
    const float spinUp = smooth(0.0f, 22.0f, age);             // the funnel coming down, the debris cloud growing
    const float body = 0.62f + 0.38f * std::sin(kPi * std::clamp(t / 0.8f, 0.0f, 1.0f)); // peaks through the middle
    const float rope = 1.0f - 0.85f * smooth(0.78f, 1.0f, t);  // roping out: thin, then gone
    return spinUp * body * rope;
}

float Tornado::funnel() const
{
    const float t = life > 0.0f ? age / life : 1.0f;
    return smooth(0.0f, 25.0f, age + 6.0f) * (1.0f - smooth(0.95f, 1.0f, t));
}

float Tornado::spinAt(float r) const
{
    const float vrot = std::max(vmax - glm::length(vel), 8.0f);
    if (r < coreRadius)
        return vrot * r / std::max(coreRadius, 1.0f);
    return vrot * std::pow(coreRadius / r, kAlpha);
}

glm::vec2 Tornado::windAt(glm::vec2 p) const
{
    const glm::vec2 d = p - pos;
    const float r = glm::length(d);
    const float s = strength();
    if (r < 0.5f || s <= 0.0f)
        return vel * s;
    const float far = 8.0f * damageRadius;
    if (r > far)
        return glm::vec2(0.0f);
    const float vt = spinAt(r) * s * (1.0f - smooth(0.6f * far, far, r));
    // Counter-clockwise seen from above (x east, z south: north is -z).
    const glm::vec2 tangent(d.y / r, -d.x / r);
    // Near the ground friction slows the spin and the air spirals in: strongest
    // just outside the core, where the inflow jet meets it.
    const float inflow = 0.45f * vt * smooth(0.3f * coreRadius, 1.2f * coreRadius, r);
    return tangent * vt - (d / r) * inflow + vel * s;
}

float Tornado::liftAt(glm::vec2 p) const
{
    const float r = glm::length(p - pos);
    const float vrot = std::max(vmax - glm::length(vel), 8.0f);
    const float x = (r - coreRadius) / std::max(coreRadius, 1.0f);
    return strength() * 0.55f * vrot * std::exp(-x * x * 1.5f);
}

// ---- Warnings ------------------------------------------------------------------------

bool TornadoWarning::contains(glm::vec2 p) const
{
    float sign = 0.0f;
    for (int i = 0; i < 4; ++i) {
        const float c = cross2(corner[(i + 1) % 4] - corner[i], p - corner[i]);
        if (c == 0.0f)
            continue;
        if (sign == 0.0f)
            sign = c;
        else if ((c > 0.0f) != (sign > 0.0f))
            return false;
    }
    return true;
}

std::string TornadoWarning::alertText() const
{
    // The real WEA wording, 90 characters: "NWS: TORNADO WARNING in this area til 7:45 PM CDT. Take shelter now. Check media."
    return "NWDS: TORNADO WARNING in this area til " + clockText(untilHour) + " CDT. Take shelter now. Check media.";
}

std::string TornadoWarning::bulletin(const std::string& place) const
{
    std::string s = "The National Weather Disservice in Shy Town has issued a Tornado Warning for " + place + " until " +
                    clockText(untilHour) + ". ";
    if (observed)
        s += "At " + clockText(issuedHour) + ", a confirmed tornado was observed. HAZARD: Damaging tornado. SOURCE: Weather spotters "
             "confirmed tornado. IMPACT: Flying debris will be dangerous to those caught without shelter. Mobile homes will be "
             "damaged or destroyed. Damage to roofs, windows, and vehicles will occur. Tree damage is likely.";
    else
        s += "At " + clockText(issuedHour) + ", a severe thunderstorm capable of producing a tornado was located on radar. HAZARD: "
             "Tornado. SOURCE: Radar indicated rotation. IMPACT: Flying debris will be dangerous to those caught without shelter.";
    s += " PRECAUTIONARY/PREPAREDNESS ACTIONS: TAKE COVER NOW! Move to a basement or an interior room on the lowest floor of a "
         "sturdy building. Avoid windows. If you are outdoors, in a mobile home, or in a vehicle, move to the closest substantial "
         "shelter and protect yourself from flying debris.";
    return s;
}

// ---- The system ----------------------------------------------------------------------

TornadoSystem::TornadoSystem(std::shared_ptr<const World> world) : m_world(std::move(world)) { placeSirens(); }

TornadoSystem::~TornadoSystem() = default;

uint32_t TornadoSystem::rand()
{
    m_rng ^= m_rng << 13;
    m_rng ^= m_rng >> 7;
    m_rng ^= m_rng << 17;
    return uint32_t(m_rng >> 16);
}

int TornadoSystem::rollEf()
{
    float u = unit();
    for (int ef = 0; ef < 5; ++ef) {
        if (u < efShare(ef))
            return ef;
        u -= efShare(ef);
    }
    return 5;
}

void TornadoSystem::placeSirens()
{
    m_sirens.clear();
    if (!m_world)
        return;
    // Outdoor warning sirens over the built-up area, about one every 1.3 km
    // (each reaches ~1.6 km), on the nearest city block to each grid point.
    const World& w = *m_world;
    const int n = w.blocksPerSide();
    const int every = std::max(4, int(1300.0f / w.pitch()));
    for (int gz = every / 2; gz < n; gz += every)
        for (int gx = every / 2; gx < n; gx += every) {
            int found = -1;
            for (int r = 0; r <= every / 3 && found < 0; ++r)
                for (int dz = -r; dz <= r && found < 0; ++dz)
                    for (int dx = -r; dx <= r && found < 0; ++dx) {
                        const int bx = gx + dx, bz = gz + dz;
                        if (bx < 0 || bz < 0 || bx >= n || bz >= n || !w.isUrban(bx, bz))
                            continue;
                        found = bz * n + bx;
                    }
            if (found < 0)
                continue;
            const int bx = found % n, bz = found / n;
            Siren s;
            // On a pole at the block's corner, by the intersection.
            s.pos = w.blockMin(bx, bz) - glm::vec2(w.roadWidth() * 0.25f);
            s.ground = w.groundHeight(s.pos);
            // Zones: the city is split into a dozen or so zones (Chicago has 12), each set off as one.
            const int zoneSpan = every * 4;
            s.zone = (bz / zoneSpan) * 64 + (bx / zoneSpan);
            s.yaw = float(m_sirens.size()) * 1.7f;
            m_sirens.push_back(s);
        }
}

Tornado TornadoSystem::make(glm::vec2 p, int ef, glm::vec2 vel, uint32_t cell, float life)
{
    Tornado t;
    t.id = m_nextId++;
    t.cell = cell;
    t.seed = (uint64_t(rand()) << 32) | rand();
    t.pos = p;
    t.vel = vel;
    t.ground = m_world ? m_world->groundHeight(p) : 0.0f;
    t.ef = std::clamp(ef, 0, 5);
    const EfRange r = efRange(t.ef);
    t.vmax = r.lo + (r.hi - r.lo) * (0.15f + 0.7f * unit());
    // Width and path from the record, with the spread real ones have (log-normal).
    const float width = efPathWidth(t.ef) * std::exp(0.35f * (unit() + unit() - 1.0f));
    t.damageRadius = std::max(18.0f, width * 0.5f);
    const float speed = std::max(glm::length(vel), 4.0f);
    // Ground-relative EF0 edge: spin + motion = 29 m/s on the worst side.
    const float vrot = std::max(t.vmax - glm::length(vel), 8.0f);
    const float need = std::max(kEf0 - glm::length(vel), 8.0f);
    t.coreRadius = std::clamp(t.damageRadius * std::pow(std::min(need / vrot, 1.0f), 1.0f / kAlpha), 6.0f, t.damageRadius);
    if (life > 0.0f) {
        t.life = life;
    } else {
        // Long tracks are cut down to fit an island (and a player's patience): 0.6 km .. 14 km.
        const float path = std::clamp(efPathLength(t.ef) * 0.55f * std::exp(0.5f * (unit() + unit() - 1.0f)), 600.0f, 14000.0f);
        t.life = std::clamp(path / speed, 45.0f, 900.0f);
    }
    return t;
}

uint32_t TornadoSystem::warn(glm::vec2 p, glm::vec2 vel, uint32_t cell)
{
    TornadoWarning w;
    w.id = m_nextId++;
    w.cell = cell;
    const glm::vec2 d = unitOr(vel, glm::vec2(1.0f, 0.0f));
    const glm::vec2 side(-d.y, d.x);
    const float valid = 360.0f; // game seconds
    const float ahead = glm::length(vel) * valid + 2500.0f;
    const glm::vec2 back = p - d * 1500.0f, front = p + d * ahead;
    const float w0 = 1800.0f, w1 = 3600.0f; // half widths: it fans out ahead, as the storm's path gets less certain
    w.corner[0] = back - side * w0;
    w.corner[1] = back + side * w0;
    w.corner[2] = front + side * w1;
    w.corner[3] = front - side * w1;
    w.issued = m_time;
    w.expires = m_time + valid;
    w.issuedHour = m_hour;
    // The "til" time: the same span on the game's own clock (it runs faster than real time).
    w.untilHour = m_hour + valid * m_hoursPerSecond;
    m_warnings.push_back(w);
    m_events.push_back({TornadoEvent::Kind::Warning, w.id, glm::vec3(p.x, 0.0f, p.y), 1.0f});
    sirenZones(w, false);
    return w.id;
}

void TornadoSystem::sirenZones(const TornadoWarning& w, bool test)
{
    // Polygon warnings: only sirens inside it sound (Chicago sounds whole
    // zones; the zones a polygon touches go together).
    std::vector<int> zones;
    for (const Siren& s : m_sirens)
        if (w.contains(s.pos) && std::find(zones.begin(), zones.end(), s.zone) == zones.end())
            zones.push_back(s.zone);
    for (int z : zones)
        soundSirens(z, kSirenSeconds, test);
}

void TornadoSystem::soundSirens(int zone, float seconds, bool test)
{
    glm::vec2 at(0.0f);
    int n = 0;
    for (Siren& s : m_sirens)
        if (zone < 0 || s.zone == zone) {
            s.sounding = std::max(s.sounding, seconds);
            s.test = test;
            at += s.pos;
            ++n;
        }
    if (n > 0) {
        at /= float(n);
        m_events.push_back({TornadoEvent::Kind::SirensOn, uint32_t(zone), glm::vec3(at.x, 0.0f, at.y), test ? 0.0f : 1.0f});
    }
}

uint32_t TornadoSystem::spawn(glm::vec2 p, int ef, glm::vec2 vel, bool warnedAhead, float life)
{
    if (glm::length(vel) < 1.0f)
        vel = glm::vec2(13.0f, -4.0f); // east-north-east at 30 mph: the usual for Kaskaw
    uint32_t fresh = 0; // a warning issued just now, with the touchdown: it goes out as observed, no "upgrade"
    if (warnedAhead) {
        bool covered = false;
        for (const TornadoWarning& w : m_warnings)
            covered = covered || w.contains(p);
        if (!covered)
            fresh = warn(p - vel * 60.0f, vel);
    }
    Tornado t = make(p, ef, vel, 0, life);
    m_tornadoes.push_back(t);
    m_lastMark.push_back(p);
    m_events.push_back({TornadoEvent::Kind::Touchdown, t.id, glm::vec3(p.x, 0.0f, p.y), float(t.ef)});
    // Confirmed: the warning (or a new one) is now for an observed tornado.
    bool upgraded = false;
    for (TornadoWarning& w : m_warnings)
        if (w.contains(p)) {
            if (!w.observed && w.id != fresh)
                m_events.push_back({TornadoEvent::Kind::WarningUpgraded, w.id, glm::vec3(p.x, 0.0f, p.y), 1.0f});
            w.observed = true;
            upgraded = true;
            if (w.id != fresh)
                sirenZones(w, false); // sounded again
        }
    if (!upgraded) {
        warn(p, vel);
        m_warnings.back().observed = true;
    }
    return t.id;
}

std::vector<TornadoEvent> TornadoSystem::takeEvents() { return std::exchange(m_events, {}); }

glm::vec2 TornadoSystem::windAt(glm::vec2 p) const
{
    glm::vec2 v(0.0f);
    for (const Tornado& t : m_tornadoes)
        v += t.windAt(p);
    return v;
}

float TornadoSystem::trackPeakAt(glm::vec2 p, float threshold, float* seconds) const
{
    float peak = 0.0f, longest = 0.0f;
    for (const TrackStep& s : m_track) {
        const float d = segmentDistance(p, s.a, s.b);
        if (d > s.radius * 3.0f)
            continue;
        // The worst wind there: the spin at that distance plus the motion.
        Tornado t;
        t.vmax = s.vmax;
        t.coreRadius = s.coreRadius;
        t.vel = s.vel;
        const float speed = glm::length(s.vel);
        const float w = t.spinAt(std::max(d, 0.5f)) + speed;
        peak = std::max(peak, w);
        if (w > threshold) {
            // How far out the wind is above the threshold, and so how long it blew over p.
            float r = t.coreRadius;
            const float vrot = std::max(s.vmax - speed, 8.0f);
            if (threshold - speed > 1.0f)
                r = t.coreRadius * std::pow(std::max(vrot / (threshold - speed), 1.0f), 1.0f / kAlpha);
            const float chord = 2.0f * std::sqrt(std::max(r * r - d * d, 0.0f));
            longest = std::max(longest, chord / std::max(speed, 4.0f));
        }
    }
    if (seconds)
        *seconds = longest;
    return peak;
}

std::vector<const TornadoWarning*> TornadoSystem::warningsAt(glm::vec2 p) const
{
    std::vector<const TornadoWarning*> out;
    for (const TornadoWarning& w : m_warnings)
        if (w.contains(p))
            out.push_back(&w);
    return out;
}

const Siren* TornadoSystem::loudestSiren(glm::vec3 listener, float* distance) const
{
    const Siren* best = nullptr;
    float bestD = kSirenReach * 2.5f;
    for (const Siren& s : m_sirens) {
        if (s.sounding <= 0.0f)
            continue;
        const float d = glm::length(glm::vec3(s.pos.x, s.ground + 15.0f, s.pos.y) - listener);
        if (d < bestD) {
            bestD = d;
            best = &s;
        }
    }
    if (distance)
        *distance = bestD;
    return best;
}

void TornadoSystem::step(float dt, const WeatherSystem& weather, double clockHours)
{
    if (dt > 0.0f && m_time > 0.0f) {
        const double rate = (clockHours - m_clockHours) / double(dt);
        if (rate > 0.0 && rate < 1.0)
            m_hoursPerSecond = float(rate);
    }
    m_clockHours = clockHours;
    m_hour = float(std::fmod(clockHours, 24.0));
    if (!m_clockKnown) {
        // Warnings issued before the first step (a tornado put down at start-up) didn't know the time yet.
        m_clockKnown = true;
        for (TornadoWarning& w : m_warnings) {
            w.issuedHour = m_hour - (m_time - w.issued) * m_hoursPerSecond;
            w.untilHour = w.issuedHour + (w.expires - w.issued) * m_hoursPerSecond;
        }
    }
    m_time += dt;

    // The monthly test: first Tuesday of the month, 10 AM (day 1 is a Monday).
    {
        const int day = int(clockHours / 24.0);
        const int weekday = day % 7;
        const int doy = std::clamp(int(weather.dayOfYear()), 0, 364);
        int month = 0;
        while (month < 11 && doy >= kMonthStart[month + 1])
            ++month;
        const int dom = doy - kMonthStart[month] + 1;
        if (weekday == 1 && dom <= 7 && m_hour >= 10.0f && m_hour < 10.25f && m_lastTestDay != day) {
            m_lastTestDay = day;
            soundSirens(-1, 60.0f, true);
        }
    }

    if (enabled) {
        // Storms that show rotation get a warning; some of them put a tornado down.
        for (const Cell& c : weather.cells()) {
            if (c.kind != CellKind::Supercell)
                continue;
            auto it = std::find_if(m_cells.begin(), m_cells.end(), [&](const CellState& s) { return s.cell == c.id; });
            const bool rotating = c.severity > 0.65f && c.strength() > 0.45f;
            if (it == m_cells.end()) {
                if (!rotating)
                    continue;
                CellState s;
                s.cell = c.id;
                // Strong rotation is warned for at once; one in ten tornadoes comes with no warning
                // (rotation too small or fast for the radar), warned only once it's seen.
                const float sev = std::clamp((c.severity - 0.65f) / 0.35f, 0.0f, 1.0f);
                // A tornado already down under this storm (put there by hand, or loaded) is its tornado,
                // and a warning already out for this spot is its warning: no second alert, no second funnel.
                for (Tornado& t : m_tornadoes)
                    if (t.cell == 0 && glm::length(t.pos - c.pos) < 4000.0f) {
                        t.cell = c.id;
                        s.dropped = true;
                        s.willProduce = true;
                    }
                for (TornadoWarning& w : m_warnings)
                    if (w.cell == 0 && w.contains(c.pos)) {
                        w.cell = c.id;
                        s.warning = w.id;
                        s.warnedAt = w.issued;
                    }
                const bool surprise = unit() < 0.1f;
                if (s.dropped || s.warning != 0) {
                    // adopted above
                } else if (!surprise) {
                    s.warning = warn(c.pos, c.vel, c.id);
                    s.warnedAt = m_time;
                    s.willProduce = unit() < hitRate * (0.6f + 0.8f * sev);
                    s.dropAt = m_time + leadTime * (0.6f + 0.8f * unit());
                } else {
                    s.willProduce = unit() < 0.5f;
                    s.dropAt = m_time + 10.0f + 20.0f * unit();
                }
                m_cells.push_back(s);
                it = m_cells.end() - 1;
            }
            CellState& s = *it;
            if (s.willProduce && !s.dropped && m_time >= s.dropAt && c.strength() > 0.3f) {
                s.dropped = true;
                // On the storm's rear flank, right of its motion (the hook echo).
                spawnFromCell(c.updraft(), c, s.warning != 0);
            }
        }
        // Forget storms that are gone.
        m_cells.erase(std::remove_if(m_cells.begin(), m_cells.end(),
                                     [&](const CellState& s) {
                                         return std::none_of(weather.cells().begin(), weather.cells().end(),
                                                             [&](const Cell& c) { return c.id == s.cell; });
                                     }),
                      m_cells.end());
    }

    // Tornadoes run with their storm.
    for (size_t i = 0; i < m_tornadoes.size(); ++i) {
        Tornado& t = m_tornadoes[i];
        for (const Cell& c : weather.cells())
            if (c.id == t.cell && glm::length(c.vel) > 1.0f)
                t.vel = glm::mix(t.vel, c.vel, std::min(dt * 0.05f, 1.0f));
        // They wander a little about the storm's track (cycloidal loops round the mesocyclone).
        const float wob = std::sin(t.age * 0.21f + float(t.seed & 255u)) * 0.18f + std::sin(t.age * 0.07f + float((t.seed >> 8) & 255u)) * 0.12f;
        const glm::vec2 d = unitOr(t.vel, glm::vec2(1.0f, 0.0f));
        const glm::vec2 move = t.vel + glm::vec2(-d.y, d.x) * (wob * glm::length(t.vel));
        t.pos += move * dt;
        t.travelled += glm::length(move) * dt;
        t.age += dt;
        if (m_world)
            t.ground = m_world->groundHeight(t.pos);
        // Roping out, the funnel trails far behind aloft and leans over.
        t.lean = 0.25f + 1.0f * smooth(0.78f, 1.0f, t.age / t.life);
        // The damage track, a step every 25 m.
        glm::vec2& mark = m_lastMark[i];
        if (glm::length(t.pos - mark) >= kStep) {
            const float s = t.strength();
            TrackStep step;
            step.tornado = t.id;
            step.a = mark;
            step.b = t.pos;
            step.vmax = glm::length(t.vel) + std::max(t.vmax - glm::length(t.vel), 8.0f) * s;
            step.coreRadius = t.coreRadius;
            step.radius = t.damageRadius * std::sqrt(std::max(s, 0.05f));
            step.vel = t.vel;
            step.time = m_time;
            if (step.vmax > kEf0)
                m_track.push_back(step);
            mark = t.pos;
        }
    }
    for (size_t i = 0; i < m_tornadoes.size();) {
        const Tornado& t = m_tornadoes[i];
        const float h = m_world ? m_world->sizeMetres() * 0.5f + 2000.0f : 1e9f;
        if (t.age >= t.life || std::abs(t.pos.x) > h || std::abs(t.pos.y) > h) {
            m_events.push_back({TornadoEvent::Kind::Lifted, t.id, glm::vec3(t.pos.x, 0.0f, t.pos.y), float(t.ef)});
            m_tornadoes.erase(m_tornadoes.begin() + long(i));
            m_lastMark.erase(m_lastMark.begin() + long(i));
        } else {
            ++i;
        }
    }
    // An old track is forgotten after a couple of game days (the city has cleaned up by then).
    m_track.erase(std::remove_if(m_track.begin(), m_track.end(), [&](const TrackStep& s) { return m_time - s.time > 7200.0f; }),
                  m_track.end());

    // Warnings run out (early, once their storm is gone and no tornado is down).
    for (TornadoWarning& w : m_warnings) {
        const bool stormGone = w.cell != 0 && std::none_of(weather.cells().begin(), weather.cells().end(),
                                                           [&](const Cell& c) { return c.id == w.cell; });
        const bool tornadoInside = std::any_of(m_tornadoes.begin(), m_tornadoes.end(), [&](const Tornado& t) { return w.contains(t.pos); });
        if (stormGone && !tornadoInside)
            w.expires = std::min(w.expires, m_time);
        if (tornadoInside)
            w.expires = std::max(w.expires, m_time + 30.0f);
    }
    for (size_t i = 0; i < m_warnings.size();) {
        if (m_time >= m_warnings[i].expires) {
            const glm::vec2 c = (m_warnings[i].corner[0] + m_warnings[i].corner[2]) * 0.5f;
            m_events.push_back({TornadoEvent::Kind::WarningEnded, m_warnings[i].id, glm::vec3(c.x, 0.0f, c.y), 1.0f});
            m_warnings.erase(m_warnings.begin() + long(i));
        } else {
            ++i;
        }
    }

    // Sirens wind down at the end of their three minutes; their horns turn (about once every 9 s).
    for (Siren& s : m_sirens) {
        if (s.sounding <= 0.0f)
            continue;
        s.yaw += dt * 2.0f * kPi / 9.0f;
        s.sounding -= dt;
        if (s.sounding <= 0.0f) {
            s.sounding = 0.0f;
            m_events.push_back({TornadoEvent::Kind::SirensOff, uint32_t(s.zone), glm::vec3(s.pos.x, s.ground, s.pos.y), s.test ? 0.0f : 1.0f});
        }
    }
}

void TornadoSystem::spawnFromCell(glm::vec2 at, const Cell& c, bool warned)
{
    const int ef = std::min(rollEf() + (c.severity > 0.9f ? 1 : 0), 5);
    Tornado t = make(at, ef, glm::length(c.vel) > 1.0f ? c.vel : glm::vec2(13.0f, -4.0f), c.id, -1.0f);
    m_tornadoes.push_back(t);
    m_lastMark.push_back(at);
    m_events.push_back({TornadoEvent::Kind::Touchdown, t.id, glm::vec3(at.x, 0.0f, at.y), float(t.ef)});
    bool upgraded = false;
    for (TornadoWarning& w : m_warnings)
        if (w.cell == c.id || w.contains(at)) {
            if (!w.observed)
                m_events.push_back({TornadoEvent::Kind::WarningUpgraded, w.id, glm::vec3(at.x, 0.0f, at.y), 1.0f});
            w.observed = true;
            upgraded = true;
            sirenZones(w, false);
        }
    if (!upgraded) {
        // Nobody saw it coming: the warning goes out now, for a confirmed tornado.
        warn(at, t.vel, c.id);
        m_warnings.back().observed = true;
    }
    (void)warned;
}

void TornadoSystem::age(float seconds)
{
    for (Tornado& t : m_tornadoes) {
        t.age = std::min(t.age + seconds, t.life * 0.6f);
        t.lean = 0.25f;
    }
}

void TornadoSystem::clear()
{
    m_tornadoes.clear();
    m_warnings.clear();
    m_track.clear();
    m_cells.clear();
    m_events.clear();
    m_lastMark.clear();
    for (Siren& s : m_sirens)
        s.sounding = 0.0f;
    m_time = 0.0f;
}

void TornadoSystem::save(std::ostream& f) const
{
    f << "tstate " << m_time << ' ' << m_nextId << '\n';
    for (const Tornado& t : m_tornadoes)
        f << "tor " << t.id << ' ' << t.cell << ' ' << t.seed << ' ' << t.pos.x << ' ' << t.pos.y << ' ' << t.vel.x << ' ' << t.vel.y
          << ' ' << t.ef << ' ' << t.vmax << ' ' << t.coreRadius << ' ' << t.damageRadius << ' ' << t.age << ' ' << t.life << ' '
          << t.travelled << '\n';
    for (const TornadoWarning& w : m_warnings) {
        f << "twarn " << w.id << ' ' << w.cell;
        for (const glm::vec2& c : w.corner)
            f << ' ' << c.x << ' ' << c.y;
        f << ' ' << w.issued << ' ' << w.expires << ' ' << (w.observed ? 1 : 0) << ' ' << w.issuedHour << ' ' << w.untilHour << '\n';
    }
    for (const TrackStep& s : m_track)
        f << "ttrack " << s.tornado << ' ' << s.a.x << ' ' << s.a.y << ' ' << s.b.x << ' ' << s.b.y << ' ' << s.radius << ' ' << s.vmax
          << ' ' << s.coreRadius << ' ' << s.vel.x << ' ' << s.vel.y << ' ' << s.time << '\n';
}

bool TornadoSystem::loadLine(const std::string& line)
{
    std::istringstream in(line);
    std::string tag;
    in >> tag;
    if (tag == "tstate") {
        in >> m_time >> m_nextId;
        return true;
    }
    if (tag == "tor") {
        Tornado t;
        in >> t.id >> t.cell >> t.seed >> t.pos.x >> t.pos.y >> t.vel.x >> t.vel.y >> t.ef >> t.vmax >> t.coreRadius >> t.damageRadius >>
            t.age >> t.life >> t.travelled;
        if (!in)
            return true;
        m_tornadoes.push_back(t);
        m_lastMark.push_back(t.pos);
        return true;
    }
    if (tag == "twarn") {
        TornadoWarning w;
        int observed = 0;
        in >> w.id >> w.cell;
        for (glm::vec2& c : w.corner)
            in >> c.x >> c.y;
        in >> w.issued >> w.expires >> observed >> w.issuedHour >> w.untilHour;
        if (!in)
            return true;
        w.observed = observed != 0;
        m_warnings.push_back(w);
        return true;
    }
    if (tag == "ttrack") {
        TrackStep s;
        in >> s.tornado >> s.a.x >> s.a.y >> s.b.x >> s.b.y >> s.radius >> s.vmax >> s.coreRadius >> s.vel.x >> s.vel.y >> s.time;
        if (in)
            m_track.push_back(s);
        return true;
    }
    return false;
}

} // namespace sandbox::weather
