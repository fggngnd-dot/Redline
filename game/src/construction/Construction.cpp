#include "construction/Construction.h"

#include "World.h"
#include "WorldMeshes.h"
#include "destruction/Structure.h"

#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>
#include <sstream>

namespace sandbox::construction {

namespace {

uint64_t hashStep(uint64_t& s)
{
    s += 0x9E3779B97F4A7C15ull;
    uint64_t z = s;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}
float unit(uint64_t& s) { return float(hashStep(s) >> 40) / float(1ull << 24); }

// How long each stage takes in working hours, for a two-storey house.
// (NAHB's 25-week build squeezed ~5x, plus debris removal and the fence.)
struct Times {
    float debris, cleared, fenced, foundation, frame, enclosed, finishing;
};
constexpr Times kHouse{10.0f, 3.0f, 3.0f, 12.0f, 18.0f, 24.0f, 30.0f};
constexpr Times kGas{8.0f, 2.0f, 2.0f, 8.0f, 10.0f, 0.0f, 14.0f};
constexpr Times kRepair{0.0f, 0.0f, 4.0f, 0.0f, 0.0f, 16.0f, 12.0f};

} // namespace

const char* stageName(Stage s)
{
    switch (s) {
    case Stage::Debris: return "clearing the debris";
    case Stage::Cleared: return "cleared lot";
    case Stage::Fenced: return "fenced site";
    case Stage::Foundation: return "foundation";
    case Stage::Frame: return "framing";
    case Stage::Enclosed: return "closing in";
    case Stage::Finishing: return "finishing";
    case Stage::Done: return "done";
    }
    return "?";
}

const char* kindName(SiteKind k)
{
    switch (k) {
    case SiteKind::Rebuild: return "rebuild";
    case SiteKind::Repair: return "repair";
    case SiteKind::GasStation: return "gas station rebuild";
    case SiteKind::Renovation: return "renovation";
    case SiteKind::NewBuild: return "new building";
    case SiteKind::Bridge: return "bridge repair";
    case SiteKind::Hero: return "tower rebuild";
    case SiteKind::Span: return "span rebuild";
    }
    return "?";
}

ConstructionSystem::ConstructionSystem(const World& world) : m_world(world) {}

float ConstructionSystem::workingHoursBetween(double from, double to)
{
    if (!(to > from))
        return 0.0f;
    double total = 0.0;
    double day = std::floor(from / 24.0);
    for (int guard = 0; guard < 400 && day * 24.0 < to; ++guard, day += 1.0) {
        const double a = std::max(from, day * 24.0 + kWorkStart), b = std::min(to, day * 24.0 + kWorkEnd);
        if (b > a)
            total += b - a;
    }
    return float(total);
}

glm::vec2 ConstructionSystem::streetGate(glm::vec2 lo, glm::vec2 hi) const
{
    // The side of the block nearest the lot, then a few metres out into the street.
    const glm::vec2 c = (lo + hi) * 0.5f;
    const int bx = m_world.blockX(c.x), bz = m_world.blockZ(c.y);
    const glm::vec2 bmin = m_world.blockMin(bx, bz), bmax = bmin + glm::vec2(m_world.settings().blockSize);
    const float d[4] = {lo.y - bmin.y, bmax.y - hi.y, lo.x - bmin.x, bmax.x - hi.x};
    const int side = int(std::min_element(d, d + 4) - d);
    const float out = 4.5f;
    switch (side) {
    case 0: return {c.x, bmin.y - out};
    case 1: return {c.x, bmax.y + out};
    case 2: return {bmin.x - out, c.y};
    default: return {bmax.x + out, c.y};
    }
}

void ConstructionSystem::placeSpots(Site& s) const
{
    // Inside the fence: the corners and the middle of each side, a metre in.
    s.workSpots.clear();
    const glm::vec2 h = s.halfSize - glm::vec2(1.2f);
    const float y = s.baseY;
    for (const glm::vec2 f : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1), glm::vec2(0, -1), glm::vec2(0, 1),
                              glm::vec2(-1, 0), glm::vec2(1, 0)})
        s.workSpots.push_back({s.centre.x + f.x * h.x, y, s.centre.y + f.y * h.y});
}

float ConstructionSystem::hoursFor(const Site& s, Stage st) const
{
    // Bigger buildings take longer (a walk-up ~1.6x a house), the city's own work a bit less
    // (it's planned, not a ruin).
    const Times& t = s.kind == SiteKind::GasStation ? kGas : (s.kind == SiteKind::Repair || s.kind == SiteKind::Renovation) ? kRepair : kHouse;
    float size = std::clamp(float(s.floors) / 2.0f, 0.6f, 2.5f) * (s.house ? 1.0f : 1.3f);
    if (s.kind == SiteKind::GasStation)
        size = 1.0f;
    if (s.kind == SiteKind::Renovation)
        size *= 2.5f; // a renovation drags on (and there's nothing urgent about it)
    if (s.kind == SiteKind::Hero) // slip-formed in the round: weeks of game time for a cooling tower
        size = std::clamp((s.topY - s.baseY) / 20.0f, 1.5f, 6.0f);
    float h = 0.0f;
    switch (st) {
    case Stage::Debris: h = t.debris; break;
    case Stage::Cleared: h = t.cleared; break;
    case Stage::Fenced: h = t.fenced; break;
    case Stage::Foundation: h = t.foundation; break;
    case Stage::Frame: h = t.frame; break;
    case Stage::Enclosed: h = t.enclosed; break;
    case Stage::Finishing: h = t.finishing; break;
    case Stage::Done: h = 0.0f; break;
    }
    if (s.kind == SiteKind::Bridge)
        h = st == Stage::Fenced ? 4.0f : st == Stage::Frame ? 50.0f : st == Stage::Finishing ? 10.0f : 0.0f;
    if (s.kind == SiteKind::Span) {
        // Wreck cut up and lifted out (from the river: barges and a crawler crane), new bearings
        // and piers, girders set, deck poured or ties and rail laid. A bridge ~3 weeks of
        // working days, an El span ~2 (the CTA had the Loop back in days after 1977, but
        // it hadn't lost the steel).
        const float el = s.house ? 0.55f : 1.0f; // (house: an El span)
        h = st == Stage::Debris ? 40.0f : st == Stage::Fenced ? 4.0f : st == Stage::Foundation ? 30.0f : st == Stage::Frame ? 60.0f
          : st == Stage::Enclosed ? 20.0f : st == Stage::Finishing ? 12.0f : 0.0f;
        return h * el;
    }
    return h * size;
}

uint8_t ConstructionSystem::needsFor(const Site& s, Stage st) const
{
    switch (st) {
    case Stage::Debris: return Haul | Dig | Crew;
    case Stage::Cleared: return 0;
    case Stage::Fenced: return Crew;
    case Stage::Foundation: return Dig | Pour | Crew;
    case Stage::Frame:
        return uint8_t(Crew | (s.big || s.kind == SiteKind::Bridge || s.kind == SiteKind::Span ? Lift : 0) |
                       (s.kind == SiteKind::Bridge || s.kind == SiteKind::Hero || s.kind == SiteKind::Span ? Pour : 0));
    case Stage::Enclosed: return uint8_t(Crew | (s.big ? Lift : 0));
    case Stage::Finishing: return uint8_t(Crew | Haul);
    case Stage::Done: return 0;
    }
    return 0;
}

Stage ConstructionSystem::nextStage(const Site& s) const
{
    // Skip the stages a kind of job doesn't have (zero hours).
    Stage st = s.stage;
    while (st != Stage::Done) {
        st = Stage(int(st) + 1);
        if (st == Stage::Done || hoursFor(s, st) > 0.0f)
            return st;
    }
    return Stage::Done;
}

void ConstructionSystem::enter(Site& s, Stage st)
{
    s.stage = st;
    s.hours = 0.0f;
    s.waiting = 0.0f;
    s.stageHours = hoursFor(s, st);
    s.needs = needsFor(s, st);
    s.worked = 0;
    ++s.version;
    m_events.push_back({s.id, st, s.kind, s.building, {s.centre.x, s.baseY, s.centre.y}});
}

uint32_t ConstructionSystem::addBuilding(uint64_t lot, glm::vec2 lo, glm::vec2 hi, float baseY, float topY, int floors, bool house,
                                         bool standing)
{
    if (const Site* s = siteFor(lot, false))
        return s->id;
    Site s;
    s.id = m_nextId++;
    s.kind = standing ? SiteKind::Repair : SiteKind::Rebuild;
    s.building = lot;
    s.centre = (lo + hi) * 0.5f;
    s.halfSize = (hi - lo) * 0.5f + glm::vec2(1.5f); // the fence stands off the walls
    s.baseY = baseY;
    s.topY = topY;
    s.floors = floors;
    s.house = house;
    s.big = !house && floors >= 3;
    s.gate = streetGate(lo, hi);
    placeSpots(s);
    m_sites.push_back(s);
    enter(m_sites.back(), standing ? Stage::Fenced : Stage::Debris);
    return s.id;
}

uint32_t ConstructionSystem::addGasStation(int station, glm::vec2 centre, glm::vec2 half, float yaw)
{
    if (const Site* s = siteFor(uint64_t(station), true))
        return s->id;
    Site s;
    s.id = m_nextId++;
    s.kind = SiteKind::GasStation;
    s.building = uint64_t(station);
    s.centre = centre;
    // (Forecourts are turned by yaw: the fence is drawn in their frame; this box holds it.)
    const float c = std::abs(std::cos(yaw)), sn = std::abs(std::sin(yaw));
    s.halfSize = glm::vec2(half.x * c + half.y * sn, half.x * sn + half.y * c) + glm::vec2(1.0f);
    s.yaw = yaw;
    s.topY = 5.5f;
    s.floors = 1;
    s.house = false;
    const glm::vec2 front(std::sin(yaw), std::cos(yaw));
    s.gate = centre + front * (half.y + 5.0f);
    placeSpots(s);
    m_sites.push_back(s);
    enter(m_sites.back(), Stage::Debris);
    return s.id;
}

uint32_t ConstructionSystem::addHero(uint64_t id, glm::vec2 centre, float baseY, float radius, float height)
{
    if (const Site* s = siteFor(id, false))
        return s->id;
    Site s;
    s.id = m_nextId++;
    s.kind = SiteKind::Hero;
    s.building = id;
    s.centre = centre;
    s.halfSize = glm::vec2(radius + 4.0f);
    s.baseY = baseY;
    s.topY = baseY + height;
    s.floors = std::max(1, int(height / 3.3f));
    s.house = false;
    s.big = true; // cranes for the shell
    s.gate = streetGate(centre - s.halfSize, centre + s.halfSize);
    placeSpots(s);
    m_sites.push_back(s);
    enter(m_sites.back(), Stage::Debris);
    return s.id;
}

uint32_t ConstructionSystem::addSpan(uint64_t id, glm::vec2 lo, glm::vec2 hi, float baseY, float topY, bool el)
{
    if (const Site* s = siteFor(id, false))
        return s->id;
    Site s;
    s.id = m_nextId++;
    s.kind = SiteKind::Span;
    s.building = id;
    s.centre = (lo + hi) * 0.5f;
    s.halfSize = (hi - lo) * 0.5f;
    s.baseY = baseY;
    s.topY = topY;
    s.floors = 1;
    s.house = el;
    s.big = true;
    const bool alongX = s.halfSize.x > s.halfSize.y;
    s.gate = s.centre - (alongX ? glm::vec2(s.halfSize.x + 3.0f, 0.0f) : glm::vec2(0.0f, s.halfSize.y + 3.0f));
    placeSpots(s);
    m_sites.push_back(s);
    enter(m_sites.back(), Stage::Debris);
    return s.id;
}

const Site* ConstructionSystem::siteFor(uint64_t building, bool gasStation) const
{
    for (const Site& s : m_sites)
        if (s.building == building && (s.kind == SiteKind::GasStation) == gasStation)
            return &s;
    return nullptr;
}

const Site* ConstructionSystem::siteAt(glm::vec2 p, float margin) const
{
    for (const Site& s : m_sites)
        if (std::abs(p.x - s.centre.x) < s.halfSize.x + margin && std::abs(p.y - s.centre.y) < s.halfSize.y + margin)
            return &s;
    return nullptr;
}

bool ConstructionSystem::lotFree(uint64_t lot) const
{
    return !siteFor(lot, false) && !lotRemoved(lot);
}

void ConstructionSystem::keepCityBusy(const glm::vec3& around, double clockHours)
{
    if (!cityWork || clockHours < m_nextCityCheck)
        return;
    m_nextCityCheck = clockHours + 1.0; // once a game hour
    int have[3] = {0, 0, 0};
    for (const Site& s : m_sites)
        if (s.kind == SiteKind::Renovation)
            ++have[0];
        else if (s.kind == SiteKind::NewBuild)
            ++have[1];
        else if (s.kind == SiteKind::Bridge)
            ++have[2];
    const World& w = m_world;
    const float pitch = w.pitch();
    const int cbx = w.blockX(around.x), cbz = w.blockZ(around.z);
    const int n = w.blocksPerSide();
    // Somewhere 300 m to 1.5 km off: out of sight when it starts, findable after.
    auto pickBlock = [&](int& bx, int& bz) {
        const float a = unit(m_seed) * 6.2831853f, r = (300.0f + 1200.0f * unit(m_seed)) / pitch;
        bx = cbx + int(std::round(std::cos(a) * r));
        bz = cbz + int(std::round(std::sin(a) * r));
        return bx >= 0 && bz >= 0 && bx < n && bz < n;
    };
    for (int kind = 0; kind < 2; ++kind) {
        const int want = kind == 0 ? renovations : newBuilds;
        for (int tries = 0; tries < 12 && have[kind] < want; ++tries) {
            int bx = 0, bz = 0;
            if (!pickBlock(bx, bz) || w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const BlockPlan plan = w.planBlock(bx, bz);
            if (plan.lots.empty())
                continue;
            const Lot& lot = plan.lots[size_t(hashStep(m_seed) % plan.lots.size())];
            destruction::StructureSpec spec;
            if (!lotFree(lot.seed) || !breakableBuilding(plan, lot, w.settings().kerbHeight, &spec))
                continue;
            Site s;
            s.id = m_nextId++;
            s.kind = kind == 0 ? SiteKind::Renovation : SiteKind::NewBuild;
            s.building = lot.seed;
            s.centre = (spec.lo + spec.hi) * 0.5f;
            s.halfSize = (spec.hi - spec.lo) * 0.5f + glm::vec2(1.5f);
            s.baseY = spec.baseY;
            s.topY = spec.topY;
            s.floors = spec.floors;
            s.house = spec.house;
            s.big = !spec.house && spec.floors >= 3;
            s.gate = streetGate(spec.lo, spec.hi);
            placeSpots(s);
            m_sites.push_back(s);
            Site& added = m_sites.back();
            if (kind == 1) {
                // A new building: it starts at the foundation on a cleared, fenced lot,
                // a random way into the job (so a new game has some at every stage).
                enter(added, Stage::Foundation);
                const int skip = int(unit(m_seed) * 3.0f);
                for (int k = 0; k < skip; ++k)
                    enter(added, nextStage(added));
            } else {
                enter(added, Stage::Fenced);
            }
            ++have[kind];
        }
    }
    for (int tries = 0; tries < 20 && have[2] < bridgeRepairs; ++tries) {
        int bx = 0, bz = 0;
        if (!pickBlock(bx, bz))
            continue;
        const bool alongX = (hashStep(m_seed) & 1) != 0;
        const RoadKind k = alongX ? w.roadX(bx, bz) : w.roadZ(bx, bz);
        if (k != RoadKind::Bridge)
            continue;
        const float rw = w.roadWidth(), bs = w.settings().blockSize;
        const glm::vec2 o = w.origin();
        Site s;
        s.id = m_nextId++;
        s.kind = SiteKind::Bridge;
        s.building = uint64_t(bx) << 32 | uint64_t(uint32_t(bz)) | (alongX ? 1ull << 63 : 0);
        if (alongX) {
            s.centre = {o.x + float(bx) * pitch + rw + bs * 0.5f, o.y + float(bz) * pitch + rw * 0.5f};
            s.halfSize = {bs * 0.25f, rw * 0.25f};
            s.baseY = w.bridgeDeckX(bx, bz);
            s.gate = s.centre - glm::vec2(bs * 0.3f, 0.0f);
        } else {
            s.centre = {o.x + float(bx) * pitch + rw * 0.5f, o.y + float(bz) * pitch + rw + bs * 0.5f};
            s.halfSize = {rw * 0.25f, bs * 0.25f};
            s.baseY = w.bridgeDeckZ(bx, bz);
            s.gate = s.centre - glm::vec2(0.0f, bs * 0.3f);
        }
        if (siteAt(s.centre, 10.0f))
            continue;
        s.topY = s.baseY;
        s.house = false;
        s.big = true;
        placeSpots(s);
        m_sites.push_back(s);
        enter(m_sites.back(), Stage::Fenced);
        ++have[2];
    }
}

void ConstructionSystem::markWorkDone(uint32_t site, Need need)
{
    for (Site& s : m_sites)
        if (s.id == site)
            s.worked |= uint8_t(need) & s.needs;
}

void ConstructionSystem::setCrewed(uint32_t site, bool crewed)
{
    for (Site& s : m_sites)
        if (s.id == site)
            s.crewed = crewed;
}

bool ConstructionSystem::advance(uint32_t site)
{
    for (Site& s : m_sites)
        if (s.id == site && s.stage != Stage::Done) {
            const Stage next = nextStage(s);
            if (next == Stage::Done)
                finish(s);
            else
                enter(s, next);
            m_sites.erase(std::remove_if(m_sites.begin(), m_sites.end(), [](const Site& o) { return o.stage == Stage::Done; }), m_sites.end());
            return true;
        }
    return false;
}

void ConstructionSystem::finish(Site& s)
{
    s.stage = Stage::Done;
    ++s.version;
    m_events.push_back({s.id, Stage::Done, s.kind, s.building, {s.centre.x, s.baseY, s.centre.y}});
}

void ConstructionSystem::step(double clockHours)
{
    if (m_clock < 0.0 || clockHours < m_clock) { // first step (or the clock went back: a load)
        m_clock = clockHours;
        return;
    }
    const float work = workingHoursBetween(m_clock, clockHours) * speed;
    m_clock = clockHours;
    if (work <= 0.0f)
        return;
    for (Site& s : m_sites) {
        if (s.stage == Stage::Done)
            continue;
        float left = work;
        for (int guard = 0; guard < 10 && left > 0.0f && s.stage != Stage::Done; ++guard) {
            if (selfServe && !s.crewed && (s.worked & s.needs) != s.needs) {
                // Nobody sends crews yet: they turn up about an hour into the working day.
                const float wait = std::min(left, std::max(0.0f, 1.0f - s.waiting));
                s.waiting += wait;
                left -= wait;
                if (s.waiting >= 1.0f)
                    s.worked = s.needs;
                continue;
            }
            if ((s.worked & s.needs) != s.needs)
                break; // waiting on city services
            const float use = std::min(left, s.stageHours - s.hours);
            s.hours += use;
            left -= use;
            if (s.hours >= s.stageHours - 1e-4f) {
                const Stage next = nextStage(s);
                if (next == Stage::Done)
                    finish(s);
                else
                    enter(s, next);
            }
        }
    }
    m_sites.erase(std::remove_if(m_sites.begin(), m_sites.end(), [](const Site& s) { return s.stage == Stage::Done; }), m_sites.end());
}

std::vector<ConstructionEvent> ConstructionSystem::takeEvents()
{
    std::vector<ConstructionEvent> out;
    out.swap(m_events);
    return out;
}

void ConstructionSystem::save(std::ostream& out) const
{
    for (const Site& s : m_sites)
        out << "site " << s.id << ' ' << int(s.kind) << ' ' << int(s.stage) << ' ' << s.building << ' ' << s.centre.x << ' ' << s.centre.y
            << ' ' << s.halfSize.x << ' ' << s.halfSize.y << ' ' << s.yaw << ' ' << s.baseY << ' ' << s.topY << ' ' << s.floors << ' '
            << int(s.house) << ' ' << int(s.big) << ' ' << s.gate.x << ' ' << s.gate.y << ' ' << s.hours << ' ' << int(s.worked) << ' '
            << s.waiting << '\n';
}

bool ConstructionSystem::loadLine(const std::string& line)
{
    std::istringstream in(line);
    std::string what;
    in >> what;
    if (what != "site")
        return false;
    Site s;
    int kind = 0, stage = 0, house = 0, big = 0, worked = 0;
    if (!(in >> s.id >> kind >> stage >> s.building >> s.centre.x >> s.centre.y >> s.halfSize.x >> s.halfSize.y >> s.yaw >> s.baseY >> s.topY >>
          s.floors >> house >> big >> s.gate.x >> s.gate.y >> s.hours >> worked >> s.waiting))
        return true;
    s.kind = SiteKind(std::clamp(kind, 0, int(SiteKind::Span)));
    s.stage = Stage(std::clamp(stage, 0, int(Stage::Finishing)));
    s.house = house != 0;
    s.big = big != 0;
    s.stageHours = hoursFor(s, s.stage);
    s.needs = needsFor(s, s.stage);
    s.worked = uint8_t(worked) & s.needs;
    placeSpots(s);
    for (Site& o : m_sites)
        if (o.id == s.id)
            return true;
    m_nextId = std::max(m_nextId, s.id + 1);
    m_sites.push_back(s);
    return true;
}

void ConstructionSystem::clear()
{
    m_sites.clear();
    m_events.clear();
    m_clock = -1.0;
    m_nextCityCheck = 0.0;
}

} // namespace sandbox::construction
