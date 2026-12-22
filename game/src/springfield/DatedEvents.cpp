#include "DatedEvents.h"

#include "../CarModels.h"
#include "../Random.h"
#include "../Surfaces.h"
#include "../wildlife/Wildlife.h"
#include "Springfield.h"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <redline/Photometry.h>
#include <redline/physics/PhysicsWorld.h>
#include <redline/physics/Vehicle.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::springfield {

using motion::Activity;
using motion::Prop;
using redline::Material;
using redline::Mesh;
using redline::MeshBuilder;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kNear = 170.0f, kGone = 230.0f; // people appear and go
constexpr float kInHouse = 75.0f;               // and the crowd inside the theater

float flat(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }
float yawTo(const glm::vec3& from, const glm::vec3& to) { return std::atan2(to.x - from.x, to.z - from.z); }

// Somebody ordinary: a man or a woman, not in shorts.
int somebody(uint64_t seed, bool female)
{
    std::vector<int> all;
    const auto& looks = pedLooks();
    for (int i = 0; i < kCivilianLooks && i < int(looks.size()); ++i)
        if (looks[size_t(i)].female == female && !looks[size_t(i)].look.shorts)
            all.push_back(i);
    return all.empty() ? 0 : all[size_t(hashOf(seed, 0x50B) % all.size())];
}

int carModel(const char* slug)
{
    const auto& cars = carCatalogue();
    for (size_t i = 0; i < cars.size(); ++i)
        if (cars[i].slug == slug)
            return int(i);
    return -1;
}

float hourOf(const Date& d) { return float(d.hour) + float(d.minute) / 60.0f; }

// What the neighbors say, and what's said when it's over.
struct Talk {
    const char* lines[5];
    const char* end;
    const char* byTeo;
};
const Talk& talkOf(CobraEnd e)
{
    static const Talk hoe{{"Stay back! It'll strike!", "Look at its neck. That's no blacksnake.", "Somebody call the police station.",
                           "I never saw a snake stand up before.", "Keep them children on the porch!"},
                          "Got him. Lord, look at the size of him.", "Mister, I don't know who you are, but thank you."};
    static const Talk dog{{"The dog had it backed up against the step.", "That's another one. Just like last week's.", "Hold that dog! Hold him!",
                           "They said the first one was a cobra.", "A cobra! On Olive Street!"},
                          "That's two. How many has he got?", "You did that like you'd done it before."};
    static const Talk jack{{"Hand me that jack handle.", "That makes four, if I get him.", "They come up from under the porches.",
                            "I've lived here thirty years and never seen the like.", "Don't you take your eyes off him."},
                           "Four. That's four of them.", "Well, I'll be. Right between the eyes."};
    static const Talk gas{{"Everybody across the street, please.", "He's under the floor. We've put gas in.", "Here he comes. Stand clear!",
                           "The pet man says they aren't his.", "Seven, counting this one."},
                          "He's down. That's seven.", "Sir, leave the snakes to the police next time."};
    static const Talk car{{"I thought it was a piece of hose.", "It moved when I went over it.", "Is it dead? You look.",
                           "Eight of them now. Eight!", "I'm not getting out again till it's gone."},
                          "It's dead now, all right.", "Better you than me, mister."};
    static const Talk pick{{"It's by the ice box, I said. He laughed at me.", "All I had was the ice pick.", "Watch it. Watch it!",
                            "I thought we were through with these.", "It'll frost soon. They can't stand frost."},
                           "And that's the last time he laughs at me.", "Did you see that? Did you see him?"};
    static const Talk caught{{"Easy. Easy now. I want him alive.", "Keep that sack open.", "He's worth more to me in a box.",
                              "The zoo says they'll take him.", "Nobody move sudden."},
                             "In the sack. Tie it. Tie it twice.", "I wanted that one alive, friend."};
    switch (e) {
    case CobraEnd::Hoe: return hoe;
    case CobraEnd::Dog: return dog;
    case CobraEnd::JackHandle: return jack;
    case CobraEnd::TearGas: return gas;
    case CobraEnd::Car: return car;
    case CobraEnd::IcePick: return pick;
    default: return caught;
    }
}

const char* const kHometowns[] = {"TULSA OKLA.", "PADUCAH KY.", "DES MOINES", "JOPLIN MO.", "WICHITA KAN.", "HI MOTHER!", "FT. SMITH ARK.", "OMAHA NEBR."};

// The running order, seconds: talk, a tune, applause, talk, the other tune, applause, and round again.
struct Item {
    enum Kind { Talk, Tune, Applause } kind;
    float seconds;
    const char* clip;
    const char* line;
};
const Item kOrder[] = {
    {Item::Talk, 7.0f, nullptr, "Howdy, everybody! It's the Hilltop Hoedown, live from Springfield, Missouri!"},
    {Item::Talk, 7.0f, nullptr, "Take your partners, folks. Boys, give us \"Buckin' Mule\"!"},
    {Item::Tune, 164.0f, "town/hoedown_1", nullptr},
    {Item::Applause, 11.0f, nullptr, nullptr},
    {Item::Talk, 7.0f, nullptr, "We've got people here from Tulsa, Paducah and Des Moines. Hold up them signs!"},
    {Item::Talk, 7.0f, nullptr, "This next one's about a hen who laid an egg and had to tell everybody."},
    {Item::Tune, 176.0f, "town/hoedown_2", nullptr},
    {Item::Applause, 11.0f, nullptr, nullptr},
};
int orderAt(float t, float* into = nullptr)
{
    float whole = 0.0f;
    for (const Item& i : kOrder)
        whole += i.seconds;
    t = std::fmod(t, whole);
    for (int k = 0; k < int(std::size(kOrder)); ++k) {
        if (t < kOrder[k].seconds) {
            if (into)
                *into = t;
            return k;
        }
        t -= kOrder[k].seconds;
    }
    return 0;
}

// What's on the letter boards: three lines in front, the first two on the ends.
struct Board {
    std::string key, front[3], end[2];
};
Board boardOn(const Date& d, bool run)
{
    if (showNight(d))
        return {"tonite", {"TONITE  LIVE  ON  TV", "HILLTOP  HOEDOWN", "COAST TO COAST  6:30"}, {"LIVE TV", "TONITE"}};
    if (run)
        return {"run", {"HILLTOP  HOEDOWN", "EVERY SATURDAY NIGHT", "LIVE TV  6:30  SEATS $1"}, {"LIVE TV", "SAT. 6:30"}};
    if (d.year < 1930)
        return {"early", {"VAUDEVILLE", "AND  PHOTOPLAYS", "TWICE DAILY"}, {"VAUDEVILLE", "TODAY"}};
    static const char* const films[][3] = {{"THE LAST STAGE WEST", "PLUS CARTOON", "ALWAYS COOL INSIDE"},
                                           {"HER SECOND MISTAKE", "AND SHORT SUBJECTS", "MATINEE DAILY 2:00"},
                                           {"TROUBLE AT DRY FORK", "BIG DOUBLE FEATURE", "CHILDREN 10 CENTS"}};
    const int k = int(hashOf(uint64_t(d.year * 60 + d.month * 5 + d.day / 7), 9) % 3);
    return {"film" + std::to_string(k), {films[k][0], films[k][1], films[k][2]}, {"NOW", "SHOWING"}};
}

} // namespace

std::optional<CobraSpot> cobraSpot(const World& w, int cobra, bool hiding)
{
    if (w.settings().town != Town::Springfield)
        return {};
    const Cobra& c = cobras()[size_t(cobra)];
    const BlockPlan b = w.planBlock(kSquareLine + c.block.x, kSquareLine + c.block.y);
    std::vector<const Lot*> homes;
    for (const Lot& l : b.lots)
        if (l.house && l.facing == c.side)
            homes.push_back(&l);
    if (homes.empty())
        return {};
    std::sort(homes.begin(), homes.end(), [](const Lot* a, const Lot* z) { return a->x0 + a->z0 < z->x0 + z->z0; });
    const Lot& home = *homes[size_t(1 + cobra * 2) % homes.size()];
    const float y = w.settings().kerbHeight;
    CobraSpot s;
    s.house = frameOf(home, y);
    s.yaw = s.house.yawOut();
    // The best clear place on the lawn: off the walk and the drive, away from a tree.
    float best = -1.0f;
    for (float u = 1.2f; u < s.house.width - 1.0f; u += 0.8f)
        for (float d : {3.2f, 4.2f}) {
            const glm::vec3 p = hiding ? s.house.at(u, 0.0f, -s.house.depth - d + 1.0f) : s.house.at(u, 0.0f, d);
            float clear = 6.0f;
            for (const glm::vec4& r : b.drives)
                clear = std::min(clear, glm::length(glm::max(glm::max(glm::vec2(r.x - p.x, r.y - p.z), glm::vec2(p.x - r.z, p.z - r.w)), glm::vec2(0.0f))));
            for (const glm::vec2& t : b.yardTrees)
                clear = std::min(clear, glm::distance(t, {p.x, p.z}) - 0.6f);
            for (const Shed& g : b.sheds)
                clear = std::min(clear, glm::length(glm::max(glm::max(glm::vec2(g.x0 - p.x, g.z0 - p.z), glm::vec2(p.x - g.x1, p.z - g.z1)), glm::vec2(0.0f))));
            if (clear > best) {
                best = clear;
                s.at = p;
            }
        }
    return s;
}

DatedEvents::~DatedEvents()
{
    for (const auto& v : {m_tune, m_band, m_murmur, m_applause})
        if (v && m_device)
            m_device->remove(v.get());
}

int DatedEvents::snakes() const
{
    int n = 0;
    for (const Scene& s : m_scenes)
        n += s.snake && !s.done ? 1 : 0;
    return n;
}

Pedestrian* DatedEvents::person(Simulation& sim, int part, const glm::vec3& feet, float yaw, int look, Activity act, Prop carry, float seat, std::string sign)
{
    PedestrianSystem& peds = sim.pedestrians();
    const uint32_t id = peds.spawnStaff(feet, yaw, look, seat);
    Pedestrian* p = peds.find(id);
    if (!p)
        return nullptr;
    if (seat < 0.0f && act != Activity::None) {
        p->activity = act;
        p->activityTime = float(p->seed % 97) * 0.13f;
        p->activityBlend = 1.0f;
        p->activityFor = 1e9f;
    }
    p->carry = carry;
    m_people.push_back({id, part, std::move(sign)});
    return p;
}

void DatedEvents::sendHome(Simulation& sim, int part)
{
    std::erase_if(m_people, [&](const Actor& a) {
        if (part >= 0 && a.part != part)
            return false;
        sim.pedestrians().removeStaff(a.id);
        return true;
    });
}

void DatedEvents::leave(Simulation& sim)
{
    sendHome(sim, -1);
    for (const Scene& s : m_scenes)
        if (s.snake)
            sim.wildlife().removeSnake(s.snake);
    m_scenes.clear();
    m_cars.push_back(std::exchange(m_musicCar, 0));
    for (uint32_t id : m_cars)
        if (Car* c = sim.cars().byId(id); c && c != sim.playerCar())
            sim.cars().remove(c);
    m_cars.clear();
    for (auto* bodies : {&m_doorBodies, &m_truckBodies}) {
        for (JPH::BodyID b : *bodies)
            sim.physics().removeAndDestroy(b);
        bodies->clear();
    }
    m_theater.reset();
    m_musicAt.reset();
    m_mark.reset();
    m_world = nullptr;
    m_day = 0;
    m_run = m_truck = m_doorsOpen = m_onAir = m_onStage = false;
    m_door = 0.0f;
}

void DatedEvents::update(Simulation& sim, const Date& today, story::StoryState& flags, float dt)
{
    const World& w = sim.world();
    m_clock += dt;
    m_now = today;
    if (&w != m_world || stamp(today) != m_day) {
        if (m_world)
            leave(sim);
        m_world = &w;
        m_day = stamp(today);
        m_theater = downtownLot(w, Front::Theater);
        if (m_theater)
            m_house = frameOf(*m_theater, w.settings().kerbHeight);
        if (onDay(*event("cobras"), today)) {
            m_scenes.assign(cobras().size(), {});
            m_news = "There is a cobra loose on the east side";
            for (size_t i = 0; i < cobras().size(); ++i)
                if (cobraOn(int(i), today, [&](const std::string& k) { return flags.get(k); }) == CobraDay::Out)
                    m_news = std::string("They have found a cobra on ") + cobras()[i].street;
        } else if (showNight(today)) {
            m_news = "Live television tonight at the theater on Jefferson";
        }
    }
    m_mark.reset();
    if (!m_scenes.empty()) {
        cobraDay(sim, flags, dt);
        musicCar(sim);
    }
    if (m_theater)
        theaterDay(sim, flags, dt);
}

// --- The cobras ------------------------------------------------------------------------------------

void DatedEvents::cobraPeople(Simulation& sim, int i)
{
    const Cobra& c = cobras()[size_t(i)];
    const auto spot = cobraSpot(sim.world(), i, false);
    if (!spot)
        return;
    const Frame& f = spot->house;
    Scene& scene = m_scenes[size_t(i)];
    const glm::vec3 snake = spot->at;
    const float baseY = snake.y;
    auto around = [&](float along, float out) { // metres from the snake, along the front and toward the street
        glm::vec3 p = snake + f.t * along + f.n * out;
        p.y = baseY;
        return p;
    };
    auto stand = [&](float along, float out, int look, Activity act = Activity::None, Prop carry = Prop::None) {
        const glm::vec3 p = around(along, out);
        return person(sim, kCobraPart + i, p, yawTo(p, snake), look, act, carry);
    };
    const uint64_t s = hashOf(0xC0B7Au, uint64_t(i));
    const bool police = c.end == CobraEnd::TearGas || c.date.month >= 9;
    Pedestrian* lead = nullptr;
    switch (c.end) {
    case CobraEnd::CaughtByShop:
    case CobraEnd::CaughtForZoo: lead = stand(1.5f, 1.0f, somebody(s, false), Activity::Wait); break;
    case CobraEnd::TearGas: lead = stand(1.6f, 1.6f, responderLook(ResponderLook::OfficerMale2), Activity::DirectTraffic); break;
    case CobraEnd::IcePick: lead = stand(1.2f, 1.1f, somebody(s, true), Activity::Hammer); break;
    case CobraEnd::JackHandle: lead = stand(1.2f, 1.2f, somebody(s, false), Activity::Hammer); break;
    default: lead = stand(1.3f, 1.3f, somebody(s, false), Activity::Rake, Prop::Hoe); break;
    }
    scene.lead = lead ? lead->id : 0;
    // Neighbors, the brave ones nearer; nobody comes without something in their hands.
    const Activity doing[] = {Activity::Argue, Activity::None, Activity::Talk, Activity::None, Activity::Listen, Activity::None, Activity::Talk};
    const int crowd = c.end == CobraEnd::TearGas ? 7 : 5;
    for (int k = 0; k < crowd; ++k) {
        const float a = -1.05f + 2.1f * float(k) / float(crowd - 1), r = 3.3f + 0.9f * float((k * 7 + i) % 3);
        stand(std::sin(a) * r, std::cos(a) * r, somebody(s + 11 + uint64_t(k), k % 2 == 0), doing[k], doing[k] == Activity::None ? Prop::Hoe : Prop::None);
    }
    if (police) {
        stand(-1.7f, 1.9f, responderLook(ResponderLook::OfficerMale), Activity::Talk);
        stand(-2.8f, 2.6f, responderLook(ResponderLook::OfficerMale2));
    }
}

void DatedEvents::cobraDay(Simulation& sim, story::StoryState& flags, float dt)
{
    const World& w = sim.world();
    const glm::vec3 me = sim.player().feet();
    const float hour = hourOf(m_now);
    const auto look = [&](const std::string& k) { return flags.get(k); };
    float nearest = 1e9f;
    for (size_t i = 0; i < m_scenes.size(); ++i) {
        Scene& s = m_scenes[i];
        const Cobra& c = cobras()[i];
        const CobraDay day = cobraOn(int(i), m_now, look);
        if (day == CobraDay::None || (day == CobraDay::Gone && !s.snake))
            continue;
        const bool out = c.date.year == m_now.year && c.date.month == m_now.month && c.date.day == m_now.day;
        const auto spot = cobraSpot(w, int(i), !out);
        if (!spot)
            continue;
        const float dist = flat(spot->at, me);
        if (out && !s.done && dist < nearest) {
            nearest = dist;
            m_mark = Mark{spot->at, "COBRA"};
        }
        if (dist > kGone) {
            if (s.snake) {
                sim.wildlife().removeSnake(s.snake);
                s.snake = 0;
            }
            if (s.peopled) {
                sendHome(sim, kCobraPart + int(i));
                s.peopled = false;
                s.lead = 0;
            }
            continue;
        }
        if (dist > kNear)
            continue;
        if (!s.snake && !s.done) {
            s.snake = sim.wildlife().spawnSnake(w, wildlife::SnakeKind::MonocledCobra, {spot->at.x, spot->at.z}, spot->yaw);
            if (wildlife::Snake* sn = sim.wildlife().findSnake(s.snake)) {
                sn->home = {spot->at.x, spot->at.z};
                sn->homeRadius = out ? 0.8f : 3.0f;
            }
        }
        const bool awake = hour >= 6.0f && hour < 21.0f;
        if (out && awake && !s.peopled) {
            cobraPeople(sim, int(i));
            s.peopled = true;
        }
        wildlife::Snake* sn = sim.wildlife().findSnake(s.snake);
        Pedestrian* lead = s.lead ? sim.pedestrians().find(s.lead) : nullptr;
        if (sn && !s.done) {
            sn->cornered = lead != nullptr;
            if (lead)
                sn->foe = {lead->position.x, lead->position.z};
            // Under a wheel.
            if (const Car* car = sim.playerCar(); car && sn->state != wildlife::SnakeState::Dead) {
                const glm::vec3 body = sn->points[size_t(wildlife::kSnakePoints / 2)];
                for (const auto& wheel : car->wheels)
                    if (flat(wheel.position, body) < 0.45f && std::abs(wheel.position.y - body.y) < 0.6f && glm::length(glm::vec3(car->vehicle->state().velocity)) > 0.7f) {
                        sim.wildlife().hurtSnake(s.snake, 100.0f);
                        break;
                    }
            }
        }
        // It's dead (his doing, unless it was ours), or gone from where he skinned it.
        if (!s.done && s.snake && (!sn || sn->state == wildlife::SnakeState::Dead)) {
            s.done = true;
            if (!s.ours) {
                flags.set(cobraFlag(int(i)), stamp(m_now));
                flags.set("tt.event.cobras.teo", stamp(m_now));
                m_news = "One cobra less";
                if (lead)
                    sim.pedestrians().speak(*lead, talkOf(c.end).byTeo);
            }
        }
        if (s.done || !out || dist > 28.0f || !lead)
            continue;
        s.watched += dt;
        s.sayIn -= dt;
        if (s.sayIn <= 0.0f && s.line < 5) {
            // Round the crowd, the one with the hoe first.
            std::vector<uint32_t> ids;
            for (const Actor& a : m_people)
                if (a.part == kCobraPart + int(i))
                    ids.push_back(a.id);
            if (!ids.empty())
                if (Pedestrian* p = sim.pedestrians().find(ids[size_t(s.line) % ids.size()]))
                    sim.pedestrians().speak(*p, talkOf(c.end).lines[s.line]);
            ++s.line;
            s.sayIn = 6.5f;
        }
        // Left to itself, it ends the way it did.
        if (s.watched > 48.0f) {
            s.ours = true;
            if (c.end == CobraEnd::CaughtByShop || c.end == CobraEnd::CaughtForZoo)
                sim.wildlife().removeSnake(s.snake);
            else
                sim.wildlife().killSnake(s.snake);
            sim.pedestrians().speak(*lead, talkOf(c.end).end);
            lead->activity = Activity::None;
            lead->carry = Prop::Hoe;
        }
    }
    // Every day of the scare somebody is keeping watch, up and down the 1400 block of Olive.
    const BlockPlan watch = w.planBlock(kSquareLine + 19, kSquareLine - 3);
    const glm::vec3 middle{(watch.x0 + watch.x1) * 0.5f, 0.0f, watch.z1};
    if (!m_mark) {
        const auto shop = downtownLot(w, Front::AnimalShop);
        m_mark = Mark{shop ? frameOf(*shop, 0.0f).at(4.0f, 0.0f, 3.0f) : middle, "COBRA SCARE"};
    }
    const bool there = std::any_of(m_people.begin(), m_people.end(), [](const Actor& a) { return a.part == kWatchPart; });
    const float d = flat(middle, me);
    if (there && (d > kGone || hour < 6.0f || hour >= 21.0f)) {
        sendHome(sim, kWatchPart);
    } else if (!there && d < kNear && hour >= 6.0f && hour < 21.0f) {
        int k = 0;
        for (const Lot& l : watch.lots) {
            if (!l.house || l.facing != 1)
                continue;
            const Frame f = frameOf(l, w.settings().kerbHeight);
            const uint64_t s = hashOf(l.seed, 0xCB);
            if (k % 2 == 0)
                person(sim, kWatchPart, f.at(f.width * 0.8f, 0.0f, 2.2f), f.yawOut() + 0.4f, somebody(s, k % 4 == 0), Activity::None, Prop::Hoe);
            else
                person(sim, kWatchPart, f.at(f.width * 0.25f, 0.0f, 3.0f), f.yawOut() - 0.9f, somebody(s, false), Activity::Rake, Prop::Hoe);
            ++k;
        }
        const auto shop = downtownLot(w, Front::AnimalShop);
        if (shop) { // and two people having it out with the dealer on his own doorstep
            const Frame f = frameOf(*shop, w.settings().kerbHeight);
            const glm::vec3 a = f.at(f.width * 0.5f, 0.0f, 0.5f), b = f.at(f.width * 0.5f + 0.7f, 0.0f, 1.9f), e = f.at(f.width * 0.5f - 0.9f, 0.0f, 1.8f);
            person(sim, kWatchPart, a, yawTo(a, b), somebody(17, false), Activity::Talk);
            person(sim, kWatchPart, b, yawTo(b, a), somebody(23, true), Activity::Argue);
            person(sim, kWatchPart, e, yawTo(e, a), somebody(31, false), Activity::Argue);
        }
    }
}

// 5 October: up and down St. Louis Street at a walk, playing to the snakes.
void DatedEvents::musicCar(Simulation& sim)
{
    const float hour = hourOf(m_now);
    m_musicAt.reset();
    if (m_day != 19531005 || hour < 8.0f || hour >= 18.5f)
        return;
    const World& w = sim.world();
    const glm::vec2 from = w.blockMin(kSquareLine + 17, kSquareLine - 1), to = w.blockMin(kSquareLine + 21, kSquareLine - 1);
    if (!m_musicCar) {
        const float lane = from.y - w.roadWidth() * 0.5f + w.settings().laneWidth * 0.5f; // eastbound, the inside lane
        const glm::vec3 at{from.x + 95.0f, 0.1f, lane};
        const int model = carModel("garland-fleetway");
        if (model < 0 || flat(at, sim.player().feet()) > kNear)
            return;
        Car* car = sim.spawnCar(model, 3, at, kPi * 0.5f);
        if (!car)
            return;
        car->keep = true;
        car->someoneIn = true;
        car->age = 1;
        m_musicCar = car->id;
        m_musicLane = lane;
        m_musicFrom = from.x;
        m_musicTo = to.x;
    }
    Car* car = sim.cars().byId(m_musicCar);
    if (!car || car == sim.playerCar())
        return;
    m_musicAt = car->current.position + glm::vec3(0.0f, 1.9f, 0.0f);
    // Its driver holds 6 mph and the middle of the lane, and stops at the end of the beat.
    const glm::vec3 p = car->current.position, nose = car->current.rotation * glm::vec3(0, 0, 1);
    const float speed = car->vehicle->state().forwardSpeed;
    const bool end = p.x > m_musicTo;
    const bool blocked = flat(sim.player().feet(), p + nose * 4.5f) < 3.5f && !sim.playerCar();
    car->aiDriving = !end;
    car->aiInput = {};
    if (end || blocked) {
        car->aiInput.brake = speed > 0.2f ? 0.5f : 0.0f;
        car->aiInput.handbrake = speed < 0.3f;
    } else {
        car->aiInput.throttle = std::clamp((2.7f - speed) * 0.35f, 0.0f, 0.5f);
        car->aiInput.brake = speed > 3.6f ? 0.2f : 0.0f;
        const float yawOff = std::atan2(nose.z, nose.x); // + turned south
        car->aiInput.steer = std::clamp((m_musicLane - p.z) * 0.12f - yawOff * 1.2f, -0.6f, 0.6f);
    }
    if (!m_mark || m_mark->label != "COBRA")
        m_mark = Mark{p, "MUSIC TRUCK"};
}

// --- The theater ---------------------------------------------------------------------------------------

void DatedEvents::showPeople(Simulation& sim)
{
    const Frame& f = m_house;
    const float in = f.yawIn(), out = f.yawOut();
    auto at = [&](float u, float d) { return f.at(u, theater::floorAt(u, d), d); };
    // On stage: the band at the back, the master of ceremonies at his microphone, four couples dancing.
    person(sim, kStagePart, at(8.2f, -44.2f), out, somebody(101, false), Activity::Violin);
    person(sim, kStagePart, at(10.0f, -44.8f), out, somebody(102, false), Activity::Violin);
    person(sim, kStagePart, at(12.0f, -45.2f), out, somebody(103, false), Activity::Drums);
    person(sim, kStagePart, at(14.2f, -44.6f), out, somebody(104, true), Activity::Violin);
    person(sim, kStagePart, at(5.6f, -38.0f), out + 0.25f, somebody(105, false), Activity::Talk);
    for (int k = 0; k < 4; ++k) {
        const float a = kPi * 0.25f + kPi * 0.5f * float(k);
        const glm::vec2 c{13.2f + std::cos(a) * 2.1f, -40.2f + std::sin(a) * 1.7f};
        const glm::vec3 him = at(c.x - 0.45f, c.y), her = at(c.x + 0.45f, c.y);
        person(sim, kStagePart, him, yawTo(him, her), somebody(110 + uint64_t(k), false), Activity::Dance);
        person(sim, kStagePart, her, yawTo(her, him), somebody(120 + uint64_t(k), true), Activity::Dance);
    }
    // The cameramen, and the floor manager by the steps.
    for (float u : {7.85f, 16.15f})
        person(sim, kStagePart, at(u, -33.95f), in, somebody(uint64_t(130.0f + u), false), Activity::None);
    person(sim, kStagePart, at(2.3f, -35.2f), in + 0.7f, somebody(140, false), Activity::Listen);
    // The house: people from four states, thickest down the middle.
    const auto& seats = theater::seats();
    int placed = 0;
    for (size_t i = 0; i < seats.size() && placed < 72; ++i) {
        const theater::Seat& s = seats[i];
        const float centre = std::abs(s.u - 12.0f) / 12.0f;
        if (float(hashOf(i, 0x5EA7) % 1000) / 1000.0f > 0.46f - 0.28f * centre - 0.01f * float(s.row))
            continue;
        const bool sign = placed % 9 == 4;
        person(sim, kHousePart, at(s.u, s.d + 0.02f), in, somebody(200 + i, i % 2 == 0), Activity::Sit, Prop::None, 0.46f,
               sign ? kHometowns[size_t(placed / 9) % std::size(kHometowns)] : "");
        ++placed;
    }
}

void DatedEvents::theaterDay(Simulation& sim, story::StoryState& flags, float dt)
{
    const glm::vec3 me = sim.player().feet();
    const Frame& f = m_house;
    const glm::vec3 front = f.at(12.0f, 0.0f, 0.0f);
    const float dist = flat(front, me);
    const float hour = hourOf(m_now);
    const bool tonight = showNight(m_now);
    const TownEvent& show = *event("tv_night");
    m_run = daysBetween(show.first, m_now) >= -2 && daysBetween(m_now, show.last) >= 0;
    m_doorsOpen = tonight && hour >= kDoorsHour - 0.5f && hour < kOffAirHour + 0.6f;
    m_onAir = tonight && hour >= kOnAirHour && hour < kOffAirHour;
    m_door += std::clamp((m_doorsOpen ? 1.0f : 0.0f) - m_door, -dt * 1.5f, dt * 1.5f);
    if (tonight)
        m_mark = Mark{front, m_onAir ? "ON THE AIR" : "LIVE TV 6:30"};

    // Shut doors.
    redline::physics::PhysicsWorld& physics = sim.physics();
    if (!m_doorsOpen && m_doorBodies.empty() && dist < kNear) {
        for (const auto& door : theater::kDoors) {
            const glm::vec3 half = glm::abs(f.t) * ((door[1] - door[0]) * 0.5f) + glm::vec3(0, theater::kDoorHeight * 0.5f, 0) + glm::abs(f.n) * 0.08f;
            JPH::RefConst<JPH::Shape> shape = new JPH::BoxShape(redline::physics::toJolt(half), 0.02f);
            m_doorBodies.push_back(physics.addStatic(shape, f.at((door[0] + door[1]) * 0.5f, theater::kDoorHeight * 0.5f, -0.18f)));
        }
    } else if (m_doorsOpen && !m_doorBodies.empty()) {
        for (JPH::BodyID b : m_doorBodies)
            physics.removeAndDestroy(b);
        m_doorBodies.clear();
    }

    // The truck, at the kerb all day.
    const bool truck = tonight && hour >= 6.5f && hour < 23.5f;
    if (truck && !m_truck && dist < kNear) {
        const glm::vec3 half = glm::abs(f.t) * 3.9f + glm::vec3(0.0f, 1.5f, 0.0f) + glm::abs(f.n) * 1.2f;
        const glm::vec3 c = f.at(-1.6f, 1.5f - 0.18f, 6.0f);
        JPH::RefConst<JPH::Shape> shape = new JPH::BoxShape(redline::physics::toJolt(half), 0.05f);
        m_truckBodies.push_back(physics.addStatic(shape, c));
        m_truck = true;
    } else if (!truck && m_truck) {
        for (JPH::BodyID b : m_truckBodies)
            physics.removeAndDestroy(b);
        m_truckBodies.clear();
        m_truck = false;
    }
    if (m_truck) // nobody else gets the space
        for (size_t i = 0; i < sim.cars().cars().size(); ++i) {
            Car* c = sim.cars().cars()[i].get();
            const glm::vec3 at = f.local(c->current.position);
            if (c != sim.playerCar() && !c->keep && !c->traffic && at.x > -9.0f && at.x < 6.0f && at.z > 4.0f && at.z < 8.0f) {
                sim.cars().remove(c);
                break;
            }
        }

    auto has = [&](int part) { return std::any_of(m_people.begin(), m_people.end(), [&](const Actor& a) { return a.part == part; }); };
    // A technician by the truck, and the line: a few who came a long way from the morning, all down the block by six.
    const bool line = tonight && hour >= 7.0f && hour < kOnAirHour + 0.1f;
    if (truck && dist < kNear && !has(kCrewPart)) {
        const glm::vec3 a = f.at(3.2f, 0.0f, 3.3f), b = f.at(-0.4f, 0.0f, 3.6f);
        person(sim, kCrewPart, a, yawTo(a, b), somebody(301, false), Activity::Coffee);
        person(sim, kCrewPart, b, yawTo(b, a), somebody(302, false), Activity::Talk);
    } else if (has(kCrewPart) && (!truck || dist > kGone)) {
        sendHome(sim, kCrewPart);
    }
    const bool evening = hour >= kDoorsHour - 0.6f;
    const int want = !line || dist > kGone ? 0 : evening ? 22 : 5;
    const int here = int(std::count_if(m_people.begin(), m_people.end(), [](const Actor& a) { return a.part == kQueuePart; }));
    if (want != here && (want == 0 || dist < kNear)) {
        sendHome(sim, kQueuePart);
        const Activity doing[] = {Activity::Talk, Activity::Listen, Activity::None, Activity::Laugh, Activity::Smoke, Activity::None};
        for (int k = 0; k < want; ++k) { // two by two from the box office along the wall
            const float u = 14.2f + 0.95f * float(k / 2), d = k % 2 ? 1.5f : 0.75f;
            const glm::vec3 p = f.at(u, 0.0f, d);
            const bool sign = k % 5 == 1;
            const float turn = sign ? f.yawOut() : f.yawOut() + kPi * 0.5f * (k % 3 == 0 ? 0.5f : 1.0f);
            person(sim, kQueuePart, p, turn, somebody(320 + uint64_t(k), k % 2 == 0), sign ? Activity::None : doing[k % 6], Prop::None, -1.0f,
                   sign ? kHometowns[size_t(k / 5) % std::size(kHometowns)] : "");
        }
    }

    // Inside, while it's on.
    const bool inside = tonight && hour >= kOnAirHour - 0.25f && hour < kOffAirHour;
    const glm::vec3 hall = f.at(12.0f, 0.0f, -24.0f);
    const float inDist = flat(hall, me);
    if (inside && inDist < kInHouse && !has(kStagePart)) {
        showPeople(sim);
        m_show = 5.0f;
    } else if (has(kStagePart) && (!inside || inDist > kInHouse + 25.0f)) {
        sendHome(sim, kStagePart);
        sendHome(sim, kHousePart);
    }
    if (!has(kStagePart))
        return;
    const int before = orderAt(m_show);
    m_show += dt;
    const int item = orderAt(m_show);
    const bool dancing = kOrder[item].kind == Item::Tune;
    int k = 0;
    Pedestrian* host = nullptr;
    for (const Actor& a : m_people) {
        if (a.part != kStagePart)
            continue;
        Pedestrian* p = sim.pedestrians().find(a.id);
        const int who = k++;
        if (who == 4)
            host = p;
        if (!p || who > 12)
            continue;
        // The band and the dancers stand easy between tunes.
        const Activity play = who == 2 ? Activity::Drums : who < 4 ? Activity::Violin : who == 4 ? Activity::Listen : Activity::Dance;
        const Activity rest = who == 4 ? Activity::Talk : who < 4 ? play : Activity::Listen;
        const Activity now = dancing ? play : rest;
        if (p->activity != now) {
            p->activity = now;
            p->activityBlend = 0.0f;
        }
    }
    if ((item != before || m_show - dt <= 5.0f) && kOrder[item].line && host && inDist < 45.0f && m_onAir)
        sim.pedestrians().speak(*host, kOrder[item].line);
    // Teo, on national television.
    const glm::vec3 local = f.local(me);
    const bool stage = local.y > 0.8f && local.z < -theater::kApron && local.z > -theater::kStageBack && local.x > 0.5f && local.x < 23.5f && !sim.playerCar();
    if (stage && !m_onStage && m_onAir) {
        if (flags.get(kStageFlag) != m_day)
            m_news = "You are on live television, coast to coast";
        flags.set(kStageFlag, m_day);
        if (host)
            sim.pedestrians().speak(*host, "Well now, folks, I don't believe we've met this fella!");
    }
    m_onStage = stage;
}

// --- Drawing ------------------------------------------------------------------------------------------------

const Mesh* DatedEvents::textMesh(const std::string& key, const std::function<void(MeshBuilder&)>& build)
{
    auto& slot = m_text[key];
    if (!slot) {
        MeshBuilder mb;
        build(mb);
        slot = std::make_unique<Mesh>(mb.data());
    }
    return slot.get();
}

void DatedEvents::buildMeshes()
{
    if (m_built)
        return;
    m_built = true;
    // Everything here is built in a building's own coordinates: x along the front, y up, z out toward the street.
    const glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
    const glm::vec3 cream{0.80f, 0.76f, 0.64f}, navy{0.04f, 0.09f, 0.20f}, steel{0.55f, 0.56f, 0.58f}, black{0.03f, 0.03f, 0.035f}, red{0.55f, 0.07f, 0.05f};
    const Surfaces& s = surfaces();
    auto up = [](MeshBuilder& mb) { return std::make_unique<Mesh>(mb.data()); };
    auto barrel = [&](MeshBuilder& mb, glm::vec3 a, glm::vec3 b, float ra, float rb, glm::vec3 c, Material m) { // a tube from a to b
        const glm::vec3 d = glm::normalize(b - a), side = glm::normalize(glm::cross(d, std::abs(d.y) > 0.9f ? X : Y));
        mb.loft({{a, ra, ra, c}, {b, rb, rb, c}}, side, glm::cross(d, side), 16, m);
    };
    { // The remote truck, its nose along -x: a coachbuilt box on a truck chassis, a platform and a dish on the roof.
        MeshBuilder mb;
        const float w = 1.2f;
        mb.box({-2.2f, 0.62f, -w}, {3.9f, 3.0f, w}, cream, Material::Paint, false);
        mb.box({-2.22f, 0.62f, -w - 0.015f}, {3.92f, 1.28f, w + 0.015f}, navy, Material::Paint, false);
        for (float x : {-2.2f, 3.9f}) // its corners, rounded
            for (float z : {-w, w})
                mb.cylinder({x, 0.62f, z}, 0.09f, 2.38f, cream, Material::Plain, 12);
        mb.box({-2.3f, 2.98f, -w - 0.06f}, {4.0f, 3.06f, w + 0.06f}, steel, Material::Metal, false);
        // The cab: a bonnet, a split windscreen, mudguards.
        mb.loft({{{-2.1f, 1.5f, 0.0f}, 1.08f, 0.82f, cream}, {{-2.75f, 1.45f, 0.0f}, 1.02f, 0.74f, cream}, {{-3.0f, 1.2f, 0.0f}, 0.86f, 0.5f, cream}, {{-3.85f, 1.12f, 0.0f}, 0.66f, 0.42f, cream}, {{-3.98f, 1.1f, 0.0f}, 0.5f, 0.34f, cream}},
                Z, Y, 28, Material::Plain);
        for (float z : {-0.5f, 0.5f})
            mb.quad({-2.86f, 1.55f, z + 0.42f}, {-2.86f, 1.55f, z - 0.42f}, {-2.56f, 2.12f, z - 0.36f}, {-2.56f, 2.12f, z + 0.36f}, glm::vec3(0.1f, 0.12f, 0.13f), Material::CarGlass);
        for (float i = 0; i < 6; ++i) // the grille
            mb.box({-4.0f, 0.86f + 0.09f * i, -0.42f}, {-3.94f, 0.9f + 0.09f * i, 0.42f}, steel, Material::Metal, false);
        for (float z : {-0.92f, 0.92f}) {
            mb.ellipsoid({-3.15f, 0.72f, z}, {0.66f, 0.42f, 0.27f}, navy, Material::Plain, 18, 10);
            mb.ellipsoid({-3.82f, 1.0f, z * 0.8f}, {0.1f, 0.13f, 0.13f}, glm::vec3(0.8f), Material::Metal, 12, 8);
            for (float x : {-3.15f, 2.55f}) {
                barrel(mb, {x, 0.46f, z - 0.13f}, {x, 0.46f, z + 0.13f}, 0.46f, 0.46f, black, Material::Plain);
                barrel(mb, {x, 0.46f, z - 0.14f}, {x, 0.46f, z + 0.14f}, 0.24f, 0.24f, cream, Material::Plain);
            }
        }
        mb.box({-4.12f, 0.5f, -1.05f}, {-4.02f, 0.66f, 1.05f}, steel, Material::Metal, false);
        mb.box({3.95f, 0.5f, -1.1f}, {4.1f, 0.64f, 1.1f}, steel, Material::Metal, false);
        // Side doors, louvres, the panel the cables plug into.
        for (float z : {-w - 0.03f, w + 0.03f}) {
            const float o = z > 0 ? 1.0f : -1.0f;
            mb.box({0.2f, 0.7f, z - 0.012f}, {1.0f, 2.8f, z + 0.012f}, cream * 0.93f, Material::Plain, false);
            mb.box({0.4f, 2.0f, z}, {0.8f, 2.5f, z + o * 0.02f}, glm::vec3(0.09f, 0.1f, 0.1f), Material::CarGlass, false);
            mb.box({0.92f, 1.6f, z}, {0.98f, 1.7f, z + o * 0.06f}, steel, Material::Metal, false);
            for (int i = 0; i < 7; ++i)
                mb.box({2.9f, 2.0f + 0.09f * float(i), z}, {3.6f, 2.05f + 0.09f * float(i), z + o * 0.03f}, steel * 0.7f, Material::Metal, false);
        }
        mb.box({2.8f, 0.75f, -w - 0.1f}, {3.5f, 1.2f, -w}, black, Material::Plain, false);
        for (const auto& [z, right] : {std::pair{w + 0.02f, X}, std::pair{-w - 0.02f, -X}}) {
            letters(mb, "HILLTOP TELEVISION", {right.x > 0 ? -1.0f : -1.0f, 2.35f, z}, right, Y, 0.27f, 0.055f, 0.01f, navy, Material::Plain, 2.2f);
            letters(mb, "LIVE COAST TO COAST", {1.0f, 1.45f, z}, right, Y, 0.2f, 0.035f, 0.01f, red, Material::Plain, 5.0f);
            letters(mb, "REMOTE UNIT", {2.2f, 0.96f, z + (z > 0 ? 0.01f : -0.01f)}, right, Y, 0.2f, 0.036f, 0.01f, cream, Material::Plain, 2.4f);
        }
        // On the roof: rail, tripod and the microwave dish, looking off toward the tower.
        for (float x : {-1.2f, 0.4f, 2.0f, 3.6f})
            for (float z : {-1.05f, 1.05f})
                mb.cylinder({x, 3.06f, z}, 0.018f, 0.8f, steel, Material::Metal, 8);
        for (float z : {-1.05f, 1.05f})
            for (float y : {3.45f, 3.85f})
                barrel(mb, {-1.2f, y, z}, {3.6f, y, z}, 0.016f, 0.016f, steel, Material::Metal);
        for (int i = 0; i < 3; ++i) {
            const float a = 2.094f * float(i);
            barrel(mb, {1.6f + std::cos(a) * 0.6f, 3.06f, std::sin(a) * 0.6f}, {1.6f, 4.25f, 0.0f}, 0.022f, 0.022f, steel, Material::Metal);
        }
        const glm::vec3 look = glm::normalize(glm::vec3(0.75f, 0.12f, -0.65f)), side = glm::normalize(glm::cross(look, Y)), upward = glm::cross(side, look);
        std::vector<redline::LoftRing> bowl, back;
        for (int i = 0; i <= 8; ++i) {
            const float r = 0.62f * float(i) / 8.0f + 0.01f, z = 0.42f * r * r;
            bowl.push_back({glm::vec3(1.6f, 4.3f, 0.0f) + look * z, r, r, glm::vec3(0.82f)});
            back.push_back({glm::vec3(1.6f, 4.3f, 0.0f) + look * (z - 0.015f), r, r, glm::vec3(0.7f)});
        }
        std::reverse(back.begin(), back.end());
        mb.loft(bowl, side, upward, 28, Material::Plain, false, false);
        mb.loft(back, side, upward, 28, Material::Plain, false, false);
        barrel(mb, glm::vec3(1.6f, 4.3f, 0.0f), glm::vec3(1.6f, 4.3f, 0.0f) + look * 0.42f, 0.02f, 0.035f, steel, Material::Metal);
        // The gangway ladder up the back.
        for (float z : {0.3f, 0.75f})
            mb.box({4.02f, 0.8f, z - 0.015f}, {4.05f, 3.4f, z + 0.015f}, steel, Material::Metal, false);
        for (float y = 1.0f; y < 3.3f; y += 0.3f)
            mb.box({4.02f, y, 0.3f}, {4.05f, y + 0.03f, 0.75f}, steel, Material::Metal, false);
        m_truckMesh = up(mb);
    }
    { // Cables from the truck over the pavement, in at the left-hand doors and down the aisle (in the theater's frame).
        MeshBuilder mb;
        auto run = [&](std::vector<glm::vec2> pts, float r) {
            for (size_t i = 0; i + 1 < pts.size(); ++i) {
                const auto y = [&](glm::vec2 p) { return theater::floorAt(p.x, p.y) + r + 0.008f; };
                barrel(mb, {pts[i].x, y(pts[i]), pts[i].y}, {pts[i + 1].x, y(pts[i + 1]), pts[i + 1].y}, r, r, black, i % 2 ? Material::Plain : Material::Plain);
            }
        };
        for (int c = 0; c < 4; ++c) {
            const float o = 0.07f * float(c);
            std::vector<glm::vec2> pts{{1.5f + o, 4.75f}, {1.7f + o * 1.5f, 3.4f}, {2.6f + o, 2.2f - o}, {5.4f + o, 1.5f - o * 1.4f}, {5.55f + o, 0.0f}, {5.6f + o, -0.6f}};
            for (float d = -2.0f; d > -8.4f; d -= 1.6f)
                pts.push_back({5.8f + (d + 2.0f) * -0.22f + o + 0.05f * std::sin(d * 1.7f + float(c)), d});
            for (float d = -8.6f; d > -33.0f; d -= 1.5f)
                pts.push_back({7.25f + o + 0.05f * std::sin(d * 1.3f + float(c) * 2.0f), d});
            pts.push_back(c % 2 ? glm::vec2(15.6f, -34.6f) : glm::vec2(7.6f, -34.4f));
            run(pts, 0.022f);
        }
        m_cables = up(mb);
    }
    { // A studio camera on its pedestal, looking along +z: a grey box, a turret of four lenses, the viewfinder's hood.
        MeshBuilder mb;
        const glm::vec3 grey{0.36f, 0.38f, 0.39f};
        for (int i = 0; i < 3; ++i) {
            const float a = 2.094f * float(i) + 0.5236f;
            const glm::vec3 foot{std::cos(a) * 0.42f, 0.09f, std::sin(a) * 0.42f};
            barrel(mb, {0.0f, 0.16f, 0.0f}, foot, 0.05f, 0.035f, grey * 0.8f, Material::Plain);
            barrel(mb, foot - X * 0.03f, foot + X * 0.03f, 0.085f, 0.085f, black, Material::Plain);
        }
        mb.cylinder({0.0f, 0.12f, 0.0f}, 0.12f, 0.75f, grey * 0.8f, Material::Plain, 20);
        mb.cylinder({0.0f, 0.85f, 0.0f}, 0.055f, 0.34f, steel, Material::Metal, 16);
        const float y = 1.42f;
        mb.box({-0.17f, y - 0.22f, -0.42f}, {0.17f, y + 0.2f, 0.36f}, grey, Material::Plain, false);
        mb.box({-0.175f, y - 0.19f, -0.36f}, {0.175f, y - 0.16f, 0.3f}, steel, Material::Metal, false);
        mb.box({-0.14f, y + 0.2f, -0.44f}, {0.14f, y + 0.42f, 0.1f}, grey * 0.9f, Material::Plain, false);
        mb.box({-0.17f, y + 0.17f, -0.62f}, {0.17f, y + 0.45f, -0.42f}, black, Material::Plain, false);
        barrel(mb, {0.0f, y, 0.36f}, {0.0f, y, 0.4f}, 0.16f, 0.16f, steel, Material::Metal);
        const float lens[4][2] = {{0.22f, 0.032f}, {0.12f, 0.04f}, {0.34f, 0.045f}, {0.17f, 0.03f}};
        for (int i = 0; i < 4; ++i) {
            const float a = 1.5708f * float(i) + 0.785f;
            const glm::vec3 c{std::cos(a) * 0.09f, y + std::sin(a) * 0.09f, 0.4f};
            barrel(mb, c, c + Z * lens[i][0], lens[i][1], lens[i][1] * 1.1f, black, Material::Plain);
            mb.ellipsoid(c + Z * lens[i][0], {lens[i][1], lens[i][1], 0.008f}, glm::vec3(0.12f, 0.1f, 0.2f), Material::CarGlass, 12, 6);
        }
        for (float x : {-0.2f, 0.2f}) // the pan handles
            barrel(mb, {x, y - 0.1f, -0.3f}, {x * 1.4f, y - 0.28f, -0.8f}, 0.012f, 0.016f, black, Material::Plain);
        for (float x : {-0.18f, 0.18f})
            letters(mb, "HILLTOP TV", {x, y + 0.03f, -0.05f}, x > 0 ? -Z : Z, Y, 0.07f, 0.013f, 0.003f, cream);
        letters(mb, "TV", {0.0f, y + 0.31f, 0.1f}, X, Y, 0.1f, 0.02f, 0.003f, cream);
        m_camera = up(mb);
    }
    { // The set (in the theater's frame): a barn front, a porch, hay, a wagon wheel, the show's name over it all.
        MeshBuilder mb;
        const Material in = Material::Interior;
        const float y0 = theater::kStageUp, z = -47.6f;
        const glm::vec3 barn{0.62f, 0.16f, 0.12f}, trim{1.2f, 1.15f, 1.0f}, plank{0.82f, 0.62f, 0.42f};
        mb.texture = s.wood;
        for (float x = 4.0f; x < 20.0f; x += 0.4f) // board and batten under a gambrel gable
            for (int k = 0; k < 1; ++k) {
                const float m = std::abs(x + 0.2f - 12.0f);
                const float top = m < 3.6f ? 6.9f - 0.28f * m : 5.9f - 0.95f * (m - 3.6f);
                const float shade = 0.9f + 0.2f * float(hashOf(uint64_t(x * 10.0f), 1) % 100) / 100.0f;
                mb.box({x, y0, z - 0.05f}, {x + 0.385f, y0 + std::max(top, 1.6f), z}, barn * shade, in, false);
            }
        const float dx0 = 9.8f, dx1 = 14.2f;
        for (const auto& [a, b, c, d] : {std::tuple{dx0, dx1, 3.3f, 3.5f}, std::tuple{dx0, dx1, 0.0f, 0.2f}, std::tuple{dx0, dx0 + 0.2f, 0.0f, 3.5f}, std::tuple{dx1 - 0.2f, dx1, 0.0f, 3.5f}, std::tuple{11.9f, 12.1f, 0.0f, 3.5f},
                                        std::tuple{11.0f, 13.0f, 4.1f, 4.25f}, std::tuple{11.0f, 13.0f, 5.6f, 5.75f}, std::tuple{11.0f, 11.15f, 4.1f, 5.75f}, std::tuple{12.85f, 13.0f, 4.1f, 5.75f}})
            mb.box({a, y0 + c, z}, {b, y0 + d, z + 0.06f}, trim, in, false);
        for (float x : {dx0 + 0.2f, 12.1f}) // the crosses on its doors
            for (int k = 0; k < 2; ++k) {
                const glm::vec3 a{x, y0 + (k ? 3.3f : 0.2f), z + 0.03f}, b{x + 1.7f, y0 + (k ? 0.2f : 3.3f), z + 0.03f};
                barrel(mb, a, b, 0.07f, 0.07f, trim, in);
            }
        mb.texture = -1;
        mb.box({11.15f, y0 + 4.25f, z}, {12.85f, y0 + 5.6f, z + 0.02f}, glm::vec3(0.05f, 0.04f, 0.03f), in, false);
        // The porch at stage right: a floor, posts, a shingled roof, a door and a window with a light in it.
        mb.texture = s.wood;
        mb.box({17.0f, y0, -46.8f}, {21.8f, y0 + 0.22f, -44.4f}, plank, in, false);
        mb.box({17.0f, y0, -47.0f}, {21.8f, y0 + 3.4f, -46.8f}, plank * 0.8f, in, false);
        for (float x : {17.2f, 19.4f, 21.6f})
            mb.box({x - 0.06f, y0 + 0.22f, -44.6f}, {x + 0.06f, y0 + 2.7f, -44.48f}, trim, in, false);
        mb.quad({16.8f, y0 + 2.7f, -44.2f}, {22.0f, y0 + 2.7f, -44.2f}, {22.0f, y0 + 3.6f, -47.0f}, {16.8f, y0 + 3.6f, -47.0f}, plank * 0.45f, in);
        mb.box({16.8f, y0 + 2.6f, -44.25f}, {22.0f, y0 + 2.72f, -44.17f}, trim, in, false);
        mb.box({17.6f, y0 + 0.22f, -46.8f}, {18.6f, y0 + 2.3f, -46.74f}, glm::vec3(0.3f, 0.42f, 0.36f), in, false);
        mb.box({19.8f, y0 + 1.0f, -46.8f}, {21.0f, y0 + 2.2f, -46.74f}, trim, in, false);
        mb.texture = -1;
        mb.box({19.88f, y0 + 1.08f, -46.74f}, {20.92f, y0 + 2.12f, -46.72f}, glm::vec3(0.26f, 0.17f, 0.06f), Material::Emissive, false);
        // Hay bales, tied twice; a wagon wheel against them; a rail fence along the front of the band.
        Random r(1955);
        auto bale = [&](float x, float y, float zz, bool turned) {
            const glm::vec3 h = turned ? glm::vec3(0.24f, 0.2f, 0.48f) : glm::vec3(0.48f, 0.2f, 0.24f);
            const glm::vec3 c{x, y0 + y + 0.2f, zz}, straw{0.95f, 0.74f, 0.32f};
            mb.box(c - h, c + h, straw * r.range(0.85f, 1.05f), in, false);
            for (int i = 0; i < 70; ++i) { // ends of straw sticking out
                glm::vec3 p{r.range(-h.x, h.x), r.range(-h.y, h.y), r.range(-h.z, h.z)};
                const int axis = r.range(0, 2);
                p[axis] = (r.chance(0.5f) ? 1.0f : -1.0f) * h[axis];
                glm::vec3 e{r.range(-0.04f, 0.04f), r.range(-0.04f, 0.04f), r.range(-0.04f, 0.04f)};
                mb.triangle(c + p, c + p + glm::vec3(0.008f, 0.004f, 0.008f), c + p * 1.02f + e, straw * r.range(0.7f, 1.2f), in);
            }
            for (float t : {-0.45f, 0.45f}) {
                const glm::vec3 o = turned ? glm::vec3(0, 0, h.z * t) : glm::vec3(h.x * t, 0, 0);
                const glm::vec3 e = turned ? glm::vec3(h.x + 0.006f, h.y + 0.006f, 0.007f) : glm::vec3(0.007f, h.y + 0.006f, h.z + 0.006f);
                mb.box(c + o - e, c + o + e, glm::vec3(0.4f, 0.3f, 0.16f), in, false);
            }
        };
        for (const auto& [x, y, zz, t] : {std::tuple{4.6f, 0.0f, -45.4f, false}, std::tuple{5.6f, 0.0f, -45.5f, false}, std::tuple{5.1f, 0.4f, -45.45f, false}, std::tuple{4.4f, 0.0f, -44.6f, true},
                                          std::tuple{7.0f, 0.0f, -46.2f, true}, std::tuple{15.8f, 0.0f, -46.0f, false}, std::tuple{16.0f, 0.4f, -46.0f, true}, std::tuple{20.9f, 0.0f, -42.6f, true}})
            bale(x, y, zz, t);
        for (int i = 0; i < 24; ++i) {
            const float a0 = 6.2832f * float(i) / 24.0f, a1 = 6.2832f * float(i + 1) / 24.0f;
            const glm::vec3 c{6.3f, y0 + 0.66f, -45.05f};
            barrel(mb, c + glm::vec3(std::cos(a0), std::sin(a0), 0) * 0.62f, c + glm::vec3(std::cos(a1), std::sin(a1), 0) * 0.62f, 0.035f, 0.035f, plank * 0.6f, in);
            if (i % 2 == 0)
                barrel(mb, c, c + glm::vec3(std::cos(a0), std::sin(a0), 0) * 0.6f, 0.025f, 0.018f, plank * 0.75f, in);
        }
        for (float x : {3.9f, 6.5f}) {
            barrel(mb, {x, y0, -42.6f}, {x, y0 + 1.0f, -42.6f}, 0.06f, 0.05f, plank * 0.7f, in);
            for (float y : {0.42f, 0.82f})
                if (x < 5.0f)
                    barrel(mb, {x - 0.2f, y0 + y, -42.6f}, {x + 2.8f, y0 + y + 0.05f, -42.55f}, 0.045f, 0.04f, plank * 0.75f, in);
        }
        // The name, cut out of board and hung over the barn; bulbs round it.
        mb.texture = s.wood;
        mb.box({5.0f, y0 + 5.0f, -43.2f}, {19.0f, y0 + 6.3f, -43.12f}, plank * 0.55f, in, false);
        letters(mb, kShowName, {12.0f, y0 + 5.65f, -43.12f}, X, Y, 0.85f, 0.17f, 0.06f, glm::vec3(1.5f, 1.25f, 0.6f), in, 13.0f);
        for (float x = 5.1f; x < 19.0f; x += 0.35f)
            for (float y : {5.06f, 6.24f})
                mb.ellipsoid({x, y0 + y, -43.09f}, glm::vec3(0.035f), glm::vec3(0.5f, 0.33f, 0.14f), Material::Emissive, 6, 4);
        for (float x : {5.6f, 18.4f})
            barrel(mb, {x, y0 + 6.3f, -43.16f}, {x, 14.8f, -43.16f}, 0.012f, 0.012f, steel, in);
        // The microphone at the front, on a chromed stand.
        const glm::vec3 mic{5.45f, y0, -37.45f};
        mb.cylinder(mic, 0.15f, 0.025f, black, in, 20);
        mb.cylinder(mic, 0.011f, 1.42f, steel * 1.6f, in, 10);
        mb.ellipsoid(mic + Y * 1.5f, {0.045f, 0.09f, 0.045f}, steel * 1.7f, in, 14, 10);
        // Lights on a pipe over the front of the stage, and the ladder of them each side.
        barrel(mb, {3.6f, 8.6f, -39.4f}, {20.4f, 8.6f, -39.4f}, 0.03f, 0.03f, black, in);
        for (float x = 4.6f; x < 20.0f; x += 1.9f) {
            barrel(mb, {x, 8.45f, -39.4f}, {x, 8.15f, -39.75f}, 0.17f, 0.22f, black, in);
            mb.ellipsoid({x, 8.13f, -39.78f}, {0.19f, 0.09f, 0.14f}, glm::vec3(1.2f, 1.0f, 0.7f), Material::Emissive, 12, 6);
        }
        m_barn = up(mb);
    }
    { // The mirror slung over the dancers for the shot from above, in the theater's frame.
        MeshBuilder mb;
        const glm::vec3 c{13.2f, 6.9f, -40.8f}, a = X * 1.9f, b = glm::normalize(glm::vec3(0.0f, 1.0f, -1.0f)) * 1.35f;
        mb.quad(c - a - b, c + a - b, c + a + b, c - a + b, glm::vec3(0.85f), Material::Metal);
        mb.quad(c + a - b, c - a - b, c - a + b, c + a + b, glm::vec3(0.3f, 0.22f, 0.14f), Material::Interior);
        for (const auto& [p, q] : {std::pair{c - a - b, c + a - b}, std::pair{c - a + b, c + a + b}, std::pair{c - a - b, c - a + b}, std::pair{c + a - b, c + a + b}})
            barrel(mb, p, q, 0.05f, 0.05f, glm::vec3(0.35f, 0.25f, 0.15f), Material::Interior);
        for (const glm::vec3& p : {c - a + b, c + a + b, c - a - b, c + a - b})
            barrel(mb, p, {p.x, 14.8f, p.z}, 0.008f, 0.008f, steel, Material::Interior);
        m_mirror = up(mb);
    }
    { // The picture sheet, when it's a movie house.
        MeshBuilder mb;
        const glm::vec3 white{1.5f, 1.48f, 1.42f}, dark{0.05f, 0.045f, 0.05f};
        mb.box({5.2f, 2.0f, -39.6f}, {18.8f, 7.4f, -39.55f}, dark, Material::Interior, false);
        mb.quad({5.6f, 2.3f, -39.54f}, {18.4f, 2.3f, -39.54f}, {18.4f, 7.1f, -39.54f}, {5.6f, 7.1f, -39.54f}, white, Material::Interior);
        for (float x = 3.7f; x < 20.3f; x += 0.28f) // drapes either side
            if (x < 5.4f || x > 18.5f)
                barrel(mb, {x, theater::kStageUp, -39.2f}, {x, 8.0f, -39.2f}, 0.16f, 0.16f, glm::vec3(0.36f, 0.05f, 0.07f), Material::Interior);
        m_screen = up(mb);
    }
    { // One leaf of a front door, hung at its left edge: chrome round plate glass, a porthole bar. 1.5 m by the door's height.
        MeshBuilder mb;
        const float w = 1.49f, h = theater::kDoorHeight - 0.02f;
        const glm::vec3 chrome{0.72f, 0.72f, 0.7f};
        mb.box({0.0f, 0.02f, -0.02f}, {w, 0.32f, 0.02f}, glm::vec3(0.33f, 0.06f, 0.07f), Material::Plain, false);
        mb.box({0.0f, h - 0.12f, -0.02f}, {w, h, 0.02f}, chrome, Material::Metal, false);
        mb.box({0.0f, 0.02f, -0.022f}, {0.09f, h, 0.022f}, chrome, Material::Metal, false);
        mb.box({w - 0.09f, 0.02f, -0.022f}, {w, h, 0.022f}, chrome, Material::Metal, false);
        mb.box({0.09f, 0.32f, -0.006f}, {w - 0.09f, h - 0.12f, 0.006f}, glm::vec3(0.09f, 0.08f, 0.07f), Material::CarGlass, false);
        for (float zz : {-0.06f, 0.06f})
            barrel(mb, {w - 0.2f, 0.95f, zz}, {w - 0.2f, 1.5f, zz}, 0.016f, 0.016f, chrome, Material::Metal);
        m_leaf = up(mb);
    }
    { // Two loudspeaker horns on a board, for a car's roof: the origin on the roof, the nose along +z.
        MeshBuilder mb;
        mb.texture = s.wood;
        mb.box({-0.5f, 0.0f, -0.55f}, {0.5f, 0.04f, 0.55f}, glm::vec3(0.6f, 0.45f, 0.3f), Material::Plain, false);
        mb.texture = -1;
        for (float d : {1.0f, -1.0f}) {
            const glm::vec3 grey{0.45f, 0.48f, 0.46f};
            std::vector<redline::LoftRing> rings;
            for (int i = 0; i <= 10; ++i) {
                const float k = float(i) / 10.0f, r = 0.035f * std::exp(k * 2.15f);
                rings.push_back({{0.0f, 0.36f, d * (0.02f + 0.55f * k)}, r, r, grey});
            }
            mb.loft(rings, X * d, Y, 24, Material::Plain, true, false);
            for (auto& ring : rings)
                ring.ra *= 0.94f, ring.rb *= 0.94f, ring.color = glm::vec3(0.12f);
            std::reverse(rings.begin(), rings.end());
            mb.loft(rings, X * d, Y, 24, Material::Plain, false, false);
            mb.box({-0.04f, 0.04f, d * 0.24f - 0.03f}, {0.04f, 0.3f, d * 0.24f + 0.03f}, steel * 0.6f, Material::Metal, false);
        }
        mb.box({-0.44f, 0.04f, -0.16f}, {-0.2f, 0.26f, 0.16f}, glm::vec3(0.16f, 0.18f, 0.16f), Material::Plain, false); // the amplifier
        m_horns = up(mb);
    }
    for (bool lit : {false, true}) { // ON AIR, over the arch: 1.5 m wide, facing +z
        MeshBuilder mb;
        mb.box({-0.8f, -0.3f, -0.1f}, {0.8f, 0.3f, 0.0f}, black, Material::Plain, false);
        mb.box({-0.74f, -0.24f, 0.0f}, {0.74f, 0.24f, 0.01f}, lit ? glm::vec3(0.42f, 0.02f, 0.015f) : glm::vec3(0.13f, 0.02f, 0.02f), lit ? Material::Emissive : Material::Plain, false);
        letters(mb, "ON  AIR", {0.0f, 0.0f, 0.01f}, X, Y, 0.3f, 0.06f, 0.006f, lit ? glm::vec3(0.5f, 0.45f, 0.38f) : glm::vec3(0.4f, 0.3f, 0.28f), lit ? Material::Emissive : Material::Plain);
        (lit ? m_onAirLit : m_onAirSign) = up(mb);
    }
    { // A puff of gas, 1 m across.
        MeshBuilder mb;
        mb.ellipsoid(glm::vec3(0.0f), glm::vec3(0.5f), glm::vec3(0.86f, 0.87f, 0.84f), Material::Plain, 16, 10);
        m_gas = up(mb);
    }
}

void DatedEvents::draw(const Simulation& sim, const glm::vec3& viewPos, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights,
                       std::vector<redline::IndoorVolume>& rooms)
{
    if (!m_world)
        return;
    buildMeshes();
    const glm::mat3 one(1.0f);
    auto yawed = [](float a) { return glm::mat3_cast(glm::angleAxis(a, glm::vec3(0, 1, 0))); };

    // The signs people hold: white card, their town in black paint.
    for (const Actor& a : m_people) {
        if (a.sign.empty())
            continue;
        const Pedestrian* p = sim.pedestrians().find(a.id);
        if (!p || p->state != Pedestrian::State::Idle || glm::distance(p->position, viewPos) > 70.0f)
            continue;
        const Mesh* m = textMesh("sign " + a.sign, [&](MeshBuilder& mb) {
            mb.box({-0.42f, -0.2f, -0.006f}, {0.42f, 0.2f, 0.0f}, glm::vec3(0.82f, 0.80f, 0.72f), Material::Plain, false);
            letters(mb, a.sign, {0.0f, 0.0f, 0.0f}, {1, 0, 0}, {0, 1, 0}, 0.19f, 0.034f, 0.003f, glm::vec3(0.03f), Material::Plain, 0.76f);
        });
        const glm::vec3 fwd{std::sin(p->yaw), 0.0f, std::cos(p->yaw)};
        const bool seated = p->seatHeight >= 0.0f;
        const float lift = (seated ? 1.42f : 1.22f) + 0.02f * std::sin(m_clock * 1.7f + float(p->id));
        out.push_back({m, yawed(p->yaw), p->position + fwd * (seated ? 0.36f : 0.3f) + glm::vec3(0.0f, lift, 0.0f)});
    }

    if (!m_scenes.empty()) {
        // 9 September: gas rolling out from under the house.
        if (m_day == 19530909)
            for (size_t i = 0; i < m_scenes.size(); ++i) {
                if (cobras()[i].end != CobraEnd::TearGas || !m_scenes[i].peopled)
                    continue;
                const auto spot = cobraSpot(*m_world, int(i), false);
                if (!spot || glm::distance(spot->at, viewPos) > 120.0f)
                    continue;
                for (int k = 0; k < 14; ++k) {
                    const float age = std::fmod(m_clock * 0.11f + float(k) * 0.0713f, 1.0f), u = spot->house.width * (0.12f + 0.055f * float(k));
                    const float size = 0.35f + 1.5f * age;
                    out.push_back({m_gas.get(), one * size, spot->house.at(u + 0.4f * std::sin(float(k) * 2.4f + age * 3.0f), 0.2f + 0.9f * age, 0.35f + 1.9f * age),
                                   glm::vec4(0.32f * (1.0f - age), 0, 0, 288)});
                }
            }
        const auto& cars = sim.cars().cars();
        const auto music = std::find_if(cars.begin(), cars.end(), [&](const auto& c) { return m_musicCar && c->id == m_musicCar; });
        if (music != cars.end()) {
            const Car* car = music->get();
            const CarDesign& d = carCatalogue()[size_t(car->model)];
            const glm::mat3 r = glm::mat3_cast(car->current.rotation);
            // (A car's position is its body's; its roof stands roofHeight over the road.)
            const float road = car->wheels[0].position.y - d.wheelRadius;
            out.push_back({m_horns.get(), r, glm::vec3(car->current.position.x, road + d.roofHeight - 0.01f, car->current.position.z) - r[2] * 0.1f});
        }
    }

    if (!m_theater)
        return;
    const Frame& f = m_house;
    const float dist = flat(f.at(12.0f, 0.0f, -4.0f), viewPos);
    if (dist > 260.0f)
        return;
    const glm::mat3 basis = f.basis();
    auto put = [&](const Mesh* m, const glm::vec3& p = glm::vec3(0.0f)) { out.push_back({m, basis, f.at(p.x, p.y, p.z)}); };
    // The letter boards.
    if (theaterStands(m_theater->year) && (m_theater->year == 0 || m_theater->year >= 1930)) {
        const Board b = boardOn(m_now, m_run);
        put(textMesh("board " + b.key, [&](MeshBuilder& mb) {
            using namespace theater;
            const glm::vec3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1}, ink{0.02f, 0.02f, 0.022f}, red{0.42f, 0.02f, 0.02f};
            const float row = (kBoard1 - kBoard0) / 3.0f, mid = (kMarqueeU0 + kMarqueeU1) * 0.5f;
            for (int i = 0; i < 3; ++i)
                letters(mb, b.front[i], {mid, kBoard1 - row * (float(i) + 0.5f), kMarqueeOut + 0.03f}, X, Y, 0.44f, 0.095f, 0.03f, i == 1 ? red : ink, Material::Plain, 17.0f);
            for (int i = 0; i < 2; ++i) {
                const float y = (kBoard0 + kBoard1) * 0.5f + (i ? -0.4f : 0.4f);
                letters(mb, b.end[i], {kMarqueeU0 - 0.03f, y, kMarqueeOut * 0.5f}, Z, Y, 0.44f, 0.09f, 0.03f, ink, Material::Plain, 2.5f);
                letters(mb, b.end[i], {kMarqueeU1 + 0.03f, y, kMarqueeOut * 0.5f}, -Z, Y, 0.44f, 0.09f, 0.03f, ink, Material::Plain, 2.5f);
            }
        }));
    }
    if (dist < 120.0f)
        for (const auto& door : theater::kDoors)
            for (int side = 0; side < 2; ++side) { // two leaves, opening in
                const float swing = m_door * 1.45f * (side ? -1.0f : 1.0f);
                const glm::vec3 hinge = f.at(side ? door[1] - 0.005f : door[0] + 0.005f, 0.0f, -0.2f);
                out.push_back({m_leaf.get(), basis * yawed(side ? kPi + swing : swing), hinge});
            }
    if (m_truck) {
        out.push_back({m_truckMesh.get(), basis, f.at(-1.6f, -0.18f, 6.0f)});
        put(m_cables.get());
    }
    if (dist > 90.0f)
        return;
    // Inside.
    const float in = f.local(viewPos).z;
    if (m_run) {
        put(m_barn.get());
        put(m_mirror.get());
        for (float u : {7.85f, 16.15f}) {
            const float turn = kPi + (u < 12.0f ? -0.35f : 0.3f) + 0.05f * std::sin(m_clock * 0.3f + u);
            out.push_back({m_camera.get(), basis * yawed(turn), f.at(u, theater::floorAt(u, -34.7f), -34.75f)});
        }
        put((m_onAir ? m_onAirLit : m_onAirSign).get(), {12.0f, 9.0f, -theater::kHall + 0.2f});
        put((m_onAir ? m_onAirLit : m_onAirSign).get(), {2.9f, 3.45f, 0.17f});
    } else {
        put(m_screen.get());
    }
    if (dist > 70.0f || in > 25.0f)
        return;
    const bool up = m_doorsOpen;
    auto room = [&](float u0, float u1, float v0, float v1, float d0, float d1, glm::vec3 light) {
        const glm::vec3 a = f.at(u0, v0, d0), b = f.at(u1, v1, d1);
        redline::IndoorVolume v;
        v.box.include(glm::min(a, b));
        v.box.include(glm::max(a, b));
        v.light = light;
        if (rooms.size() < redline::Renderer::kMaxIndoorVolumes)
            rooms.push_back(v);
    };
    const glm::vec3 warm{1.0f, 0.82f, 0.58f};
    using namespace theater;
    room(0.35f, 23.65f, 0.0f, 4.35f, -kLobby, -0.35f, warm * (up ? 0.8f : 0.12f));
    room(0.35f, 23.65f, 0.0f, 10.2f, -kHall, -kLobby, warm * (m_onAir ? 0.24f : up ? 0.55f : 0.06f));
    room(0.35f, 23.65f, 0.0f, 15.2f, -kStageBack - 0.5f, -kHall, warm * (m_onAir ? 1.35f : up ? 0.6f : 0.06f));
    if (!up)
        return;
    const glm::vec3 lamp = redline::photometry::fixtureColor(redline::photometry::Fixture::FluorescentT8);
    const float strength = glm::max(lamp.x, glm::max(lamp.y, lamp.z));
    for (float u : {6.0f, 12.0f, 18.0f}) { // the stage lights, from the balcony's front
        redline::LocalLight l;
        l.position = f.at(u, 8.2f, -39.4f);
        l.radius = 14.0f;
        l.color = warm * strength * (m_onAir ? 1.6f : 0.5f);
        lights.push_back(l);
    }
    for (float u : {5.0f, 12.0f, 19.0f}) {
        redline::LocalLight l;
        l.position = f.at(u, 4.0f, -4.5f);
        l.radius = 8.0f;
        l.color = warm * strength * 0.5f;
        lights.push_back(l);
    }
}

void DatedEvents::hangNeon(const World& w, redline::neon::SignSet& signs)
{
    const int year = w.settings().town == Town::Springfield ? w.settings().year : -2;
    if (year == m_hungYear)
        return;
    for (auto h : m_neon)
        signs.remove(h);
    m_neon.clear();
    m_hungYear = year;
    for (Front front : {Front::Theater, Front::AnimalShop})
        if (const auto lot = downtownLot(w, front))
            for (const auto& s : downtownNeon(*lot, w.settings().kerbHeight))
                m_neon.push_back(signs.add(s));
}

// --- Sound -----------------------------------------------------------------------------------------------------

void DatedEvents::sounds(redline::audio::AudioDevice* device, const glm::vec3& listener, bool paused)
{
    m_device = device;
    if (!device)
        return;
    sandbox::SceneAcoustics* scene = sandbox::SceneAcoustics::current();
    if (!scene)
        return;
    // Keeps a loop going while it's wanted; starts it from `from` seconds.
    auto loop = [&](std::shared_ptr<redline::audio::LoopVoice>& v, bool want, const std::string& clip, const glm::vec3& at, float gain, float near, uint64_t key, float from = 0.0f) {
        if (!want) {
            if (v) {
                v->gain = 0.0f;
                device->remove(v.get());
                v.reset();
            }
            return;
        }
        if (!v) {
            const auto c = redline::audio::SoundBank::shared().get(clip);
            if (!c)
                return;
            v = std::make_shared<redline::audio::LoopVoice>(c, redline::audio::Bus::Effects, from);
            device->add(v);
        }
        const float d = glm::distance(at, listener) / near;
        v->place(scene->placeLasting(key, at), paused ? 0.0f : gain / (1.0f + d * d));
    };
    loop(m_tune, m_world && m_musicAt, "town/snake_charmer", m_musicAt.value_or(glm::vec3(0.0f)), 0.9f, 14.0f, 0x7A53E001u);
    const bool inside = m_theater && std::any_of(m_people.begin(), m_people.end(), [](const Actor& a) { return a.part == kStagePart; });
    float into = 0.0f;
    const Item& item = kOrder[orderAt(m_show, &into)];
    const glm::vec3 stage = m_house.at(11.0f, 2.4f, -43.0f), hall = m_house.at(12.0f, 2.0f, -26.0f);
    const std::string clip = inside && item.kind == Item::Tune ? item.clip : "";
    if (clip != m_bandClip) {
        loop(m_band, false, "", stage, 0.0f, 1.0f, 0);
        m_bandClip = clip;
    }
    loop(m_band, !clip.empty(), clip, stage, 1.0f, 13.0f, 0x7A53E002u, into);
    loop(m_murmur, inside && item.kind != Item::Applause, "town/theater_murmur", hall, item.kind == Item::Talk ? 0.35f : 0.12f, 9.0f, 0x7A53E003u);
    loop(m_applause, inside && item.kind == Item::Applause, "town/applause_1", hall, 0.9f, 10.0f, 0x7A53E004u, 3.0f);
}

} // namespace sandbox::springfield
