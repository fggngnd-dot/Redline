#include "Company.h"

#include "../Geo.h"
#include "../Hud.h"
#include "../Layout.h"
#include "../Ship.h"
#include "Games.h"
#include "Gestures.h"

#include <redline/Window.h>

#include <algorithm>
#include <cstdio>

namespace deck {
using hall::Thing;
using redline::Key;

namespace {
constexpr glm::vec2 kPitDesk{7.9f, -11.6f}, kBarEnd{6.0f, -15.2f}, kStaffWait{-8.6f, -12.4f};
constexpr float kTurned = 0.35f; // the buzz at which heads turn
constexpr glm::vec3 kDial{0.0f, 2.12f, -19.574f}, kBell{0.0f, 2.98f, -19.36f}, kCounter{-1.4f, 1.1f, -16.9f};
glm::vec2 flat(const glm::vec3& p) { return {p.x, p.z}; }
float toYaw(glm::vec2 d) { return std::atan2(d.x, d.y); }
bool carded(Thing t) { return t == Thing::Roulette || t == Thing::Craps || t == Thing::Blackjack; }
bool atBarNow(const Company::You& y)
{
    return y.at < 0 && !y.below && std::abs(y.feet.x) < 5.3f && y.feet.z < -14.9f && y.feet.z > -16.7f && std::cos(y.yaw) > 0.2f;
}

// Onlookers leave whoever's serving you room at your elbow.
float elbow(int at) { return carded(hall::spots()[size_t(at)].thing) ? 1.30f : 0.95f; }

std::string degreesText(float d)
{
    char s[24];
    std::snprintf(s, sizeof s, d < 3.0f ? "%.2f" : "%.1f", double(d));
    return s;
}
} // namespace

namespace {
// The seed picks how they stand, of the seven captured ways (motion::idle). Two
// of those walk about by 0.7 m, into the table or the next person: not in here.
uint32_t calm(uint32_t& n)
{
    while ((7919u * n / 2u) % 7u % 3u == 0 && (7919u * n / 2u) % 7u)
        ++n;
    return 7919u * n++;
}
} // namespace

Company::Company(uint64_t seed) : m_waves(seed), m_rng(seed)
{
    uint32_t n = 1;
    int slots = 0, tables = 0, bars = 0, thing = -1;
    // Somebody at a table or machine, given in its own frame.
    auto post = [&](const hall::Spot& s, glm::vec2 p, float yaw, Dress d, Stance how, Job job) {
        Body b;
        b.who.at = s.at + yawed(s.yaw) * glm::vec3(p.x, 0, p.y);
        b.who.yaw = b.homeYaw = b.goalYaw = s.yaw + yaw;
        b.who.dress = d;
        b.who.stance = b.manner = how;
        b.who.seed = calm(n);
        b.job = job;
        b.table = thing;
        b.home = b.goal = flat(b.who.at);
        m_bodies.push_back(std::move(b));
    };
    auto deals = [&](Handwork::Post how) { // whoever was posted last
        Body& b = m_bodies.back();
        const hall::Spot& s = hall::spots()[size_t(b.table)];
        const glm::vec3 p = glm::transpose(yawed(s.yaw)) * (b.who.at - s.at);
        b.work = Handwork(how, {p.x, p.z}, b.who.seed);
    };
    for (const hall::Spot& s : hall::spots()) {
        ++thing;
        switch (s.thing) {
        case Thing::Roulette:
            post(s, {0.04f, -0.76f}, 0.0f, Dress::CroupierLady, Stance::Move, Job::Dealer); // in the bay cut for them, by the wheel
            deals(Handwork::Post::Wheel);
            post(s, {1.72f, 0.10f}, -kPi * 0.5f, Dress::SuitNavy, Stance::Move, Job::Regular);
            post(s, {1.15f, 1.06f}, kPi - 0.3f, Dress::LadyWine, Stance::Move, Job::Regular);
            post(s, {-0.95f, 1.06f}, kPi + 0.2f, Dress::DinnerJacket, Stance::Talk, Job::Regular);
            break;
        case Thing::Craps:
            post(s, {0.0f, -1.08f}, 0.0f, Dress::Croupier, Stance::Move, Job::Dealer);
            deals(Handwork::Post::Stick);
            post(s, {1.15f, -1.08f}, 0.0f, Dress::Croupier, Stance::Move, Job::Post);
            deals(Handwork::Post::Base);
            post(s, {1.10f, 1.12f}, kPi, Dress::SuitBrown, Stance::Move, Job::Regular);
            post(s, {1.80f, 1.10f}, kPi + 0.5f, Dress::SuitOld, Stance::Talk, Job::Regular);
            post(s, {-1.35f, 1.12f}, kPi - 0.2f, Dress::LadyTeal, Stance::Move, Job::Regular);
            break;
        case Thing::Blackjack: { // on their stools, where BlackjackTable stands them
            auto stool = [](int i) { return glm::vec2(layout::blackjackSpot(i).x * 1.45f, layout::blackjackSpot(i).y + 0.62f); };
            post(s, {0.0f, -0.80f}, 0.0f, tables ? Dress::CroupierLady : Dress::Croupier, Stance::Move, Job::Dealer);
            deals(Handwork::Post::Cards);
            if (tables++) {
                post(s, stool(1), kPi - 0.6f, Dress::SuitGrey, Stance::Sit, Job::Post);
                post(s, stool(5), kPi + 0.6f, Dress::LadyIvory, Stance::Sit, Job::Post);
            } else
                post(s, stool(1), kPi - 0.6f, Dress::SuitOld, Stance::Sit, Job::Post);
            break;
        }
        case Thing::Slot:
            if (const int k = slots++; k % 6 == 2)
                post(s, {0.0f, 0.62f}, kPi, k % 4 ? Dress::LadyTeal : Dress::SuitBrown, Stance::Move, Job::Post);
            break;
        case Thing::Bar: // its stools stand 1.2 m apart from -1.8
            if (!bars++) {
                post(s, {0.9f, -0.75f}, 0.2f, Dress::Barman, Stance::Serve, Job::Post);
                post(s, {-0.6f, 0.85f}, kPi, Dress::SuitNavy, Stance::Sit, Job::Post);
                post(s, {0.6f, 0.85f}, kPi + 0.4f, Dress::LadyWine, Stance::Sit, Job::Post);
            } else
                post(s, {1.8f, 0.85f}, kPi, Dress::SuitGrey, Stance::Sit, Job::Post);
            break;
        case Thing::Cashier: post(s, {0.0f, -0.55f}, 0.0f, Dress::Croupier, Stance::Serve, Job::Post); break;
        case Thing::CrewDoor: post(s, {-1.0f, 0.62f}, 0.0f, Dress::Guard, Stance::Move, Job::Post); break;
        default: break;
        }
    }
    auto stand = [&](glm::vec2 at, float yaw, Dress d, Job job) {
        Body b;
        b.who.at = {at.x, 0, at.y};
        b.who.yaw = b.homeYaw = b.goalYaw = yaw;
        b.who.dress = d;
        b.who.seed = calm(n);
        b.job = job;
        b.home = b.goal = at;
        m_bodies.push_back(std::move(b));
    };
    stand(kPitDesk, -0.7f, Dress::DinnerJacket, Job::Boss);
    stand(kBarEnd, 0.1f, Dress::CroupierLady, Job::Waitress);
    stand(kStaffWait, 0.9f, Dress::Croupier, Job::Relief);
    constexpr Dress out[] = {Dress::SuitGrey, Dress::LadyIvory, Dress::DinnerJacket, Dress::SuitNavy, Dress::LadyTeal,
                             Dress::SuitBrown, Dress::LadyWine, Dress::SuitOld, Dress::SuitGrey, Dress::LadyIvory};
    const auto& idle = m_floor.idling();
    for (size_t i = 0; i < std::size(out); ++i) { // guests about the room
        for (size_t tries = 0; tries < idle.size(); ++tries) {
            const Floor::Slot& s = idle[(i * 5 + 1 + tries) % idle.size()];
            if (taken(s.at, nullptr))
                continue;
            stand(s.at, s.yaw, out[i], Job::Guest);
            m_bodies.back().rest = 1.0f + 2.3f * float(i);
            break;
        }
    }
    m_rumours = {
        "\"The ball leaves the rim on the high side. Watch which way she leans, then bet.\"",
        "\"The pit never minds a man who drinks. Have a whisky and they look elsewhere.\"",
        "\"There's a pump two decks down can lean this ship. The barman's got a key, if you ask him nicely.\"",
        "\"When the pit boss stands over you, nothing cools off. Get up, and he goes back to his corner.\"",
        "\"He prices the sea, that barman. He doesn't price what goes on below.\"",
        "\"Leave her leaning and the bridge feels it. A few minutes and they pump her straight.\"",
    };
}

Company::Body* Company::find(Job job)
{
    const auto it = std::find_if(m_bodies.begin(), m_bodies.end(), [&](const Body& b) { return b.job == job; });
    return it == m_bodies.end() ? nullptr : &*it;
}

int Company::watching() const
{
    return int(std::count_if(m_bodies.begin(), m_bodies.end(), [](const Body& b) { return b.watching && !b.walking(); }));
}

bool Company::taken(glm::vec2 p, const Body* but, float apart) const
{
    for (const Body& b : m_bodies)
        if (&b != but && (glm::distance(b.goal, p) < apart || (!b.walking() && glm::distance(flat(b.who.at), p) < apart)))
            return true;
    for (const Floor::Disc& d : m_others)
        if (glm::distance(d.at, p) < apart)
            return true;
    return !m_you.below && glm::distance(stage(), p) < 0.85f;
}

bool Company::send(Body& b, glm::vec2 to, float yaw)
{
    std::vector<Floor::Disc> others;
    for (const Body& o : m_bodies)
        if (&o != &b)
            others.push_back({flat(o.who.at), Floor::kApart + 0.08f});
    others.insert(others.end(), m_others.begin(), m_others.end());
    if (!m_you.below)
        others.push_back({stage(), 0.75f});
    const glm::vec2 from = flat(b.who.at);
    std::vector<glm::vec2> way;
    if (!m_floor.route(from, to, others, way))
        return false;
    b.way = std::move(way);
    b.leg = 0;
    b.goal = to;
    b.goalYaw = yaw;
    b.held = 0.0f;
    b.who.stance = Stance::Move;
    return true;
}

bool Company::takeSlot(Body& b, int thing, float beyond, float within)
{
    // The nearest to you that's free, the rail before the row behind it.
    std::vector<std::pair<float, const Floor::Slot*>> open;
    for (const Floor::Slot& s : m_floor.watching(thing))
        if (const float d = glm::distance(s.at, stage()); d >= beyond && d < within && !taken(s.at, &b))
            open.push_back({d + (b.job == Job::Guest ? 0.9f * float(s.row) : 0.0f), &s});
    std::sort(open.begin(), open.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    for (size_t i = 0; i < std::min<size_t>(open.size(), 8); ++i)
        if (send(b, open[i].second->at, open[i].second->yaw))
            return true;
    return false;
}

bool Company::wander(Body& b)
{
    b.watching = false;
    b.stake = 0;
    b.rest = m_rng.range(6.0f, 20.0f);
    for (int tries = 0; tries < 6; ++tries) {
        const int thing = int(m_rng.below(uint32_t(hall::spots().size())));
        const bool table = m_rng.unit() < 0.4f && thing != m_you.at && !m_floor.watching(thing).empty();
        const auto& from = table ? m_floor.watching(thing) : m_floor.idling();
        const Floor::Slot& s = from[m_rng.below(uint32_t(from.size()))];
        if (glm::distance(s.at, flat(b.who.at)) > 1.5f && !taken(s.at, &b, 0.66f) && send(b, s.at, s.yaw))
            return true;
    }
    return false;
}

// Whoever's nearest steps aside, or the next if they're hemmed in themselves.
void Company::makeWay(glm::vec2 round)
{
    std::vector<Body*> near;
    for (Body& o : m_bodies)
        if ((o.job == Job::Guest || o.job == Job::Regular) && !o.walking() && glm::distance(o.goal, round) < 2.6f)
            near.push_back(&o);
    std::sort(near.begin(), near.end(), [&](const Body* x, const Body* y) { return glm::distance(x->goal, round) < glm::distance(y->goal, round); });
    for (Body* o : near)
        if (wander(*o))
            return;
}

void Company::walk(Body& b, float dt)
{
    Person& w = b.who;
    auto turn = [&](float want, float rate) { w.yaw += std::clamp(std::remainder(want - w.yaw, kTau), -dt * rate, dt * rate); };
    if (!b.walking()) {
        w.speed = std::max(0.0f, w.speed - dt * 4.0f);
        if (!b.seated())
            turn(b.goalYaw, 2.6f);
        if (w.speed <= 0.0f && glm::distance(b.goal, b.home) < 0.05f)
            w.stance = b.manner;
        return;
    }
    const glm::vec2 at = flat(w.at), d = b.way[b.leg] - at;
    const float far = glm::length(d);
    if (far < (b.leg + 1 < b.way.size() ? 0.12f : 0.03f)) {
        if (b.leg++ > 0) // the first is only where they're standing
            b.tries = 0;
        return;
    }
    glm::vec2 way = d / far;
    float left = far;
    for (size_t k = b.leg + 1; k < b.way.size(); ++k)
        left += glm::distance(b.way[k], b.way[k - 1]);
    // Two people meeting each step to their right; nobody pushes past anybody.
    float aside = 0.0f;
    for (const Body& o : m_bodies)
        if (&o != &b && o.walking()) {
            const glm::vec2 to = flat(o.who.at) - at;
            if (const float l = glm::length(to); l < 1.5f && glm::dot(to, way) > 0.5f * l)
                aside = std::max(aside, 1.5f - l);
        }
    if (aside > 0.0f && far > 0.5f) {
        const glm::vec2 veer = glm::normalize(way + 0.75f * aside * glm::vec2(-way.y, way.x));
        if (m_floor.clear(at + veer * 0.35f, Floor::kBody + 0.03f))
            way = veer;
    }
    auto meets = [&](glm::vec2 o, float reach) {
        const glm::vec2 to = o - at;
        const float l = glm::length(to);
        return l < reach && glm::dot(to, way) > 0.05f * l;
    };
    bool blocked = !m_you.below && meets(stage(), 0.62f);
    for (const Body& o : m_bodies)
        blocked = blocked || (&o != &b && meets(flat(o.who.at), o.walking() ? 0.57f : 0.52f));
    const float off = std::abs(std::remainder(toYaw(way) - w.yaw, kTau));
    const float pace = std::min({1.15f, w.speed + dt * 1.8f, 0.25f + 1.3f * left}) * (off > 1.3f ? 0.0f : 1.0f - 0.45f * off);
    turn(toYaw(way), 4.5f);
    const float go = std::min(far, pace * dt);
    // A veer may have left a corner between here and there: find the way again.
    const bool corner = glm::distance(at, b.goal) > 0.6f && m_floor.clear(at, 0.22f) && !m_floor.clear(at + way * std::max(go, 0.01f), 0.22f);
    if (corner && b.held < 0.3f)
        b.held = 2.0f;
    if (blocked || corner) {
        w.speed = 0.0f;
        b.held += dt;
        if (b.held < 0.5f + 0.13f * float(w.seed / 7919u % 11)) // not both at once
            return;
        b.held = 0.0f;
        if (send(b, b.goal, b.goalYaw) && ++b.tries < 4)
            return;
        b.tries = 0;
        if (b.job == Job::Guest || b.job == Job::Regular) { // never mind, then: here will do
            b.way.clear();
            b.leg = 0;
            b.goal = at;
            b.goalYaw = w.yaw;
            b.rest = m_rng.range(2.0f, 5.0f);
            b.watching = b.watching && glm::distance(at, stage()) < 2.4f;
        } else if (b.job == Job::Boss || b.job == Job::Waitress) { // no getting through; back, when there's a way
            b.way.clear();
            b.leg = 0;
            b.goal = at;
            b.goalYaw = w.yaw;
            const bool close = b.job == Job::Waitress && b.watching && m_offer < 0.0f && m_you.at >= 0 && glm::distance(at, stage()) < 2.1f;
            b.restake = 2.0f;
            if (close) // near enough to hold the tray out from here
                b.goalYaw = toYaw(stage() - at);
            else {
                b.watching = false;
                if (b.job == Job::Waitress) { // she waits there for somebody to move, not back at the bar
                    m_offer = -1.0f;
                    m_drinkWait = 1.0f;
                    b.restake = 15.0f;
                }
            }
        }
        return;
    }
    b.held = std::max(0.0f, b.held - dt);
    if (go > 0.0f)
        w.walk(go, pace);
    w.speed = pace;
    w.at += glm::vec3(way.x, 0, way.y) * go;
}

void Company::act(Body& b, float dt)
{
    Person& w = b.who;
    // What the arms ought to be doing now, and how far along they are.
    auto want = b.job == Job::Boss && !b.walking() ? gesture::behind : b.watching && b.job == Job::Guest && !b.walking() ? gesture::watch : nullptr;
    if (carrying(b))
        want = m_offer > 0.0f && !b.walking() ? gesture::offer : gesture::carry;
    const bool working = b.work.post() != Handwork::Post::None && !b.walking() && glm::distance(flat(w.at), b.home) < 0.06f && std::abs(std::remainder(b.homeYaw - w.yaw, kTau)) < 0.15f;
    if (working) {
        b.work.step(dt, m_you.at >= 0 && m_you.at == b.table);
        want = gesture::work;
    }
    if (b.cue > 0.0f)
        b.cue -= dt;
    else if (b.react) {
        b.acting -= dt;
        if (b.acting <= 0.0f || b.walking())
            b.react = nullptr;
        else
            want = b.react;
    }
    if (b.job == Job::Waitress && want) { // the glass stays in her hand between the two
        w.act = want;
        w.how = std::min(1.0f, w.how + dt * 4.0f);
    } else if (w.act == want)
        w.how = want ? std::min(1.0f, w.how + dt * 4.5f) : 0.0f;
    else if ((w.how -= dt * 5.0f) <= 0.0f) {
        w.how = 0.0f;
        w.act = want;
    }
    using redline::anim::Grip;
    if (w.act == gesture::work)
        w.hands = b.work.grips();
    else if (w.act == gesture::clap)
        w.hands.set(Grip::Open, Grip::Open);
    else if (w.act == gesture::cheer)
        w.hands.set(Grip::Fist, Grip::Fist);
    else // flat under the tray, or loose
        w.hands.set(Grip::Relaxed, w.act == gesture::carry || w.act == gesture::offer ? Grip::Open : Grip::Relaxed);
    if (w.act != gesture::work)
        w.hands.step(dt);
    // Heads turn when you go by, if you're worth it.
    float look = 0.0f, bow = b.job == Job::Boss && b.watching ? 0.18f : 0.0f;
    const glm::vec2 to = stage() - flat(w.at);
    const float near = glm::length(to);
    if (!m_you.below && !working && !b.walking() && near < 4.5f && near > 0.3f && (std::abs(m_regard.buzz()) > kTurned || (b.job == Job::Boss && b.watching))) {
        const float a = std::remainder(toYaw(to) - w.yaw, kTau);
        if (std::abs(a) < 1.3f && (m_you.at < 0 || std::fmod(m_seated + float(w.seed / 7919u % 13), 9.0f) < 2.5f)) // from the wheel to you and back
        {
            look = 0.8f * a;
            bow = std::clamp(0.12f + std::atan2(1.60f - m_you.eye.y, near), 0.0f, 0.45f); // down to your eyes
        }
    }
    w.nod += (bow - w.nod) * std::min(1.0f, dt * 3.5f);
    w.glance += (look - w.glance) * std::min(1.0f, dt * 3.5f);
}

void Company::hear(int gain, Night& night)
{
    if (m_you.at < 0 || gain == 0)
        return;
    using M = Regard::Moment;
    m_since = 0.0f;
    const bool was = m_regard.shunned();
    const M m = m_regard.result(gain, night.tableMax());
    int n = 0;
    for (Body& b : m_bodies) {
        const bool with = b.job != Job::Boss && b.job != Job::Waitress && (b.watching || (b.job == Job::Regular && b.table == m_you.at));
        if (!with || b.walking())
            continue;
        ++n;
        if (gain > 0) {
            b.stake = std::min(b.stake * 2, 400);
            if (m == M::Win && m_rng.unit() < 0.4f)
                continue;
            b.react = m == M::BigWin || (m == M::GoodWin && m_rng.unit() < 0.35f) ? gesture::cheer : gesture::clap;
            b.acting = m_rng.range(1.2f, 2.0f) + (m == M::BigWin ? 1.8f : m == M::GoodWin ? 0.7f : 0.0f);
        } else {
            b.stake = 0;
            b.restake = m_rng.range(2.0f, 5.0f);
            if (m_rng.unit() < 0.35f)
                continue;
            b.react = gesture::groan;
            b.acting = m_rng.range(1.0f, 1.8f);
        }
        b.cue = m_rng.range(0.05f, 0.65f);
    }
    if (gain > 0 && n >= 2) { // no recording of a disappointed crowd, so losses are quiet
        const glm::vec3 at = hall::spots()[size_t(m_you.at)].at + glm::vec3(0, 1.5f, 0);
        const float loud = std::min(1.0f, 0.35f + 0.07f * float(n));
        night.sound(m == M::Win ? "crowd/cheer_small" : "crowd/cheer_happy", at, loud);
        if (m == M::BigWin)
            night.sound("crowd/applause", at, loud);
    }
    if (!was && m_regard.shunned() && night.noteFor <= 0.0f)
        night.say("People have started to find somewhere else to stand.", 5.0f);
}

void Company::crowd(float dt, Night& night)
{
    m_since += dt;
    const int at = m_you.at;
    if (at >= 0) {
        m_seated += dt;
        m_away = 0.0f;
        if (m_wasAt < 0) { // you've just sat down
            m_seated = 0.0f;
            for (Body& b : m_bodies) // make room
                if ((b.job == Job::Regular || b.job == Job::Guest) && glm::distance(b.goal, stage()) < elbow(at) && !takeSlot(b, at, elbow(at)))
                    wander(b);
            if (m_lastTable >= 0 && m_lastTable != at && night.noteFor <= 0.0f) {
                if (m_regard.buzz() > 0.5f)
                    night.say("\"So you're the one they were shouting about over there.\"", 5.0f);
                else if (m_regard.shunned())
                    night.say("The talk stops when you sit down. They've heard about you here.", 5.0f);
            }
            m_lastTable = at;
        }
    } else
        m_away += dt;
    m_wasAt = at;
    for (Body& b : m_bodies) // they put their money where yours is
        if (b.watching && b.job == Job::Guest && !b.walking() && b.stake == 0 && (b.restake -= dt) <= 0.0f) {
            constexpr int put[] = {5, 10, 25, 25, 50};
            b.stake = put[m_rng.below(5)];
        }
    if ((m_think -= dt) > 0.0f)
        return;
    m_think = 0.45f;

    const int have = int(std::count_if(m_bodies.begin(), m_bodies.end(), [](const Body& b) { return b.watching && b.job == Job::Guest; }));
    const int want = at < 0 ? (m_away < 4.0f ? have : 0) : m_regard.onlookers(carded(hall::spots()[size_t(at)].thing) ? 8 : 4);
    if (at >= 0)
        for (Body& b : m_bodies) // you've moved, and they come along
            if (b.watching && b.job == Job::Guest && b.table != at) {
                if (takeSlot(b, at, elbow(at)))
                    b.table = at;
                else
                    wander(b);
                break;
            }
    if (want > have) {
        Body* best = nullptr;
        float near = 1e9f;
        for (Body& b : m_bodies)
            if (const float d = glm::distance(flat(b.who.at), stage()); b.job == Job::Guest && !b.watching && d < near) {
                near = d;
                best = &b;
            }
        if (best && takeSlot(*best, at, elbow(at))) {
            best->watching = true;
            best->table = at;
            best->stake = 0;
            best->restake = 1.5f;
        }
    } else if (want < have) {
        for (auto b = m_bodies.rbegin(); b != m_bodies.rend(); ++b)
            if (b->watching && b->job == Job::Guest && !b->react) {
                wander(*b);
                break;
            }
    }
    if (at >= 0 && m_regard.shunned())
        for (Body& b : m_bodies)
            if (b.job == Job::Regular && b.table == at && !b.walking() && glm::distance(b.goal, b.home) < 0.05f) {
                wander(b);
                b.rest = m_rng.range(35.0f, 60.0f);
                break;
            }
    for (Body& b : m_bodies) { // one at a time
        if (b.walking() || b.watching || b.rest > 0.0f)
            continue;
        if (b.job == Job::Guest) {
            wander(b);
            break;
        }
        if (b.job == Job::Regular && glm::distance(b.goal, b.home) > 0.05f) {
            if ((b.table == at && (m_regard.shunned() || glm::distance(b.home, stage()) < elbow(at))) || taken(b.home, &b) || !send(b, b.home, b.homeYaw))
                b.rest = 6.0f;
            break;
        }
    }
}

void Company::house(float dt, Night& night, const redline::Window* window)
{
    const int at = m_you.at;
    for (Body& b : m_bodies)
        if ((b.job == Job::Boss || b.job == Job::Waitress) && !b.watching && !b.walking() && glm::distance(b.goal, b.home) > 0.05f && (b.restake -= dt) <= 0.0f) {
            b.restake = 3.0f;
            send(b, b.home, b.homeYaw);
        }
    if (Body* boss = find(Job::Boss)) {
        const bool wants = at >= 0 && (night.heat > 55.0f || (m_regard.buzz() > 0.72f && m_regard.streak() >= 3));
        m_bossFor = wants ? 12.0f : (at < 0 ? std::min(m_bossFor, 2.0f) : m_bossFor) - dt;
        if (wants && (!boss->watching || boss->table != at) && takeSlot(*boss, at, carded(hall::spots()[size_t(at)].thing) ? 1.25f : 1.60f)) {
            boss->watching = true;
            boss->table = at;
        } else if (boss->watching && m_bossFor <= 0.0f && send(*boss, boss->home, boss->homeYaw))
            boss->watching = false;
        if (boss->watching && !boss->walking() && at >= 0) {
            if (boss->rest <= 0.0f && night.noteFor <= 0.0f) {
                boss->rest = 150.0f;
                night.say("The pit boss has come over to watch. Nothing cools off while he's here.", 5.0f);
            }
            if (night.heat > 0.0f) // Aboard lets it fade by as much
                night.heat = std::min(99.0f, night.heat + 0.12f * dt);
        }
    }
    // Drinks on the house: a guest with money down is worth a whisky.
    if (Body* girl = find(Job::Waitress)) {
        if (at >= 0 && (m_since < 30.0f || m_owed))
            m_drinkWait -= dt * (1.0f + 1.5f * std::max(0.0f, m_regard.buzz()));
        if (!girl->watching && !girl->walking() && at >= 0 && m_drinkWait <= 0.0f && night.drunk < 0.55f) {
            m_owed = true;
            if (takeSlot(*girl, at, 0.90f, 2.1f)) {
                girl->watching = true;
                girl->goalYaw = toYaw(stage() - girl->goal);
            } else { // no way through: whoever's nearest you steps aside for her
                m_drinkWait = 2.0f;
                makeWay(stage());
                if (const glm::vec2 from = flat(girl->who.at); glm::distance(from, stage()) > 5.0f) { // and she sets off meanwhile
                    std::vector<glm::vec2> edge;
                    for (int k = 0; k < 16; ++k)
                        for (float r : {2.7f, 3.4f}) {
                            const glm::vec2 p = stage() + r * glm::vec2(std::sin(float(k) * kTau / 16.0f), std::cos(float(k) * kTau / 16.0f));
                            if (m_floor.clear(p, Floor::kBody + 0.05f) && !taken(p, girl, 0.8f))
                                edge.push_back(p);
                        }
                    std::sort(edge.begin(), edge.end(), [&](glm::vec2 x, glm::vec2 y) { return glm::distance(x, from) < glm::distance(y, from); });
                    for (size_t k = 0; k < std::min<size_t>(edge.size(), 4); ++k)
                        if (send(*girl, edge[k], toYaw(stage() - edge[k]))) {
                            girl->restake = 15.0f;
                            break;
                        }
                }
            }
        }
        if (girl->watching && !girl->walking()) {
            if (m_offer < 0.0f)
                m_offer = 14.0f;
            m_offer -= dt;
            const bool took = at >= 0 && window && window->wasKeyPressed(Key::T);
            if (took) {
                night.drunk = std::min(1.0f, night.drunk + 0.22f);
                night.heat = std::max(0.0f, night.heat - 14.0f);
                night.sound("room/glass_clink", {girl->goal.x, 1.2f, girl->goal.y});
                night.say("Whisky, on the house. The pit likes a guest who drinks.");
            }
            if (took || m_offer <= 0.0f || at < 0) {
                m_offer = 0.0f;
                if (took || at < 0)
                    m_drinkWait = 0.0f;
                if ((m_drinkWait -= dt) > 0.0f)
                    ; // somebody's moving for her
                else if (!send(*girl, girl->home, girl->homeYaw)) {
                    m_drinkWait = 1.0f;
                    makeWay(flat(girl->who.at));
                } else {
                    m_offer = -1.0f;
                    m_drinkWait = m_rng.range(110.0f, 170.0f);
                    m_owed = false;
                    girl->watching = false;
                }
            }
        }
    }
    m_swapWait -= dt;
    if (m_showing > 0.0f)
        m_showing = std::max(0.0f, m_showing - dt);
    swapDealer(night);
}

// The house has one more superstition than its guests: a lucky table gets a new dealer.
void Company::swapDealer(Night& night)
{
    if (m_swap == 0) {
        Body* fresh = find(Job::Relief);
        const int at = m_you.at;
        if (!fresh || at < 0 || m_swapWait > 0.0f || m_regard.streak() < 4 || m_regard.buzz() < 0.55f || !carded(hall::spots()[size_t(at)].thing) || fresh->walking()) {
            if (fresh && !fresh->walking() && glm::distance(fresh->goal, fresh->home) > 0.05f) // called off
                send(*fresh, fresh->home, fresh->homeYaw);
            return;
        }
        const auto old = std::find_if(m_bodies.begin(), m_bodies.end(), [&](const Body& b) { return b.job == Job::Dealer && b.table == at; });
        if (old == m_bodies.end())
            return;
        const hall::Spot& s = hall::spots()[size_t(at)];
        constexpr glm::vec2 sides[] = {{0.0f, -0.75f}, {0.6f, -0.45f}, {-0.6f, -0.45f}, {0.75f, 0.0f}, {-0.75f, 0.0f}};
        for (; m_swapSide < int(std::size(sides)); ++m_swapSide) {
            const glm::vec2 by = sides[m_swapSide];
            const glm::vec2 p = old->home + flat(yawed(s.yaw) * glm::vec3(by.x, 0, by.y));
            if (m_floor.clear(p) && !taken(p, fresh) && send(*fresh, p, toYaw(old->home - p))) {
                m_swapping = int(old - m_bodies.begin());
                m_swap = 1;
                return;
            }
        }
        m_swapSide = 0;
        m_swapWait = 20.0f;
        return;
    }
    Body& fresh = *find(Job::Relief);
    Body& old = m_bodies[size_t(m_swapping)];
    if (m_swap == 1 && !fresh.walking()) {
        if (m_showing < 0.0f) {
            m_showing = old.work.post() == Handwork::Post::Stick ? 0.1f : 1.45f;
            old.work.showEmpty();
        }
        if (m_showing > 0.0f)
            return;
        m_showing = -1.0f;
        if (send(old, fresh.home, fresh.homeYaw)) {
            m_swap = 2;
            if (m_you.at == old.table && night.noteFor <= 0.0f)
                night.say("The dealer shows both hands empty and walks. The pit would like your luck to change.", 6.0f);
        } else { // the relief's in the way: wait on another side
            ++m_swapSide;
            m_swap = 0;
        }
    } else if (m_swap == 2 && !fresh.walking() && glm::distance(flat(old.who.at), old.home) > 0.9f) {
        if (send(fresh, old.home, old.homeYaw))
            m_swap = 3;
    } else if (m_swap == 3 && !fresh.walking() && !old.walking()) {
        std::swap(fresh.home, old.home);
        std::swap(fresh.homeYaw, old.homeYaw);
        std::swap(fresh.table, old.table);
        std::swap(fresh.job, old.job);
        std::swap(fresh.manner, old.manner);
        std::swap(fresh.work, old.work);
        m_swap = m_swapSide = 0;
        m_swapWait = 240.0f;
    }
}

void Company::bar(float dt, const Ship& ship, const redline::Window* window, Night& night)
{
    m_roll += (ship.roll() - m_roll) * std::min(1.0f, dt * 3.0f);
    const int bell = int(std::floor(night.hour * 2.0f + 1e-4f));
    if (m_bell >= 0 && bell == m_bell + 1)
        night.sound("ship/bell", kBell, 0.9f);
    m_bell = bell;
    using News = WaveBook::News;
    const int riding = m_waves.riding();
    const News news = m_waves.step(night.hour, ship.sea(), ship.roll(), ship.ballast());
    if (news == News::Closed && riding > 0)
        night.say("The barman turns the red hands back to nought. From now to the bell.", 5.0f);
    else if (news == News::Refunded && m_waves.paid() > 0) {
        night.cash += m_waves.paid();
        night.say("\"You weren't here for the bell, sir.\" The barman hands back your " + dollars(m_waves.paid()) + ".", 6.0f);
    } else if (news == News::Settled && m_waves.staked() > 0) {
        const int paid = m_waves.paid(), staked = m_waves.staked();
        night.collect(paid, staked);
        std::string line = "The bell. She leaned " + degreesText(m_waves.reached()) + " degrees. ";
        line += paid > 0 ? "The barman pays you " + dollars(paid) + "." : "The barman keeps your " + dollars(staked) + ".";
        if (m_waves.smelled()) {
            night.heat = std::min(99.0f, night.heat + 14.0f);
            line += " \"Funny sort of wave, sir.\" He shuts the book.";
        } else if (paid > staked)
            night.sound("chips/pile_push", kCounter);
        night.say(line, 7.0f);
    }
    m_atBar = atBarNow(m_you);
    if (!window)
        return;
    if (!m_atBar) {
        m_book = false;
        return;
    }
    if (window->wasKeyPressed(Key::B) && m_waves.ready())
        m_book = !m_book;
    if (window->wasKeyPressed(Key::G)) {
        if (!night.pay(3))
            night.say("You haven't the price of a drink.");
        else {
            night.sound("room/glass_toast", {-0.5f, 1.1f, -16.9f});
            std::string line = m_rumours[m_rumour++ % m_rumours.size()];
            if (night.drunk > 0.5f) { // yours is loose too
                night.heat = std::min(99.0f, night.heat + 5.0f);
                line += " And you say more than you meant to.";
            }
            night.say(line, 8.0f);
        }
    }
    if (!m_book)
        return;
    if (const float s = window->scrollDelta(); s != 0.0f)
        night.chip = std::clamp(night.chip + (s > 0 ? 1 : -1), 0, layout::kDenoms - 1);
    constexpr Key num[] = {Key::Num1, Key::Num2, Key::Num3};
    for (int i = 0; i < 3; ++i)
        if (window->wasKeyPressed(num[i])) {
            const int amount = layout::kDenom[night.chip];
            if (const std::string no = m_waves.refuses(i, amount); !no.empty())
                night.say(no);
            else if (night.pay(amount)) {
                m_waves.bet(i, amount);
                night.sound("chips/single", kCounter);
            }
        }
}

void Company::update(float dt, const You& you, const Ship& ship, const redline::Window* window, Night& night)
{
    m_you = you;
    if (you.feet.x > hall::kHalfX + 0.2f) { // out on deck, at the pool table: nobody in here can see you
        m_you.at = -1;
        m_you.below = true;
    }
    const int won = night.won - m_won, lost = night.lost - m_lost;
    if (won > 0 || lost > 0)
        hear(won - lost, night);
    m_regard.step(dt, m_you.at >= 0);
    crowd(dt, night);
    house(dt, night, window);
    bar(dt, ship, window, night);
    m_won = night.won; // the barman's money isn't the table's
    m_lost = night.lost;
    for (Body& b : m_bodies) {
        b.rest -= dt;
        walk(b, dt);
        act(b, dt);
    }
}

void Company::listen(const std::vector<Cue>& cues)
{
    for (const Cue& c : cues)
        for (Body& b : m_bodies)
            if (b.work.post() != Handwork::Post::None && b.table >= 0) {
                const hall::Spot& s = hall::spots()[size_t(b.table)];
                b.work.listen(c.sound, glm::transpose(yawed(s.yaw)) * (c.at - s.at));
            }
}

void Company::draw(const Stage& s, const People& people, const Kit& kit, const Props& props, const glm::vec3& eye, float seconds, const glm::vec3& down) const
{
    const glm::vec2 you = flat(glm::transpose(s.turn) * (eye - s.at));
    int backing = 0;
    for (const Body& b : m_bodies) {
        if (glm::distance(flat(b.who.at), you) < (m_you.at >= 0 ? 0.85f : 0.42f)) // you've taken their place, or they'd fill your view
            continue;
        if (b.who.act == gesture::work) {
            const glm::vec3 up = -glm::normalize(down);
            const glm::quat upright = glm::normalize(glm::quat(1.0f + up.y, glm::cross(glm::vec3(0, 1, 0), up))), face = glm::angleAxis(b.who.yaw, glm::vec3(0, 1, 0));
            const glm::quat table = glm::angleAxis(b.homeYaw, glm::vec3(0, 1, 0)); // dealers face straight across theirs
            gesture::Work work{&b.work, people.height(b.who.dress) / 1.78f, glm::inverse(upright * face) * table};
            Person p = b.who;
            p.wrist = work.wrist;
            gesture::working = &work;
            people.draw(s, p, eye, seconds, down);
            gesture::working = nullptr;
            if (b.work.post() == Handwork::Post::Stick && p.how > 0.5f) {
                if (!m_stick) { // whangee cane, bent over at the working end; the tip at the origin, the butt along +z
                    Geo g;
                    const Skin cane = deck::cloth(look().lacquer, {0.62f, 0.43f, 0.20f});
                    g.bar({{-0.075f, 0, -0.012f}, {-0.045f, 0, -0.012f}, {-0.016f, 0, -0.004f}, {-0.003f, 0, 0.022f}, {0, 0, 0.07f}, {0, 0, 1.10f}}, 0.0075f, cane, 12);
                    for (int k = 0; k < 14; ++k)
                        g.bar({{0, 0, 0.10f + 0.070f * float(k)}, {0, 0, 0.104f + 0.070f * float(k)}}, 0.0088f, cane, 12);
                    m_stick = std::make_unique<redline::Mesh>(g.data());
                }
                const hall::Spot& t = hall::spots()[size_t(b.table)];
                const glm::vec3 z = glm::normalize(b.work.side(1).at - b.work.tip()), x = glm::normalize(glm::cross(glm::vec3(0, 1, 0), z));
                s.put(m_stick.get(), t.at + yawed(t.yaw) * b.work.tip(), yawed(t.yaw) * glm::mat3(x, glm::cross(z, x), z));
            }
        } else
            people.draw(s, b.who, eye, seconds, down);
        if (carrying(b)) {
            if (!m_tray) { // a little silver salver, on her fingertips
                Geo g;
                g.turned({0, 0, 0}, {{0.0f, 0.0f}, {0.095f, 0.0f}, {0.122f, 0.012f}, {0.130f, 0.014f}, {0.130f, 0.017f}, {0.120f, 0.016f}, {0.095f, 0.005f}, {0.0f, 0.005f}}, metal({0.90f, 0.89f, 0.86f}, 0.42f), 40);
                m_tray = std::make_unique<redline::Mesh>(g.data());
            }
            const glm::vec3 tray = b.who.hand + yawed(b.who.yaw) * glm::vec3(0.015f, 0.038f, 0.085f);
            s.put(m_tray.get(), tray);
            putKit(s, kit, "whisky_glass", tray + glm::vec3(0, 0.005f, 0));
        }
        // What they've put down beside your bet.
        if (!b.watching || b.job != Job::Guest || b.stake <= 0 || b.walking() || m_you.at < 0)
            continue;
        const hall::Spot& t = hall::spots()[size_t(m_you.at)];
        const glm::mat3 turn = yawed(t.yaw);
        if (t.thing == Thing::Roulette && backing < 6) // along the apron, clear of the layout
            props.stack(s, t.at + turn * glm::vec3(1.06f - 0.17f * float(backing++), layout::kRouletteFelt + 0.002f, 0.533f), turn, b.stake);
        else if (t.thing == Thing::Blackjack && backing < 2) { // back bets, either side of yours
            const glm::vec2 spot = layout::blackjackSpot(3) + glm::vec2(backing++ ? 0.10f : -0.10f, 0.07f);
            props.stack(s, t.at + turn * glm::vec3(spot.x, layout::kBlackjackFelt + 0.002f, spot.y), turn, b.stake);
        }
    }
    // The clinometer over the bar, its red drag hands, and the bell.
    if (!m_bellMesh) {
        for (auto& hand : m_hands) {
            Geo g;
            g.block({-0.0028f, -0.158f, 0.0466f}, {0.0028f, -0.02f, 0.0486f}, 0.0004f, {{0.62f, 0.03f, 0.02f}});
            hand = std::make_unique<redline::Mesh>(g.data());
        }
        Geo g; // hangs from the origin
        g.turned({0, -0.25f, 0}, {{0.0f, 0.02f}, {0.106f, 0.0f}, {0.128f, 0.0f}, {0.118f, 0.025f}, {0.092f, 0.06f}, {0.080f, 0.12f}, {0.072f, 0.17f}, {0.045f, 0.20f}, {0.0f, 0.21f}},
                 finish::brass(), 40);
        g.turned({0, -0.045f, 0}, {{0.0f, 0.0f}, {0.016f, 0.005f}, {0.016f, 0.04f}, {0.0f, 0.046f}}, finish::brass(), 16);
        g.bar({{0, -0.24f, 0}, {0, -0.29f, 0}}, 0.012f, finish::oldBrass(), 10);
        m_bellMesh = std::make_unique<redline::Mesh>(g.data());
        Geo a;
        a.bar({{0, 0, -0.215f}, {0, 0, 0.012f}}, 0.010f, finish::brass(), 10);
        a.block({-0.035f, -0.05f, -0.222f}, {0.035f, 0.05f, -0.212f}, 0.003f, finish::brass());
        m_bracket = std::make_unique<redline::Mesh>(a.data());
    }
    auto about = [](float a) { return glm::mat3(glm::rotate(glm::mat4(1.0f), a, glm::vec3(0, 0, 1))); };
    putKit(s, kit, "clinometer_face", kDial);
    putKit(s, kit, "clinometer_needle", kDial, about(m_roll));
    s.put(m_hands[0].get(), kDial, about(radians(m_waves.starboard())));
    s.put(m_hands[1].get(), kDial, about(-radians(m_waves.port())));
    s.put(m_bracket.get(), kBell);
    s.put(m_bellMesh.get(), kBell, about(m_roll));
}

void Company::hud(Hud& h, const Night& night) const
{
    if (m_you.at >= 0) {
        if (m_offer > 0.0f) {
            h.panel({60.0f, 372.0f}, {36.0f, 36.0f});
            h.text("T", {78.0f, 398.0f}, 24.0f, Hud::kGold, redline::TextAlign::Center);
            h.text("Take the whisky, on the house", {110.0f, 398.0f}, 24.0f, Hud::kCream);
        }
        if (const int n = watching(); n > 0) {
            h.panel({60.0f, 322.0f}, {36.0f, 36.0f});
            h.text("Q", {78.0f, 348.0f}, 24.0f, Hud::kGold, redline::TextAlign::Center);
            h.text(n == 1 ? "Look round: somebody's watching" : "Look round: " + std::to_string(n) + " watching", {110.0f, 348.0f}, 24.0f, Hud::kCream);
        }
        return;
    }
    if (!m_atBar && !m_book)
        return;
    if (!m_book) {
        h.text("[B]  Bet on the waves        [G]  Stand your neighbour a drink, $3", {h.width() * 0.5f, 985.0f}, 24.0f, Hud::kCream, redline::TextAlign::Center);
        return;
    }
    const float x = h.width() - 700.0f, y = 210.0f, mid = x + 280.0f;
    const auto centre = redline::TextAlign::Center;
    h.panel({x, y}, {560.0f, 372.0f});
    h.text("How far will she lean?", {mid, y + 52.0f}, 38.0f, Hud::kGold, centre, Hud::Face::Deco);
    const bool counting = m_waves.stage() == WaveBook::Stage::Counting;
    const float into = night.hour * 2.0f - std::floor(night.hour * 2.0f);
    const int minutes = std::max(1, int(std::ceil((counting ? 1.0f - into : 0.5f - into) * 30.0f)));
    const std::string when = std::to_string(minutes) + (minutes == 1 ? " minute" : " minutes");
    h.text(m_waves.stage() == WaveBook::Stage::Shut ? "The book is shut" : counting ? "Counting now. The bell goes in " + when : "Bets for " + when + ", then he counts to the bell",
           {mid, y + 88.0f}, 22.0f, Hud::kCream, centre);
    float row = y + 142.0f;
    for (size_t i = 0; i < 3; ++i, row += 50.0f) {
        const WaveBook::Mark& m = m_waves.marks()[i];
        const bool there = counting && std::max(m_waves.port(), m_waves.starboard()) >= m.degrees;
        h.panel({x + 28.0f, row - 27.0f}, {36.0f, 36.0f});
        h.text(std::to_string(i + 1), {x + 46.0f, row}, 24.0f, Hud::kGold, centre);
        h.text(degreesText(m.degrees) + " degrees or more", {x + 82.0f, row}, 25.0f, there ? Hud::kGreen : Hud::kCream);
        h.text(m.pays == m.to ? "evens" : std::to_string(m.pays) + " to " + std::to_string(m.to), {x + 418.0f, row}, 25.0f, Hud::kGold, redline::TextAlign::Right);
        if (m.bet)
            h.text(dollars(m.bet), {x + 532.0f, row}, 25.0f, Hud::kGreen, redline::TextAlign::Right);
    }
    h.text(counting ? "Red hands: port " + degreesText(m_waves.port()) + ", starboard " + degreesText(m_waves.starboard()) : "The dial behind him shows how she's rolling now",
           {mid, y + 306.0f}, 22.0f, Hud::kCream, centre);
    h.text("1 to 3 bet your chip   Wheel changes chip   B close", {mid, y + 344.0f}, 21.0f, Hud::kCream.withAlpha(0.75f), centre);
    h.chips(night.chip, night.cash);
}

} // namespace deck
