#include "life/Changes.h"

#include "life/Census.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ostream>
#include <sstream>

namespace sandbox::life {

namespace {

uint64_t mix(uint64_t x)
{
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdull;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ull;
    x ^= x >> 33;
    return x;
}

float unit(uint64_t x) { return float(mix(x) >> 40) / float(1ull << 24); }

// How far back the turnover is worked out (a year of fortnights): older changes have
// settled in (someone who moved two years ago is just a resident there).
constexpr int kMaxEpochs = 26;

// A block within `reach` of (bx, bz) with homes (to move to) or jobs (to work at).
bool blockNear(const Census& census, int bx, int bz, int reach, uint64_t h, bool homes, int& outBx, int& outBz)
{
    for (int k = 0; k < 12; ++k) {
        const uint64_t g = mix(h + uint64_t(k) * 0x9E3779B97F4A7C15ull);
        const int x = bx + int(g % uint64_t(2 * reach + 1)) - reach, z = bz + int((g >> 20) % uint64_t(2 * reach + 1)) - reach;
        if (!census.inside(x, z) || (x == bx && z == bz))
            continue;
        const BlockCensus& b = census.block(x, z);
        if (homes ? b.homes > 0 : b.jobs > 0) {
            outBx = x;
            outBz = z;
            return true;
        }
    }
    return false;
}

} // namespace

const char* lifeEventName(LifeEventKind k)
{
    switch (k) {
    case LifeEventKind::Moved: return "moved house";
    case LifeEventKind::NewJob: return "started a new job";
    case LifeEventKind::LostJob: return "lost their job";
    case LifeEventKind::Retired: return "retired";
    case LifeEventKind::Baby: return "had a baby";
    case LifeEventKind::Died: return "was killed";
    case LifeEventKind::Funeral: return "was laid to rest";
    case LifeEventKind::LeftTown: return "left town";
    case LifeEventKind::QuitJob: return "quit after the robbery";
    default: return "?";
    }
}

bool turnoverOf(const Census& census, ResidentId id, int epoch, LifeEventKind& kind, int& bx, int& bz)
{
    return turnoverOf(census, id, nullptr, epoch, kind, bx, bz);
}

bool turnoverOf(const Census& census, ResidentId id, const Resident* base, int epoch, LifeEventKind& kind, int& bx, int& bz)
{
    if (epoch < 1)
        return false; // (the first fortnight is the census as it is)
    const uint64_t h = mix(uint64_t(id) * 0x2545F4914F6CDD1Dull + uint64_t(epoch) * 0x9E37ull);
    const float u = float(h >> 40) / float(1ull << 24);
    if (u >= 0.08f && u <= 0.995f)
        return false; // (most fortnights, for most people, nothing changes: no need to look them up)
    const Resident r = base ? *base : census.baseResident(id);
    if (r.id == kNobody || r.age < 18)
        return false;
    bx = r.homeBx;
    bz = r.homeBz;
    // Rates a fortnight, near enough to a big American city's: about one in nine households
    // moves in a year (mostly nearby), job changes and layoffs, retirements, births.
    float t = 0.0045f;
    if (u < t) {
        kind = LifeEventKind::Moved;
        return blockNear(census, r.homeBx, r.homeBz, 10, h ^ 0x30F3ull, true, bx, bz);
    }
    if (r.employed() && r.job != Occupation::Student) {
        if (u < (t += 0.004f)) {
            kind = LifeEventKind::NewJob;
            return blockNear(census, r.workBx, r.workBz, 14, h ^ 0x10Bull, false, bx, bz);
        }
        if (u < (t += 0.0015f)) {
            kind = LifeEventKind::LostJob;
            return true;
        }
        if (r.age >= 62 && u < (t += 0.02f)) {
            kind = LifeEventKind::Retired;
            return true;
        }
    } else if (r.job == Occupation::Unemployed && u < (t += 0.05f)) {
        kind = LifeEventKind::NewJob;
        return blockNear(census, r.homeBx, r.homeBz, 14, h ^ 0x10Bull, false, bx, bz);
    }
    if (r.female && r.age >= 22 && r.age <= 42 && r.inHousehold <= 1 && u > 0.995f) {
        kind = LifeEventKind::Baby;
        return true;
    }
    return false;
}

void LifeChanges::apply(const Census& census, Resident& r) const
{
    // The city's turnover, oldest first (a later move overrides an earlier one).
    const int now = int(std::floor(m_clock / kEpochHours));
    const Resident base = r;
    for (int e = std::max(1, now - kMaxEpochs + 1); e <= now; ++e) {
        LifeEventKind k;
        int bx = 0, bz = 0;
        if (!turnoverOf(census, r.id, &base, e, k, bx, bz))
            continue;
        switch (k) {
        case LifeEventKind::Moved:
            r.homeBx = bx;
            r.homeBz = bz;
            r.home = census.doorOn(bx, bz, r.family ^ uint64_t(e));
            r.moved = true;
            break;
        case LifeEventKind::NewJob:
            r.workBx = bx;
            r.workBz = bz;
            r.work = census.doorOn(bx, bz, r.seed ^ uint64_t(e) * 31u);
            if (r.job == Occupation::Unemployed || r.job == Occupation::Homemaker)
                r.job = (mix(r.seed + uint64_t(e)) & 1) ? Occupation::Retail : Occupation::Food;
            r.newJob = true;
            break;
        case LifeEventKind::LostJob:
        case LifeEventKind::Retired:
            r.workBx = r.workBz = -1;
            r.job = k == LifeEventKind::Retired ? Occupation::Retired : Occupation::Unemployed;
            r.newJob = true;
            break;
        default: break;
        }
    }
    // What Teo did.
    const auto it = m_records.find(r.id);
    if (it == m_records.end())
        return;
    const Record& rec = it->second;
    if (rec.quit >= 0.0 && rec.quit <= m_clock && r.employed()) {
        r.workBx = r.workBz = -1;
        r.job = Occupation::Unemployed;
        r.newJob = true;
    }
    if (rec.died >= 0.0)
        r.gone = 1;
    else if (rec.leaves >= 0.0 && rec.leaves <= m_clock)
        r.gone = 2;
}

void LifeChanges::died(ResidentId id, double when)
{
    Record& rec = m_records[id];
    if (rec.died >= 0.0)
        return;
    rec.died = when;
    scheduleFuneral(m_census, id, when);
}

void LifeChanges::leaveTown(ResidentId id, double when)
{
    Record& rec = m_records[id];
    if (rec.leaves < 0.0 || when < rec.leaves)
        rec.leaves = when;
}

void LifeChanges::quitJob(ResidentId id, double when)
{
    Record& rec = m_records[id];
    if (rec.quit < 0.0)
        rec.quit = when;
}

bool LifeChanges::dead(ResidentId id) const
{
    const auto it = m_records.find(id);
    return it != m_records.end() && it->second.died >= 0.0;
}

bool LifeChanges::leftTown(ResidentId id, double now) const
{
    const auto it = m_records.find(id);
    return it != m_records.end() && it->second.leaves >= 0.0 && it->second.leaves <= now;
}

int LifeChanges::deaths() const
{
    int n = 0;
    for (const auto& [id, r] : m_records)
        n += r.died >= 0.0;
    return n;
}

int LifeChanges::leavers(double now) const
{
    int n = 0;
    for (const auto& [id, r] : m_records)
        n += r.died < 0.0 && r.leaves >= 0.0 && r.leaves <= now;
    return n;
}

void LifeChanges::scheduleFuneral(const Census* census, ResidentId id, double when)
{
    Funeral f;
    f.who = id;
    // Five to eight days on, not a Sunday (game day 0 is a Monday).
    double day = std::floor((when + kFuneralAfterMin + 24.0 * double(mix(id) % 4u)) / 24.0);
    if (int(day) % 7 == 6)
        day += 1.0;
    f.day = day * 24.0;
    if (census) {
        const Resident r = census->baseResident(id);
        int cx = r.homeBx, cz = r.homeBz;
        if (r.id != kNobody && census->nearest(r.homeBx, r.homeBz, AmChurch, 24, r.family, cx, cz)) {
            f.churchBx = cx;
            f.churchBz = cz;
            f.door = census->doorOn(cx, cz, 0xC4u);
        } else if (r.id != kNobody) {
            f.churchBx = r.homeBx;
            f.churchBz = r.homeBz;
            f.door = r.home;
        }
    }
    m_funerals.push_back(f);
}

LifeChanges::Funeral* LifeChanges::funeralAt(double now)
{
    const double hour = now - std::floor(now / 24.0) * 24.0;
    if (hour < 10.0 || hour > 12.5)
        return nullptr;
    const double day = std::floor(now / 24.0) * 24.0;
    for (Funeral& f : m_funerals)
        if (!f.held && std::abs(f.day - day) < 1.0 && f.churchBx >= 0)
            return &f;
    return nullptr;
}

const LifeChanges::Funeral* LifeChanges::funeralFor(ResidentId id) const
{
    for (const Funeral& f : m_funerals)
        if (f.who == id)
            return &f;
    return nullptr;
}

std::vector<LifeEvent> LifeChanges::turnover(const Census& census, int epoch, int bx0, int bz0, int radius) const
{
    std::vector<LifeEvent> out;
    for (int bz = bz0 - radius; bz <= bz0 + radius; ++bz)
        for (int bx = bx0 - radius; bx <= bx0 + radius; ++bx) {
            if (!census.inside(bx, bz))
                continue;
            const int homes = census.block(bx, bz).homes;
            for (int u = 0; u < homes; ++u) {
                const ResidentId id = census.residentOn(bx, bz, u);
                LifeEvent e;
                if (!id || !turnoverOf(census, id, epoch, e.kind, e.bx, e.bz))
                    continue;
                e.who = id;
                e.when = double(epoch) * kEpochHours + double(mix(id ^ uint64_t(epoch)) % uint64_t(kEpochHours));
                out.push_back(e);
            }
        }
    return out;
}

std::vector<LifeEvent> LifeChanges::news(const Census& census, double from, double to, int bx, int bz, int radius) const
{
    std::vector<LifeEvent> out;
    for (int e = std::max(1, int(std::floor(from / kEpochHours))); e <= int(std::floor(to / kEpochHours)); ++e)
        for (const LifeEvent& ev : turnover(census, e, bx, bz, radius))
            if (ev.when >= from && ev.when <= to)
                out.push_back(ev);
    const auto near = [&](ResidentId id) {
        const Resident r = census.baseResident(id);
        return r.id != kNobody && std::abs(r.homeBx - bx) <= radius && std::abs(r.homeBz - bz) <= radius;
    };
    for (const auto& [id, rec] : m_records) {
        if (!near(id))
            continue;
        const auto add = [&](LifeEventKind k, double when) {
            if (when >= from && when <= to)
                out.push_back({k, id, when, census.blockXOf(id), census.blockZOf(id)});
        };
        if (rec.died >= 0.0)
            add(LifeEventKind::Died, rec.died);
        if (rec.leaves >= 0.0)
            add(LifeEventKind::LeftTown, rec.leaves);
        if (rec.quit >= 0.0)
            add(LifeEventKind::QuitJob, rec.quit);
    }
    for (const Funeral& f : m_funerals)
        if (f.held && near(f.who) && f.day + 11.0 >= from && f.day + 11.0 <= to)
            out.push_back({LifeEventKind::Funeral, f.who, f.day + 11.0, f.churchBx, f.churchBz});
    std::sort(out.begin(), out.end(), [](const LifeEvent& a, const LifeEvent& b) { return a.when > b.when; });
    return out;
}

void LifeChanges::save(std::ostream& f) const
{
    char buf[200];
    for (const auto& [id, r] : m_records) {
        std::snprintf(buf, sizeof buf, "lifechange %u %.3f %.3f %.3f\n", id, r.died, r.leaves, r.quit);
        f << buf;
    }
    for (const Funeral& fu : m_funerals) {
        std::snprintf(buf, sizeof buf, "funeral %u %.1f %d %d %.2f %.2f %d\n", fu.who, fu.day, fu.churchBx, fu.churchBz, double(fu.door.x),
                      double(fu.door.y), fu.held ? 1 : 0);
        f << buf;
    }
}

bool LifeChanges::loadLine(const std::string& line)
{
    if (line.rfind("lifechange ", 0) == 0) {
        std::istringstream in(line.substr(11));
        ResidentId id = 0;
        Record r;
        if (in >> id >> r.died >> r.leaves >> r.quit)
            m_records[id] = r;
        return true;
    }
    if (line.rfind("funeral ", 0) == 0) {
        std::istringstream in(line.substr(8));
        Funeral f;
        int held = 0;
        if (in >> f.who >> f.day >> f.churchBx >> f.churchBz >> f.door.x >> f.door.y >> held) {
            f.held = held != 0;
            m_funerals.push_back(f);
        }
        return true;
    }
    return false;
}

void LifeChanges::clear()
{
    m_records.clear();
    m_funerals.clear();
}

} // namespace sandbox::life
