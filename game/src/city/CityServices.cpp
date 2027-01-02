#include "CityServices.h"

#include <sstream>
#include <cstdio>
#include <cstdlib>

#include "../Random.h"
#include "../ShyTown.h"
#include "../Streets.h"
#include "../map/MapPlaces.h"
#include "../timetravel/Era.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <map>
#include <mutex>

namespace sandbox::city {

namespace {

constexpr float kPi = 3.14159265f;
constexpr uint32_t kCityUnitBase = 0x20000000u; // traffic unit ids for the city's trucks (power/ uses 0x40000000)

glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }
glm::vec2 forwardOf(float yaw) { return {std::sin(yaw), std::cos(yaw)}; }

void goTo(Pedestrian& p, glm::vec2 goal, float speed, float within = 0.35f)
{
    p.orders.goal = goal;
    p.orders.hasGoal = true;
    p.orders.speed = speed;
    p.orders.arriveWithin = within;
}

void faceTo(Pedestrian& p, glm::vec3 at)
{
    p.orders.face = at;
    p.orders.hasFace = true;
}

bool working(const Pedestrian* p) { return p && p->state == Pedestrian::State::Responding && !p->hidden; }

// The world position of a point at the back of a truck (`side`: + to the truck's left).
glm::vec2 truckRear(const TrafficAgent& a, float behind, float side = 0.0f)
{
    const glm::vec2 f = forwardOf(a.yaw);
    const glm::vec2 left{f.y, -f.x};
    return flat(a.position) - f * (a.halfLength + behind) + left * side;
}

// Where a sweeper heads for on a face before it starts brushing.
float sweepEntry(const FaceGeometry& g) { return std::min(20.0f, g.length() * 0.4f); }

// Where to drive next to reach `along` on face `to`: on another side of the same block, the
// way round is one right turn at a time (sides 0 -> 3 -> 1 -> 2), each leg aimed well along
// the next side (a point just round the corner counts as reached from the junction). Left to
// itself, a truck picks its turns toward the goal and can wander off round other blocks.
glm::vec2 roundTheBlock(const World& w, const TrafficAgent& a, const Face& to, float along)
{
    const FaceGeometry target = faceGeometry(w, to);
    Face on;
    if (!faceAt(w, flat(a.position), on, 7.5f) || on.bx != to.bx || on.bz != to.bz || on == to)
        return target.lane(along);
    if (glm::dot(forwardOf(a.yaw), faceGeometry(w, on).drive) < 0.5f)
        return target.lane(along);
    static const int nextSide[4] = {3, 2, 0, 1};
    const Face next{on.bx, on.bz, nextSide[on.side]};
    const FaceGeometry ng = faceGeometry(w, next);
    if (!ng.street)
        return target.lane(along);
    return next == to ? target.lane(std::min(along, sweepEntry(target))) : ng.lane(sweepEntry(ng));
}

} // namespace

const char* crewName(CrewKind k)
{
    switch (k) {
    case CrewKind::Garbage: return "Streets & Sanitation garbage truck";
    case CrewKind::Sweeper: return "street sweeper";
    case CrewKind::ParkingAide: return "parking aide";
    case CrewKind::Tow: return "Calder Road Towing";
    case CrewKind::Pothole: return "Dept. of Transportation pothole crew";
    case CrewKind::AnimalControl: return "Animal Care & Control";
    case CrewKind::LineCrew: return "Lakeshore Electric line crew";
    case CrewKind::Rodent: return "Bureau of Rodent Control";
    case CrewKind::Construction: return "building site crew";
    case CrewKind::Coroner: return "Crook County Medical Examiner";
    case CrewKind::Mail: return "U.S. Mail carrier";
    case CrewKind::SchoolBus: return "school bus";
    case CrewKind::Landscaper: return "landscaping crew";
    case CrewKind::SnowPlow: return "Snow Command plow";
    case CrewKind::Vendor: return "street vendor";
    case CrewKind::News: return "TV news live truck";
    case CrewKind::Transit: return "city bus";
    default: return "city crew";
    }
}

const std::vector<ImpoundLot>& impoundLots(const World& w)
{
    static std::mutex lock;
    static std::map<std::pair<uint64_t, int>, std::vector<ImpoundLot>> cache; // by world seed and year
    const std::pair<uint64_t, int> key = w.settings().key();
    std::lock_guard<std::mutex> guard(lock);
    auto it = cache.find(key);
    if (it != cache.end())
        return it->second;
    std::vector<ImpoundLot> lots;
    for (const map::DraftPlace& d : map::draftPlaces()) {
        if (d.category != map::PlaceCategory::Impound)
            continue;
        const glm::vec2 at = w.fromDraft(d.map);
        // The gate: on the sidewalk of the nearest street side of its block.
        const int bx = w.blockX(at.x), bz = w.blockZ(at.y);
        ImpoundLot lot;
        lot.name = d.name;
        lot.gate = at;
        float best = 1e30f;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                for (int side = 0; side < 4; ++side) {
                    const FaceGeometry g = faceGeometry(w, {bx + dx, bz + dz, side});
                    if (!g.street)
                        continue;
                    const float along = std::clamp(glm::dot(at - g.from, g.drive), 6.0f, g.length() - 6.0f);
                    const glm::vec2 kerb = g.kerb(along, 1.6f);
                    const float d = glm::length(kerb - at);
                    if (d < best) {
                        best = d;
                        lot.gate = kerb;
                    }
                }
        lots.push_back(lot);
    }
    return cache.emplace(key, std::move(lots)).first->second;
}

CityServices::CityServices(const std::vector<CarModelData>& models) : m_models(models)
{
    m_garbageModel = carModelWithLivery(Livery::Garbage);
    m_sweeperModel = carModelWithLivery(Livery::Sweeper);
    m_towModel = carModelWithLivery(Livery::TowTruck);
    m_roadModel = carModelWithLivery(Livery::RoadCrew);
    m_animalModel = carModelWithLivery(Livery::AnimalControl);
    m_lineModel = carModelWithLivery(Livery::Utility);
    m_dumpModel = carModelWithLivery(Livery::DumpTruck);
    m_mixerModel = carModelWithLivery(Livery::Mixer);
    m_boomTruckModel = carModelWithLivery(Livery::BoomTruck);
    m_coronerModel = carModelWithLivery(Livery::Coroner);
    m_mailModel = carModelWithLivery(Livery::Mail);
    m_busModel = carModelWithLivery(Livery::SchoolBus);
    m_plowModel = carModelWithLivery(Livery::SnowPlow);
    m_iceCreamModel = carModelWithLivery(Livery::IceCream);
    for (size_t i = 0; i < carCatalogue().size() && m_transitModel < 0; ++i)
        if (carCatalogue()[i].transitBus)
            m_transitModel = int(i);
    for (size_t i = 0; i < models.size() && i < carCatalogue().size(); ++i)
        if (carCatalogue()[i].livery == Livery::NewsVan && carCatalogue()[i].liveryVariant >= 0 &&
            carCatalogue()[i].liveryVariant < int(NewsStation::Count))
            m_newsModels[carCatalogue()[i].liveryVariant] = int(i);
    const auto& list = carCatalogue();
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].model == "G-1500" && list[i].livery == Livery::None)
            m_pickupModel = int(i);
}

CityServices::~CityServices() = default;

std::vector<CityEvent> CityServices::takeEvents()
{
    std::vector<CityEvent> out;
    out.swap(m_events);
    return out;
}

Crew& CityServices::newCrew(CrewKind kind)
{
    auto c = std::make_unique<Crew>();
    c->id = m_nextCrew++;
    c->kind = kind;
    m_crews.push_back(std::move(c));
    return *m_crews.back();
}

void CityServices::removeCrew(Crew& c, TrafficSystem* traffic, PedestrianSystem* people)
{
    if (people)
        for (uint32_t id : c.people)
            people->remove(id);
    c.people.clear();
    if (traffic && c.agent)
        traffic->removeAgent(c.agent);
    c.agent = 0;
    if (c.kind == CrewKind::Garbage)
        m_blocksClaimed.erase(blockKey(c.bx, c.bz));
    if (c.kind == CrewKind::Sweeper) {
        m_facesClaimed.erase(faceKey(c.face));
        for (const Face& f : c.faces)
            m_facesClaimed.erase(faceKey(f));
    }
    if (c.kind == CrewKind::SnowPlow) {
        m_plowClaimed.erase(faceKey(c.face));
        for (const Face& f : c.faces)
            m_plowClaimed.erase(faceKey(f));
    }
    if (c.kind == CrewKind::Tow)
        m_towClaimed.erase(c.carId);
    if (c.kind == CrewKind::Pothole)
        m_potholesClaimed.erase(c.potholeKey);
    if (c.kind == CrewKind::LineCrew)
        m_poleJobsClaimed.erase(c.pole.id);
    if (c.kind == CrewKind::Rodent)
        m_ratBlocksClaimed.erase(blockKey(c.bx, c.bz));
    if (c.kind == CrewKind::Construction)
        m_siteAsked.erase((uint64_t(c.site) << 8) | c.bring);
    if (c.kind == CrewKind::Coroner && c.body) {
        // Bagged (or in the van): it goes with them. Otherwise it's left for the next van.
        if (people && (c.bagged || c.loaded)) {
            people->remove(c.body);
            ++m_bodiesRemoved;
        } else {
            m_bodiesClaimed.erase(c.body);
        }
        c.body = 0;
        c.cotOut = false;
    }
    if (c.kind == CrewKind::Mail)
        m_mailClaimed.erase(blockKey(c.bx, c.bz));
    if (c.kind == CrewKind::Landscaper)
        m_yardClaimed.erase(c.yard);
    if ((c.kind == CrewKind::Vendor || c.kind == CrewKind::News) && people) {
        // The line breaks up: they go on their way.
        for (uint32_t id : c.queue)
            if (Pedestrian* p = people->find(id); p && (p->pointKey & 0xC0000000u) == 0x40000000u) {
                p->pointKey = 0;
                p->toPoint = false;
                if (p->state == Pedestrian::State::Idle)
                    p->activityFor = 0.01f;
            }
        c.queue.clear();
        c.queueTime.clear();
    }
    if (people && (c.kind == CrewKind::LineCrew))
        for (uint32_t id : c.people)
            if (Pedestrian* p = people->find(id))
                p->raised = 0.0f;
    if (c.kind == CrewKind::AnimalControl && people)
        if (Pedestrian* owner = people->find(c.dogOwner)) {
            owner->dogHandler = 0;
            if (!c.dogAboard)
                m_dogsClaimed.erase(c.dogOwner);
        }
    for (const Crew::Job& j : c.jobs)
        if (j.cart)
            m_live.erase(j.cart);
    c.jobs.clear();
}

void CityServices::clear(TrafficSystem* traffic, PedestrianSystem* people)
{
    for (auto& c : m_crews)
        removeCrew(*c, traffic, people);
    m_crews.clear();
    m_live.clear();
    for (float& t : m_crewWait)
        t = 0.0f;
    m_aideGaveUp.clear();
    m_blocksClaimed.clear();
    m_facesClaimed.clear();
    m_towClaimed.clear();
    m_potholesClaimed.clear();
    m_potholesWatched.clear();
    m_workZones.clear();
    m_dogsClaimed.clear();
    m_dogAlone.clear();
    m_poleJobsClaimed.clear();
    m_ratBlocksClaimed.clear();
    m_rats.clear();
    m_excavators.clear();
    m_spoil.clear();
    m_sitesCrewed.clear();
    m_siteAsked.clear();
    m_bodiesClaimed.clear();
    m_bodyLying.clear();
    m_mailClaimed.clear();
    m_yardClaimed.clear();
    m_sites = nullptr; // (the sites' own crewed flags are let go by releaseSites, or go with the sites)
    m_blocksWatched.clear();
    m_facesWatched.clear();
    m_prompt.clear();
    m_chopper = NewsChopper{};
    m_newsCovered.clear();
    m_newsSeen.clear();
    m_leads.clear();
    m_wantedFor = 0.0f;
}

int CityServices::crewsOut(CrewKind k) const
{
    int n = m_crewWait[int(k)] > 0.0f ? 1 : 0; // (one was just driven off the job: the yard waits a while)
    for (const auto& c : m_crews)
        if (c->kind == k)
            ++n;
    return n;
}

TrafficAgent* CityServices::truckOf(TrafficSystem& traffic, const Crew& c) const
{
    return c.agent ? traffic.findAgent(c.agent) : nullptr;
}

const CartLive* CityServices::cartLive(uint64_t id) const
{
    auto it = m_live.find(id);
    return it == m_live.end() ? nullptr : &it->second;
}

const std::vector<CartSpot>& CityServices::carts(const World& w, int bx, int bz) const
{
    const uint64_t key = blockKey(bx, bz);
    auto it = m_cartCache.find(key);
    if (it != m_cartCache.end())
        return it->second;
    if (m_cartCache.size() > 4000)
        m_cartCache.clear();
    std::vector<CartSpot> list;
    cartsForBlock(w, bx, bz, list);
    return m_cartCache.emplace(key, std::move(list)).first->second;
}

bool CityServices::blockDone(const World& w, int bx, int bz) const
{
    const uint64_t key = blockKey(bx, bz);
    if (m_blocksDone.count(key))
        return true;
    if (weekday(m_clock) != pickupWeekday(w, bx, bz))
        return false;
    // Out of sight, the truck came when it was due.
    return !m_blocksWatched.count(key) && !m_blocksClaimed.count(key) && m_hour >= pickupHour(w, bx, bz);
}

bool CityServices::cartOut(const World& w, const CartSpot& c) const
{
    if (m_forcedPickup.count(blockKey(c.face.bx, c.face.bz)))
        return true;
    const int wd = weekday(m_clock);
    const int day = pickupWeekday(w, c.face.bx, c.face.bz);
    if (wd == day && wd < 5)
        return m_hour < 20.0f; // taken back in after dinner
    // Out the evening before.
    return (wd + 1) % 7 == day && m_hour >= 18.0f;
}

bool CityServices::cartEmptied(const World& w, const CartSpot& c) const
{
    if (m_forcedPickup.count(blockKey(c.face.bx, c.face.bz)))
        return m_cartsDone.count(c.id) != 0;
    if (weekday(m_clock) != pickupWeekday(w, c.face.bx, c.face.bz))
        return false;
    return m_cartsDone.count(c.id) || blockDone(w, c.face.bx, c.face.bz);
}

bool CityServices::swept(const World& w, const Face& f) const
{
    const uint64_t key = faceKey(f);
    if (m_facesSwept.count(key))
        return true; // (a sweeper sent off its schedule counts too)
    if (!sweepToday(w, f, m_clock))
        return false;
    return !m_facesWatched.count(key) && !m_facesClaimed.count(key) && m_hour >= sweepHour(w, f);
}

bool CityServices::parkingFilter(const void* context, const ParkedSlot& slot)
{
    const auto* self = static_cast<const CityServices*>(context);
    if (!self || !self->enabled || !self->m_world)
        return true;
    const Face f{slot.faceBx, slot.faceBz, slot.faceSide};
    // A snow ban on: everyone moved their car, bar the odd one (towed).
    if (self->banNow(*self->m_world, f) != SnowBan::None)
        return scofflaw(slot.id) && !self->m_towedSlots.count(slot.id);
    // Dibs: the spot's been dug out and its owner's out; a chair holds it.
    if (self->m_dibs && !snowRoute(*self->m_world, f) && dibsItem(slot.id, self->m_day) != 0)
        return false;
    if (!sweepToday(*self->m_world, f, self->m_clock))
        return true;
    // Sweeping day: people moved their cars last night. The odd one forgot (and gets towed).
    return scofflaw(slot.id) && !self->m_towedSlots.count(slot.id);
}

// ---- Watching the blocks around the player --------------------------------------------

void CityServices::watchBlocks(const World& w, const CityInput& in)
{
    const glm::vec2 me = flat(in.player);
    const float r = noticeRange, pitch = w.pitch();
    const int bx0 = w.blockX(me.x - r), bx1 = w.blockX(me.x + r);
    const int bz0 = w.blockZ(me.y - r), bz1 = w.blockZ(me.y + r);
    std::unordered_set<uint64_t> blocks, faces;
    const int wd = weekday(m_clock);
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            const glm::vec2 c = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f);
            if (glm::length(c - me) > r + pitch * 0.5f || w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            if (wd < 5 && pickupWeekday(w, bx, bz) == wd && !carts(w, bx, bz).empty()) {
                const uint64_t key = blockKey(bx, bz);
                blocks.insert(key);
                // Just come into view after its truck was due: it came while you were away.
                if (!m_blocksWatched.count(key) && !m_blocksClaimed.count(key) && m_hour >= pickupHour(w, bx, bz))
                    m_blocksDone.insert(key);
            }
            if (wd < 5)
                for (int side = 0; side < 4; ++side) {
                    const Face f{bx, bz, side};
                    if (!sweepToday(w, f, m_clock) || !faceGeometry(w, f).street)
                        continue;
                    const uint64_t key = faceKey(f);
                    faces.insert(key);
                    if (!m_facesWatched.count(key) && !m_facesClaimed.count(key) && m_hour >= sweepHour(w, f))
                        m_facesSwept.insert(key);
                }
        }
    m_blocksWatched.swap(blocks);
    m_facesWatched.swap(faces);
}

// ---- The director: who's out working near the player ------------------------------------

void CityServices::director(const World& w, const CityInput& in, TrafficSystem& traffic, PedestrianSystem& people, CarSystem& cars)
{
    const glm::vec2 me = flat(in.player);
    const int wd = weekday(m_clock);
    // Garbage: a truck to the nearest block that's due and not done.
    if (wd < 5 && m_hour >= kShiftStart && m_hour < kShiftEnd && crewsOut(CrewKind::Garbage) == 0) {
        float best = 1e30f;
        int bbx = 0, bbz = 0;
        for (int bz = w.blockZ(me.y - noticeRange); bz <= w.blockZ(me.y + noticeRange); ++bz)
            for (int bx = w.blockX(me.x - noticeRange); bx <= w.blockX(me.x + noticeRange); ++bx) {
                const uint64_t key = blockKey(bx, bz);
                if (!m_blocksWatched.count(key) || m_blocksDone.count(key) || m_blocksClaimed.count(key))
                    continue;
                if (pickupHour(w, bx, bz) > m_hour + 0.2f)
                    continue;
                const float d = glm::length(w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f) - me);
                if (d < best) {
                    best = d;
                    bbx = bx;
                    bbz = bz;
                }
            }
        if (best < 1e29f) {
            Crew& c = newCrew(CrewKind::Garbage);
            if (!planGarbage(w, c, bbx, bbz)) {
                m_blocksDone.insert(blockKey(bbx, bbz));
                m_crews.pop_back();
            } else {
                // The truck comes round the corner a couple of blocks off.
                const glm::vec2 target = faceGeometry(w, c.stops.front().face).lane(c.stops.front().along);
                glm::vec2 away = target - me;
                if (glm::length(away) < 1.0f)
                    away = {1.0f, 0.0f};
                const glm::vec2 from = target + glm::normalize(away) * 160.0f;
                TrafficAgent* a = traffic.spawnService(w, m_garbageModel, 0, from, target, kCityUnitBase | c.id);
                if (!a) {
                    m_crews.pop_back();
                } else {
                    c.agent = a->id;
                    m_blocksClaimed.insert(blockKey(bbx, bbz));
                    a->lightsOn = true;
                    a->orders.speedCap = 9.0f;
                    traffic.setDestination(w, *a, target, true);
                    // Two laborers riding the back step.
                    for (int k = 0; k < 2; ++k) {
                        const ResponderLook looks[3] = {ResponderLook::SanitationMale, ResponderLook::SanitationFemale,
                                                        ResponderLook::SanitationMale2};
                        const glm::vec2 at = truckRear(*a, 0.3f, k == 0 ? 0.85f : -0.85f);
                        if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian,
                                                                  responderLook(looks[(c.id + uint32_t(k)) % 3]),
                                                                  glm::vec3(at.x, 0.0f, at.y), a->yaw, kCityUnitBase | c.id)) {
                            c.people.push_back(p->id);
                            c.jobs.push_back({});
                        }
                    }
                }
            }
        }
    }
    // Street sweeping: a sweeper for the faces due, a parking aide for the cars still on them.
    if (wd < 5 && m_hour >= kSweepFrom && m_hour < kSweepTo) {
        if (crewsOut(CrewKind::Sweeper) == 0) {
            std::vector<std::pair<float, Face>> due;
            for (int bz = w.blockZ(me.y - noticeRange); bz <= w.blockZ(me.y + noticeRange); ++bz)
                for (int bx = w.blockX(me.x - noticeRange); bx <= w.blockX(me.x + noticeRange); ++bx)
                    for (int side = 0; side < 4; ++side) {
                        const Face f{bx, bz, side};
                        const uint64_t key = faceKey(f);
                        if (!m_facesWatched.count(key) || m_facesSwept.count(key) || m_facesClaimed.count(key))
                            continue;
                        if (sweepHour(w, f) > m_hour)
                            continue;
                        const FaceGeometry g = faceGeometry(w, f);
                        due.push_back({glm::length((g.from + g.to) * 0.5f - me), f});
                    }
            if (!due.empty())
                sendSweeper(w, traffic, me, false);
        }
        if (crewsOut(CrewKind::ParkingAide) == 0) {
            // A car still parked on a face being swept today: the aide comes to write it up.
            for (const auto& car : cars.cars()) {
                if (car->driven || car->traffic || m_tickets.count(car->id))
                    continue;
                const glm::vec3 p = car->current.position;
                if (glm::length(flat(p) - me) > noticeRange)
                    continue;
                Face f;
                if (!faceAt(w, flat(p), f) || !sweepToday(w, f, m_clock))
                    continue;
                if (const auto gave = m_aideGaveUp.find(faceKey(f)); gave != m_aideGaveUp.end() && gave->second == dayIndex(m_clock))
                    continue; // (she was scared off this one today)
                sendParkingAide(w, people, flat(p));
                break;
            }
        }
    }
}

// ---- Garbage --------------------------------------------------------------------------

bool CityServices::planGarbage(const World& w, Crew& c, int bx, int bz)
{
    c.bx = bx;
    c.bz = bz;
    c.stops.clear();
    c.stop = 0;
    c.atStop = false;
    const auto& list = carts(w, bx, bz);
    if (list.empty())
        return false;
    // Round the block with it on the right: low Z, high X, high Z, low X (right turns all the way).
    const int order[4] = {0, 3, 1, 2};
    const float truckHalf = m_models[size_t(m_garbageModel)].halfExtents.z;
    for (int k : order) {
        std::vector<const CartSpot*> on;
        for (const CartSpot& s : list)
            if (s.face.side == k && !m_cartsDone.count(s.id))
                on.push_back(&s);
        if (on.empty())
            continue;
        std::sort(on.begin(), on.end(), [](const CartSpot* a, const CartSpot* b) { return a->along < b->along; });
        const FaceGeometry g = faceGeometry(w, on.front()->face);
        Crew::Stop stop;
        for (const CartSpot* s : on) {
            if (!stop.carts.empty() && s->along - stop.along > 11.0f) {
                c.stops.push_back(stop);
                stop = {};
            }
            if (stop.carts.empty())
                stop.along = s->along;
            stop.face = s->face;
            stop.carts.push_back(s->id);
        }
        c.stops.push_back(stop);
        // Where the truck's middle stops: its back end level with the first cart of the stop, inside the face.
        for (Crew::Stop& st : c.stops)
            if (st.face == on.front()->face)
                st.along = std::clamp(st.along + 2.5f + truckHalf, truckHalf + 2.0f, g.length() - 1.0f);
    }
    return !c.stops.empty();
}

void CityServices::stepGarbage(const World& w, Crew& c, TrafficSystem& traffic, PedestrianSystem& people, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    if (!a) {
        // The truck's gone (taken, wrecked): the crew walk off.
        for (uint32_t id : c.people)
            if (Pedestrian* p = people.find(id); p && p->state == Pedestrian::State::Responding) {
                p->keep = false, p->riding = false;
                p->state = Pedestrian::State::Walking;
                p->orders = {};
            }
        c.people.clear();
        c.phase = Crew::Phase::Leaving;
        return;
    }
    // Anyone scared off runs like anyone else; once they've calmed down (and aren't hurt)
    // they walk back to the truck and carry on. The hurt, and anyone who ran far, are off the job.
    size_t onJob = 0;
    for (size_t i = 0; i < c.people.size();) {
        Pedestrian* p = people.find(c.people[i]);
        Crew::Job& j = c.jobs[i];
        const bool gone = !p || p->wounds.dead || p->state == Pedestrian::State::Down || p->state == Pedestrian::State::Carried ||
                          glm::length(flat(p->position) - flat(a->position)) > 150.0f;
        if (gone) {
            if (j.cart)
                m_live.erase(j.cart); // the cart's left where it was (put back by the next crew)
            if (p)
                p->keep = false, p->riding = false;
            c.people.erase(c.people.begin() + std::ptrdiff_t(i));
            c.jobs.erase(c.jobs.begin() + std::ptrdiff_t(i));
            continue;
        }
        if (!working(p)) {
            if (j.cart) {
                m_live.erase(j.cart); // dropped where it was: someone fetches it again
                j.cart = 0;
            }
            p->riding = false;
            j.step = Crew::Job::Step::ToTruck;
            j.time = 0.0f;
            const bool calm = (p->state == Pedestrian::State::Walking || p->state == Pedestrian::State::Idle ||
                               p->state == Pedestrian::State::WaitingToCross || p->state == Pedestrian::State::Crossing) &&
                              p->sinceScare > 6.0f;
            if (calm && c.phase != Crew::Phase::Leaving) {
                p->state = Pedestrian::State::Responding;
                p->orders = {};
                p->keep = true;
            }
        }
        onJob += working(p) ? 1 : 0;
        ++i;
    }
    c.lostCrew = onJob ? 0.0f : c.lostCrew + dt;
    if (c.lostCrew > 45.0f && c.phase != Crew::Phase::Leaving) {
        c.phase = Crew::Phase::Leaving; // the block waits for another truck
        m_blocksClaimed.erase(blockKey(c.bx, c.bz));
    }

    const glm::vec2 fwd = forwardOf(a->yaw);
    auto stepSpot = [&](size_t i) { return truckRear(*a, 0.35f, i == 0 ? 0.85f : -0.85f); };
    auto ride = [&](size_t i, Pedestrian& p) {
        // On the back step, holding on.
        const glm::vec2 at = stepSpot(i);
        p.position = {at.x, people.groundHeight(w, at) + 0.42f, at.y};
        p.velocity = glm::vec2(a->speed) * fwd;
        p.yaw = a->yaw + (i == 0 ? 0.6f : -0.6f);
        p.orders.hasGoal = false;
        p.orders.hasFace = false;
        p.orders.action = Pedestrian::Action::None;
        p.riding = true;
    };

    if (c.phase == Crew::Phase::Leaving) {
        a->orders.active = false;
        a->hold = false;
        a->lightsOn = false;
        for (size_t i = 0; i < c.people.size(); ++i)
            if (Pedestrian* p = people.find(c.people[i]); working(p))
                ride(i, *p);
        return;
    }
    if (c.stop >= c.stops.size()) {
        // Block done: on to the next one due near here, or back to the yard.
        m_blocksDone.insert(blockKey(c.bx, c.bz));
        m_blocksClaimed.erase(blockKey(c.bx, c.bz));
        float best = 1e30f;
        int bbx = 0, bbz = 0;
        const glm::vec2 here = flat(a->position);
        for (int bz = c.bz - 3; bz <= c.bz + 3; ++bz)
            for (int bx = c.bx - 3; bx <= c.bx + 3; ++bx) {
                const uint64_t key = blockKey(bx, bz);
                if (!m_blocksWatched.count(key) || m_blocksDone.count(key) || m_blocksClaimed.count(key))
                    continue;
                if (pickupHour(w, bx, bz) > m_hour + 1.0f)
                    continue;
                const float d = glm::length(w.blockMin(bx, bz) - here);
                if (d < best) {
                    best = d;
                    bbx = bx;
                    bbz = bz;
                }
            }
        if (best < 1e29f && planGarbage(w, c, bbx, bbz)) {
            m_blocksClaimed.insert(blockKey(bbx, bbz));
            a->hold = false;
            traffic.setDestination(w, *a, faceGeometry(w, c.stops.front().face).lane(c.stops.front().along), true);
        } else {
            c.phase = Crew::Phase::Leaving;
        }
        return;
    }

    Crew::Stop& stop = c.stops[c.stop];
    const FaceGeometry g = faceGeometry(w, stop.face);
    if (!c.atStop) {
        a->orders.speedCap = 7.0f;
        a->orders.stopShort = 0.0f;
        a->orders.pullOver = 1.2f;
        a->lightsOn = true;
        const glm::vec2 goal = roundTheBlock(w, *a, stop.face, stop.along);
        if (!a->orders.active || glm::length(a->orders.destination - goal) > 0.5f)
            traffic.setDestination(w, *a, goal, true);
        // Nobody gets left behind: the truck waits (a minute at most) for anyone not on the step.
        bool waiting = false;
        for (size_t i = 0; i < c.people.size(); ++i) {
            Pedestrian* p = people.find(c.people[i]);
            if (c.jobs[i].step == Crew::Job::Step::Riding) {
                if (working(p))
                    ride(i, *p);
                continue;
            }
            waiting = true;
            if (working(p)) {
                const glm::vec2 spot = stepSpot(i);
                goTo(*p, spot, 1.8f, 0.35f);
                p->orders.hasFace = false;
                p->orders.action = Pedestrian::Action::None;
                // (Or close and held up a while: something in the way of the last half metre, the step's
                // hand rail or the other laborer, mustn't keep the truck at the kerb.)
                const float off = glm::length(flat(p->position) - spot);
                if (off < 0.5f || (off < 2.5f && c.waitTime > 8.0f) || c.waitTime > 20.0f) { // (stuck further off: they hop on)
                    c.jobs[i].step = Crew::Job::Step::Riding;
                    c.jobs[i].time = 0.0f;
                }
            }
        }
        c.waitTime = waiting ? c.waitTime + dt : 0.0f;
        a->hold = waiting && c.waitTime < 60.0f;
        if (a->hold)
            return;
        if (a->arrived) {
            a->hold = true;
            c.atStop = true;
            c.phaseTime = 0.0f;
        }
        return;
    }

    // Stopped: the laborers get the carts.
    c.phaseTime += dt;
    const auto& list = carts(w, c.bx, c.bz);
    auto spotOf = [&](uint64_t id) -> const CartSpot* {
        for (const CartSpot& s : list)
            if (s.id == id)
                return &s;
        return nullptr;
    };
    const glm::vec2 tipPoint = truckRear(*a, 1.05f);
    const glm::vec3 tipAt(tipPoint.x - fwd.x * -0.55f, people.groundHeight(w, tipPoint) + 1.45f, tipPoint.y - fwd.y * -0.55f);
    bool allBack = true;
    for (size_t i = 0; i < c.people.size(); ++i) {
        Pedestrian* pp = people.find(c.people[i]);
        if (!working(pp))
            continue; // off somewhere, scared: back when they've calmed down
        Pedestrian& p = *pp;
        Crew::Job& j = c.jobs[i];
        j.time += dt;
        using S = Crew::Job::Step;
        switch (j.step) {
        case S::Riding:
        case S::ToTruck: {
            // Free: take the next cart nobody's on.
            uint64_t next = 0;
            for (uint64_t id : stop.carts) {
                if (m_cartsDone.count(id))
                    continue;
                bool taken = false;
                for (const Crew::Job& o : c.jobs)
                    if (o.cart == id)
                        taken = true;
                if (!taken) {
                    next = id;
                    break;
                }
            }
            if (next && c.phaseTime > 0.6f + float(i) * 0.5f) {
                const CartSpot* s = spotOf(next);
                if (!s) {
                    m_cartsDone.insert(next);
                    break;
                }
                j.cart = next;
                j.step = S::ToCart;
                j.time = 0.0f;
                // If the cart's already been moved by a crew earlier, it's where they left it.
                j.cartHome = s->kerb;
                j.cartYaw = s->yaw;
                p.state = Pedestrian::State::Responding;
                p.riding = false;
                goTo(p, s->kerb + g.out * 0.65f, 1.8f, 0.4f);
                faceTo(p, glm::vec3(s->kerb.x, 0.8f, s->kerb.y));
                p.orders.action = Pedestrian::Action::None;
                allBack = false;
                break;
            }
            if (j.step == S::Riding) {
                ride(i, p);
            } else {
                // Walking back to the step. (Every other step gives up in the end, and so does this one: someone
                // who can't get within half a metre of it in 20 s, round a car parked tight behind the truck or a
                // crowd at a street fight, climbs on from where they are. Before, the truck sat there two and a half
                // minutes.)
                const glm::vec2 spot = stepSpot(i);
                goTo(p, spot, 1.6f, 0.35f);
                p.orders.hasFace = false;
                p.orders.action = Pedestrian::Action::None;
                const float off = glm::length(flat(p.position) - spot);
                if (off < 0.5f || (off < 2.5f && j.time > 8.0f) || j.time > 20.0f) {
                    j.step = S::Riding;
                    j.time = 0.0f;
                } else {
                    allBack = false;
                }
            }
            break;
        }
        case S::ToCart:
            allBack = false;
            if (p.atGoal() || j.time > 25.0f) {
                j.step = S::Wheel;
                j.time = 0.0f;
                CartLive live;
                live.position = j.cartHome;
                live.yaw = j.cartYaw;
                live.wheeling = true;
                m_live[j.cart] = live;
                goTo(p, tipPoint + glm::vec2(-fwd.y, fwd.x) * (i == 0 ? 0.15f : -0.15f), 1.25f, 0.3f);
                p.orders.hasFace = false;
                p.orders.action = Pedestrian::Action::Carry;
            }
            break;
        case S::Wheel: {
            allBack = false;
            // The cart rolls along in front of them, tilted back on its wheels.
            const glm::vec2 pf = forwardOf(p.yaw);
            CartLive& live = m_live[j.cart];
            live.position = flat(p.position) + pf * 0.72f;
            live.yaw = p.yaw; // handle toward them
            live.wheeling = true;
            if (p.atGoal() || j.time > 30.0f) {
                j.step = S::Tip;
                j.time = 0.0f;
                p.orders.hasGoal = false;
                faceTo(p, tipAt);
                p.orders.action = Pedestrian::Action::None;
            }
            break;
        }
        case S::Tip: {
            allBack = false;
            // Hooked on the tipper bar: up, shaken out over the hopper, down again.
            const float t = j.time;
            const float up = t < 1.1f ? t / 1.1f : t < 3.2f ? 1.0f : std::max(0.0f, 1.0f - (t - 3.2f) / 1.1f);
            CartLive& live = m_live[j.cart];
            live.tip = up * up * (3.0f - 2.0f * up);
            live.tipAt = tipAt;
            live.tipYaw = a->yaw;
            live.wheeling = false;
            live.position = tipPoint - fwd * 0.2f;
            live.yaw = a->yaw + kPi;
            if (t >= 4.3f) {
                m_cartsDone.insert(j.cart);
                ++m_cartsEmptied;
                live.tip = 0.0f;
                live.wheeling = true;
                j.step = S::Return;
                j.time = 0.0f;
                goTo(p, j.cartHome + g.out * 0.65f, 1.3f, 0.35f);
                p.orders.hasFace = false;
                p.orders.action = Pedestrian::Action::Carry;
            }
            break;
        }
        case S::Return: {
            allBack = false;
            const glm::vec2 pf = forwardOf(p.yaw);
            CartLive& live = m_live[j.cart];
            live.position = flat(p.position) + pf * 0.72f;
            live.yaw = p.yaw; // handle toward them
            if (p.atGoal() || j.time > 30.0f) {
                m_live.erase(j.cart); // back at the kerb, empty
                j.cart = 0;
                j.step = S::ToTruck;
                j.time = 0.0f;
                p.orders.action = Pedestrian::Action::None;
            }
            break;
        }
        }
    }
    bool stopDone = true;
    for (uint64_t id : stop.carts)
        if (!m_cartsDone.count(id))
            stopDone = false;
    if ((stopDone && allBack) || c.phaseTime > 150.0f || (c.people.empty() && c.phaseTime > 5.0f)) {
        if (c.phaseTime > 150.0f || c.people.empty())
            for (uint64_t id : stop.carts)
                m_live.erase(id);
        ++c.stop;
        c.atStop = false;
        a->hold = false;
        for (Crew::Job& j : c.jobs) {
            j = {};
        }
    }
}

bool CityServices::sendGarbageTruck(const World& w, TrafficSystem& traffic, PedestrianSystem& people, glm::vec2 near)
{
    // The nearest served block, due or not (the dev menu wants to see it now).
    float best = 1e30f;
    int bbx = 0, bbz = 0;
    for (int bz = w.blockZ(near.y) - 4; bz <= w.blockZ(near.y) + 4; ++bz)
        for (int bx = w.blockX(near.x) - 4; bx <= w.blockX(near.x) + 4; ++bx) {
            if (m_blocksClaimed.count(blockKey(bx, bz)) || carts(w, bx, bz).empty())
                continue;
            const float d = glm::length(w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f) - near);
            if (d < best) {
                best = d;
                bbx = bx;
                bbz = bz;
            }
        }
    if (best > 1e29f)
        return false;
    // Collection day there, whatever day it is.
    m_blocksDone.erase(blockKey(bbx, bbz));
    for (const CartSpot& s : carts(w, bbx, bbz))
        m_cartsDone.erase(s.id);
    Crew& c = newCrew(CrewKind::Garbage);
    if (!planGarbage(w, c, bbx, bbz)) {
        m_crews.pop_back();
        return false;
    }
    const glm::vec2 target = faceGeometry(w, c.stops.front().face).lane(c.stops.front().along);
    const FaceGeometry g = faceGeometry(w, c.stops.front().face);
    // In from behind, along the street (a block back).
    const glm::vec2 from = target - g.drive * (w.pitch() * 1.2f);
    TrafficAgent* a = traffic.spawnService(w, m_garbageModel, 0, from, target, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    a->lightsOn = true;
    m_blocksClaimed.insert(blockKey(bbx, bbz));
    m_forcedPickup.insert(blockKey(bbx, bbz));
    traffic.setDestination(w, *a, target, true);
    for (int k = 0; k < 2; ++k) {
        const glm::vec2 at = truckRear(*a, 0.3f, k == 0 ? 0.85f : -0.85f);
        if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian,
                                                  responderLook(k == 0 ? ResponderLook::SanitationMale : ResponderLook::SanitationFemale),
                                                  glm::vec3(at.x, 0.0f, at.y), a->yaw, kCityUnitBase | c.id)) {
            c.people.push_back(p->id);
            c.jobs.push_back({});
        }
    }
    return true;
}

// ---- Street sweeping ----------------------------------------------------------------------

bool CityServices::sendSweeper(const World& w, TrafficSystem& traffic, glm::vec2 near, bool force)
{
    // The faces to do: those due today near `near` (or, from the dev menu, the nearest street faces).
    std::vector<std::pair<float, Face>> todo;
    const bool forced = force || !(weekday(m_clock) < 5 && m_hour >= kSweepFrom && m_hour < kSweepTo);
    for (int bz = w.blockZ(near.y) - 3; bz <= w.blockZ(near.y) + 3; ++bz)
        for (int bx = w.blockX(near.x) - 3; bx <= w.blockX(near.x) + 3; ++bx)
            for (int side = 0; side < 4; ++side) {
                const Face f{bx, bz, side};
                const uint64_t key = faceKey(f);
                if (m_facesClaimed.count(key) || m_facesSwept.count(key))
                    continue;
                const FaceGeometry g = faceGeometry(w, f);
                if (!g.street)
                    continue;
                if (!forced && (!sweepToday(w, f, m_clock) || sweepHour(w, f) > m_hour || !m_facesWatched.count(key)))
                    continue;
                todo.push_back({glm::length((g.from + g.to) * 0.5f - near), f});
            }
    if (todo.empty())
        return false;
    std::sort(todo.begin(), todo.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    Crew& c = newCrew(CrewKind::Sweeper);
    c.face = todo.front().second;
    for (size_t i = 1; i < todo.size() && c.faces.size() < 5; ++i)
        c.faces.push_back(todo[i].second);
    const FaceGeometry g = faceGeometry(w, c.face);
    const glm::vec2 from = g.lane(0.0f) - g.drive * (w.pitch() * 1.1f);
    TrafficAgent* a = traffic.spawnService(w, m_sweeperModel, 0, from, g.lane(sweepEntry(g)), kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    a->lightsOn = true;
    m_facesClaimed.insert(faceKey(c.face));
    for (const Face& f : c.faces)
        m_facesClaimed.insert(faceKey(f));
    traffic.setDestination(w, *a, g.lane(sweepEntry(g)), true);
    return true;
}

void CityServices::stepSweeper(const World& w, Crew& c, TrafficSystem& traffic, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    if (!a) {
        c.phase = Crew::Phase::Leaving;
        return;
    }
    c.phaseTime += dt;
    if (c.phase == Crew::Phase::Leaving) {
        a->orders.active = false;
        a->lightsOn = false;
        return;
    }
    const FaceGeometry g = faceGeometry(w, c.face);
    const float at = glm::dot(flat(a->position) - g.from, g.drive);
    const float across = glm::dot(flat(a->position) - g.from, g.out);
    // On this face: in its kerb-side lane (not across the road in the other one), facing the way it runs.
    const bool onFace = at > -4.0f && at < g.length() + 2.0f && across > 0.0f && across < g.kerbToLane + 1.2f &&
                        glm::dot(forwardOf(a->yaw), g.drive) > 0.6f;
    if (c.phase == Crew::Phase::Driving) {
        a->orders.speedCap = 9.0f;
        a->orders.pullOver = 1.4f;
        if (onFace && at < g.length() * 0.5f) {
            c.phase = Crew::Phase::Working;
            c.phaseTime = 0.0f;
        } else if (c.phaseTime > 120.0f) {
            c.phase = Crew::Phase::Leaving; // can't get there
            return;
        }
    }
    if (c.phase == Crew::Phase::Working) {
        // Brushing the gutter: slow, tucked over toward the kerb, a little ahead at a time.
        a->orders.speedCap = 2.6f;
        a->orders.pullOver = 2.4f;
        a->orders.stopShort = 0.0f;
        c.along = std::max(c.along, at);
        const float ahead = std::min(c.along + 14.0f, g.length() + 3.0f);
        traffic.setDestination(w, *a, g.lane(ahead), true);
        if (at >= g.length() - 3.5f || c.phaseTime > 150.0f) {
            m_facesSwept.insert(faceKey(c.face));
            m_facesClaimed.erase(faceKey(c.face));
            if (c.faces.empty()) {
                c.phase = Crew::Phase::Leaving;
                return;
            }
            // The next face: the nearest one left.
            size_t best = 0;
            float bestD = 1e30f;
            for (size_t i = 0; i < c.faces.size(); ++i) {
                const FaceGeometry gi = faceGeometry(w, c.faces[i]);
                // Faces running the way the sweeper already faces come first (no U-turns).
                const float d = glm::length(gi.from - flat(a->position)) +
                                (glm::dot(gi.drive, forwardOf(a->yaw)) < 0.0f ? 80.0f : 0.0f);
                if (d < bestD) {
                    bestD = d;
                    best = i;
                }
            }
            c.face = c.faces[best];
            c.faces.erase(c.faces.begin() + std::ptrdiff_t(best));
            c.phase = Crew::Phase::Driving;
            c.phaseTime = 0.0f;
            c.along = 0.0f;
            traffic.setDestination(w, *a, faceGeometry(w, c.face).lane(sweepEntry(faceGeometry(w, c.face))), true);
        }
        return;
    }
    // (A point well along the face: one just round the corner would count as reached from the junction.)
    if (!a->orders.active || glm::length(a->orders.destination - g.lane(sweepEntry(g))) > 0.5f)
        traffic.setDestination(w, *a, g.lane(sweepEntry(g)), true);
}

// ---- Parking enforcement ------------------------------------------------------------------

bool CityServices::sendParkingAide(const World& w, PedestrianSystem& people, glm::vec2 near)
{
    Face f;
    if (!faceAt(w, near, f, 9.0f)) {
        // Not in a kerb lane: the nearest street face.
        float best = 1e30f;
        bool found = false;
        for (int side = 0; side < 4; ++side) {
            const Face cand{w.blockX(near.x), w.blockZ(near.y), side};
            const FaceGeometry g = faceGeometry(w, cand);
            if (!g.street)
                continue;
            const float d = glm::length((g.from + g.to) * 0.5f - near);
            if (d < best) {
                best = d;
                f = cand;
                found = true;
            }
        }
        if (!found)
            return false;
    }
    const FaceGeometry g = faceGeometry(w, f);
    // The aide starts at the near end of the block, on the sidewalk.
    const float startAlong = glm::dot(near - g.from, g.drive) > g.length() * 0.5f ? g.length() - 2.0f : 2.0f;
    const glm::vec2 at = g.kerb(startAlong, 1.4f);
    Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(ResponderLook::ParkingAide),
                                          glm::vec3(at.x, 0.0f, at.y), std::atan2(g.drive.x, g.drive.y), kCityUnitBase);
    if (!p)
        return false;
    Crew& c = newCrew(CrewKind::ParkingAide);
    c.face = f;
    c.along = startAlong;
    c.people.push_back(p->id);
    c.jobs.push_back({});
    return true;
}

void CityServices::ticket(const World& w, const Car& car, bool playerCar, const char* why, int amount)
{
    amount = era::price(amount, w.settings().year);
    m_tickets[car.id] = m_day;
    ++m_ticketsWritten;
    if (playerCar) {
        CityEvent e;
        e.kind = CityEvent::Kind::Ticket;
        e.amount = amount;
        e.position = car.current.position;
        e.text = std::string("Parking ticket: ") + why + ", $" + std::to_string(amount);
        m_events.push_back(e);
    }
}

void CityServices::stepAide(const World& w, Crew& c, PedestrianSystem& people, CarSystem& cars, float dt)
{
    Pedestrian* p = c.people.empty() ? nullptr : people.find(c.people.front());
    if (!working(p)) {
        // Scared off or hurt on her round (not just done): that face is left for today, and no aide comes out for a
        // few minutes.
        static const bool oldReturn = std::getenv("REDLINE_OLD_CREW_RETURN") != nullptr;
        if (!oldReturn && c.phase != Crew::Phase::Leaving) {
            m_crewWait[int(CrewKind::ParkingAide)] = 240.0f;
            m_aideGaveUp[faceKey(c.face)] = dayIndex(m_clock);
        }
        if (p)
            p->keep = false;
        c.people.clear();
        c.phase = Crew::Phase::Leaving;
        return;
    }
    c.phaseTime += dt;
    Crew::Job& j = c.jobs.front();
    j.time += dt;
    const FaceGeometry g = faceGeometry(w, c.face);
    if (c.phase == Crew::Phase::Leaving) {
        // Off round the corner: a pedestrian like anyone else from here.
        p->keep = false;
        p->state = Pedestrian::State::Walking;
        p->orders = {};
        c.people.clear();
        return;
    }
    if (j.step == Crew::Job::Step::Tip) {
        // Writing one up (the notepad), then the ticket goes under the wiper.
        if (j.time > 6.0f) {
            for (const auto& car : cars.cars())
                if (car->id == uint32_t(j.cart)) {
                    const bool mine = car->id == cars.lastCarId && car->id != cars.playerCarId;
                    ticket(w, *car, mine);
                    // Scofflaws (and you) get towed; most of the rest just get the ticket.
                    const bool tow = mine || hashOf(car->id, 0x70E) % 2u == 0u;
                    if (tow && !m_towClaimed.count(car->id))
                        m_pendingTows.push_back({car->id, mine});
                }
            j.step = Crew::Job::Step::ToCart;
            j.cart = 0;
            j.time = 0.0f;
            p->orders.action = Pedestrian::Action::None;
        }
        return;
    }
    // Along the sidewalk, looking at each car parked on this side.
    const Car* next = nullptr;
    float nextAlong = 1e30f;
    for (const auto& car : cars.cars()) {
        if (car->driven || car->traffic || m_tickets.count(car->id))
            continue;
        const glm::vec2 cp = flat(car->current.position);
        Face f;
        if (!faceAt(w, cp, f) || !(f == c.face))
            continue;
        const float along = glm::dot(cp - g.from, g.drive);
        if (std::abs(along - c.along) < nextAlong && along > -1.0f) {
            nextAlong = std::abs(along - c.along);
            next = car.get();
        }
    }
    if (next) {
        const glm::vec2 cp = flat(next->current.position);
        const float along = glm::dot(cp - g.from, g.drive);
        const glm::vec2 stand = g.kerb(along, 0.7f);
        goTo(*p, stand, 1.35f, 0.4f);
        faceTo(*p, next->current.position + glm::vec3(0.0f, 0.6f, 0.0f));
        p->orders.action = Pedestrian::Action::None;
        if (p->atGoal()) {
            j.step = Crew::Job::Step::Tip;
            j.cart = next->id;
            j.time = 0.0f;
            p->orders.action = Pedestrian::Action::Notepad;
            c.along = along;
        }
        return;
    }
    // Nothing left on this side: on to the end of the block, then off.
    const float endAlong = c.along < g.length() * 0.5f ? g.length() - 1.0f : 1.0f;
    goTo(*p, g.kerb(endAlong, 1.6f), 1.35f, 0.6f);
    p->orders.hasFace = false;
    if (p->atGoal() || c.phaseTime > 240.0f)
        c.phase = Crew::Phase::Leaving;
}

// ---- Towing -----------------------------------------------------------------------------

bool CityServices::sendTowTruck(const World& w, TrafficSystem& traffic, PedestrianSystem& people, const Car& car, bool playerCar)
{
    (void)people;
    if (m_towClaimed.count(car.id))
        return false;
    Face f;
    const glm::vec2 cp = flat(car.current.position);
    glm::vec2 target = cp;
    float truckHalf = m_models[size_t(m_towModel)].halfExtents.z;
    if (faceAt(w, cp, f, 9.0f)) {
        const FaceGeometry g = faceGeometry(w, f);
        const float along = glm::dot(cp - g.from, g.drive);
        target = g.lane(std::min(along + truckHalf + 3.5f, g.length() + 4.0f));
    }
    const glm::vec2 fromDir = glm::length(target - flat(m_player)) > 1.0f ? glm::normalize(target - flat(m_player)) : glm::vec2(1, 0);
    Crew& c = newCrew(CrewKind::Tow);
    TrafficAgent* a = traffic.spawnService(w, m_towModel, 0, target + fromDir * 170.0f, target, kCityUnitBase | c.id);
    if (!a) {
        m_crews.pop_back();
        return false;
    }
    c.agent = a->id;
    c.carId = car.id;
    c.playerCar = playerCar;
    a->lightsOn = false;
    a->orders.pullOver = 1.6f;
    traffic.setDestination(w, *a, target, true);
    m_towClaimed.insert(car.id);
    return true;
}

void CityServices::stepTow(const World& w, const CityInput& in, Crew& c, TrafficSystem& traffic, PedestrianSystem& people,
                           CarSystem& cars, float dt)
{
    TrafficAgent* a = truckOf(traffic, c);
    if (!a) {
        for (uint32_t id : c.people)
            people.remove(id);
        c.people.clear();
        c.phase = Crew::Phase::Leaving;
        return;
    }
    c.phaseTime += dt;
    Car* car = nullptr;
    for (const auto& k : cars.cars())
        if (k->id == c.carId)
            car = k.get();
    if (c.phase == Crew::Phase::Leaving) {
        a->orders.active = false;
        a->hold = false;
        a->lightsOn = c.loaded;
        return;
    }
    // Gone, or somebody drove it off before the hook went on: nothing to tow.
    if (!c.loaded && (!car || car->driven || (in.playerCar && in.playerCar->id == c.carId))) {
        for (uint32_t id : c.people)
            people.remove(id);
        c.people.clear();
        c.phase = Crew::Phase::Leaving;
        return;
    }
    if (c.phase == Crew::Phase::Driving) {
        if (a->arrived || c.phaseTime > 150.0f) {
            a->hold = true;
            a->lightsOn = true;
            c.phase = Crew::Phase::Working;
            c.phaseTime = 0.0f;
            // The driver gets down from the cab.
            const glm::vec2 f = forwardOf(a->yaw);
            const glm::vec2 left{f.y, -f.x};
            const glm::vec2 door = flat(a->position) + f * 1.2f + left * 1.6f;
            if (Pedestrian* p = people.spawnResponder(w, Pedestrian::Role::Civilian, responderLook(ResponderLook::TowDriver),
                                                      glm::vec3(door.x, 0.0f, door.y), a->yaw + kPi, kCityUnitBase | c.id))
                c.people.push_back(p->id);
        }
        return;
    }
    // Working: walk to the car's nose, hook it up, winch it aboard.
    Pedestrian* p = c.people.empty() ? nullptr : people.find(c.people.front());
    if (!c.loaded) {
        if (!working(p)) {
            // Scared off or knocked down: they come back once they've calmed down (a street
            // fight down the block isn't the end of the job); after 45 s the truck gives up.
            const bool lost = !p || p->wounds.dead || p->state == Pedestrian::State::Carried;
            if (!lost && (p->state == Pedestrian::State::Walking || p->state == Pedestrian::State::Idle ||
                          p->state == Pedestrian::State::WaitingToCross || p->state == Pedestrian::State::Crossing) &&
                p->sinceScare > 6.0f) {
                p->state = Pedestrian::State::Responding;
                p->orders = {};
                p->keep = true;
            }
            c.lostCrew += dt;
            if (lost || c.lostCrew > 45.0f) {
                if (p)
                    p->keep = false;
                c.people.clear();
                c.phase = Crew::Phase::Leaving; // scared off for good
            }
            return;
        }
        c.lostCrew = 0.0f;
        const glm::quat r = car->current.rotation;
        const glm::vec3 nose = car->current.position + r * glm::vec3(0.0f, 0.0f, m_models[size_t(car->model)].halfExtents.z + 0.55f);
        goTo(*p, flat(nose), 1.6f, 0.45f);
        faceTo(*p, car->current.position);
        // (Boxed in by the cars around it: after a while the hook goes on from where the driver can reach.)
        if (p->atGoal() || (c.phaseTime > 20.0f && glm::length(flat(p->position) - flat(nose)) < 6.0f)) {
            p->orders.action = Pedestrian::Action::Kneel;
            c.hook += dt;
        }
        if (c.hook > 7.0f) {
            c.loaded = true;
            c.towModel = car->model;
            c.towPaint = car->paintPick;
            c.towDamage = car->damage;
            if (car->slot)
                m_towedSlots.insert(car->slot);
            const bool mine = c.playerCar || car->id == cars.lastCarId;
            if (mine)
                impoundRecord(w, cars, *car, "Your car was towed");
            m_tickets.erase(car->id);
            cars.remove(car);
            car = nullptr;
            ++m_carsTowed;
            c.phaseTime = 0.0f;
            if (p)
                p->orders.action = Pedestrian::Action::None;
        }
        return;
    }
    // Loaded: back to the cab and away.
    if (p) {
        const glm::vec2 f = forwardOf(a->yaw);
        const glm::vec2 left{f.y, -f.x};
        const glm::vec2 door = flat(a->position) + f * 1.2f + left * 1.6f;
        goTo(*p, door, 1.6f, 0.5f);
        p->orders.hasFace = false;
        if (p->atGoal() || c.phaseTime > 30.0f || !working(p)) {
            people.remove(p->id);
            c.people.clear();
        }
        return;
    }
    c.phase = Crew::Phase::Leaving;
}

// ---- The impound ------------------------------------------------------------------------

void CityServices::stepImpound(const World& w, const CityInput& in, CarSystem& cars)
{
    m_prompt.clear();
    if (!in.onFoot || m_impounded.empty())
        return;
    const auto& lots = impoundLots(w);
    for (size_t li = 0; li < lots.size(); ++li) {
        if (glm::length(lots[li].gate - flat(in.player)) > 5.0f)
            continue;
        size_t pick = m_impounded.size();
        for (size_t i = 0; i < m_impounded.size(); ++i)
            if (m_impounded[i].lot == int(li)) {
                pick = i;
                break;
            }
        if (pick == m_impounded.size()) {
            m_prompt = lots[li].name + ": none of your cars here";
            return;
        }
        const ImpoundedCar& ic = m_impounded[pick];
        const int fee = era::price(kTowFee + kStoragePerDay * std::max(0, m_day - ic.dayTowed), w.settings().year);
        const CarDesign& d = carCatalogue()[size_t(ic.model)];
        m_prompt = "E: pay $" + std::to_string(fee) + " and get your " + d.make + " " + d.model + " back";
        if (in.cash < fee)
            m_prompt = "Impound: $" + std::to_string(fee) + " to get your " + d.make + " " + d.model + " back (not enough cash)";
        if (!in.interact || in.cash < fee)
            return;
        // Paid: the car's brought round to the kerb outside the gate.
        Face f;
        glm::vec2 at = lots[li].gate;
        float yaw = 0.0f;
        if (faceAt(w, lots[li].gate, f, 8.0f)) {
            const FaceGeometry g = faceGeometry(w, f);
            const float along = std::clamp(glm::dot(lots[li].gate - g.from, g.drive), 4.0f, g.length() - 4.0f);
            at = g.kerb(along) + g.out * 1.3f;
            yaw = std::atan2(g.drive.x, g.drive.y);
        }
        CityEvent paid;
        paid.kind = CityEvent::Kind::Paid;
        paid.amount = fee;
        paid.position = in.player;
        paid.text = "Paid the impound $" + std::to_string(fee);
        m_events.push_back(paid);
        if (Car* car = cars.spawn(ic.model, ic.paint, glm::vec3(at.x, w.settings().kerbHeight * 0.0f + 0.35f, at.y), yaw)) {
            car->damage = ic.damage;
            cars.lastCarId = car->id;
        }
        CityEvent out;
        out.kind = CityEvent::Kind::Released;
        out.position = glm::vec3(at.x, 0.0f, at.y);
        out.text = std::string("Your ") + d.make + " " + d.model + " is at the kerb";
        m_events.push_back(out);
        m_impounded.erase(m_impounded.begin() + std::ptrdiff_t(pick));
        m_prompt.clear();
        return;
    }
}

// ---- The player's own car on a sweeping-day block ------------------------------------------

void CityServices::checkPlayerCar(const World& w, const CityInput& in, TrafficSystem* traffic, PedestrianSystem* people,
                                  CarSystem& cars)
{
    const bool hours = weekday(m_clock) < 5 && m_hour >= kSweepFrom && m_hour < kSweepTo;
    // Left far away (not a physics car): towed on the clock once its street's sweeper is due.
    const CarSystem::RememberedCar& rem = cars.rememberedLastCar();
    Face remFace;
    const bool remOnStreet = rem.active && faceAt(w, flat(rem.position), remFace);
    const SnowBan remBan = remOnStreet ? banNow(w, remFace) : SnowBan::None;
    const bool remSwept = remOnStreet && hours && sweepToday(w, remFace, m_clock) && m_hour >= sweepHour(w, remFace) - 0.5f;
    if (remOnStreet && (remSwept || remBan != SnowBan::None)) {
        {
            const auto& lots = impoundLots(w);
            int lot = 0;
            float best = 1e30f;
            for (size_t i = 0; i < lots.size(); ++i) {
                const float d = glm::length(lots[i].gate - flat(rem.position));
                if (d < best) {
                    best = d;
                    lot = int(i);
                }
            }
            m_impounded.push_back({rem.model, rem.paint, rem.damage, lot, m_day});
            CityEvent t;
            t.kind = CityEvent::Kind::Ticket;
            t.amount = era::price(remSwept ? kStreetCleaningTicket : kSnowBanTicket, w.settings().year);
            t.position = rem.position;
            t.text = std::string("Parking ticket: ") +
                     (remSwept ? "street cleaning" : remBan == SnowBan::Overnight ? "winter overnight parking ban" : "2-inch snow route ban") +
                     ", $" + std::to_string(t.amount);
            m_events.push_back(t);
            CityEvent e;
            e.kind = CityEvent::Kind::Towed;
            e.position = rem.position;
            e.text = lots.empty() ? "Your car was towed" : "Your car was towed to the " + lots[size_t(lot)].name;
            m_events.push_back(e);
            ++m_carsTowed;
            ++m_ticketsWritten;
            cars.forgetLastCar();
        }
    }
    // Nearby: the aide writes it up (the director sends her), then the tow truck comes.
    (void)traffic;
    (void)people;
    (void)in;
}

// ---- The step ---------------------------------------------------------------------------

void CityServices::step(const World& w, const CityInput& in, TrafficSystem* traffic, PedestrianSystem* people, CarSystem& cars,
                        float dt)
{
    m_sites = in.construction;
    m_weather = in.weather;
    m_world = &w;
    m_clock = in.clock;
    m_hour = hourOf(in.clock);
    m_player = in.player;
    playerPlow(w, in, dt);
    const int day = dayIndex(in.clock);
    if (day != m_day) {
        m_day = day;
        m_blocksDone.clear();
        m_cartsDone.clear();
        m_facesSwept.clear();
        m_towedSlots.clear();
        m_forcedPickup.clear();
        m_mailDone.clear();
        m_yardsToday.clear();
        // The yard-waste trucks take the lawn bags the morning after they go out.
        m_leafBags.erase(std::remove_if(m_leafBags.begin(), m_leafBags.end(), [&](const LeafBags& b) { return b.day < m_day - 1; }),
                         m_leafBags.end());
        for (auto it = m_tickets.begin(); it != m_tickets.end();)
            it = it->second < m_day ? m_tickets.erase(it) : std::next(it);
    }
    if (!enabled) {
        releaseSites();
        if (!m_crews.empty())
            clear(traffic, people);
        return;
    }
    stepImpound(w, in, cars);
    m_scanTimer -= dt;
    if (m_scanTimer <= 0.0f) {
        m_scanTimer = 1.0f;
        watchBlocks(w, in);
        watchPotholes(w, in);
        watchLeaves(in);
        checkPlayerCar(w, in, traffic, people, cars);
        // CITY_DEBUG=1: every crew once a second.
        static const bool debug = std::getenv("CITY_DEBUG") != nullptr;
        if (debug && traffic)
            for (const auto& c : m_crews) {
                const TrafficAgent* a = truckOf(*traffic, *c);
                std::printf("[city] %.1f h player (%.1f %.1f) crew %u %s phase %d stop %zu/%zu at %d jobs", double(m_hour), double(m_player.x), double(m_player.z), c->id, crewName(c->kind),
                            int(c->phase), c->stop, c->stops.size(), int(c->atStop));
                for (size_t i = 0; i < c->jobs.size(); ++i) {
                    const Pedestrian* p = people && i < c->people.size() ? people->find(c->people[i]) : nullptr;
                    std::printf(" %d:%d/%d/%.0f%s", int(c->jobs[i].step), c->jobs[i].stage, p ? int(p->state) : -1, p ? double(p->sinceScare) : -1.0,
                                p && p->hidden ? "h" : "");
                }
                if (c->jobs.empty())
                    for (uint32_t id : c->people)
                        if (const Pedestrian* p = people ? people->find(id) : nullptr)
                            std::printf(" person %d at (%.1f %.1f) goal (%.1f %.1f) hook %.1f", int(p->state), double(p->position.x),
                                        double(p->position.z), double(p->orders.goal.x), double(p->orders.goal.y), double(c->hook));
                if (a)
                    std::printf(" truck (%.1f %.1f) v %.1f dest (%.1f %.1f) arrived %d hold %d", double(a->position.x),
                                double(a->position.z), double(a->speed), double(a->orders.destination.x), double(a->orders.destination.y),
                                int(a->arrived), int(a->hold));
                std::printf("\n");
            }
        if (traffic && people) {
            director(w, in, *traffic, *people, cars);
            roadDirector(w, in, *traffic, *people);
            animalDirector(w, in, *traffic, *people);
            lineDirector(w, in, *traffic, *people);
            rodentDirector(w, in, *traffic, *people);
            siteDirector(w, in, *traffic, *people);
            coronerDirector(w, in, *traffic, *people);
            mailDirector(w, in, *traffic, *people);
            snowDirector(w, in, *traffic);
            banDirector(w, in, cars);
            if (scheduledRuns) {
                busDirector(w, in, *traffic);
                transitDirector(w, in, *traffic);
                landscapeDirector(w, in, *traffic, *people);
                vendorDirector(w, in, *traffic, *people);
                if (newsCrews)
                    newsDirector(w, in, *traffic, *people);
            }
        }
    }
    // Tows waiting for a truck (one at a time).
    if (traffic && people && !m_pendingTows.empty() && crewsOut(CrewKind::Tow) == 0) {
        const PendingTow t = m_pendingTows.front();
        m_pendingTows.erase(m_pendingTows.begin());
        for (const auto& car : cars.cars())
            if (car->id == t.carId && !car->driven) {
                sendTowTruck(w, *traffic, *people, *car, t.playerCar);
                break;
            }
    }
    if (!traffic || !people) {
        releaseSites();
        if (!m_crews.empty())
            clear(traffic, people);
        return;
    }
    const glm::vec2 me = flat(in.player);
    m_workZones.clear();
    playerIceCreamStep(w, in, people, dt);
    stepNewsChopper(w, in, dt);
    stepRats(w, in, people, traffic, dt);
    stepExcavators(w, *traffic, dt);
    for (float& t : m_crewWait)
        t = std::max(0.0f, t - dt);
    for (size_t i = 0; i < m_crews.size();) {
        Crew& c = *m_crews[i];
        switch (c.kind) {
        case CrewKind::Garbage: stepGarbage(w, c, *traffic, *people, dt); break;
        case CrewKind::Sweeper: stepSweeper(w, c, *traffic, dt); break;
        case CrewKind::ParkingAide: stepAide(w, c, *people, cars, dt); break;
        case CrewKind::Tow: stepTow(w, in, c, *traffic, *people, cars, dt); break;
        case CrewKind::Pothole: stepPothole(w, c, *traffic, *people, dt); break;
        case CrewKind::AnimalControl: stepAnimal(w, c, *traffic, *people, dt); break;
        case CrewKind::LineCrew: stepLine(w, c, *traffic, *people, dt); break;
        case CrewKind::Rodent: stepRodent(w, c, *traffic, *people, dt); break;
        case CrewKind::Construction: stepSite(w, c, *traffic, *people, dt); break;
        case CrewKind::Coroner: stepCoroner(w, c, *traffic, *people, dt); break;
        case CrewKind::Mail: stepMail(w, c, *traffic, *people, dt); break;
        case CrewKind::SchoolBus: stepBus(w, c, *traffic, dt); break;
        case CrewKind::Transit: stepTransit(w, c, *traffic, dt); break;
        case CrewKind::Landscaper: stepLandscapers(w, c, *traffic, *people, dt); break;
        case CrewKind::SnowPlow: stepSnowPlow(w, in, c, *traffic, dt); break;
        case CrewKind::Vendor:
            stepVendor(w, in, c, *traffic, *people, dt);
            vendorCustomers(w, c, *people, dt);
            break;
        case CrewKind::News:
            stepNews(w, in, c, *traffic, *people, dt);
            newsOnlookers(w, c, *people, dt);
            break;
        default: break;
        }
        if (TrafficAgent* a = truckOf(*traffic, c); a && a->car)
            workParts(c, *a->car, a->yaw);
        // Tidy away: out of range (the work finishes on the clock), or gone off once done.
        glm::vec2 where = me;
        if (TrafficAgent* a = truckOf(*traffic, c))
            where = flat(a->position);
        else if (!c.people.empty())
            if (Pedestrian* p = people->find(c.people.front()))
                where = flat(p->position);
        const float d = glm::length(where - me);
        const bool gone = (c.phase == Crew::Phase::Leaving && (d > crewRange * 0.75f || (!c.agent && c.people.empty()) ||
                                                               (c.agent && !truckOf(*traffic, c)))) ||
                          d > crewRange + 90.0f;
        if (gone) {
            if (c.kind == CrewKind::Garbage && c.phase != Crew::Phase::Leaving) {
                // Out of sight mid-route: the rest of the block gets done anyway.
                m_blocksDone.insert(blockKey(c.bx, c.bz));
            }
            if (c.kind == CrewKind::Sweeper && c.phase != Crew::Phase::Leaving)
                m_facesSwept.insert(faceKey(c.face));
            if (c.kind == CrewKind::Pothole && c.phase != Crew::Phase::Leaving)
                m_potholesFixed.insert(c.potholeKey); // finished out of sight
            if (c.kind == CrewKind::LineCrew && c.phase != Crew::Phase::Leaving)
                m_poleJobsDone.insert(c.poleJobKey);
            if (c.kind == CrewKind::Rodent && c.phase != Crew::Phase::Leaving)
                m_blockBaited[blockKey(c.bx, c.bz)] = dayIndex(m_clock);
            if (c.kind == CrewKind::Construction && c.phase != Crew::Phase::Leaving && !c.marked)
                markSite(c.site, c.bring); // finished out of sight
            if (c.kind == CrewKind::Mail && c.phase != Crew::Phase::Leaving)
                m_mailDone.insert(blockKey(c.bx, c.bz));
            if (c.kind == CrewKind::SnowPlow && c.phase != Crew::Phase::Leaving) {
                // Out of sight mid-route: the rest of its faces get done anyway.
                finishPlowFace(w, c, c.face, false);
                for (const Face& f : c.faces)
                    finishPlowFace(w, c, f, false);
                c.faces.clear();
            }
            if (c.kind == CrewKind::Landscaper && c.phase != Crew::Phase::Leaving)
                m_yardsToday.insert(c.yard);
            if (c.kind == CrewKind::Coroner && c.phase != Crew::Phase::Leaving)
                c.bagged = true; // (taken away out of sight: removeCrew takes the body)
            removeCrew(c, traffic, people);
            m_crews.erase(m_crews.begin() + std::ptrdiff_t(i));
            continue;
        }
        ++i;
    }
    vendorPlayer(in); // (walk up to a cart: E buys)
}

void CityServices::impoundRecord(const World& w, CarSystem& cars, const Car& car, const std::string& what)
{
    const auto& lots = impoundLots(w);
    int lot = 0;
    float best = 1e30f;
    for (size_t i = 0; i < lots.size(); ++i) {
        const float d = glm::length(lots[i].gate - flat(car.current.position));
        if (d < best) {
            best = d;
            lot = int(i);
        }
    }
    m_impounded.push_back({car.model, car.paintPick, car.damage, lot, m_day});
    CityEvent e;
    e.kind = CityEvent::Kind::Towed;
    e.position = car.current.position;
    e.text = lots.empty() ? what : what + " to the " + lots[size_t(lot)].name;
    m_events.push_back(e);
    if (car.id == cars.lastCarId)
        cars.lastCarId = 0;
}

void CityServices::impoundAfterArrest(const World& w, CarSystem& cars, Car& car)
{
    impoundRecord(w, cars, car, "Your car was impounded after the arrest: towed");
    m_tickets.erase(car.id);
    cars.remove(&car);
    ++m_carsTowed;
}

void CityServices::saveImpound(std::ostream& out) const
{
    for (const ImpoundedCar& c : m_impounded)
        out << "impound " << c.model << " " << c.paint << " " << c.damage << " " << c.lot << " " << c.dayTowed << "\n";
}

bool CityServices::loadImpoundLine(const std::string& line)
{
    if (line.rfind("impound ", 0) != 0)
        return false;
    std::istringstream s(line.substr(8));
    ImpoundedCar c;
    if (s >> c.model >> c.paint >> c.damage >> c.lot >> c.dayTowed && c.model >= 0 && c.lot >= 0)
        m_impounded.push_back(c);
    return true;
}

} // namespace sandbox::city

namespace sandbox::city {

// A crew's truck with moving parts of its own (vvslov's handed-over models, tools/cars/newset/service.py): its job
// controls follow what the crew is doing. (Cars.cpp moves each one at its own pace and in a safe order; a model
// without a control by that name just ignores it, and the old drawn trucks have none.)
void CityServices::workParts(const Crew& c, Car& car, float yaw)
{
    auto& jobs = car.jobs;
    const bool working = c.phase == Crew::Phase::Working;
    switch (c.kind) {
    case CrewKind::Garbage: {
        // The tippers up while a laborer tips a cart; the packing cycle runs (about 14 s a stroke) while the
        // truck's stopped at its carts and nobody's tipping.
        bool tipping = false;
        for (const Crew::Job& j : c.jobs)
            tipping = tipping || j.step == Crew::Job::Step::Tip;
        jobs["tipper"] = tipping ? 1.0f : 0.0f;
        const float stroke = c.phaseTime / 14.0f;
        jobs["pack"] = working && c.atStop && !tipping ? stroke - std::floor(stroke) : 0.0f;
        break;
    }
    case CrewKind::Sweeper:
        jobs["brooms"] = working ? 1.0f : 0.0f;
        jobs["spin_broom"] = working ? 110.0f : 0.0f; // (gutter brooms turn about 100-120 rpm)
        break;
    case CrewKind::Tow:
        // The bed back and down to the road while the car's being winched on; up and forward to drive off.
        jobs["deck"] = !c.loaded && c.hook > 0.0f ? 1.0f : 0.0f;
        jobs["spin_winch"] = !c.loaded && c.hook > 0.0f ? 12.0f : 0.0f;
        break;
    case CrewKind::Pothole:
        // The arrow board up behind the truck for the whole job; the lids open and the augers feed the chute
        // while the patch goes in.
        jobs["arrow"] = working ? 1.0f : 0.0f;
        jobs["lids"] = working && c.patch > 0.0f && c.patch < 1.0f ? 1.0f : 0.0f;
        jobs["spin_auger"] = working && c.patch > 0.0f && c.patch < 1.0f ? 20.0f : 0.0f;
        break;
    case CrewKind::LineCrew: {
        // The crew's boom pose (city/Boom.h) on the bucket truck's crane controls: legs, lower boom, turret, upper.
        jobs["outriggers"] = c.outriggers > 0.5f ? 1.0f : 0.0f;
        jobs["boom"] = std::clamp(glm::degrees(c.boom.lower) / 100.0f, 0.0f, 1.0f);
        float slew = c.boom.yaw / 3.14159265f;
        slew -= 2.0f * std::round(slew * 0.5f);
        jobs["slew"] = slew;
        jobs["reach"] = std::clamp(glm::degrees(c.boom.elbow) / 173.0f, 0.0f, 1.0f);
        break;
    }
    case CrewKind::SnowPlow:
        // The blade down on the road angled to throw the snow to the kerb (right), the wing out with it, salt
        // off the spinner.
        jobs["plow"] = c.blade;
        jobs["angle"] = c.blade > 0.5f ? -0.7f : 0.0f;
        jobs["wing"] = c.blade > 0.9f ? 1.0f : 0.0f;
        jobs["spread"] = c.spread;
        jobs["spin_spread"] = 240.0f * c.spread;
        break;
    case CrewKind::SchoolBus:
        jobs["stoparm"] = c.stopArm;
        jobs["entry"] = c.reds ? 1.0f : 0.0f;
        break;
    case CrewKind::Transit:
        jobs["kneel"] = c.kneel;
        jobs["doors"] = c.doors;
        jobs["doors_rear"] = c.doors;
        jobs["ramp"] = c.busRamp;
        break;
    case CrewKind::Vendor:
        if (c.vendor == VendorKind::IceCream) {
            jobs["serve"] = c.selling ? 1.0f : 0.0f;
            jobs["spin_cone"] = c.tune ? 6.0f : 0.0f;
        }
        break;
    case CrewKind::News: {
        // The mast up (or the satellite truck's dish raised), the head or dish turned to where the crew aims it.
        jobs["mast"] = c.mast;
        float aim = (c.dishYaw - yaw) / 3.14159265f;
        aim -= 2.0f * std::round(aim * 0.5f);
        jobs["aim"] = c.mast > 0.95f ? aim : 0.0f;
        jobs["tilt"] = c.mast > 0.95f ? std::clamp(c.dishTilt / glm::radians(60.0f), -1.0f, 1.0f) : 0.0f;
        jobs["generator"] = c.mast > 0.05f ? 1.0f : 0.0f;
        break;
    }
    default: break;
    }
}

} // namespace sandbox::city
