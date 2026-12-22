#include "Races.h"

#include "../ship/Games.h"

#include <redline/Log.h>

#include <algorithm>
#include <cstdio>

namespace deck::tokyo {
using redline::Key;

namespace {
constexpr float kShare = 0.18f;    // what the slate keeps
constexpr float kNearMe = 700.0f;  // metres: further off, nobody sees it run
constexpr float kStanding = 26.0f; // metres from the slate that still count as being there

glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }
glm::vec2 rightOf(glm::vec2 t) { return {-t.y, t.x}; }
float yawOf(glm::vec2 d) { return std::atan2(d.x, d.y); }
glm::vec3 ahead(float yaw) { return {std::sin(yaw), 0.0f, std::cos(yaw)}; }
} // namespace

std::string Races::timeText(float t)
{
    char s[16];
    std::snprintf(s, sizeof s, "%d:%04.1f", int(t) / 60, double(std::fmod(t, 60.0f)));
    return s;
}
std::string Races::toOne(float odds)
{
    char s[16];
    std::snprintf(s, sizeof s, std::abs(odds - std::round(odds)) < 0.05f ? "%.0f to 1" : "%.1f to 1", double(odds));
    return s;
}

float Races::odds(const Racer& r)
{
    const float o = std::min((1.0f - kShare) / std::max(r.chance, 0.01f) - 1.0f, 25.0f);
    return std::max(0.2f, o < 2.0f ? std::floor(o * 10.0f) / 10.0f : o < 6.0f ? std::floor(o * 2.0f) / 2.0f : std::floor(o));
}

Races::Races(const City& city, const Network& net, const Expressway& road, const Garage& garage, const Twins& twins, redline::physics::PhysicsWorld& physics)
    : m_city(city), m_road(road), m_garage(garage), m_twins(twins), m_physics(physics)
{
    m_meets[0].event = "race";
    m_meets[0].title = "The new expressway: out, round the barrier, home";
    m_meets[0].entry = 20;
    m_meets[0].prize = 150;
    m_meets[0].course = shibaCourse(road);
    m_meets[1].event = "race_ginza";
    m_meets[1].title = "Three times round Ginza";
    m_meets[1].entry = 50;
    m_meets[1].prize = 400;
    m_meets[1].course = ginzaCourse(city, net, 3);
    for (int i = 0; i < int(racers().size()); ++i)
        m_meets[racers()[size_t(i)].rides ? 0 : 1].field.push_back(i);
    for (Meet& m : m_meets) {
        const Course& c = m.course;
        // By the side of the road: up on the deck behind the grid; in Ginza on the pavement.
        auto beside = [&](float s, float side, float in, float* yaw) {
            glm::vec2 t;
            c.at(s, 0.0f, &t);
            float off = side * (c.bikes ? c.room(s, side) - in : c.room(s, side) + 0.3f + in);
            if (!c.bikes)
                for (int k = 0; k < 14 && !city.pavement(c.at(s, off)); ++k)
                    off += side * 0.3f;
            if (yaw)
                *yaw = yawOf(rightOf(t) * -side);
            const glm::vec2 p = c.at(s, off);
            return glm::vec3(p.x, c.bikes ? c.ground : city.groundAt(p) == 0 ? 0.0f : kPave, p.y);
        };
        const float here = c.bikes ? 13.0f : c.start - 4.0f;
        m.slate = beside(here, -1.0f, 0.9f, &m.slateYaw);
        m.starter = beside(c.start + 3.0f, 1.0f, c.bikes ? 0.45f : 0.6f, &m.starterYaw);
        for (float s : {here - 5.0f, here + 6.0f})
            m.fires.push_back(beside(s, 1.0f, 0.9f, nullptr));
        Rng rng(c.bikes ? 1964u : 924u);
        const Dress who[] = {Dress::Student, Dress::Labourer, Dress::SuitNavy, Dress::OfficeLady, Dress::Salaryman, Dress::Student, Dress::LadyCoat, Dress::SuitBrown};
        for (int k = 0; k < 14; ++k) {
            const float side = k % 2 ? 1.0f : -1.0f, s = c.bikes ? 1.5f + 1.35f * float(k) : c.start - 9.0f + 1.7f * float(k);
            Watcher w;
            float yaw = 0.0f;
            w.who.at = beside(s, side, c.bikes ? 0.5f + rng.range(0.0f, 0.5f) : rng.range(0.4f, 1.3f), &yaw);
            const bool clear = glm::distance(w.who.at, m.slate) > 1.7f && glm::distance(w.who.at, m.starter) > 1.2f &&
                               std::all_of(m.fires.begin(), m.fires.end(), [&](const glm::vec3& f) { return glm::distance(f, w.who.at) > 0.95f; });
            if (!clear)
                continue;
            w.who.dress = who[rng.below(uint32_t(std::size(who)))];
            w.who.seed = rng.next();
            w.who.yaw = yaw + rng.range(-0.5f, 0.5f);
            w.who.stance = rng.below(3) ? Stance::Move : Stance::Talk;
            for (const glm::vec3& f : m.fires)
                if (glm::distance(f, w.who.at) < 1.9f) {
                    w.who.yaw = yawOf(flat(f - w.who.at));
                    w.who.stance = Stance::Move;
                    w.warm = true;
                }
            m.crowd.push_back(w);
        }
    }
}
Races::~Races() = default;

void Races::begin(uint64_t seed)
{
    m_rng = Rng(seed ^ 0x7a11u);
    for (Meet& m : m_meets) {
        m.race.reset();
        m.yours.reset();
        m.bets.clear();
        m.stage = Phase::Quiet;
        m.youIn = m.paid = m.stands = false;
        m.over = m.shout = 0.0f;
    }
    m_mode = Mode::None;
    m_dark = 0.0f;
    m_off = false;
}

const char* Races::nameOf(const Meet& m, int runner) const
{
    const int r = m.race ? m.race->runners()[size_t(runner)].racer : -1;
    return r < 0 ? "You" : racers()[size_t(r)].name;
}

int Races::nearestMeet(const glm::vec3& feet, float reach) const
{
    for (int i = 0; i < 2; ++i)
        if (m_meets[i].stage != Phase::Quiet && std::abs(feet.y - m_meets[i].slate.y) < 2.5f && glm::distance(feet, m_meets[i].slate) < reach)
            return i;
    return -1;
}

void Races::assemble(Meet& m, bool you)
{
    m.race.reset();
    m.yours.reset();
    m.race = std::make_unique<Race>(m_physics, m_garage, m.course, m.field, you, uint64_t(m_rng.next()), 1.0f);
    if (you && m.course.bikes) {
        float yaw = 0.0f;
        const glm::vec3 at = m.course.grid(int(m.field.size()), &yaw);
        Motorbike::Tune t;
        t.power = 1.08f;
        t.grip = 1.03f;
        m.yours = std::make_unique<Motorbike>(m_physics, at + glm::vec3(0, 0.03f, 0), yaw, t);
        m_behind = yaw;
    }
    m.youIn = you;
}

void Races::disperse(Meet& m)
{
    m.race.reset();
    m.yours.reset();
    m.stands = false;
    m.stage = Phase::Done;
    m.over = 1e6f;
}

void Races::stepBack()
{
    m_mode = Mode::None;
    m_off = true;
    m_offAt = m_from;
    const glm::vec3 d = m_meets[m_at].slate - m_from;
    m_offYaw = std::atan2(d.x, -d.z);
}

void Races::ready(Meet& m, bool you, Night& night, Tonight* tonight, float hour)
{
    if (you) {
        night.pay(m.entry);
        night.lost += m.entry;
    }
    if (!m.race || you != m.youIn)
        assemble(m, you);
    if (tonight)
        if (const int e = tonight->find(m.event); e >= 0 && tonight->entries()[size_t(e)].start > hour)
            tonight->bring(e, hour + 0.002f);
    m.stage = Phase::Counting;
    m.count = kCount;
    if (you && m.course.bikes) {
        m_mode = Mode::Ride;
        m_orbit = m_tilt = 0.0f;
        m_other = false;
        m_dark = 1.6f; // a moment, while the grid sorts itself out
    }
}

int Races::favourite(const Meet& m)
{
    return *std::max_element(m.field.begin(), m.field.end(), [](int a, int b) { return racers()[size_t(a)].chance < racers()[size_t(b)].chance; });
}

// Nobody of yours was there: it ran all the same, by what each of them wins in the long run.
void Races::unseen(Meet& m, Tonight& tonight, Night& night)
{
    float all = 0.0f;
    for (int i : m.field)
        all += racers()[size_t(i)].chance;
    float draw = m_rng.unit() * all;
    int won = m.field.back();
    for (int i : m.field)
        if ((draw -= racers()[size_t(i)].chance) < 0.0f) {
            won = i;
            break;
        }
    payOut(m, won, night, false);
    if (const int e = tonight.find(m.event); e >= 0)
        tonight.settle(e, won == favourite(m) ? "favourite" : "outsider");
    disperse(m);
}

void Races::payOut(Meet& m, int winner, Night& night, bool there)
{
    m.paid = true;
    int stakes = 0, back = 0;
    for (const Bet& b : m.bets) {
        stakes += b.stake;
        if (b.racer == winner)
            back += b.stake + std::min(int(float(b.stake) * b.odds), kMostPaid);
    }
    m.bets.clear();
    night.cash += back;
    (back > stakes ? night.won : night.lost) += std::abs(back - stakes);
    const std::string who = winner < 0 ? std::string("Nobody") : racers()[size_t(winner)].name;
    if (stakes == 0) {
        if (there && !m.youIn)
            night.say(who + (winner < 0 ? " got home." : " takes it."), 6.0f);
    } else if (back > 0)
        night.say(there ? who + " takes it. He counts you out " + dollars(back) + "." : "A boy on a bicycle finds you. " + who + " won it, and here is your " + dollars(back) + ".", 8.0f);
    else
        night.say(who + (winner < 0 ? " got home. " : there ? " takes it. " : " won it, you hear. ") + "That was your " + dollars(stakes) + ".", 7.0f);
}

void Races::finish(Meet& m, Tonight& tonight, Night& night)
{
    const int w = m.race->winner(), won = w < 0 ? -1 : m.race->runners()[size_t(w)].racer;
    if (!m.paid)
        payOut(m, won, night, true);
    if (const int e = tonight.find(m.event); e >= 0) {
        tonight.settle(e, w < 0 ? "crash" : won == favourite(m) ? "favourite" : "outsider");
        tonight.endNow(e);
    }
    m.stage = Phase::Done;
    m.over = 0.0f;
    redline::log::info("Race over (" + std::string(m.event) + "): " + (w < 0 ? std::string("nobody") : std::string(nameOf(m, w)) + " in " + timeText(m.race->runners()[size_t(w)].time)));
}

// --- At the slate ----------------------------------------------------------------
std::string Races::offer(const glm::vec3& feet, const Wheel* wheel) const
{
    if (away())
        return {};
    if (wheel) {
        const Meet& m = m_meets[1];
        if (m.stage == Phase::Gathered && glm::distance(feet, m.slate) < kStanding && std::abs(wheel->state().forwardSpeed) < 1.5f)
            return "Race them, " + dollars(m.entry) + " to get in";
        return {};
    }
    const int i = nearestMeet(feet, kStanding);
    if (i < 0)
        return {};
    const Meet& m = m_meets[i];
    if (m.stage == Phase::Gathered && glm::distance(feet, m.slate) < 2.6f)
        return "Talk to the man with the slate";
    if (m.race && (m.stage == Phase::Counting || m.stage == Phase::Running) && !m.youIn)
        return "Follow the race";
    return {};
}

void Races::use(const glm::vec3& feet, const Wheel* wheel, Night& night)
{
    if (wheel) {
        Meet& m = m_meets[1];
        if (!m.bets.empty()) {
            night.say("\"Bet or drive. Nobody does both with me.\"", 4.0f);
            return;
        }
        if (night.cash < m.entry) {
            night.say("\"" + dollars(m.entry) + ", friend. Then you're a racing driver.\"", 4.0f);
            return;
        }
        // Behind the line, pointing the right way, or he won't have you.
        float off = 0.0f;
        const float s = m.course.locate(flat(feet), m.course.start, &off, 58.0f, 20.0f);
        glm::vec2 t;
        m.course.at(s, 0.0f, &t);
        if (s > m.course.start - 1.0f || glm::dot(flat(ahead(wheel->yaw())), t) < 0.85f || std::abs(off) > 7.0f) {
            night.say("\"Behind the line, and facing the way we're going!\"", 5.0f);
            return;
        }
        m_at = 1;
        ready(m, true, night, nullptr, 0.0f);
        return;
    }
    const int i = nearestMeet(feet, kStanding);
    if (i < 0)
        return;
    m_at = i;
    m_from = feet;
    m_orbit = m_tilt = 0.0f;
    if (m_meets[i].stage == Phase::Gathered) {
        m_mode = Mode::Slate;
        m_pick = 0;
        m_said = i == 0 ? "\"The expressway opens next week. Tonight it's ours. Who do you like?\"" : "\"The trams are in bed. Three times round, and mind the police box. Who do you like?\"";
    } else if (m_meets[i].race)
        watch(false);
}

void Races::watch(bool roadside)
{
    m_mode = Mode::Watch;
    m_whom = 0;
    m_post = -1.0f;
    m_other = roadside;
    m_behind = yawOf(flat(m_meets[m_at].race->runners()[0].turn * glm::vec3(0, 0, 1)));
}

void Races::slateKeys(const redline::Window& w, float hour, Tonight& tonight, Night& night)
{
    Meet& m = m_meets[m_at];
    const int n = int(m.field.size());
    for (int k = 0; k < n; ++k)
        if (w.wasKeyPressed(Key(int(Key::Num1) + k)))
            m_pick = k;
    if (w.wasKeyPressed(Key::W) || w.wasKeyPressed(Key::Up))
        m_pick = (m_pick + n - 1) % n;
    if (w.wasKeyPressed(Key::S) || w.wasKeyPressed(Key::Down))
        m_pick = (m_pick + 1) % n;
    if (w.wasKeyPressed(Key::A) || w.wasKeyPressed(Key::Left))
        m_step = std::max(0, m_step - 1);
    if (w.wasKeyPressed(Key::D) || w.wasKeyPressed(Key::Right))
        m_step = std::min(kSteps - 1, m_step + 1);
    if (w.wasKeyPressed(Key::F)) {
        const int on = m.field[size_t(m_pick)], more = stake(m_step);
        const Racer& r = racers()[size_t(on)];
        const auto b = std::find_if(m.bets.begin(), m.bets.end(), [&](const Bet& x) { return x.racer == on; });
        const int all = more + (b == m.bets.end() ? 0 : b->stake);
        if (float(all) * odds(r) > float(kMostPaid))
            m_said = "\"" + dollars(kMostPaid) + " is the most I pay out on one of them. I have a family.\"";
        else if (!night.pay(more))
            m_said = "\"Show me the money first.\"";
        else {
            if (b == m.bets.end())
                m.bets.push_back({on, more, odds(r)});
            else
                b->stake = all;
            m_said = "\"" + dollars(more) + " on " + r.name + ", " + toOne(odds(r)) + ". Written down.\"";
            m_noises.push_back({"coins/drop_coins", m.slate + glm::vec3(0, 1, 0), 0.4f, 2.0f, 1.0f});
        }
    }
    if (w.wasKeyPressed(Key::R)) {
        if (!m.course.bikes)
            m_said = "\"In what? Fetch a car, pull up behind the line, and we'll talk.\"";
        else if (!m.bets.empty())
            m_said = "\"Bet or ride. Nobody does both with me.\"";
        else if (night.cash < m.entry)
            m_said = "\"" + dollars(m.entry) + " for the borrow of the machine. No credit.\"";
        else {
            ready(m, true, night, &tonight, hour);
            return;
        }
    }
    if (w.wasKeyPressed(Key::Space)) {
        ready(m, false, night, &tonight, hour);
        watch(true); // from beside the road, to see them go
    } else if (w.wasKeyPressed(Key::E))
        stepBack();
}

// --- In the saddle ------------------------------------------------------------------
void Races::rideKeys(Meet& m, float dt, const redline::Window& w, float wet, Night& night)
{
    redline::physics::DriverInput in;
    const Race::Runner& me = *m.race->you();
    const float v = std::abs(m.yours->state().forwardSpeed);
    const bool grid = m.stage == Phase::Counting;
    in.throttle = w.isKeyDown(Key::W) ? 1.0f : 0.0f;
    in.brake = w.isKeyDown(Key::S) ? 1.0f : 0.0f;
    if (in.brake > 0.0f && v < 0.6f) { // it has no reverse
        in.brake = 0.0f;
        in.handbrake = true;
    }
    in.steer = float(int(w.isKeyDown(Key::D)) - int(w.isKeyDown(Key::A)));
    if (grid || me.out) {
        in.handbrake = true;
        in.throttle *= grid ? 0.8f : 0.0f;
        in.steer = 0.0f;
    }
    m.yours->drive(in, dt, wet);
    if (w.wasKeyPressed(Key::C))
        m_other = !m_other;
    if (!w.wasKeyPressed(Key::E) || grid)
        return;
    const bool ended = me.time >= 0.0f || me.out || m.race->phase() == Race::Phase::Over;
    if (m.yours->fallen()) {
        if (m.yours->down() < 1.5f)
            return;
        if (ended) {
            getOff(m);
            return;
        }
        glm::vec2 t;
        const glm::vec2 p = m.course.at(me.s, std::clamp(me.off, -m.course.room(me.s, -1.0f) + 0.8f, m.course.room(me.s, 1.0f) - 0.8f), &t);
        m.yours->lift({p.x, m.course.ground + 0.03f, p.y}, yawOf(t));
        m_behind = yawOf(t);
    } else if (v < 1.5f) {
        if (!ended) {
            m.race->giveUp();
            night.say("You pull in, and somebody's brother takes his machine back.", 5.0f);
        }
        getOff(m);
    }
}

void Races::getOff(Meet& m)
{
    const auto& s = m.yours->state();
    const float yaw = yawOf(flat(s.rotation * glm::vec3(0, 0, 1)));
    const glm::vec3 on{s.position.x, m.course.ground, s.position.z}, left{std::cos(yaw), 0, -std::sin(yaw)}, up(0, 0.8f, 0);
    m.left = Twins::parked(on, yaw, 2);
    m.stands = true;
    m.yours.reset();
    m_mode = Mode::None;
    m_off = true;
    const float side = m_physics.sphereCast(on + up, on + up + left * 0.95f, 0.3f, true) < 0.99f ? -0.95f : 0.95f; // to its left, unless the wall is there
    m_offAt = on + left * side + glm::vec3(0, 0.1f, 0);
    m_offYaw = kPi - yaw;
}

bool Races::ashore(glm::vec3& at, float& yaw)
{
    if (!m_off)
        return false;
    m_off = false;
    at = m_offAt;
    yaw = m_offYaw;
    return true;
}

glm::vec3 Races::feet() const
{
    const Meet& m = m_meets[m_at];
    if (m_mode == Mode::Ride && m.yours)
        return m.yours->state().position;
    if (m_mode == Mode::Watch && m.race)
        return m.race->runners()[size_t(m_whom)].at;
    return m_from;
}

// --- The run of it --------------------------------------------------------------------
void Races::clock(Meet& m, const glm::vec3& feet, float dt, float hour, Tonight& tonight, Night& night)
{
    const int e = tonight.find(m.event);
    if (e < 0)
        return;
    const Tonight::Entry x = tonight.entries()[size_t(e)];
    const float far = glm::distance(feet, m.slate);
    if (m.stage == Phase::Quiet) {
        float from = x.start - 0.55f;
        if (const int meet = m.course.bikes ? tonight.find("race_meet") : -1; meet >= 0)
            from = tonight.entries()[size_t(meet)].start;
        if (hour >= from && hour < x.start && x.stage != Tonight::Stage::Off) {
            m.stage = Phase::Gathered;
            m.over = 0.0f;
            m.paid = m.youIn = m.stands = false;
        } else if (hour >= x.start) {
            m.stage = Phase::Done; // it was run before you knew of it
            m.over = 1e6f;
        }
    }
    if (m.stage == Phase::Gathered) {
        if (m.course.bikes && !m.race && far < 520.0f)
            assemble(m, false); // up there they can wait where they'll start; Ginza still has its traffic
        if (m.race && far > kNearMe)
            m.race.reset();
        if (hour >= x.start) {
            if (m_mode == Mode::Slate && &m == &m_meets[m_at])
                stepBack(); // he shuts the book on you
            if (far < kNearMe)
                ready(m, false, night, nullptr, hour);
            else
                unseen(m, tonight, night);
        }
    }
    if (m.stage == Phase::Counting) {
        const float was = m.count;
        m.count -= dt;
        if (was > 0.35f && m.count <= 0.35f)
            m_noises.push_back({"crowd/cheer_men", m.slate + glm::vec3(0, 1.5f, 0), 0.8f, 9.0f, 1.0f});
        if (m.count <= 0.0f) {
            m.race->go();
            m.stage = Phase::Running;
        }
    }
}

void Races::drive(float dt, const redline::Window& w, const glm::vec3& feet, const Wheel* wheel, float hour, float wet, Tonight& tonight, Night& night, const Traffic& traffic)
{
    m_dark = std::max(0.0f, m_dark - dt * 1.3f);
    if (m_mode == Mode::Slate)
        slateKeys(w, hour, tonight, night);
    for (Meet& m : m_meets) {
        clock(m, feet, dt, hour, tonight, night);
        if (!m.race)
            continue;
        std::vector<Race::Other> others;
        if (!m.course.bikes)
            for (const Traffic::Passing& p : traffic.passing(m.slate, 900.0f))
                others.push_back({flat(p.at), flat(p.velocity), Garage::spec(p.model).size.z * 0.5f});
        if (m_mode != Mode::Ride && !(wheel && m.youIn)) // you, standing about; or your car in the way
            others.push_back({flat(m_mode == Mode::None ? feet : m_from), wheel ? flat(wheel->velocity()) : glm::vec2(0.0f), wheel ? wheel->length() * 0.5f : 0.4f});
        m.race->drive(dt, wet, others);
        m.shout = std::max(0.0f, m.shout - dt);
        if (m.stage == Phase::Running && m.shout <= 0.0f && m.race->clock() > 6.0f) // coming by the start: they hear about it
            for (const Race::Runner& r : m.race->runners())
                if (r.speed > 8.0f && glm::distance(r.at, m.slate) < 45.0f) {
                    m.shout = 9.0f;
                    m_noises.push_back({m_rng.below(2) ? "crowd/cheer_happy" : "crowd/cheer_men", m.slate + glm::vec3(0, 1.5f, 0), 0.9f, 9.0f, 1.0f});
                    break;
                }
    }
    Meet& m = m_meets[m_at];
    if (m_mode == Mode::Ride && m.yours)
        rideKeys(m, dt, w, wet, night);
    else if (m_mode == Mode::Watch) {
        if (!m.race || w.wasKeyPressed(Key::E))
            stepBack();
        else {
            for (int k = 0; k < int(m.race->runners().size()); ++k)
                if (w.wasKeyPressed(Key(int(Key::Num1) + k))) {
                    m_whom = k;
                    m_post = -1.0f;
                }
            if (w.wasKeyPressed(Key::C)) {
                m_other = !m_other;
                m_post = -1.0f;
            }
        }
    }
    // Out of your car, out of the race.
    if (Meet& g = m_meets[1]; g.youIn && !wheel && g.race && g.race->you() && g.race->you()->time < 0.0f && !g.race->you()->out && g.stage != Phase::Done) {
        g.race->giveUp();
        night.say("Out of the car is out of the race.", 4.0f);
    }
}

void Races::settle(float dt, const Wheel* wheel, Tonight& tonight, Night& night)
{
    for (Meet& m : m_meets) {
        if (m.yours)
            m.yours->settle(dt);
        if (m.race) {
            const redline::physics::VehicleState* yours = !m.youIn ? nullptr : m.yours ? &m.yours->state() : !m.course.bikes && wheel ? &wheel->state() : nullptr;
            const float was = m.race->you() ? m.race->you()->time : -1.0f;
            m.race->settle(dt, yours);
            if (const Race::Runner* me = m.race->you()) {
                if (m.stage == Phase::Counting && !m.course.bikes && !me->out && me->s > m.course.start + 3.0f) {
                    m.race->giveUp();
                    night.say("You went before the lantern did. He keeps your " + dollars(m.entry) + ".", 6.0f);
                }
                if (was < 0.0f && me->time >= 0.0f) { // home
                    const int purse = me->place == 1 ? m.prize : me->place == 2 ? m.entry : 0;
                    night.cash += purse;
                    night.won += purse;
                    const std::string in = timeText(me->time);
                    night.say(me->place == 1   ? "First home, in " + in + ". That's " + dollars(purse) + ", and nobody can hear you for the shouting."
                              : me->place == 2 ? "Second, in " + in + ". You get your money back."
                                               : "Home in " + in + ", place " + std::to_string(me->place) + ".",
                              8.0f);
                    m_noises.push_back({me->place == 1 ? "crowd/cheer_big" : "crowd/cheer_small", m.slate + glm::vec3(0, 1.5f, 0), 1.0f, 12.0f, 1.0f});
                }
            }
            if (m.stage == Phase::Running) {
                const int w = m.race->winner();
                if (!m.paid && !m.youIn && w >= 0 && m.race->clock() > m.race->runners()[size_t(w)].time + 1.5f)
                    payOut(m, m.race->runners()[size_t(w)].racer, night, true);
                if (m.race->phase() == Race::Phase::Over)
                    finish(m, tonight, night);
            }
        }
        for (Watcher& p : m.crowd) {
            bool by = m.stage == Phase::Counting && m.count < 0.6f;
            if (m.race && m.stage == Phase::Running)
                for (const Race::Runner& r : m.race->runners())
                    by = by || (r.speed > 6.0f && glm::distance(r.at, p.who.at) < 38.0f);
            p.cheer += ((by && p.who.seed % 4 ? 1.0f : 0.0f) - p.cheer) * (1.0f - std::exp(-dt * 5.0f));
        }
        if (m.stage == Phase::Done && m.race) {
            m.over += dt;
            if (m.over > 75.0f && !(away() && &m == &m_meets[m_at]))
                disperse(m);
        }
    }
}

void Races::inTheRoad(std::vector<Traffic::Obstacle>& out) const
{
    if (const Meet& m = m_meets[1]; m.race)
        for (const Race::Runner& r : m.race->runners())
            if (r.racer >= 0) {
                const glm::vec2 nose = flat(r.turn * glm::vec3(0, 0, 1));
                for (float along : {-0.33f, 0.0f, 0.33f})
                    out.push_back({flat(r.at) + nose * (r.length * along), flat(r.velocity), r.width * 0.5f, nose});
            }
}

void Races::solidAround(std::vector<glm::vec3>& out) const
{
    if (const Meet& m = m_meets[1]; m.race)
        for (const Race::Runner& r : m.race->runners())
            out.push_back(r.at);
}

std::vector<Races::Mark> Races::marks() const
{
    std::vector<Mark> out;
    if (m_meets[0].stage != Phase::Quiet && m_meets[0].stage != Phase::Done)
        out.push_back({"Bike race", m_road.foot()});
    if (m_meets[1].stage != Phase::Quiet && m_meets[1].stage != Phase::Done)
        out.push_back({"Car race", flat(m_meets[1].slate)});
    return out;
}

std::string Races::roll() const
{
    std::string s = "Races:";
    const char* const names[] = {"quiet", "gathered", "counting", "running", "done"};
    for (const Meet& m : m_meets) {
        s += std::string(" ") + m.event + " " + names[int(m.stage)];
        if (m.race) {
            const auto& all = m.race->runners();
            s += " " + timeText(m.race->clock());
            for (size_t i = 0; i < all.size(); ++i)
                s += ", " + std::to_string(all[i].place) + " " + nameOf(m, int(i)) + " " + std::to_string(int(all[i].s)) + " m" + (all[i].out ? " out" : all[i].time >= 0.0f ? " home" : "");
        }
        s += ";";
    }
    return s;
}

} // namespace deck::tokyo
