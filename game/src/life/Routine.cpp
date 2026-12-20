#include "Routine.h"

#include "../Random.h"
#include "../World.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::life {

namespace {

const char* kDoing[] = {"asleep", "at home", "on the way", "at work", "at school", "at lunch", "running errands",
                        "shopping", "at the gym", "jogging", "walking the dog", "having a drink", "at dinner",
                        "out for the night", "at church", "in the park", "at the beach", "at the ballgame"};

struct Builder {
    const Census& census;
    const Resident& r;
    DayPlan& plan;
    float t = 0.0f;
    int bx = 0, bz = 0;
    glm::vec2 at{0.0f};
    Doing cur = Doing::Home;

    void stay(Doing d, float until)
    {
        if (until <= t + 1e-3f)
            return;
        if (plan.count > 0) {
            Stop& last = plan.stops[size_t(plan.count - 1)];
            if (last.doing == d && last.bx == bx && last.bz == bz && std::abs(last.to - t) < 1e-3f) {
                last.to = until;
                t = until;
                cur = d;
                return;
            }
        }
        Stop s;
        s.from = t;
        s.to = until;
        s.doing = d;
        s.bx = bx;
        s.bz = bz;
        s.at = at;
        if (plan.add(s))
            cur = d;
        t = until;
    }
    // Goes to a place, leaving now, or in time to get there by `arriveBy` (filling the wait with what they're doing).
    void goTo(int nbx, int nbz, glm::vec2 where, float arriveBy = -1.0f)
    {
        const float d = glm::length(where - at);
        if (d < 1.0f && nbx == bx && nbz == bz) {
            if (arriveBy > t)
                stay(cur, arriveBy);
            return;
        }
        const Mode m = travelMode(r, d);
        const float h = travelHours(m, d);
        const float leave = arriveBy >= 0.0f ? std::max(t, arriveBy - h) : t;
        stay(cur, leave);
        Stop s;
        s.from = t;
        s.to = t + h;
        s.doing = Doing::Travel;
        s.bx = nbx;
        s.bz = nbz;
        s.at = where;
        s.fromBx = bx;
        s.fromBz = bz;
        s.fromAt = at;
        s.mode = m;
        plan.add(s);
        t += h;
        bx = nbx;
        bz = nbz;
        at = where;
        cur = Doing::Home; // replaced by the next stay
    }
    void goHome(float arriveBy = -1.0f) { goTo(r.homeBx, r.homeBz, r.home, arriveBy); }
    // Somewhere with this amenity near (cx, cz); true if found (and gone to).
    bool visit(uint16_t amenity, int cx, int cz, int radius, uint64_t salt, Doing d, float hours, float arriveBy = -1.0f)
    {
        int x = 0, z = 0;
        if (!census.nearest(cx, cz, amenity, radius, mixHash(r.seed, salt), x, z))
            return false;
        goTo(x, z, census.doorOn(x, z, hashOf(uint64_t(x), uint64_t(z), salt & 3)), arriveBy);
        stay(d, t + hours);
        return true;
    }
};

} // namespace

const char* doingName(Doing d) { return kDoing[size_t(d)]; }

bool outdoors(Doing d)
{
    switch (d) {
    case Doing::Travel:
    case Doing::Jog:
    case Doing::DogWalk:
    case Doing::Park:
    case Doing::Beach:
    case Doing::Event:
        return true;
    default:
        return false;
    }
}

const char* modeName(Mode m) { return m == Mode::Walk ? "on foot" : m == Mode::Transit ? "by El or bus" : "by car"; }

Mode travelMode(const Resident& r, float metres)
{
    if (metres < 1300.0f)
        return Mode::Walk;
    if (r.car && metres > 900.0f) {
        // Downtown jobs: most leave the car at home and take the El.
        return (mixHash(r.seed, 0xCA4) % 10) < 6 ? Mode::Drive : Mode::Transit;
    }
    return Mode::Transit;
}

float travelHours(Mode m, float metres)
{
    switch (m) {
    case Mode::Walk: return metres / 1.3f / 3600.0f + 0.02f;
    case Mode::Transit: return 0.2f + metres / 8.0f / 3600.0f;  // walk to the stop, wait, ride, walk
    default: return 0.12f + metres / 9.0f / 3600.0f;            // to the car, traffic, parking
    }
}

bool schoolDay(const DayContext& c)
{
    // Late August to mid June, Monday to Friday, off at Christmas.
    if (c.weekday >= 5)
        return false;
    if (c.dayOfYear >= 163.0f && c.dayOfYear < 236.0f)
        return false;
    if (c.dayOfYear >= 354.0f || c.dayOfYear < 3.0f)
        return false;
    return true;
}

bool beachSeason(const DayContext& c)
{
    // The Friday before Memorial Day (late May) to Labor Day (early September).
    return c.dayOfYear >= 142.0f && c.dayOfYear <= 245.0f;
}

DayPlan planDay(const Census& census, const Resident& r, const DayContext& c)
{
    DayPlan plan;
    Random rng(hashOf(r.seed, c.day, 0xDA7));
    Builder b{census, r, plan};
    b.bx = r.homeBx;
    b.bz = r.homeBz;
    b.at = r.home;
    const bool weekend = c.weekday >= 5;
    const bool friSat = c.weekday == 4 || c.weekday == 5;
    const float outdoorsMood = (c.wet ? 0.3f : 1.0f) * (c.tempC < -5.0f ? 0.35f : c.tempC < 5.0f ? 0.65f : 1.0f);

    // Work today?
    bool works = r.employed() && r.job != Occupation::Stadium && r.worksOn(c.weekday) && worksOutside(r.job) &&
                 !(r.workFromHomeFridays && c.weekday == 4);
    float shiftStart = r.shiftStart + rng.range(-0.08f, 0.08f), shiftLength = r.shiftLength;
    if (r.job == Occupation::Stadium && c.gameStart >= 0.0f && r.workBx >= 0 &&
        std::abs(r.workBx - c.gameBx) + std::abs(r.workBz - c.gameBz) <= 3) {
        works = true;
        shiftStart = c.gameStart - 3.0f;
        shiftLength = c.gameEnd - c.gameStart + 4.0f;
    }
    const bool learns = (r.job == Occupation::Student || r.job == Occupation::Child) && r.workBx >= 0 && schoolDay(c);
    const bool nightShift = works && (shiftStart >= 20.0f || shiftStart < 3.0f);
    if (nightShift && shiftStart < 3.0f)
        shiftStart += 24.0f;
    const float commute = r.employed() || learns ? travelHours(travelMode(r, glm::length(r.work - r.home)), glm::length(r.work - r.home)) : 0.0f;

    // Getting up.
    float wake = 6.6f + 1.3f * r.chrono + (weekend ? 1.3f : 0.0f) + rng.range(-0.4f, 0.4f);
    if (r.job == Occupation::Retired)
        wake += 0.5f;
    if (works && !nightShift)
        wake = std::min(wake, shiftStart - commute - rng.range(0.6f, 1.1f));
    if (learns)
        wake = std::min(wake, r.shiftStart - commute - rng.range(0.5f, 0.9f));
    if (nightShift)
        wake = 13.0f + rng.range(-0.75f, 1.25f);
    wake = std::max(wake, 3.5f);
    float bed = 22.9f + 1.3f * r.chrono + (friSat ? 1.0f : 0.0f) + rng.range(-0.5f, 0.5f);
    if (r.job == Occupation::Retired)
        bed -= 0.6f;
    plan.wake = wake;
    b.t = wake;
    b.cur = Doing::Home;
    b.stay(Doing::Home, wake + rng.range(0.25f, 0.6f));

    // The morning.
    if (r.has(DogOwner)) {
        int px = r.homeBx, pz = r.homeBz;
        glm::vec2 spot = census.doorOn(px, pz, mixHash(r.seed, c.day));
        if (census.nearest(r.homeBx, r.homeBz, AmPark, 3, r.seed, px, pz))
            spot = census.doorOn(px, pz, mixHash(r.seed, 0xD06));
        b.goTo(px, pz, spot);
        b.stay(Doing::DogWalk, b.t + rng.range(0.25f, 0.5f));
        b.goHome();
    }
    if (r.has(Jogger) && rng.chance(0.45f * outdoorsMood) && (!works || b.t + 1.0f < shiftStart - commute)) {
        int px = r.homeBx, pz = r.homeBz;
        if (census.nearest(r.homeBx, r.homeBz, uint16_t(AmPark | AmBeach), 6, r.seed, px, pz)) {
            b.goTo(px, pz, census.doorOn(px, pz, mixHash(r.seed, 0x106)));
            b.stay(Doing::Jog, b.t + rng.range(0.45f, 0.8f));
            b.goHome();
        }
    }
    if (r.has(Gym) && r.chrono < -0.2f && rng.chance(0.5f) && (!works || b.t + 1.5f < shiftStart - commute))
        if (b.visit(AmGym, r.homeBx, r.homeBz, 6, 0x6A1, Doing::Gym, rng.range(0.8f, 1.2f)))
            b.goHome();

    if (works || learns) {
        const Doing at = learns ? Doing::School : Doing::Work;
        const float start = learns ? r.shiftStart : shiftStart;
        const float end = start + (learns ? r.shiftLength : shiftLength);
        b.goTo(r.workBx, r.workBz, r.work, start);
        b.stay(at, std::max(b.t, start));
        // Lunch out near work (office workers, tradesmen, shop staff).
        const bool lunchable = !learns && end - start >= 7.0f && start < 11.5f && end > 13.5f &&
                               (r.job == Occupation::Office || r.job == Occupation::Trades || r.job == Occupation::Retail ||
                                r.job == Occupation::Public || r.job == Occupation::Health);
        // A coffee run mid-morning (offices and shops downtown empty onto the sidewalk for ten minutes).
        const bool desk = !learns && (r.job == Occupation::Office || r.job == Occupation::Public || r.job == Occupation::Health);
        if (desk && start < 9.75f && end > 11.5f && rng.chance(0.35f)) {
            b.stay(at, 9.75f + rng.range(0.0f, 1.25f));
            if (b.visit(AmDiner, r.workBx, r.workBz, 2, 0xC0F, Doing::Errand, rng.range(0.1f, 0.25f)))
                b.goTo(r.workBx, r.workBz, r.work);
        }
        if (lunchable && rng.chance(r.has(EatsOut) ? 0.75f : 0.3f)) {
            const float lunch = 11.75f + rng.range(0.0f, 1.25f);
            b.stay(at, lunch);
            if (b.visit(AmDiner, r.workBx, r.workBz, 3, 0x1C4, Doing::Lunch, rng.range(0.35f, 0.75f)))
                b.goTo(r.workBx, r.workBz, r.work);
        }
        if (desk && end > 16.5f && start < 13.0f && rng.chance(0.25f)) {
            b.stay(at, std::max(b.t, 14.5f + rng.range(0.0f, 1.5f)));
            if (b.visit(AmDiner, r.workBx, r.workBz, 2, 0xC10, Doing::Errand, rng.range(0.1f, 0.2f)))
                b.goTo(r.workBx, r.workBz, r.work);
        }
        b.stay(at, std::max(b.t, end));
        if (nightShift) {
            // Off in the morning: straight home to bed.
            b.goHome();
            plan.bed = b.t + 0.3f;
            b.stay(Doing::Home, plan.bed);
            return plan;
        }
        // After work.
        const bool drinks = r.age >= 21 && !learns &&
                            ((r.has(BarRegular) && rng.chance(0.35f)) ||
                             (r.job == Occupation::Office && (c.weekday == 3 || c.weekday == 4) && rng.chance(0.3f)));
        if (drinks && b.visit(AmBar, r.workBx, r.workBz, 3, 0xD41, Doing::Drink, rng.range(0.9f, 2.3f))) {
        } else if (r.has(Gym) && r.chrono >= -0.2f && rng.chance(0.5f)) {
            b.visit(AmGym, r.homeBx, r.homeBz, 6, 0x6A2, Doing::Gym, rng.range(0.8f, 1.2f));
        } else if (learns && r.age >= 16 && rng.chance(0.35f * outdoorsMood)) {
            int px = r.homeBx, pz = r.homeBz;
            if (census.nearest(r.homeBx, r.homeBz, AmPark, 6, r.seed, px, pz)) {
                b.goTo(px, pz, census.doorOn(px, pz, mixHash(r.seed, c.day + 3)));
                b.stay(Doing::Park, b.t + rng.range(0.7f, 2.0f));
            }
        }
        if (rng.chance(0.3f))
            b.visit(AmGrocery, r.homeBx, r.homeBz, 4, 0x6C0 + uint64_t(c.day % 3), Doing::Errand, rng.range(0.25f, 0.5f));
        b.goHome();
    } else {
        // A day off (or no job): church, brunch, the ballgame, the beach, the park, shopping, errands.
        const bool retired = r.job == Occupation::Retired;
        b.stay(Doing::Home, std::max(b.t, wake + rng.range(0.5f, 2.0f)));
        if (c.weekday == 6 && r.has(Churchgoer) && rng.chance(0.8f)) {
            const float mass = rng.chance(0.5f) ? 9.0f : 10.5f;
            int x = 0, z = 0;
            if (census.nearest(r.homeBx, r.homeBz, AmChurch, 10, r.family, x, z)) {
                b.goTo(x, z, census.doorOn(x, z, hashOf(uint64_t(x), uint64_t(z), 0xC4)), mass);
                b.stay(Doing::Church, b.t + 1.2f);
                b.goHome();
            }
        }
        if (weekend && r.has(EatsOut) && rng.chance(0.4f)) {
            b.stay(Doing::Home, std::max(b.t, 10.25f + rng.range(0.0f, 1.0f)));
            if (b.visit(AmDiner, r.homeBx, r.homeBz, 4, 0xB4C, Doing::Lunch, rng.range(0.8f, 1.5f)))
                b.goHome();
        }
        const bool game = c.gameStart >= 0.0f && r.age >= 14 &&
                          ((r.has(BallFan) && rng.chance(0.45f)) || rng.chance(0.015f)) &&
                          std::hypot(float(r.homeBx - c.gameBx), float(r.homeBz - c.gameBz)) * census.world().pitch() < 9000.0f;
        if (game) {
            // Pregame at a bar by the ballpark, the game, maybe one after.
            const float pre = c.gameStart - rng.range(1.2f, 2.2f);
            int x = c.gameBx, z = c.gameBz;
            if (r.age >= 21 && census.nearest(c.gameBx, c.gameBz, AmBar, 4, r.seed, x, z) && rng.chance(0.6f)) {
                b.goTo(x, z, census.doorOn(x, z, hashOf(uint64_t(x), uint64_t(z), r.seed & 3)), pre);
                b.stay(Doing::Drink, c.gameStart - rng.range(0.3f, 0.6f));
            }
            b.goTo(c.gameBx, c.gameBz, census.doorOn(c.gameBx, c.gameBz, mixHash(r.seed, 0xBA11)),
                   b.t < c.gameStart - 0.5f ? c.gameStart - rng.range(0.2f, 0.5f) : -1.0f);
            b.stay(Doing::Ballgame, c.gameEnd + rng.range(-0.2f, 0.1f));
            if (r.age >= 21 && rng.chance(0.3f))
                b.visit(AmBar, c.gameBx, c.gameBz, 4, 0xA1C, Doing::Drink, rng.range(0.7f, 1.8f));
            b.goHome();
        } else if (beachSeason(c) && c.tempC >= 22.0f && !c.wet &&
                   ((r.has(BeachGoer) && rng.chance(0.55f)) || rng.chance(0.05f)) && !retired) {
            int x = 0, z = 0;
            if (census.nearest(r.homeBx, r.homeBz, AmBeach, 40, r.seed, x, z)) {
                b.stay(Doing::Home, std::max(b.t, 11.5f + rng.range(0.0f, 2.5f)));
                b.goTo(x, z, census.doorOn(x, z, mixHash(r.seed, c.day)));
                b.stay(Doing::Beach, std::min(19.25f, b.t + rng.range(1.8f, 5.0f)));
                b.goHome();
            }
        } else if (r.has(ParkGoer) && rng.chance(0.45f * outdoorsMood) && c.tempC > 5.0f) {
            int x = 0, z = 0;
            if (census.nearest(r.homeBx, r.homeBz, AmPark, 6, r.seed, x, z)) {
                b.stay(Doing::Home, std::max(b.t, retired ? 9.0f + rng.range(0.0f, 1.0f) : 13.0f + rng.range(0.0f, 2.5f)));
                b.goTo(x, z, census.doorOn(x, z, mixHash(r.seed, c.day + 7)));
                b.stay(Doing::Park, b.t + rng.range(0.8f, 2.6f));
                b.goHome();
            }
        }
        if ((r.has(Shopper) && rng.chance(0.5f)) || (weekend && rng.chance(0.15f))) {
            b.stay(Doing::Home, std::max(b.t, 12.5f + rng.range(0.0f, 3.0f)));
            if (b.visit(AmGrocery, r.homeBx, r.homeBz, 12, 0x5409 + uint64_t(c.day % 5), Doing::Shopping, rng.range(0.8f, 2.2f)))
                b.goHome();
        }
        if (rng.chance(retired ? 0.65f : 0.4f)) {
            b.stay(Doing::Home, std::max(b.t, (retired ? 10.0f : 11.0f) + rng.range(0.0f, 5.0f)));
            if (b.visit(AmGrocery, r.homeBx, r.homeBz, 4, 0xE44 + uint64_t(c.day % 3), Doing::Errand, rng.range(0.25f, 0.6f)))
                b.goHome();
        }
        if (retired && r.has(EatsOut) && rng.chance(0.4f) && b.t < 11.5f) {
            b.stay(Doing::Home, 11.75f + rng.range(0.0f, 0.75f));
            if (b.visit(AmDiner, r.homeBx, r.homeBz, 4, 0x1C5, Doing::Lunch, rng.range(0.6f, 1.2f)))
                b.goHome();
        }
    }

    // The evening: the dog again, dinner out, a night out.
    if (r.has(DogOwner) && b.t < 21.0f) {
        b.stay(Doing::Home, std::max(b.t, 18.5f + rng.range(0.0f, 2.0f)));
        int px = r.homeBx, pz = r.homeBz;
        glm::vec2 spot = census.doorOn(px, pz, mixHash(r.seed, c.day + 11));
        if (census.nearest(r.homeBx, r.homeBz, AmPark, 3, r.seed, px, pz))
            spot = census.doorOn(px, pz, mixHash(r.seed, 0xD07));
        b.goTo(px, pz, spot);
        b.stay(Doing::DogWalk, b.t + rng.range(0.2f, 0.45f));
        b.goHome();
    }
    if (r.has(EatsOut) && rng.chance(friSat || weekend ? 0.45f : 0.2f) && b.t < 20.0f) {
        b.stay(Doing::Home, std::max(b.t, 18.5f + rng.range(0.0f, 1.5f)));
        if (b.visit(AmDiner, r.homeBx, r.homeBz, 5, 0xD1E + uint64_t(c.day % 4), Doing::Dinner, rng.range(0.9f, 1.6f)))
            b.goHome();
    }
    const bool sundayMorning = c.weekday == 5; // Saturday night runs into Sunday morning
    const bool clubNight = r.has(Clubber) && rng.chance(friSat ? 0.6f : c.weekday == 3 ? 0.25f : 0.05f);
    const bool barNight = !clubNight && r.has(BarRegular) && rng.chance(friSat ? 0.5f : 0.22f);
    if ((clubNight || barNight) && b.t < 23.5f) {
        b.stay(Doing::Home, std::max(b.t, (clubNight ? 22.0f : 20.5f) + rng.range(0.0f, 1.5f)));
        int x = 0, z = 0;
        const uint16_t want = clubNight ? uint16_t(AmClub | AmLateBar) : AmBar;
        if (census.nearest(r.homeBx, r.homeBz, want, clubNight ? 24 : 4, mixHash(r.seed, c.day), x, z)) {
            const bool late = (census.block(x, z).amenities & (AmClub | AmLateBar)) != 0;
            // Bars stop serving at 2 (3 on Saturday night); late bars at 4 (5).
            const float close = (late ? 28.0f : 26.0f) + (sundayMorning ? 1.0f : 0.0f);
            const float leave = rng.chance(0.55f) ? close - rng.range(0.0f, 0.15f) : std::min(close, b.t + rng.range(1.5f, 4.0f));
            b.goTo(x, z, census.doorOn(x, z, hashOf(uint64_t(x), uint64_t(z), 0xBA4)));
            b.stay(Doing::NightOut, std::max(b.t + 0.5f, leave));
            b.goHome();
        }
    }
    b.goHome();
    plan.bed = std::max(bed, b.t + 0.2f);
    b.stay(Doing::Home, plan.bed);
    return plan;
}

Whereabouts whereAt(const Census& census, const Resident& r, const DayContext& today, const DayContext& yesterday,
                    float hour)
{
    Whereabouts w;
    w.bx = r.homeBx;
    w.bz = r.homeBz;
    w.at = r.home;
    w.doing = Doing::Sleep;
    if (r.id == kNobody)
        return w;
    const DayPlan prev = planDay(census, r, yesterday);
    const DayPlan* plan = nullptr;
    DayPlan now;
    float h = hour;
    if (prev.bed > 24.0f && hour + 24.0f < prev.bed) {
        plan = &prev;
        h = hour + 24.0f;
    } else {
        now = planDay(census, r, today);
        plan = &now;
        if (h < now.wake || h >= now.bed) {
            w.until = h < now.wake ? now.wake : 48.0f;
            return w; // asleep at home
        }
    }
    const Stop* s = nullptr;
    for (int i = 0; i < plan->count; ++i)
        if (h >= plan->stops[size_t(i)].from && h < plan->stops[size_t(i)].to) {
            s = &plan->stops[size_t(i)];
            if (i + 1 < plan->count)
                w.next = plan->stops[size_t(i + 1)].doing;
            break;
        }
    if (!s) {
        w.doing = Doing::Home;
        return w;
    }
    w.doing = s->doing;
    w.until = s->to - (plan == &prev ? 24.0f : 0.0f);
    if (s->doing != Doing::Travel) {
        w.bx = s->bx;
        w.bz = s->bz;
        w.at = s->at;
        w.outside = outdoors(s->doing);
        return w;
    }
    w.travelling = true;
    w.mode = s->mode;
    w.from = s->fromAt;
    w.to = s->at;
    w.toBx = s->bx;
    w.toBz = s->bz;
    w.progress = std::clamp((h - s->from) / std::max(1e-3f, s->to - s->from), 0.0f, 1.0f);
    w.since = h - s->from;
    const glm::vec2 d = s->at - s->fromAt;
    const float len = glm::length(d);
    const glm::vec2 dir = len > 1e-3f ? d / len : glm::vec2(1.0f, 0.0f);
    switch (s->mode) {
    case Mode::Walk:
        w.at = glm::mix(s->fromAt, s->at, w.progress);
        w.outside = true;
        break;
    case Mode::Transit: {
        // Walking to the stop (the first quarter) and from it (the last); riding in between.
        const float walk = std::min(350.0f, len * 0.15f);
        if (w.progress < 0.25f) {
            w.at = s->fromAt + dir * (walk * w.progress / 0.25f);
            w.outside = true;
        } else if (w.progress > 0.75f) {
            w.at = s->at - dir * (walk * (1.0f - w.progress) / 0.25f);
            w.outside = true;
        } else
            w.at = glm::mix(s->fromAt, s->at, w.progress);
        break;
    }
    default:
        w.at = glm::mix(s->fromAt, s->at, w.progress);
        w.outside = w.progress < 0.05f || w.progress > 0.95f; // to and from the car
        if (w.progress < 0.05f)
            w.at = s->fromAt;
        else if (w.progress > 0.95f)
            w.at = s->at;
        break;
    }
    const World& world = census.world();
    w.bx = world.blockX(w.at.x);
    w.bz = world.blockZ(w.at.y);
    return w;
}

} // namespace sandbox::life
