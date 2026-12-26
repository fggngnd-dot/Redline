#include "interiors/Occupants.h"

#include "Pedestrians.h"
#include "Random.h"
#include "Surfaces.h"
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
                p.lounge = s.spot.lounge;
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
                p.lounge = s.spot.lounge;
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
                p.lounge = s.spot.lounge;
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
                p.lounge = s.spot.lounge;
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
            // Back in a sofa or an armchair; up at a table or a desk (stools and bar seats as the clip has them).
            p->seatPose = q.lounge ? 1 : q.kind == Spot::Kind::Desk || (q.kind == Spot::Kind::Seat && q.seat >= 0.42f && q.seat < 0.55f) ? 2 : 0;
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
    std::vector<std::vector<const Person*>> under; // who's in each bed
    for (const Person& p : m_present) {
        if (!p.asleep || p.bedSize.x <= 0.1f)
            continue;
        size_t k = 0;
        while (k < out.size() && glm::length(out[k].bed - p.bed) >= 0.05f)
            ++k;
        if (k == out.size()) {
            out.push_back({});
            out.back().bed = p.bed;
            under.emplace_back();
        }
        under[k].push_back(&p);
    }
    for (size_t k = 0; k < out.size(); ++k) {
        const Person& p = *under[k].front();
        Duvet& d = out[k];
        // The sleepers face the foot of the bed: the duvet runs from their chests to there.
        const glm::vec3 f(std::sin(p.yaw), 0.0f, std::cos(p.yaw)), x(f.z, 0.0f, -f.x);
        const float len = p.bedSize.y;
        // Pulled up to just under the arms: about 0.38 m above the hips.
        const float chest = std::clamp(glm::dot(p.feet - p.bed, f) - 0.38f, -len * 0.5f + 0.3f, -len * 0.5f + 0.7f);
        d.basis = glm::mat3(x * (p.bedSize.x - 0.06f), glm::vec3(0.0f, 1.0f, 0.0f), f * (len * 0.5f - chest));
        d.position = p.bed + f * chest + glm::vec3(0.0f, 0.005f, 0.0f);
        d.style = int(hashOf(uint64_t(p.id / 4u), 0xD07Eull) % uint64_t(kDuvetStyles));
        if (p.bedSize.x < 1.3f) {
            d.shape = Single;
        } else {
            bool left = false, right = false;
            for (const Person* q : under[k])
                (glm::dot(q->feet - p.bed, x) > 0.0f ? right : left) = true;
            d.shape = left && right ? Both : right ? Right : Left;
        }
    }
    return out;
}

redline::MeshData Occupants::duvetMesh(int style, int shape)
{
    static const glm::vec3 covers[kDuvetStyles] = {
        {0.92f, 0.90f, 0.86f}, // white cotton
        {0.55f, 0.62f, 0.52f}, // sage
        {0.22f, 0.27f, 0.40f}, // navy
        {0.74f, 0.55f, 0.52f}, // dusty rose
    };
    const glm::vec3 cover = covers[std::clamp(style, 0, kDuvetStyles - 1)], sheet(0.95f, 0.94f, 0.92f);
    shape = std::clamp(shape, 0, kDuvetShapes - 1);
    // A typical bed it's stretched to (1.0 or 1.6 m across, 1.5 m from the chests to the foot),
    // so the folds, the bodies and the shading come out about the right size in metres.
    const float W = shape == Single ? 1.0f : 1.6f, L = 1.5f;
    // The bodies under it: where they lie across (unit x) and how wide (metres).
    float centres[2] = {0.0f, 0.0f};
    int bodies = 1;
    if (shape == Left || shape == Right) {
        centres[0] = shape == Left ? -0.23f : 0.23f;
    } else if (shape == Both) {
        centres[0] = -0.23f;
        centres[1] = 0.23f;
        bodies = 2;
    }
    // Along a body (metres from the cover's top edge): the chest, the hips, the knees, the
    // toes standing up, then the foot of the mattress.
    auto bodyHigh = [&](float zm) {
        struct K { float z, h, w; };
        // (A body lies about a quarter of a metre deep at the chest with the arms at its sides, the pelvis
        // 0.11 m over the mattress: the cover clears it and drapes off.)
        // (The top edge folds down over the shoulders, so the face on the pillow stays clear.)
        static const K keys[] = {{0.0f, 0.17f, 0.3f}, {0.1f, 0.27f, 0.35f}, {0.24f, 0.31f, 0.36f}, {0.42f, 0.3f, 0.34f}, {0.62f, 0.27f, 0.26f},
                                 {0.9f, 0.24f, 0.23f}, {1.1f, 0.22f, 0.22f}, {1.36f, 0.38f, 0.26f}, {1.46f, 0.24f, 0.28f}, {1.5f, 0.0f, 0.3f}};
        if (zm <= keys[0].z)
            return glm::vec2(keys[0].h, keys[0].w);
        for (size_t i = 1; i < std::size(keys); ++i)
            if (zm <= keys[i].z) {
                float t = (zm - keys[i - 1].z) / (keys[i].z - keys[i - 1].z);
                t = t * t * (3.0f - 2.0f * t);
                return glm::vec2(keys[i - 1].h + (keys[i].h - keys[i - 1].h) * t, keys[i - 1].w + (keys[i].w - keys[i - 1].w) * t);
            }
        return glm::vec2(0.0f, 0.25f);
    };
    // The top: lying flat a few centimetres thick, rising over the bodies, in soft folds.
    const float edgeX = 0.46f;
    auto top = [&](float u, float v) {
        const float zm = v * L;
        const glm::vec2 hw = bodyHigh(zm);
        float rise = 0.0f;
        for (int b = 0; b < bodies; ++b) {
            const float t = std::abs(u - centres[b]) * W / hw.y;
            float g = std::exp(-std::pow(t, 3.0f));
            // A shallow groove between the legs.
            if (zm > 0.55f && zm < 1.3f)
                g -= 0.12f * std::exp(-t * t * 40.0f) * std::sin((zm - 0.55f) / 0.75f * 3.14159f);
            rise = std::max(rise, hw.x * g);
        }
        const float xm = u * W, edge = std::clamp((edgeX - std::abs(u)) * W / 0.12f, 0.0f, 1.0f);
        const float foot = std::clamp((1.0f - v) * L / 0.1f, 0.0f, 1.0f), head = std::clamp(v * L / 0.15f, 0.0f, 1.0f);
        // Folds: long soft ridges running off the bodies to the sides, finer creases over the legs,
        // and sharp-crested wrinkles (a crease is a ridge, not a wave) where the cover lies slack.
        const float sp = float(style) * 1.37f + float(shape) * 0.71f;
        auto crease = [](float a) { const float c = 1.0f - std::abs(std::sin(a)); return c * c * c - 0.25f; };
        float folds = 0.014f * std::sin(xm * 7.0f + zm * 4.0f + sp) + 0.009f * std::sin(-xm * 5.0f + zm * 9.0f + 1.7f) +
                      0.005f * std::sin(xm * 15.0f + zm * 2.5f + 0.6f * sp) + 0.004f * std::sin(zm * 21.0f - xm * 3.0f);
        const float slack = 1.0f - std::clamp(rise / 0.12f, 0.0f, 1.0f) * 0.6f;
        folds += slack * (0.016f * crease(xm * 6.3f - zm * 3.1f + sp) + 0.011f * crease(xm * 3.7f + zm * 7.9f + 2.3f + sp) +
                          0.007f * crease(xm * 13.0f + zm * 11.0f - sp));
        // Bunching where the cover pulls over a body: short creases fanning off its flanks.
        for (int b = 0; b < bodies; ++b) {
            const float dx = (u - centres[b]) * W, t = std::abs(dx) / hw.y;
            folds += 0.012f * std::exp(-std::pow(t - 1.05f, 2.0f) * 10.0f) * crease(zm * 17.0f + dx * 9.0f + sp) * std::min(1.0f, hw.x * 5.0f);
        }
        return 0.04f + rise + folds * head * (0.4f + 0.6f * edge) * foot;
    };
    // Across: the top, rounding over the mattress's edge, hanging down the side.
    std::vector<float> us;
    for (int i = 0; i <= 64; ++i)
        us.push_back(-edgeX + 2.0f * edgeX * float(i) / 64.0f);
    const float hangX[] = {0.475f, 0.49f, 0.5f, 0.507f, 0.512f, 0.515f};
    const float hangY[] = {-0.01f, -0.04f, -0.08f, -0.13f, -0.19f, -0.25f};
    for (int i = 0; i < 6; ++i) {
        us.insert(us.begin(), -hangX[i]);
        us.push_back(hangX[i]);
    }
    // Along: the turned-down top, the length of the bed, rounding over the foot.
    std::vector<float> vs;
    for (int j = 0; j <= 72; ++j)
        vs.push_back(0.97f * float(j) / 72.0f);
    const float hangZ[] = {0.985f, 0.997f, 1.004f, 1.009f, 1.012f};
    const float hangZY[] = {-0.02f, -0.06f, -0.12f, -0.18f, -0.24f};
    for (float z : hangZ)
        vs.push_back(z);
    const int nu = int(us.size()), nv = int(vs.size());
    auto drop = [&](int i, int j) {
        float y = 0.0f;
        if (i < 6)
            y += hangY[5 - i];
        else if (i >= nu - 6)
            y += hangY[i - (nu - 6)];
        if (j > 72)
            y += hangZY[j - 73];
        return y;
    };
    auto P = [&](int i, int j) {
        const float u = us[size_t(i)], v = vs[size_t(j)];
        const float uc = std::clamp(u, -edgeX, edgeX), vc = std::min(v, 0.97f);
        glm::vec3 p(u, top(uc, vc) + drop(i, j), v);
        // The hanging sides fall in loose vertical folds.
        if (drop(i, j) < -0.02f)
            p.x += (u > 0 ? 1.0f : -1.0f) * 0.006f * std::sin(v * L * 9.0f + float(style)) * (i < 6 || i >= nu - 6 ? 1.0f : 0.0f);
        return p;
    };
    redline::MeshData m;
    const int layer = surfaces().cotton;
    std::vector<glm::vec3> pos(size_t(nu * nv));
    for (int j = 0; j < nv; ++j)
        for (int i = 0; i < nu; ++i)
            pos[size_t(j * nu + i)] = P(i, j);
    for (int j = 0; j < nv; ++j)
        for (int i = 0; i < nu; ++i) {
            // Smooth normals from the neighbours, worked out in metres and stored so the stretch
            // to the bed (x by W, z by L) turns them back the right way.
            const glm::vec3 a = pos[size_t(j * nu + std::min(i + 1, nu - 1))] - pos[size_t(j * nu + std::max(i - 1, 0))];
            const glm::vec3 b = pos[size_t(std::min(j + 1, nv - 1) * nu + i)] - pos[size_t(std::max(j - 1, 0) * nu + i)];
            const glm::vec3 am(a.x * W, a.y, a.z * L), bm(b.x * W, b.y, b.z * L);
            glm::vec3 n = glm::normalize(glm::cross(bm, am));
            n = glm::normalize(glm::vec3(n.x / (W * W), n.y, n.z / (L * L)));
            redline::Vertex vx{};
            vx.position = pos[size_t(j * nu + i)];
            vx.normal = n;
            // The sheet's white edge turned down over the top of the cover.
            const bool turned = vs[size_t(j)] * L < 0.13f;
            vx.color = (turned ? sheet : cover) * (layer >= 0 ? 1.7f : 1.0f);
            vx.material = float(uint32_t(redline::Material::Interior));
            vx.uv = glm::vec2(vx.position.x * W, vx.position.z * L + vx.position.y) * 1.8f;
            vx.layer = float(layer);
            m.vertices.push_back(vx);
        }
    for (int j = 0; j + 1 < nv; ++j)
        for (int i = 0; i + 1 < nu; ++i) {
            const uint32_t a = uint32_t(j * nu + i), b = a + 1, c = a + uint32_t(nu), d = c + 1;
            m.indices.insert(m.indices.end(), {a, c, d, a, d, b});
        }
    // The top edge, so the turn-down has thickness: a strip down to the mattress.
    const uint32_t base = uint32_t(m.vertices.size());
    for (int i = 0; i < nu; ++i)
        for (int k = 0; k < 2; ++k) {
            redline::Vertex vx = m.vertices[size_t(i)];
            if (k == 1)
                vx.position.y = std::min(vx.position.y, 0.0f) - 0.005f;
            vx.normal = glm::vec3(0.0f, 0.0f, -1.0f);
            vx.color = sheet * (layer >= 0 ? 1.7f : 1.0f);
            m.vertices.push_back(vx);
        }
    for (int i = 0; i + 1 < nu; ++i) {
        const uint32_t a = base + uint32_t(i * 2), b = a + 1, c = a + 2, d = a + 3;
        m.indices.insert(m.indices.end(), {a, c, b, c, d, b});
    }
    for (const redline::Vertex& v : m.vertices)
        m.bounds.include(v.position);
    return m;
}

uint32_t Occupants::pedestrianOf(life::ResidentId id) const
{
    const auto it = m_peds.find(id);
    return it == m_peds.end() ? 0u : it->second.ped;
}

} // namespace sandbox::interiors
