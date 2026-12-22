#include "Rivals.h"

#include <algorithm>

namespace deck {
using namespace layout;
using hall::Thing;
using redline::anim::Grip;

namespace {
glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }
constexpr int kStool = 5; // the sharp's, at the first blackjack table
constexpr float kStoolHigh = 0.76f;

int thingOf(Rival r)
{
    const Thing want = r == Rival::Sharp ? Thing::Blackjack : r == Rival::Star || r == Rival::Cook ? Thing::Craps : Thing::Roulette;
    const auto& s = hall::spots();
    for (size_t i = 0; i < s.size(); ++i)
        if (s[i].thing == want)
            return int(i);
    return -1;
}
glm::vec3 stool(int thing) // the seat's middle, on the floor
{
    const hall::Spot& s = hall::spots()[size_t(thing)];
    return s.at + yawed(s.yaw) * glm::vec3(blackjackSpot(kStool).x * 1.45f, 0, blackjackSpot(kStool).y + 0.62f);
}
int cardIndex(Card c) { return c.suit * 13 + c.rank - 1; }
// Each puts their chips a little to their own side, so nobody's pile stands in another's.
constexpr glm::vec2 kSide[kGamblers] = {{0.011f, -0.011f}, {0, 0}, {0.026f, -0.022f}, {-0.030f, 0.020f}, {-0.012f, 0.012f}};
} // namespace

Rivals::Rivals(const Props& props, uint64_t seed) : m_props(props), m_habits(seed), m_rng(seed ^ 0x51ba1u)
{
    m_ready = m_figures.load();
    constexpr glm::vec3 from[kGamblers] = {{1.6f, 5.4f, 0}, {8.4f, 3.2f, 0}, {-1.6f, 7.6f, 0}, {-8.8f, 6.0f, 1.2f}, {-3.6f, -7.0f, 0.6f}};
    for (size_t i = 0; i < kGamblers; ++i) {
        Body& b = m_body[i];
        b.f.who = Who(i);
        b.f.seed = 41u + uint32_t(i) * 17u;
        b.f.at = {from[i].x, 0, from[i].y};
        b.f.yaw = b.goalYaw = from[i].z;
        b.goal = flat(b.f.at);
        b.wait = 0.5f + 1.5f * float(i);
    }
}

void Rivals::set(Rival r, float hour)
{
    Body& b = m_body[size_t(r)];
    if (cabin::open(hour)) {
        depart(size_t(r));
        b.state = State::Cabin;
    }
    m_hour = hour;
}

std::vector<Floor::Disc> Rivals::discs() const
{
    std::vector<Floor::Disc> out;
    for (const Body& b : m_body)
        if (b.state != State::Cabin && b.state != State::Gone) {
            out.push_back({flat(b.f.at), Floor::kApart});
            if (b.leg < b.way.size())
                out.push_back({b.goal, Floor::kApart});
        }
    return out;
}

bool Rivals::freeAt(glm::vec2 p, size_t but, float apart) const
{
    for (const Floor::Disc& d : m_people)
        if (glm::distance(d.at, p) < apart)
            return false;
    for (size_t k = 0; k < kGamblers; ++k)
        if (const Body& o = m_body[k]; k != but && o.state != State::Cabin && o.state != State::Gone && (glm::distance(o.goal, p) < apart || glm::distance(flat(o.f.at), p) < apart))
            return false;
    return m_you.inCabin || m_you.below || glm::distance(flat(m_you.eye), p) > 0.95f;
}

bool Rivals::send(size_t i, glm::vec2 to, float yaw)
{
    std::vector<Floor::Disc> round = m_people;
    for (Floor::Disc& d : round)
        d.r = Floor::kApart;
    for (size_t k = 0; k < kGamblers; ++k)
        if (k != i && m_body[k].state != State::Cabin && m_body[k].state != State::Gone)
            round.push_back({flat(m_body[k].f.at), Floor::kApart});
    if (!m_you.inCabin && !m_you.below)
        round.push_back({flat(m_you.eye), 0.70f});
    Body& b = m_body[i];
    std::vector<glm::vec2> way;
    if (!m_floor->route(flat(b.f.at), to, round, way))
        return false;
    b.way = std::move(way);
    b.leg = 0;
    b.goal = to;
    b.goalYaw = yaw;
    b.held = 0.0f;
    b.f.sitting = false;
    return true;
}

// Gets up from the game with whatever was on it.
void Rivals::depart(size_t i)
{
    m_habits.leave(Rival(i));
    m_body[i].f.sitting = false;
    m_body[i].reach = 0.0f;
    if (Rival(i) == Rival::Sharp)
        m_cardsOut = false;
}

bool Rivals::findPlace(size_t i, int thing)
{
    Body& b = m_body[i];
    if (Rival(i) == Rival::Sharp) { // his stool, unless you're at the table
        if (m_you.at == thing)
            return false;
        const hall::Spot& s = hall::spots()[size_t(thing)];
        const glm::vec3 at = stool(thing), out = at + yawed(s.yaw) * glm::vec3(0.30f, 0, 0.55f);
        if (!freeAt(flat(out), i, 0.45f))
            return false;
        const glm::vec2 to = flat(s.at) - flat(at);
        return send(i, flat(out), std::atan2(to.x, to.y));
    }
    const Floor::Slot* best = nullptr;
    float near = 1e9f;
    const glm::vec2 want = Rival(i) == Rival::Cook ? flat(hall::spots()[size_t(thing)].at + yawed(hall::spots()[size_t(thing)].yaw) * glm::vec3(-1.0f, 0, 1.2f)) : flat(hall::spots()[size_t(thing)].at);
    for (const Floor::Slot& s : m_floor->watching(thing))
        if (s.row == 0 && freeAt(s.at, i, Floor::kApart + 0.02f)) {
            const float d = glm::distance(s.at, want) + 0.15f * glm::distance(s.at, flat(b.f.at));
            if (d < near) {
                near = d;
                best = &s;
            }
        }
    return best && send(i, best->at, best->yaw);
}

void Rivals::walk(Body& b, float dt)
{
    auto turn = [&](float want, float rate) { b.f.yaw += std::clamp(std::remainder(want - b.f.yaw, kTau), -dt * rate, dt * rate); };
    if (b.leg >= b.way.size()) {
        b.f.speed = std::max(0.0f, b.f.speed - dt * 4.0f);
        if (!b.f.sitting)
            turn(b.goalYaw, 2.8f);
        return;
    }
    const glm::vec2 at = flat(b.f.at), d = b.way[b.leg] - at;
    const float far = glm::length(d);
    if (far < (b.leg + 1 < b.way.size() ? 0.12f : 0.03f)) {
        ++b.leg;
        return;
    }
    const glm::vec2 dir = d / far;
    // Somebody in the way: wait for them, then go round.
    bool blocked = false;
    auto ahead = [&](glm::vec2 p, float r) {
        const glm::vec2 o = p - at;
        blocked |= glm::length(o) < r && glm::dot(o, dir) > 0.15f;
    };
    for (const Floor::Disc& p : m_people)
        ahead(p.at, 0.52f);
    for (const Body& o : m_body)
        if (&o != &b && o.state != State::Cabin && o.state != State::Gone)
            ahead(flat(o.f.at), 0.52f);
    if (!m_you.inCabin && !m_you.below)
        ahead(flat(m_you.eye), 0.60f);
    if (blocked) {
        b.f.speed = std::max(0.0f, b.f.speed - dt * 5.0f);
        if ((b.held += dt) > 1.4f) {
            const size_t i = size_t(&b - m_body.data());
            if (!send(i, b.goal, b.goalYaw))
                b.held = 0.0f;
        }
        return;
    }
    turn(std::atan2(dir.x, dir.y), 5.0f);
    const float pace = b.f.who == Who::Sharp || b.f.who == Who::Widow ? 0.92f : 1.15f;
    float left = far;
    for (size_t k = b.leg + 1; k < b.way.size(); ++k)
        left += glm::distance(b.way[k], b.way[k - 1]);
    const float mps = std::min({pace, b.f.speed + dt * 2.2f, 0.25f + left * 1.6f});
    const float step = std::min(mps * dt, far);
    b.f.at += glm::vec3(dir.x, 0, dir.y) * step;
    b.f.walk(step, mps);
}

// Arrived, or time to do something else.
void Rivals::settle(size_t i, Night& night)
{
    Body& b = m_body[i];
    const Rival r = Rival(i);
    const int thing = thingOf(r);
    const bool walking = b.leg < b.way.size();
    const bool captain = cabin::open(night.hour);
    if (b.state == State::Cabin) {
        if (!captain && !m_you.inCabin && night.hour >= cabin::kTo) { // he turns them out at four
            b.f.at = cabin::kHallDoor + glm::vec3(0.9f * float(i % 2) - 0.2f, 0, 0.8f + 0.62f * float(i));
            b.f.yaw = b.goalYaw = 0.0f;
            b.goal = flat(b.f.at);
            b.way.clear();
            b.leg = 0;
            b.f.sitting = false;
            b.state = State::Rest;
            b.wait = 2.0f + 2.0f * float(i);
        }
        return;
    }
    if (b.state == State::Gone)
        return; // home on the launch, for tonight
    if (m_habits.of(r).gone && b.state != State::Leave) {
        depart(i);
        b.state = State::Leave;
        night.say(std::string(persona(r).name) + (r == Rival::Cook ? " turns his pockets out, and goes to look for the launch." : " has nothing left, and goes to find a coat."), 6.0f);
        b.wait = 0.0f;
    }
    if (captain && b.state != State::ToCabin && b.state != State::Leave) {
        if (r == Rival::Sharp && m_cardsOut)
            return; // when the hand's done
        depart(i);
        b.state = State::ToCabin;
        b.wait = 40.0f; // if the way's shut for good he's let in regardless
        send(i, flat(cabin::kHallDoor) + glm::vec2(0.0f, 0.62f), kPi);
        return;
    }
    if (walking)
        return;
    switch (b.state) {
    case State::Walk:
        b.state = b.then;
        if (b.state == State::Play) {
            b.play = m_rng.range(110.0f, 220.0f);
            b.wait = 1.5f;
            b.seen = -1;
            if (r == Rival::Sharp) {
                b.f.at = stool(thing);
                b.f.sitting = true;
                b.f.seat = kStoolHigh;
                b.f.yaw = b.goalYaw;
                b.goal = flat(b.f.at);
            }
        } else
            b.wait = m_rng.range(18.0f, 35.0f);
        break;
    case State::Rest:
        if (b.wait <= 0.0f) {
            if (findPlace(i, thing)) {
                b.state = State::Walk;
                b.then = State::Play;
            } else
                b.wait = 5.0f;
        }
        break;
    case State::Play: {
        const bool crowded = !m_you.inCabin && !m_you.below && (r == Rival::Sharp ? m_you.at == thing : glm::distance(flat(m_you.eye), flat(b.f.at)) < 0.72f);
        const bool idle = m_habits.of(r).bets.empty() && !(r == Rival::Sharp && m_cardsOut);
        if ((crowded || b.play <= 0.0f) && idle) {
            depart(i);
            if (r == Rival::Sharp) {
                const hall::Spot& s = hall::spots()[size_t(thing)];
                b.f.at = stool(thing) + yawed(s.yaw) * glm::vec3(0.30f, 0, 0.55f);
            }
            if (crowded && r != Rival::Sharp && findPlace(i, thing)) {
                b.state = State::Walk;
                b.then = State::Play;
                break;
            }
            const auto& rest = m_floor->idling();
            b.state = State::Rest;
            b.wait = 6.0f;
            for (int tries = 0; tries < 8; ++tries) {
                const Floor::Slot& s = rest[m_rng.below(uint32_t(rest.size()))];
                if (freeAt(s.at, i, 0.66f) && send(i, s.at, s.yaw)) {
                    b.state = State::Walk;
                    b.then = State::Rest;
                    break;
                }
            }
        }
        break;
    }
    case State::ToCabin:
        if (glm::distance(flat(b.f.at), flat(cabin::kHallDoor)) < 0.9f || b.wait <= 0.0f)
            b.state = State::Cabin;
        else if (std::fmod(b.wait, 3.0f) < 0.1f)
            send(i, flat(cabin::kHallDoor) + glm::vec2(0.0f, 0.62f), kPi);
        break;
    case State::Leave:
        if (glm::distance(flat(b.f.at), glm::vec2(0.0f, 18.9f)) < 0.8f)
            b.state = State::Gone;
        else if (b.wait <= 0.0f) {
            b.wait = 3.0f;
            send(i, {0.0f, 18.9f}, 0.0f);
        }
        break;
    default: break;
    }
}

void Rivals::play(size_t i, Table& t, Night& night)
{
    Body& b = m_body[i];
    const Rival r = Rival(i);
    Habits::Gambler& g = m_habits.of(r);
    const Table::Call call = t.called();
    const bool dice = r == Rival::Star || r == Rival::Cook;
    if (b.seen < 0) {
        if (!call.open)
            return;
        b.seen = call.serial;
        if (dice)
            m_habits.join(r, call.point);
    }
    if (call.serial != b.seen) {
        b.seen = call.serial;
        const int net = dice ? m_habits.dice(r, call.a, call.b) : m_habits.number(r, call.a);
        if (net) {
            b.glad = net > 0 ? 1.0f : -1.0f;
            night.sound(net > 0 ? "chips/pile_push" : "chips/slide", b.f.at + glm::vec3(0, 0.8f, 0), 0.35f);
        }
        b.wait = m_rng.range(2.5f, 6.5f);
        m_habits.broke(r);
        return;
    }
    if (b.wait > 0.0f || !call.open || b.play <= 0.0f)
        return;
    const size_t before = g.bets.size();
    const int riding = g.craps.riding();
    dice ? m_habits.backDice(r, night.tableMax()) : m_habits.backWheel(r, night.tableMax());
    if (g.bets.size() > before || g.craps.riding() > riding) {
        glm::vec2 spot{0.0f};
        if (dice) {
            for (int k = 0; k < int(CrapsBet::Count); ++k)
                if (g.craps.bet(CrapsBet(k)))
                    spot = crapsRect(CrapsBet(k)).mid();
        } else
            spot = chipSpot(g.bets.front());
        b.bet = flat(t.toShip({spot.x, 0, spot.y}));
        b.reach = 1.0f;
        night.sound("chips/stack", glm::vec3(b.bet.x, 0.8f, b.bet.y), 0.35f);
        b.wait = 2.0f;
    } else if (r == Rival::Cook && m_you.at != thingOf(r)) {
        // Nobody else is throwing, so Walt does.
        if (t.shoot(night)) {
            b.reach = 1.0f;
            b.bet = flat(t.spot().at);
        }
        b.wait = 1.0f;
    } else
        b.wait = 1.0f;
}

// He has a table's dealer to himself.
void Rivals::cards(Body& b, float dt, Night& night)
{
    if ((m_cardWait -= dt) > 0.0f)
        return;
    const glm::vec3 felt = hall::spots()[size_t(thingOf(Rival::Sharp))].at + glm::vec3(0, kBlackjackFelt, 0);
    if (m_cardsOut) {
        const auto phase = m_habits.cards().phase();
        if (phase == Blackjack::Phase::Done) { // swept away
            m_cardsOut = false;
            m_cardWait = 1.6f;
            night.sound("cards/slide", felt, 0.3f);
            return;
        }
        b.reach = phase == Blackjack::Phase::Player ? 0.7f : 0.0f;
        b.bet = flat(b.f.at) * 0.35f + flat(felt) * 0.65f;
        const bool over = m_habits.playCard();
        night.sound(over ? "chips/slide" : "cards/deal", felt, 0.3f);
        m_cardWait = over ? 3.0f : 1.1f;
        if (over)
            b.glad = m_habits.of(Rival::Sharp).last > 0 ? 0.4f : 0.0f; // he doesn't let much out
        return;
    }
    m_habits.broke(Rival::Sharp);
    if (b.play > 0.0f && m_you.at != thingOf(Rival::Sharp) && !cabin::open(night.hour) && m_habits.dealCards(night.tableMax())) {
        m_cardsOut = true;
        b.reach = 1.0f;
        b.bet = flat(b.f.at) * 0.35f + flat(felt) * 0.65f;
        night.sound("cards/deal", felt, 0.35f);
        m_cardWait = 1.5f;
    } else
        m_cardWait = 1.0f;
}

void Rivals::speak(size_t i, bool act, bool lend, Night& night)
{
    Body& b = m_body[i];
    const Rival r = Rival(i);
    Habits::Gambler& g = m_habits.of(r);
    if (act) {
        if (night.hour - g.drank < 0.10f) // half a minute
            night.say(std::string(persona(r).name) + " is still on the last one.");
        else if (night.pay(3)) {
            g.drank = night.hour;
            b.talk = 5.0f;
            night.sound("room/glass_clink", b.f.at + glm::vec3(0, 1.2f, 0));
            night.say(persona(r).line[std::min(g.heard, 2)], 9.0f);
            g.heard = std::min(3, g.heard + 1);
        } else
            night.say("A whisky's $3, and you haven't got it.");
    }
    if (lend && r == Rival::Heir) {
        if (m_habits.owed > 0) {
            if (night.pay(m_habits.owed)) {
                g.money += std::exchange(m_habits.owed, 0);
                night.say("\"Prompt. My grandfather would have liked you.\"", 5.0f);
            } else
                night.say("\"" + dollars(m_habits.owed) + ", when you have it. I did say six for five.\"", 5.0f);
        } else if (g.heard < 1)
            night.say("\"I don't believe we've met.\"");
        else if (g.money < Habits::kLoan * 3)
            night.say("\"Any other night. I'm rather extended.\"", 5.0f);
        else {
            g.money -= Habits::kLoan;
            night.cash += Habits::kLoan;
            m_habits.owed = Habits::kRepay;
            night.say("\"" + dollars(Habits::kLoan) + ". You'll make it " + dollars(Habits::kRepay) + " when it comes back. Friends don't sign things.\"", 7.0f);
        }
        b.talk = 4.0f;
    }
}

void Rivals::update(float dt, const You& you, const std::vector<std::unique_ptr<Table>>& tables, const Company& company, bool act, bool lend, Night& night)
{
    if (!m_ready)
        return;
    if (!m_up) {
        m_figures.upload();
        m_up = true;
    }
    m_you = you;
    m_floor = &company.floor();
    m_people.clear();
    for (const Company::Body& b : company.bodies()) {
        m_people.push_back({flat(b.who.at), Floor::kBody});
        if (b.walking())
            m_people.push_back({b.goal, Floor::kBody});
    }
    // You were ashore: they weren't waiting for you.
    if (m_hour < 0.0f)
        m_hour = std::min(night.hour, 18.0f);
    if (const float gone = night.hour - m_hour; gone > 0.05f) {
        for (size_t i = 0; i < kGamblers; ++i)
            depart(i);
        m_habits.pass(gone, m_hour);
        for (size_t i = 0; i < kGamblers; ++i) {
            Body& b = m_body[i];
            m_habits.leave(Rival(i));
            b.seen = -1;
            if (m_habits.of(Rival(i)).gone)
                b.state = State::Gone;
            else if (cabin::open(night.hour))
                b.state = State::Cabin;
            else if (b.state == State::Play && Rival(i) == Rival::Sharp)
                b.f.sitting = true;
        }
    }
    m_hour = night.hour;

    m_near = -1;
    float best = 1.35f;
    const glm::vec2 look{std::sin(you.yaw), -std::cos(you.yaw)};
    for (size_t i = 0; i < kGamblers; ++i) {
        Body& b = m_body[i];
        b.wait -= dt;
        b.play -= dt;
        b.talk = std::max(0.0f, b.talk - dt);
        b.glad *= std::exp(-dt * 0.35f);
        b.reach = std::max(0.0f, b.reach - dt / 1.6f);
        settle(i, night);
        if (b.state == State::Cabin || b.state == State::Gone)
            continue;
        if (!b.f.sitting)
            walk(b, dt);
        if (b.state == State::Play) {
            if (Rival(i) == Rival::Sharp)
                cards(b, dt, night);
            else if (Table* t = tables[size_t(thingOf(Rival(i)))].get())
                play(i, *t, night);
        }
        const glm::vec2 to = flat(b.f.at) - flat(you.feet);
        const float d = glm::length(to);
        if (you.at < 0 && !you.inCabin && !you.below && d < best && glm::dot(to / std::max(d, 0.01f), look) > 0.75f) {
            best = d;
            m_near = int(i);
        }
        // The head: at you when you talk, else at the game.
        float want = 0.0f;
        if (b.leg >= b.way.size() && (b.talk > 0.0f || m_near == int(i)))
            want = std::clamp(std::remainder(std::atan2(-to.x, -to.y) - b.f.yaw, kTau), -1.1f, 1.1f);
        b.f.turn += (want - b.f.turn) * std::min(1.0f, dt * 4.0f);
        const bool table = b.state == State::Play && b.talk <= 0.0f;
        b.f.nod += ((table ? 0.30f : 0.0f) - b.f.nod) * std::min(1.0f, dt * 3.0f);
        // What the money does to the face. The star's does the opposite, and the widow's nothing.
        const float feels = Rival(i) == Rival::Star ? -b.glad : Rival(i) == Rival::Widow ? 0.0f : Rival(i) == Rival::Heir ? b.glad * 0.35f : b.glad;
        b.f.mood.smile = std::max(0.0f, feels) * 0.9f;
        b.f.mood.strain = std::max(0.0f, -feels) * 0.8f;
        b.f.mood.talk = b.talk > 1.0f ? 1.0f : 0.0f;
        // A hand to the chips.
        Figure::Hand& h = b.f.hand[1];
        h.how = b.reach > 0.0f ? glm::smoothstep(0.0f, 0.35f, b.reach) * glm::smoothstep(1.0f, 0.65f, b.reach) : 0.0f;
        if (b.reach > 0.0f) {
            const glm::vec2 from = flat(b.f.at), way = b.bet - from;
            const glm::vec2 at = from + way * std::min(1.0f, 0.68f / std::max(glm::length(way), 0.01f));
            h.at = {at.x, 0.86f + (b.f.sitting ? 0.10f : 0.04f), at.y};
            h.grip = Grip::Pinch;
            h.palm = {0, -1, 0.1f};
            h.fingers = {0, -0.35f, 1};
        }
    }
    if (m_near >= 0)
        speak(size_t(m_near), act, lend, night);
}

void Rivals::draw(const Stage& s, const std::vector<std::unique_ptr<Table>>& tables, const glm::vec3& eye, float seconds, const glm::vec3& down) const
{
    if (!m_up)
        return;
    for (size_t i = 0; i < kGamblers; ++i) {
        const Body& b = m_body[i];
        const Rival r = Rival(i);
        if (b.state == State::Cabin || b.state == State::Gone)
            continue;
        m_figures.draw(s, b.f, eye, seconds, down);
        const int thing = thingOf(r);
        if (b.state != State::Play || !tables[size_t(thing)])
            continue;
        const Table& t = *tables[size_t(thing)];
        const glm::mat3 turn = yawed(t.spot().yaw);
        const Habits::Gambler& g = m_habits.of(r);
        for (const RouletteBet& bet : g.bets) {
            const glm::vec2 c = chipSpot(bet) + kSide[i];
            m_props.stack(s, t.toShip({c.x, kRouletteFelt + 0.002f, c.y}), turn, bet.amount);
        }
        for (int k = 0; k < int(CrapsBet::Count); ++k)
            if (const int on = g.craps.bet(CrapsBet(k))) {
                const glm::vec2 c = crapsRect(CrapsBet(k)).mid() + kSide[i];
                m_props.stack(s, t.toShip({c.x, kCrapsBed + 0.002f, c.y}), turn, on);
            }
        if (r != Rival::Sharp)
            continue;
        const glm::vec2 spot = blackjackSpot(kStool);
        constexpr float y = kBlackjackFelt + 0.002f;
        const glm::vec2 out = glm::normalize(spot - glm::vec2(0.0f, -0.55f));
        m_props.stack(s, t.toShip({spot.x + out.x * 0.13f - 0.05f, y, spot.y + out.y * 0.13f}), turn, std::min(g.money, 6000)); // what he has in front of him
        if (!m_cardsOut)
            continue;
        const Blackjack& game = m_habits.cards();
        const glm::mat3 fan = yawed(std::atan2(out.x, out.y));
        for (size_t h = 0; h < game.hands().size(); ++h) {
            const auto& hand = game.hands()[h];
            const glm::vec3 base = glm::vec3(spot.x, y, spot.y) + fan * glm::vec3((float(h) - float(game.hands().size() - 1) * 0.5f) * 0.13f, 0, -0.13f);
            for (size_t k = 0; k < hand.cards.size(); ++k)
                s.put(m_props.card(cardIndex(hand.cards[k])), t.toShip(base + fan * glm::vec3(0.018f * float(k), 0.0006f * float(k + 1), -0.022f * float(k))), turn * fan);
            m_props.stack(s, t.toShip(base + fan * glm::vec3(0, 0, 0.13f)), turn, hand.bet);
        }
        for (size_t k = 0; k < game.dealer().size(); ++k)
            s.put(m_props.card(k == 1 && !game.holeShown() ? kCardBack : cardIndex(game.dealer()[k])), t.toShip({kDealerCards.x + 0.070f * float(k), y + 0.0006f * float(k), kDealerCards.y}), turn);
    }
}

bool Rivals::hud(Hud& h, const Night&) const
{
    if (m_near < 0)
        return false;
    const Rival r = Rival(m_near);
    const Habits::Gambler& g = m_habits.of(r);
    const float x = h.width() * 0.5f;
    h.text(persona(r).name, {x, 92.0f}, 40.0f, Hud::kCream, redline::TextAlign::Center, Hud::Face::Deco);
    const int up = g.money + g.craps.riding() - persona(r).bankroll;
    std::string how = std::string(persona(r).is) + (up > persona(r).bankroll / 10 ? ", ahead tonight" : up < -persona(r).bankroll / 2 ? ", nearly cleaned out" : up < -persona(r).bankroll / 10 ? ", behind tonight" : "");
    h.text(how, {x, 128.0f}, 26.0f, Hud::kGold, redline::TextAlign::Center);
    if (m_habits.knows(r))
        h.text(persona(r).hint, {x, 160.0f}, 23.0f, Hud::kCream, redline::TextAlign::Center);
    std::vector<std::pair<std::string, std::string>> k{{"T", "Stand " + std::string(r == Rival::Star || r == Rival::Widow ? "her" : "him") + " a drink, $3"}};
    if (r == Rival::Heir && m_habits.owed > 0)
        k.push_back({"Y", "Pay back " + dollars(m_habits.owed)});
    else if (r == Rival::Heir && g.heard > 0)
        k.push_back({"Y", "Borrow " + dollars(Habits::kLoan)});
    h.keys(k);
    return true;
}

} // namespace deck
