#include "interiors/Occupants.h"

#include "Pedestrians.h"
#include "Random.h"
#include "interiors/Business.h"
#include "life/Life.h"
#include "life/Routine.h"
#include "motion/Activities.h"

#include <redline/MeshBuilder.h>
#include <iterator>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace sandbox::interiors {

namespace {

bool near(const glm::vec3& a, const glm::vec3& centre, float radius, float up)
{
    const float dx = a.x - centre.x, dz = a.z - centre.z;
    return dx * dx + dz * dz < radius * radius && std::abs(a.y - centre.y) < up;
}

Pedestrian* findPed(PedestrianSystem& people, uint32_t id)
{
    for (auto& p : people.people())
        if (p->id == id)
            return p.get();
    return nullptr;
}

// What someone does at a spot (the pose comes from motion/Activities).
motion::Activity activityAt(const Occupants::Person& p, uint64_t seed)
{
    using A = motion::Activity;
    if (p.customer) {
        switch (Business(p.business)) {
        case Business::Tavern:
        case Business::Lounge:
            return p.together && seed % 3 != 0 ? A::SitTalk : seed % 4 == 0 ? A::PhoneText : A::Beer;
        case Business::Diner:
        case Business::Pizzeria:
            return seed % 3 == 0 ? A::Coffee : seed % 3 == 1 ? A::Eat : (p.together ? A::SitTalk : A::PhoneText);
        case Business::Bakery:
            return seed % 2 == 0 ? A::Coffee : A::Sandwich;
        default:
            return seed % 2 == 0 ? A::PhoneText : A::Sit;
        }
    }
    switch (p.kind) {
    case Spot::Kind::Seat:
        if (p.together)
            return A::SitTalk;
        return seed % 3 == 0 ? A::PhoneText : A::Sit;
    case Spot::Kind::Desk:
        return seed % 4 == 0 ? A::PhoneCall : A::Sit;
    case Spot::Kind::Stand:
        return seed % 3 == 0 ? A::PhoneText : seed % 3 == 1 ? A::Coffee : A::None;
    case Spot::Kind::Counter:
        return seed % 5 == 0 ? A::PhoneText : A::None;
    case Spot::Kind::Floor:
        return seed % 2 == 0 ? A::Sweep : A::None;
    default:
        return A::None;
    }
}

// How full a place is (0..1) at this hour of this weekday (0 Monday).
float busyness(Business b, float hour, int weekday)
{
    const bool weekend = weekday >= 4; // Friday and Saturday nights, Sunday brunch
    auto bump = [&](float centre, float width) {
        float d = std::abs(hour - centre);
        d = std::min(d, 24.0f - d);
        return std::exp(-0.5f * (d / width) * (d / width));
    };
    float v = 0.15f;
    switch (b) {
    case Business::Tavern:
        v = 0.12f + 0.3f * bump(13.0f, 1.2f) + 0.65f * bump(20.5f, 2.6f);
        break;
    case Business::Lounge:
        v = 0.1f + 0.8f * bump(23.5f, 2.2f);
        break;
    case Business::Diner:
        v = 0.15f + 0.55f * bump(8.0f, 1.1f) + 0.65f * bump(12.5f, 1.0f) + 0.45f * bump(18.5f, 1.2f) + 0.3f * bump(2.0f, 1.0f);
        break;
    case Business::Pizzeria:
        v = 0.1f + 0.5f * bump(12.5f, 1.0f) + 0.6f * bump(19.0f, 1.6f);
        break;
    case Business::Bakery:
        v = 0.15f + 0.6f * bump(8.0f, 1.3f) + 0.25f * bump(15.0f, 1.0f);
        break;
    case Business::Takeout:
        v = 0.1f + 0.4f * bump(19.5f, 2.0f) + 0.35f * bump(1.5f, 1.0f);
        break;
    case Business::Laundromat:
        v = 0.12f + 0.35f * bump(10.0f, 2.0f) + 0.3f * bump(19.0f, 2.0f);
        break;
    default:
        v = 0.15f;
        break;
    }
    if (weekend && (b == Business::Tavern || b == Business::Lounge))
        v += 0.15f;
    return std::clamp(v, 0.0f, 0.95f);
}

// A grown-up civilian look for someone minding a shop.
int standInLook(uint64_t h)
{
    const int n = std::min(kCivilianLooks, int(pedLooks().size()));
    return n > 0 ? int(h % uint64_t(n)) : 0;
}

} // namespace

const Tenancy& Occupants::tenancy(const life::Census& census, const InteriorSystem::PeoplePlaces& places)
{
    const auto key = std::make_pair(places.bx, places.bz);
    auto it = m_tenancy.find(key);
    if (it != m_tenancy.end())
        return it->second.second;
    std::vector<Spot::Kind> posts;
    for (int i : places.posts)
        posts.push_back(places.spots[size_t(i)].spot.kind);
    Tenancy t = lease(census, places.bx, places.bz, places.homes, posts);
    // Keep about the blocks round the player.
    if (m_tenancy.size() > 24)
        m_tenancy.clear();
    return m_tenancy.emplace(key, std::make_pair(nullptr, std::move(t))).first->second.second;
}

void Occupants::refresh(const InteriorSystem& interiors, const life::LifeSystem& life, const glm::vec3& centre)
{
    const auto t0 = std::chrono::steady_clock::now();
    m_present.clear();
    m_stats.asleep = m_stats.home = m_stats.working = m_stats.customers = 0;
    const life::Census& census = life.census();
    const int hourSlot = int(life.hour() * 2.0f); // people move about the flat every half hour

    for (const auto& placesPtr : interiors.peoplePlaces()) {
        const InteriorSystem::PeoplePlaces& P = *placesPtr;
        if (P.spots.empty())
            continue;
        const Tenancy& t = tenancy(census, P);

        // Homes: whoever is in.
        for (size_t h = 0; h < P.homes.size(); ++h) {
            const HomeSlot& home = P.homes[h];
            if (h >= t.household.size() || t.household[h].empty())
                continue;
            std::vector<int> beds, rest;
            bool close = false;
            for (size_t i = 0; i < P.spots.size(); ++i) {
                const auto& s = P.spots[i];
                if (s.building != home.building || s.spot.unit != home.unit || s.spot.workPost())
                    continue;
                (s.spot.kind == Spot::Kind::Bed ? beds : rest).push_back(int(i));
                close = close || near(s.feet, centre, radius, floorsAround);
            }
            if (!close)
                continue;
            std::vector<bool> used(P.spots.size(), false);
            size_t nextBed = 0;
            for (life::ResidentId id : t.household[h]) {
                if (m_shaken.count(id))
                    continue;
                const life::Resident r = census.resident(id);
                const life::Whereabouts w = life.whereNow(r);
                if (w.travelling || (w.doing != life::Doing::Sleep && w.doing != life::Doing::Home))
                    continue;
                int spot = -1;
                const bool asleep = w.doing == life::Doing::Sleep;
                if (asleep) {
                    if (nextBed < beds.size())
                        spot = beds[nextBed++];
                } else if (!rest.empty()) {
                    // Somewhere in the flat (a seat, the stove, the telly), changing every half hour.
                    Random rng(hashOf(0x0CC7ull, uint64_t(id), uint64_t(hourSlot)));
                    const int start = rng.range(0, int(rest.size()) - 1);
                    for (size_t k = 0; k < rest.size() && spot < 0; ++k) {
                        const int j = rest[(size_t(start) + k) % rest.size()];
                        if (!used[size_t(j)])
                            spot = j;
                    }
                }
                if (spot < 0)
                    continue; // in the bath, in the closet: out of sight
                used[size_t(spot)] = true;
                const auto& s = P.spots[size_t(spot)];
                if (!near(s.feet, centre, radius, floorsAround))
                    continue;
                Person p;
                p.id = id;
                p.feet = s.feet;
                p.yaw = s.yaw;
                p.kind = s.spot.kind;
                p.seat = s.spot.seat;
                p.footrest = s.spot.footrest;
                p.look = r.look;
                p.asleep = asleep;
                p.bed = s.piece;
                p.bedSize = {s.spot.pieceSize.x, s.spot.pieceSize.y};
                const std::string& label = h < P.unitLabels.size() ? P.unitLabels[h] : std::string();
                p.what = std::string(asleep ? "asleep in " : "at home in ") + (label.empty() ? "their flat" : label);
                m_present.push_back(p);
                ++(asleep ? m_stats.asleep : m_stats.home);
            }
        }

        // Work posts: whoever's on shift.
        for (size_t k = 0; k < P.posts.size() && k < t.staff.size(); ++k) {
            const auto& s = P.spots[size_t(P.posts[k])];
            if (!near(s.feet, centre, radius, floorsAround))
                continue;
            bool staffed = false;
            for (life::ResidentId id : t.staff[k]) {
                if (m_shaken.count(id))
                    continue;
                const life::Resident r = census.resident(id);
                const life::Whereabouts w = life.whereNow(r);
                if (w.travelling || w.doing != life::Doing::Work || w.bx != P.bx || w.bz != P.bz)
                    continue;
                Person p;
                p.id = id;
                p.feet = s.feet;
                p.yaw = s.yaw;
                p.kind = s.spot.kind;
                p.seat = s.spot.seat;
                p.footrest = s.spot.footrest;
                p.look = r.look;
                p.what = "on shift at " + (s.place.empty() ? std::string(life::occupationName(r.job)) : s.place);
                m_present.push_back(p);
                ++m_stats.working;
                staffed = true;
                break; // one to a post at a time
            }
            // An open shop is never left with nobody at the till: whoever minds it
            // (the owner, family, a cousin covering) when no worker the census knows is in.
            if (!staffed && s.open >= 0.0f && withinHours(life.hour(), s.open, s.close)) {
                const uint64_t h = hashOf(0x5709Eull, uint64_t(P.bx), uint64_t(P.bz), uint64_t(k));
                const life::ResidentId stand = kStandIn | life::ResidentId(h & 0x7FFFFFFFu);
                if (m_shaken.count(stand))
                    continue;
                Person p;
                p.id = stand;
                p.feet = s.feet;
                p.yaw = s.yaw;
                p.kind = s.spot.kind;
                p.seat = s.spot.seat;
                p.footrest = s.spot.footrest;
                p.look = standInLook(h);
                p.what = "minding " + (s.place.empty() ? std::string("the shop") : s.place);
                m_present.push_back(p);
                ++m_stats.working;
            }
        }

        // Customers: the bar's regulars, the lunch crowd, someone waiting on a wash.
        // Strangers to the census (they live all over the city); how full the place
        // is goes by the trade and the hour, and who's in changes every half hour.
        if (customers) {
            const bool raining = life.raining();
            const float hour = life.hour();
            for (size_t i = 0; i < P.spots.size(); ++i) {
                const auto& s = P.spots[i];
                if (!s.spot.customer || s.business < 0 || s.open < 0.0f || !withinHours(hour, s.open, s.close))
                    continue;
                if (!near(s.feet, centre, radius, floorsAround))
                    continue;
                const float busy = std::min(0.95f, busyness(Business(s.business), hour, life.weekday()) + (raining ? 0.1f : 0.0f));
                // Each seat turns over on its own clock (a 40-90 minute stay, staggered), so the
                // room never empties and refills all at once.
                const uint64_t seatSeed = hashOf(0x5EA7ull, uint64_t(P.bx), uint64_t(P.bz), uint64_t(i));
                const int stay = 40 + int(seatSeed % 51u);
                const int visit = int((hour * 60.0f + float((seatSeed >> 8) % uint64_t(stay))) / float(stay));
                const uint64_t h = hashOf(0xC057ull, seatSeed, uint64_t(visit));
                if (float(h % 1000u) / 1000.0f >= busy)
                    continue;
                const life::ResidentId stand = kStandIn | life::ResidentId(h & 0x7FFFFFFFu);
                if (m_shaken.count(stand))
                    continue;
                Person p;
                p.id = stand;
                p.feet = s.feet;
                p.yaw = s.yaw;
                p.kind = s.spot.kind;
                p.seat = s.spot.seat;
                p.footrest = s.spot.footrest;
                p.look = standInLook(h >> 8);
                p.customer = true;
                p.business = s.business;
                p.what = "out at " + (s.place.empty() ? std::string("the bar") : s.place);
                m_present.push_back(p);
                ++m_stats.customers;
            }
        }
    }

    // Two or more sitting close together: they talk.
    for (Person& a : m_present)
        if (a.kind == Spot::Kind::Seat)
            for (const Person& b : m_present)
                if (&a != &b && b.kind == Spot::Kind::Seat && glm::length(a.feet - b.feet) < 3.2f &&
                    std::abs(a.feet.y - b.feet.y) < 1.0f)
                    a.together = true;

    // Nearest first, up to the cap.
    std::sort(m_present.begin(), m_present.end(), [&](const Person& a, const Person& b) {
        return glm::length(a.feet - centre) < glm::length(b.feet - centre);
    });
    if (int(m_present.size()) > cap)
        m_present.resize(size_t(cap));
    m_stats.refreshMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

void Occupants::sync(PedestrianSystem& people)
{
    // Who's already in the world: still wanted where they are, moved on, or had a fright.
    for (auto it = m_peds.begin(); it != m_peds.end();) {
        Pedestrian* p = findPed(people, it->second.ped);
        if (!p) { // removed by someone else (taken away by the paramedics...)
            m_shaken.insert(it->first);
            it = m_peds.erase(it);
            continue;
        }
        if (p->state != Pedestrian::State::Idle) {
            // A fright (a gun, a shot, a punch): from here on they're the street crowd's.
            p->stationed = false;
            p->seatHeight = -1.0f;
            p->footrest = -1.0f;
            p->activity = motion::Activity::None;
            m_shaken.insert(it->first);
            ++m_stats.letGo;
            it = m_peds.erase(it);
            continue;
        }
        const auto want = std::find_if(m_present.begin(), m_present.end(), [&](const Person& q) { return q.id == it->first; });
        if (want == m_present.end() || glm::length(want->feet - it->second.at.feet) > 0.05f || want->kind != it->second.at.kind) {
            people.remove(it->second.ped);
            it = m_peds.erase(it);
            continue;
        }
        ++it;
    }
    // Newcomers.
    for (const Person& q : m_present) {
        if (m_peds.count(q.id))
            continue;
        const uint32_t pid = people.spawnStaff(q.feet, q.yaw, q.look);
        Pedestrian* p = findPed(people, pid);
        if (!p)
            continue;
        p->resident = (q.id & kStandIn) ? 0u : q.id; // the street crowd won't spawn them twice
        // Already in their pose when first drawn (no blend from standing up).
        p->poseSource = -1;
        p->inertia.reset();
        motion::Activity a = q.asleep ? motion::Activity::None : activityAt(q, hashOf(uint64_t(q.id), 0xAC7ull));
        if (q.seat >= 0.0f && !q.asleep) {
            // Sitting needs a seated clip for this person's variant: find a seed that has one
            // (some variants' clips may not be installed), else plain sitting.
            const motion::Activity base = motion::activityInfo(a).seated ? a : motion::Activity::Sit;
            redline::physics::HumanoidPose probe;
            bool ok = false;
            for (uint64_t k = 0; k < 8 && !ok; ++k) {
                if (k > 0)
                    p->seed = hashOf(uint64_t(pid), 0x57AFFull, k);
                ok = motion::activityPose(base, 0.0f, uint32_t(p->seed), probe);
            }
            if (!ok && base != motion::Activity::Sit)
                a = motion::Activity::Sit;
        }
        if (q.seat >= 0.0f && !q.asleep) {
            p->seatHeight = q.seat;
            p->footrest = q.footrest;
            p->sitBlend = 1.0f;
        }
        if (a != motion::Activity::None && (q.seat < 0.0f || motion::activityInfo(a).seated || motion::activityInfo(a).walkable)) {
            p->activity = a;
            p->activityTime = float(q.id % 97) * 0.37f; // not all in step
            p->activityBlend = 1.0f;
            p->activityFor = 1e6f;
        }
        m_peds[q.id] = {pid, q};
        ++m_stats.spawned;
    }
    // The sleepers lie in their beds (the step stands everyone up first).
    for (auto& [id, in] : m_peds)
        if (in.at.asleep)
            if (Pedestrian* p = findPed(people, in.ped))
                people.poseLying(*p, in.at.feet + glm::vec3(0.0f, 0.11f, 0.0f), in.at.yaw);
}

void Occupants::clear(PedestrianSystem& people)
{
    for (auto& [id, in] : m_peds)
        people.remove(in.ped);
    m_peds.clear();
    m_present.clear();
}

std::vector<glm::vec3> Occupants::sleepers() const
{
    std::vector<glm::vec3> out;
    for (const Person& p : m_present)
        if (p.asleep)
            out.push_back(p.feet);
    return out;
}

std::vector<Occupants::Duvet> Occupants::duvets() const
{
    std::vector<Duvet> out;
    std::vector<glm::vec3> beds;
    for (const Person& p : m_present) {
        if (!p.asleep || p.bedSize.x <= 0.1f)
            continue;
        bool seen = false;
        for (const glm::vec3& b : beds)
            seen = seen || glm::length(b - p.bed) < 0.05f;
        if (seen)
            continue;
        beds.push_back(p.bed);
        // The sleepers face the foot of the bed: the duvet runs from their chests to there.
        const glm::vec3 f(std::sin(p.yaw), 0.0f, std::cos(p.yaw)), x(f.z, 0.0f, -f.x);
        const float len = p.bedSize.y, chest = -len * 0.5f + 0.52f;
        Duvet d;
        d.basis = glm::mat3(x * (p.bedSize.x - 0.06f), glm::vec3(0.0f, 1.0f, 0.0f), f * (len * 0.5f - chest - 0.02f));
        d.position = p.bed + f * chest + glm::vec3(0.0f, 0.005f, 0.0f);
        d.style = int(hashOf(uint64_t(p.id / 4u), 0xD07Eull) % uint64_t(kDuvetStyles));
        out.push_back(d);
    }
    return out;
}

redline::MeshData Occupants::duvetMesh(int style)
{
    static const glm::vec3 covers[kDuvetStyles] = {
        {0.92f, 0.90f, 0.86f}, // white cotton
        {0.55f, 0.62f, 0.52f}, // sage
        {0.22f, 0.27f, 0.40f}, // navy
        {0.74f, 0.55f, 0.52f}, // dusty rose
    };
    const glm::vec3 col = covers[std::clamp(style, 0, kDuvetStyles - 1)];
    // Across: the fold down the sides, the soft rise over the sleepers.
    const float xs[] = {-0.53f, -0.515f, -0.5f, -0.46f, -0.39f, -0.2f, 0.0f, 0.2f, 0.39f, 0.46f, 0.5f, 0.515f, 0.53f};
    const float ys[] = {-0.26f, -0.12f, 0.0f, 0.13f, 0.25f, 0.29f, 0.3f, 0.29f, 0.25f, 0.13f, 0.0f, -0.12f, -0.26f};
    // Along: turned down at the chest, flat over the legs, falling over the foot.
    const float zs[] = {0.0f, 0.04f, 0.12f, 0.3f, 0.5f, 0.7f, 0.86f, 0.95f, 1.0f, 1.012f};
    const float zk[] = {0.55f, 0.95f, 1.0f, 1.0f, 0.92f, 0.85f, 0.75f, 0.45f, 0.0f, 0.0f}; // how much of the rise
    const float zd[] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -0.24f};    // the drop at the foot
    const int nx = int(std::size(xs)), nz = int(std::size(zs));
    auto P = [&](int i, int j) {
        float y = ys[i] > 0.0f ? ys[i] * zk[j] : ys[i];
        y += zd[j];
        // A little rumple, the same on every bed of this cover.
        y += 0.008f * std::sin(float(i) * 2.1f + float(j) * 1.3f + float(style));
        return glm::vec3(xs[i], y, zs[j]);
    };
    redline::MeshBuilder mb;
    for (int j = 0; j + 1 < nz; ++j)
        for (int i = 0; i + 1 < nx; ++i) {
            // A turned-down band at the chest: the sheet's white edge.
            const glm::vec3 c = j == 0 ? glm::vec3(0.95f, 0.94f, 0.92f) : col;
            mb.quad(P(i, j), P(i, j + 1), P(i + 1, j + 1), P(i + 1, j), c, redline::Material::Interior);
        }
    // The chest edge, so the turn-down has thickness from above.
    for (int i = 0; i + 1 < nx; ++i)
        mb.quad(P(i, 0) - glm::vec3(0.0f, 0.03f, 0.0f), P(i, 0), P(i + 1, 0), P(i + 1, 0) - glm::vec3(0.0f, 0.03f, 0.0f),
                glm::vec3(0.95f, 0.94f, 0.92f), redline::Material::Interior);
    return mb.data();
}

uint32_t Occupants::pedestrianOf(life::ResidentId id) const
{
    const auto it = m_peds.find(id);
    return it == m_peds.end() ? 0u : it->second.ped;
}

} // namespace sandbox::interiors
