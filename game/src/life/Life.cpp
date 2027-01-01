#include "Life.h"

#include "../Random.h"
#include "../ShyTown.h"
#include "../World.h"
#include "../weather/WeatherSystem.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::life {

namespace {

// 0 outside [a, b], rising to 1 at `peak`.
float bell(float h, float a, float peak, float b)
{
    if (h <= a || h >= b)
        return 0.0f;
    return h < peak ? (h - a) / (peak - a) : (b - h) / (b - peak);
}

uint64_t blockKey(int bx, int bz) { return (uint64_t(uint32_t(bx)) << 32) | uint32_t(bz); }

} // namespace

LifeSystem::LifeSystem(const World& world) : m_world(world), m_census(std::make_unique<Census>(world))
{
    m_census->setChanges(&m_changes);
    m_changes.m_census = m_census.get();
    for (const LandmarkPlacement& lm : world.landmarks()) {
        const int cx = world.blockX(lm.centre.x), cz = world.blockZ(lm.centre.y);
        if (lm.id == LandmarkId::WrigglyField) {
            m_wrigglyBx = cx;
            m_wrigglyBz = cz;
        } else if (lm.id == LandmarkId::ShoulderField) {
            m_shoulderBx = cx;
            m_shoulderBz = cz;
        } else if (lm.id == LandmarkId::TheLegume) {
            m_legume = {cx, cz};
        } else if (lm.id == LandmarkId::CourtlandFountain) {
            m_grantPark = {cx, cz};
        }
    }
    // The calendar's places: the lakefront beaches (nearest Millennial Park first), the
    // neighbourhood parks and the streets of houses that throw block parties.
    const int side = m_census->side();
    for (int bz = 0; bz < side; ++bz)
        for (int bx = 0; bx < side; ++bx) {
            const BlockCensus& b = m_census->block(bx, bz);
            if (b.district < 0)
                continue;
            if (b.amenities & AmBeach)
                m_beaches.push_back({bx, bz});
            else if ((b.amenities & AmPark) && b.kind != PopDistrict::Downtown)
                m_parks.push_back({bx, bz});
            if ((b.kind == PopDistrict::Neighbour || b.kind == PopDistrict::Bungalow) && b.homes >= 12)
                m_homeBlocks.push_back({bx, bz});
        }
    if (m_legume.x < 0 && !m_beaches.empty())
        m_legume = m_beaches.front();
    if (m_grantPark.x < 0)
        m_grantPark = m_legume;
    const glm::ivec2 hub = m_legume;
    auto byHub = [&](glm::ivec2 a, glm::ivec2 b) {
        const glm::ivec2 da = a - hub, db = b - hub;
        return da.x * da.x + da.y * da.y < db.x * db.x + db.y * db.y;
    };
    std::sort(m_beaches.begin(), m_beaches.end(), byHub);
}

LifeSystem::~LifeSystem() = default;

void LifeSystem::setTime(double clockHours, float dayOfYear, float rainRate)
{
    m_clock = clockHours;
    m_changes.setClock(clockHours);
    m_dayOfYear = dayOfYear;
    m_rain = rainRate;
}

int LifeSystem::day() const { return std::max(0, int(std::floor(m_clock / 24.0))); }

float LifeSystem::hour() const { return float(m_clock - 24.0 * double(day())); }

GameDay LifeSystem::gameOn(int d) const
{
    GameDay g;
    float doy = m_dayOfYear + float(d - day());
    doy = std::fmod(doy + 3650.0f, 365.0f);
    const int weekday = d % 7;
    // Ballgames at Lakeview Field: three-game series, about half of them at home.
    if (m_wrigglyBx >= 0 && doy >= 88.0f && doy <= 270.0f) {
        const int series = int((doy - 88.0f) / 3.0f);
        const bool home = (hashOf(0xBA5EBA11ULL, series) & 1u) == 0u;
        const bool offDay = hashOf(0x0FFDA4ULL, int(doy)) % 9u == 0u;
        if (home && !offDay) {
            const bool night = weekday < 5 && hashOf(0x4167ULL, int(doy)) % 10u < 4u;
            g.on = true;
            g.start = night ? 19.08f : 13.33f;
            g.end = g.start + 3.05f;
            g.bx = m_wrigglyBx;
            g.bz = m_wrigglyBz;
            return g;
        }
    }
    // Football at Lakefront Stadium: every other Sunday, September to December, noon.
    if (m_shoulderBx >= 0 && doy >= 250.0f && doy <= 362.0f && weekday == 6 &&
        (hashOf(0xF007ULL, int(doy / 7.0f)) & 1u) == 0u) {
        g.on = true;
        g.football = true;
        g.start = 12.0f;
        g.end = 15.25f;
        g.bx = m_shoulderBx;
        g.bz = m_shoulderBz;
    }
    return g;
}

DayContext LifeSystem::context(int d) const
{
    DayContext c;
    c.day = std::max(0, d);
    c.weekday = c.day % 7;
    float doy = m_dayOfYear + float(d - day());
    c.dayOfYear = std::fmod(doy + 3650.0f, 365.0f);
    Random r(hashOf(0xDA7E7ULL, c.day));
    // The day's high: the normal for the date (a daily mean) plus the afternoon's warmth and the day's luck.
    c.tempC = weather::WeatherSystem::normalTemperature(c.dayOfYear) + 4.0f + r.range(-5.0f, 5.0f);
    c.wet = r.chance(0.3f); // Shy Town sees rain or snow on about a third of its days
    const GameDay g = gameOn(c.day);
    if (g.on) {
        c.gameStart = g.start;
        c.gameEnd = g.end;
        c.gameBx = g.bx;
        c.gameBz = g.bz;
    }
    return c;
}

Whereabouts LifeSystem::whereNow(const Resident& r) const
{
    if (r.gone) {
        // Dead, or gone from the city: never out on the street.
        Whereabouts w;
        w.bx = r.homeBx;
        w.bz = r.homeBz;
        w.at = r.home;
        w.doing = Doing::Home;
        return w;
    }
    const int d = day();
    return whereAt(*m_census, r, context(d), context(d - 1), hour());
}

const char* happeningKindName(HappeningKind k)
{
    switch (k) {
    case HappeningKind::FarmersMarket: return "farmers market";
    case HappeningKind::BlockParty: return "block party";
    case HappeningKind::Parade: return "parade";
    case HappeningKind::Marathon: return "marathon";
    case HappeningKind::AirShow: return "air show";
    case HappeningKind::HolidayMarket: return "holiday market";
    default: return "happening";
    }
}

const std::vector<Happening>& LifeSystem::happenings(int d) const
{
    const DayContext c = context(d);
    if (m_happeningsDay == d && m_happeningsDoy == int(c.dayOfYear))
        return m_happenings;
    m_happeningsDay = d;
    m_happeningsDoy = int(c.dayOfYear);
    m_happenings.clear();
    const float doy = c.dayOfYear;
    const int wd = c.weekday; // 0 Monday .. 6 Sunday
    const bool sat = wd == 5, sun = wd == 6;
    auto add = [&](HappeningKind k, std::string name, float start, float end, std::vector<glm::ivec2> blocks, float crowd, bool route) {
        std::vector<glm::ivec2> in;
        for (glm::ivec2 b : blocks)
            if (m_census->inside(b.x, b.y))
                in.push_back(b);
        if (in.empty())
            return;
        Happening h;
        h.kind = k;
        h.name = std::move(name);
        h.start = start;
        h.end = end;
        h.blocks = std::move(in);
        h.crowd = crowd;
        h.route = route;
        m_happenings.push_back(std::move(h));
    };
    // A straight run of blocks from `from`, `n` long, stepping (dx, dz).
    auto line = [](glm::ivec2 from, int dx, int dz, int n) {
        std::vector<glm::ivec2> v;
        for (int i = 0; i < n; ++i)
            v.push_back(from + glm::ivec2(dx * i, dz * i));
        return v;
    };
    // Farmers markets: Wednesdays and Saturdays, May to October; Millennial Park, and on
    // Saturdays three neighbourhood parks (a different few each week).
    if ((wd == 2 || sat) && doy >= 128.0f && doy <= 304.0f) {
        add(HappeningKind::FarmersMarket, "Millennial Park Farmers Market", 7.0f, 13.0f, {m_legume}, 70.0f, false);
        if (sat && !m_parks.empty())
            for (int k = 0; k < 3; ++k) {
                const glm::ivec2 p = m_parks[hashOf(0xFA43ULL, int(doy / 7.0f), k) % m_parks.size()];
                add(HappeningKind::FarmersMarket, "Neighborhood Farmers Market", 7.0f, 13.0f, {p}, 45.0f, false);
            }
    }
    // Block parties: summer weekends, a handful of streets of houses, noon till ten.
    if ((sat || sun) && doy >= 152.0f && doy <= 250.0f && !m_homeBlocks.empty())
        for (int k = 0; k < 5; ++k) {
            const glm::ivec2 b = m_homeBlocks[hashOf(0xB10CULL, d, k) % m_homeBlocks.size()];
            add(HappeningKind::BlockParty, "Block Party", 12.0f, 22.0f, {b}, 40.0f, false);
        }
    // Kelly Green Day: the Saturday on or before March 17 (the river dyed green that morning),
    // up the avenue through the Loop at noon.
    if (sat && doy > 76.0f - 7.0f && doy <= 76.0f)
        add(HappeningKind::Parade, "Kelly Green Day Parade", 12.0f, 15.0f, line(m_legume + glm::ivec2(-2, 0), 0, -1, 9), 210.0f, true);
    // The Holiday Lights parade: the Saturday before Thanksgiving, after dark.
    if (sat && doy >= 319.0f && doy < 326.0f)
        add(HappeningKind::Parade, "Holiday Lights Parade", 17.5f, 19.5f, line(m_legume + glm::ivec2(-1, -1), 0, -1, 8), 190.0f, true);
    // The Shy Town Marathon: the second Sunday of October, from Grant-ed Park, along the lake and back.
    if (sun && doy >= 280.0f && doy < 287.0f) {
        std::vector<glm::ivec2> course = line(m_grantPark, 0, -1, 6);
        for (size_t i = 0; i < std::min<size_t>(m_beaches.size(), 10); ++i)
            course.push_back(m_beaches[i]);
        add(HappeningKind::Marathon, "Shy Town Marathon", 7.5f, 14.0f, course, 85.0f, true);
    }
    // The Lakefront Air & Water Show: a mid-August weekend, on the beaches nearest downtown.
    if ((sat || sun) && doy >= 225.0f && doy < 232.0f && !m_beaches.empty()) {
        std::vector<glm::ivec2> shore(m_beaches.begin(), m_beaches.begin() + std::min<ptrdiff_t>(8, ptrdiff_t(m_beaches.size())));
        add(HappeningKind::AirShow, "Lakefront Air & Water Show", 10.0f, 15.5f, shore, 380.0f, false);
    }
    // The holiday market at Millennial Park, late November to Christmas Eve (later on weekends).
    if (doy >= 324.0f && doy <= 358.0f)
        add(HappeningKind::HolidayMarket, "Kriskindl Holiday Market", 11.0f, (wd >= 4 ? 22.0f : 21.0f), {m_legume}, 120.0f, false);
    return m_happenings;
}

const Happening* LifeSystem::happeningAt(int bx, int bz) const
{
    const float h = hour();
    for (const Happening& e : happenings(day()))
        if (e.on(h))
            for (glm::ivec2 b : e.blocks)
                if (std::max(std::abs(b.x - bx), std::abs(b.y - bz)) <= (e.route ? 1 : 0))
                    return &e;
    return nullptr;
}

float LifeSystem::visitors(int bx, int bz) const
{
    const BlockCensus& b = m_census->block(bx, bz);
    const float h = hour();
    const int d = day();
    const DayContext c = context(d);
    const bool weekend = c.weekday >= 5;
    const bool rain = raining();
    float v = 0.0f;
    if (b.amenities & AmBeach) {
        if (beachSeason(c) && !rain && c.tempC >= 20.0f)
            v += 260.0f * (weekend ? 1.8f : 1.0f) * bell(h, 10.5f, 15.0f, 19.6f) * std::clamp((c.tempC - 18.0f) / 10.0f, 0.0f, 1.3f);
        v += 4.0f * bell(h, 5.5f, 7.5f, 21.0f); // joggers and dog walkers on the lakefront path, all year
    } else if (b.amenities & AmPark) {
        v += (rain ? 3.0f : 16.0f) * (weekend ? 1.7f : 1.0f) * bell(h, 6.0f, 15.0f, 21.5f) * (c.tempC < 0.0f ? 0.4f : 1.0f);
    }
    // Downtown and the busy midrise streets draw people from all over the island (and out of town):
    // shoppers, tourists, people at appointments, couriers.
    if (b.kind == PopDistrict::Downtown || b.kind == PopDistrict::Midrise)
        v += (b.kind == PopDistrict::Downtown ? 16.0f : 6.0f) * (weekend ? 1.25f : 1.0f) * (rain ? 0.6f : 1.0f) *
             bell(h, 7.0f, 13.5f, 22.0f);
    // The ballpark: fans arriving, the gates, the crowd pouring out after.
    const GameDay g = gameOn(d);
    if (g.on) {
        const float dist = float(std::max(std::abs(bx - g.bx), std::abs(bz - g.bz)));
        if (dist <= 3.0f) {
            const float near = dist <= 1.0f ? 1.0f : dist <= 2.0f ? 0.55f : 0.3f;
            float f = 0.0f;
            if (h >= g.start - 2.2f && h < g.start)
                f = 0.25f + 0.75f * (h - (g.start - 2.2f)) / 2.2f;      // filling up
            else if (h >= g.start && h < g.end)
                f = 0.08f;                                               // inside: a few outside
            else if (h >= g.end && h < g.end + 0.8f)
                f = 1.3f * (1.0f - (h - g.end) / 0.8f);                 // everyone leaving at once
            v += (g.football ? 900.0f : 700.0f) * near * f;
        }
    }
    // What's on: the market, the block party, the crowd along a parade route (the route's own
    // blocks and the ones either side), filling up, at its busiest in the middle, thinning at the end.
    for (const Happening& e : happenings(d)) {
        if (!e.on(h))
            continue;
        float near = 0.0f;
        for (glm::ivec2 hb : e.blocks) {
            const int dist = std::max(std::abs(hb.x - bx), std::abs(hb.y - bz));
            near = std::max(near, dist == 0 ? 1.0f : dist == 1 ? (e.route ? 0.7f : 0.25f) : 0.0f);
        }
        if (near <= 0.0f)
            continue;
        const float peak = e.start + (e.end - e.start) * 0.45f;
        const float shape = 0.35f + 0.65f * bell(h, e.start - 0.3f, peak, e.end + 0.2f);
        v += e.crowd * near * shape * (rain && e.kind != HappeningKind::HolidayMarket ? 0.45f : 1.0f);
    }
    // Bars and clubs: smokers out front all night, then closing time empties them onto the sidewalk.
    const bool saturdayNight = (c.weekday == 6 && h < 6.0f); // Sunday small hours
    const float close = saturdayNight ? 3.0f : 2.0f, lateClose = saturdayNight ? 5.0f : 4.0f;
    if (b.amenities & AmBar) {
        if (h >= 20.0f || h < close)
            v += 4.0f;
        if (h >= close && h < close + 0.4f)
            v += 26.0f * (1.0f - (h - close) / 0.4f) * (c.weekday >= 4 || saturdayNight ? 1.6f : 1.0f);
    }
    if (b.amenities & (AmClub | AmLateBar)) {
        if (h >= 22.5f || h < 1.0f)
            v += 14.0f * (c.weekday >= 4 ? 1.5f : 0.6f); // the line at the door
        if (h >= lateClose && h < lateClose + 0.4f)
            v += 30.0f * (1.0f - (h - lateClose) / 0.4f);
    }
    return v;
}

float LifeSystem::blockOutdoors(int cx, int cz)
{
    // People per block outdoors round (cx, cz): a sample of the people who live and work on the 5x5
    // blocks around (their own day plans), plus visitors to what's on the middle blocks.
    if (!m_census->inside(cx, cz))
        return 0.0f;
    const int slot = int(std::floor(m_clock * 6.0)) * 2 + (raining() ? 1 : 0); // 10 game minutes (and rain on/off)
    Cached& cache = m_blockCache[blockKey(cx, cz)];
    if (cache.slot == slot)
        return cache.outdoors;
    if (m_blockCache.size() > 2048) {
        m_blockCache.clear();
        return blockOutdoors(cx, cz);
    }
    constexpr int R = 2;
    struct Pick {
        int bx, bz;
        uint32_t homes, workers;
    };
    std::array<Pick, (2 * R + 1) * (2 * R + 1)> blocks{};
    int nb = 0;
    double homes = 0.0, workers = 0.0;
    for (int dx = -R; dx <= R; ++dx)
        for (int dz = -R; dz <= R; ++dz) {
            const int bx = cx + dx, bz = cz + dz;
            Pick pk{bx, bz, 0, 0};
            if (m_census->inside(bx, bz)) {
                pk.homes = m_census->block(bx, bz).homes;
                pk.workers = uint32_t(m_census->workersOn(bx, bz).second);
            }
            homes += pk.homes;
            workers += pk.workers;
            blocks[size_t(nb++)] = pk;
        }
    // (The same people sampled wet or dry, so rain only ever sends some of them indoors.)
    Random rng(hashOf(0x0D7D0045ULL, cx, cz, slot & ~1));
    auto outsideHere = [&](ResidentId id) {
        const Resident r = m_census->resident(id);
        if (r.id == kNobody || r.job == Occupation::Child)
            return false;
        const Whereabouts w = whereNow(r);
        ++m_stats.evaluations;
        if (!w.outside)
            return false;
        if (raining() && !w.travelling && w.doing != Doing::DogWalk && (mixHash(r.seed, slot) % 10) >= 3)
            return false; // sheltering from the rain
        return std::abs(w.bx - cx) <= R && std::abs(w.bz - cz) <= R;
    };
    auto draw = [&](bool home) -> ResidentId {
        const double total = home ? homes : workers;
        double t = double(rng.unit()) * total;
        for (int i = 0; i < nb; ++i) {
            const Pick& pk = blocks[size_t(i)];
            const double n = home ? pk.homes : pk.workers;
            if (t < n) {
                const int k = std::min(int(t), int(n) - 1);
                if (home)
                    return m_census->residentOn(pk.bx, pk.bz, k);
                return m_census->workersOn(pk.bx, pk.bz).first[k];
            }
            t -= n;
        }
        return kNobody;
    };
    constexpr int kSamples = 320;
    double est = 0.0;
    if (homes > 0.0) {
        int out = 0;
        for (int i = 0; i < kSamples; ++i)
            out += outsideHere(draw(true)) ? 1 : 0;
        est += homes * double(out) / kSamples;
    }
    if (workers > 0.0) {
        int out = 0;
        for (int i = 0; i < kSamples; ++i)
            out += outsideHere(draw(false)) ? 1 : 0;
        est += workers * double(out) / kSamples;
    }
    float perBlock = float(est) / float(nb);
    float visit = 0.0f;
    for (int dx = -1; dx <= 1; ++dx)
        for (int dz = -1; dz <= 1; ++dz)
            visit += visitors(cx + dx, cz + dz) * (dx == 0 && dz == 0 ? 2.0f : 1.0f);
    perBlock += visit / 10.0f;
    cache.slot = slot;
    cache.outdoors = perBlock;
    return perBlock;
}

float LifeSystem::outdoorsAt(glm::vec2 p) { return blockOutdoors(m_world.blockX(p.x), m_world.blockZ(p.y)); }

float LifeSystem::crowdAt(glm::vec2 p) { return std::clamp(outdoorsAt(p) / fullBlock, 0.02f, 1.6f); }

ResidentId LifeSystem::companionFor(const Resident& r, uint64_t seed) const
{
    const BlockCensus& b = m_census->block(r.homeBx, r.homeBz);
    const int hs = std::max<int>(1, b.householdSize);
    Random rng(hashOf(seed, 0xC0A7));
    // Someone from home (the other adult, a grown child, a grandparent).
    for (int k = 0; k < hs; ++k) {
        const int unit = r.household * hs + (r.inHousehold + 1 + k) % hs;
        if (unit == r.unit || unit >= b.homes)
            continue;
        const ResidentId id = m_census->residentOn(r.homeBx, r.homeBz, unit);
        const Resident o = m_census->resident(id);
        if (o.id != kNobody && !o.gone && o.age >= 16 && rng.chance(0.7f))
            return id;
    }
    // A workmate.
    if (r.workBx >= 0) {
        const auto w = m_census->workersOn(r.workBx, r.workBz);
        if (w.second > 1) {
            const ResidentId id = w.first[rng.range(0, w.second - 1)];
            if (id != r.id && !m_changes.gone(id, m_clock))
                return id;
        }
    }
    return kNobody;
}

bool LifeSystem::walkerFrom(const Resident& r, const Whereabouts& w, bool passer, Walker& out)
{
    out = {};
    out.who = r;
    out.where = w;
    out.passerBy = passer;
    if (w.travelling) {
        out.hasDest = true;
        const glm::vec2 d = w.to - w.from;
        const float len = glm::length(d);
        const glm::vec2 dir = len > 1e-3f ? d / len : glm::vec2(1.0f, 0.0f);
        if (w.mode == Mode::Walk || w.progress > 0.5f) {
            out.dest = w.to;
            out.destBx = w.toBx;
            out.destBz = w.toBz;
        } else {
            // Off to the El stop (or the car) on the way.
            const float walk = w.mode == Mode::Transit ? std::min(350.0f, len * 0.15f) : 20.0f;
            out.dest = w.from + dir * walk;
            out.destBx = m_world.blockX(out.dest.x);
            out.destBz = m_world.blockZ(out.dest.y);
        }
    }
    ++m_stats.picks;
    if (passer)
        ++m_stats.passersBy;
    else
        ++m_stats.locals;
    return true;
}

bool LifeSystem::pickWalker(glm::vec2 at, uint64_t seed, const std::vector<ResidentId>& active, Walker& out)
{
    const int cx = m_world.blockX(at.x), cz = m_world.blockZ(at.y);
    Random rng(hashOf(seed, 0x9A1C));
    auto isActive = [&](ResidentId id) { return std::find(active.begin(), active.end(), id) != active.end(); };
    auto finish = [&](const Resident& r, const Whereabouts& w, bool passer) { return walkerFrom(r, w, passer, out); };
    // Locals: people who live or work on the blocks round here, out on the street right here, right now.
    for (int attempt = 0; attempt < 36; ++attempt) {
        const int bx = cx + rng.range(-1, 1), bz = cz + rng.range(-1, 1);
        if (!m_census->inside(bx, bz))
            continue;
        const BlockCensus& b = m_census->block(bx, bz);
        const auto workers = m_census->workersOn(bx, bz);
        const int total = int(b.homes) + workers.second;
        if (total == 0)
            continue;
        const int k = rng.range(0, total - 1);
        const ResidentId id = k < b.homes ? m_census->residentOn(bx, bz, k) : workers.first[k - b.homes];
        if (id == kNobody || isActive(id))
            continue;
        const Resident r = m_census->resident(id);
        if (r.job == Occupation::Child)
            continue;
        const Whereabouts w = whereNow(r);
        ++m_stats.evaluations;
        if (!w.outside)
            continue;
        if (raining() && !w.travelling && w.doing != Doing::DogWalk && (mixHash(r.seed, day()) % 10) >= 3)
            continue;
        if (glm::length(w.at - at) > (w.travelling ? 160.0f : 120.0f))
            continue;
        return finish(r, w, false);
    }
    // Passing through: someone from further off (a visitor to the beach, the park, the ballpark, the bars).
    for (int attempt = 0; attempt < 12; ++attempt) {
        const int bx = cx + rng.range(-28, 28), bz = cz + rng.range(-28, 28);
        if (!m_census->inside(bx, bz))
            continue;
        const BlockCensus& b = m_census->block(bx, bz);
        if (b.homes == 0)
            continue;
        const ResidentId id = m_census->residentOn(bx, bz, rng.range(0, b.homes - 1));
        if (id == kNobody || isActive(id))
            continue;
        const Resident r = m_census->resident(id);
        if (r.job == Occupation::Child)
            continue;
        // Someone plausible for the hour: in the small hours, people coming off a night out or a night shift.
        const float h = hour();
        if (h < 5.0f || h >= 23.5f) {
            const bool nightJob = r.job == Occupation::Bar || r.job == Occupation::Health || r.job == Occupation::Security ||
                                  r.job == Occupation::Warehouse || r.job == Occupation::Driver;
            if (!nightJob && (r.age > 48 || r.age < 18) && attempt < 11)
                continue;
        } else if (h < 6.5f && r.age < 18 && attempt < 11)
            continue;
        Whereabouts w;
        w.outside = true;
        w.bx = cx;
        w.bz = cz;
        w.at = at;
        const BlockCensus& here = m_census->block(cx, cz);
        const GameDay g = gameOn(day());
        if (g.on && std::max(std::abs(cx - g.bx), std::abs(cz - g.bz)) <= 3)
            w.doing = Doing::Ballgame;
        else if (happeningAt(cx, cz))
            w.doing = Doing::Event;
        else if (here.amenities & AmBeach)
            w.doing = Doing::Beach;
        else if (here.amenities & AmPark)
            w.doing = Doing::Park;
        else {
            // Heading somewhere: home, if it's walkable, else the El.
            w.doing = Doing::Travel;
            w.travelling = true;
            w.from = at;
            const float d = glm::length(r.home - at);
            w.mode = d < 1300.0f ? Mode::Walk : Mode::Transit;
            const glm::vec2 dir = d > 1e-3f ? (r.home - at) / d : glm::vec2(1.0f, 0.0f);
            w.to = d < 1300.0f ? r.home : at + dir * rng.range(150.0f, 350.0f);
            w.toBx = m_world.blockX(w.to.x);
            w.toBz = m_world.blockZ(w.to.y);
            w.progress = w.mode == Mode::Walk ? 0.3f : 0.9f;
            w.next = Doing::Home;
        }
        return finish(r, w, true);
    }
    ++m_stats.misses;
    return false;
}

int LifeSystem::departures(glm::vec2 at, float radius, const std::vector<ResidentId>& active, int budget, std::vector<Walker>& out)
{
    // Round the 3x3 blocks, a slice of the people who live or work there each call (the cursor
    // carries on where the last call stopped), looking for anyone just setting off from a door
    // close by: within the last minute and a half of game time.
    constexpr float kJustLeft = 1.5f / 60.0f;
    const int cx = m_world.blockX(at.x), cz = m_world.blockZ(at.y);
    struct Slot {
        int bx, bz, homes;
        const ResidentId* workers;
        int nWorkers;
    };
    std::array<Slot, 9> slots{};
    int total = 0, n = 0;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const int bx = cx + dx, bz = cz + dz;
            Slot s{bx, bz, 0, nullptr, 0};
            if (m_census->inside(bx, bz)) {
                s.homes = m_census->block(bx, bz).homes;
                const auto wk = m_census->workersOn(bx, bz);
                s.workers = wk.first;
                s.nWorkers = wk.second;
            }
            total += s.homes + s.nWorkers;
            slots[size_t(n++)] = s;
        }
    if (total == 0)
        return 0;
    int found = 0;
    const int looks = std::min(budget, total);
    for (int k = 0; k < looks; ++k) {
        int i = int(m_departureCursor++ % uint32_t(total));
        ResidentId id = kNobody;
        for (const Slot& s : slots) {
            if (i < s.homes) {
                id = m_census->residentOn(s.bx, s.bz, i);
                break;
            }
            i -= s.homes;
            if (i < s.nWorkers) {
                id = s.workers[i];
                break;
            }
            i -= s.nWorkers;
        }
        if (id == kNobody || std::find(active.begin(), active.end(), id) != active.end())
            continue;
        const Resident r = m_census->resident(id);
        if (r.job == Occupation::Child)
            continue;
        const Whereabouts w = whereNow(r);
        ++m_stats.evaluations;
        if (!w.travelling || !w.outside || w.since > kJustLeft || w.since < 0.0f || glm::length(w.from - at) > radius)
            continue;
        if (w.mode == Mode::Drive)
            continue; // (out to the car: the traffic system's business)
        Walker wk;
        walkerFrom(r, w, false, wk);
        out.push_back(wk);
        ++found;
    }
    return found;
}

} // namespace sandbox::life
