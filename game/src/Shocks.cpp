// Shocking events and greet/antagonize (perf/feel step 10): PedestrianSystem's
// side of ShockingEvents.h. People notice what happens around them and react
// in their own way; the player can greet or needle the person in front.

#include "AmbientScene.h"
#include "Pedestrians.h"
#include "Random.h"
#include "Streets.h"
#include "timetravel/Era.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <glm/geometric.hpp>

namespace sandbox {

using motion::Activity;

namespace {

float yawToward(glm::vec2 d) { return std::atan2(d.x, d.y); }
glm::vec2 flat(const glm::vec3& v) { return {v.x, v.z}; }

bool onFootCalm(Pedestrian::State s)
{
    using S = Pedestrian::State;
    return s == S::Walking || s == S::Crossing || s == S::WaitingToCross || s == S::Idle;
}

// What sort of person they are, from their seed (fixed for life).
bool nervous(const Pedestrian& p) { return (p.seed >> 13) % 5u == 0u; }
bool nosy(const Pedestrian& p) { return (p.seed >> 17) % 4u == 0u; }
// The same split as FightSystem::temper: 0 coward, 1 average, 2 hothead, 3 trained.
int temperOf(const Pedestrian& p)
{
    const uint32_t r = uint32_t((p.seed >> 11) % 100u);
    return r < 38 ? 0 : r < 70 ? 1 : r < 91 ? 2 : 3;
}

const char* pickLine(const char* const* lines, int count, Random& rng)
{
    int n = 0;
    while (n < count && lines[n])
        ++n;
    return n ? lines[rng.range(0, n - 1)] : nullptr;
}

} // namespace

uint32_t PedestrianSystem::shock(Shock kind, const glm::vec3& at, uint32_t source, bool byPlayer)
{
    const ShockInfo& info = shockInfo(kind, year());
    for (ShockingEvent& e : m_shocks)
        if (e.kind == kind && (source ? e.source == source : glm::length(e.position - at) < 4.0f)) {
            e.position = at;
            e.until = m_time + info.life;
            e.byPlayer = e.byPlayer || byPlayer;
            return e.id;
        }
    if (m_shocks.size() >= 32) {
        // Full: the least important (then oldest) makes way.
        auto worst = std::min_element(m_shocks.begin(), m_shocks.end(), [](const ShockingEvent& a, const ShockingEvent& b) {
            const uint8_t pa = shockInfo(a.kind).priority, pb = shockInfo(b.kind).priority;
            return pa != pb ? pa < pb : a.born < b.born;
        });
        m_shocks.erase(worst);
    }
    ShockingEvent e;
    e.id = m_nextShock++;
    e.kind = kind;
    e.position = at;
    e.born = m_time;
    e.until = m_time + info.life;
    e.source = source;
    e.byPlayer = byPlayer;
    m_shocks.push_back(e);
    return e.id;
}

void PedestrianSystem::say(Pedestrian& p, const std::string& line, bool force)
{
    // Not everyone at once, and not the same person over and over.
    if (!force && (m_time - m_lastBarkAny < 2.5f || m_time - p.lastBark < 20.0f))
        return;
    // Nobody in earshot says just what the last one said (the 12-29 playtest: "Whose car is that?" five times
    // over a burning street). REDLINE_OLD_CROWD_TALK = the old way.
    static const bool oldTalk = std::getenv("REDLINE_OLD_CROWD_TALK") != nullptr;
    if (!force && !oldTalk) {
        m_recentLines.erase(std::remove_if(m_recentLines.begin(), m_recentLines.end(),
                                           [&](const auto& l) { return m_time - l.second > 90.0f; }),
                            m_recentLines.end());
        for (const auto& l : m_recentLines)
            if (l.first == line)
                return;
        m_recentLines.push_back({line, m_time});
    }
    p.lastBark = m_time;
    m_lastBarkAny = m_time;
    m_barks.push_back({p.id, line, m_time});
}

void PedestrianSystem::stepShocks(const World& w, float dt)
{
    (void)dt;
    using S = Pedestrian::State;
    // What people themselves are a sight of: someone down, a fight.
    if (m_time >= m_nextShockScan) {
        m_nextShockScan = m_time + 1.0f;
        for (const auto& pp : m_people) {
            const Pedestrian& p = *pp;
            if (p.hidden)
                continue;
            if (p.state == S::Down || (p.state == S::Ragdoll && p.stateTime > 2.0f))
                shock(p.wounds.dead ? Shock::DeadBody : Shock::Injured, p.position, p.id);
            else if (p.state == S::Fighting)
                shock(Shock::Fight, p.position); // one event for the brawl (merged within a few metres)
        }
    }
    m_shocks.erase(std::remove_if(m_shocks.begin(), m_shocks.end(), [&](const ShockingEvent& e) { return m_time > e.until; }),
                   m_shocks.end());
    if (m_shocks.empty())
        return;
    watchShocks();
    for (auto& pp : m_people) {
        Pedestrian& p = *pp;
        if (p.role != Pedestrian::Role::Civilian || p.hidden || p.stationed || !onFootCalm(p.state) || p.fear > 0.5f ||
            p.injury > 0.05f || p.wounds.severity() > 0.05f || p.keep)
            continue; // (hurt themselves, or kept by a scripted scene: their own trouble comes first)
        // The most important event they can notice that they haven't already reacted to.
        const ShockingEvent* best = nullptr;
        float bestDist = 0.0f;
        bool again = false;
        for (const ShockingEvent& e : m_shocks) {
            const ShockInfo& info = shockInfo(e.kind, year());
            const bool seen = std::find(p.shocksSeen.begin(), p.shocksSeen.end(), e.id) != p.shocksSeen.end();
            if (e.source == p.id || (seen && !(info.keeps && m_time >= p.shockUntil)))
                continue;
            if (m_time < p.shockUntil && info.priority <= p.shockPriority)
                continue; // busy with something as big
            const float dist = glm::length(p.position - e.position);
            const bool inTheAir = e.kind == Shock::FlyingCar;
            const bool fromAbove = e.kind == Shock::Tornado || e.kind == Shock::Lightning || e.kind == Shock::Hail; // seen and heard from any height
            if (dist > info.radius || (!inTheAir && !fromAbove && std::abs(p.position.y - e.position.y) > 6.0f))
                continue;
            // Seen (in front, or close), or loud enough to turn round for.
            const bool loud = e.kind == Shock::Crash || e.kind == Shock::Siren || e.kind == Shock::Horn ||
                              e.kind == Shock::CarFire || e.kind == Shock::Fight || e.kind == Shock::CarOnSidewalk ||
                              e.kind == Shock::Tornado || e.kind == Shock::Lightning || e.kind == Shock::Hail ||
                              e.kind == Shock::OutOfNowhere || inTheAir;
            const glm::vec2 to = flat(e.position) - flat(p.position);
            const glm::vec2 facing{std::sin(p.yaw), std::cos(p.yaw)};
            if (!loud && dist > 7.0f && glm::dot(to / std::max(dist, 1e-3f), facing) < -0.2f)
                continue;
            if (!best || info.priority > shockInfo(best->kind).priority ||
                (info.priority == shockInfo(best->kind).priority && dist < bestDist)) {
                best = &e;
                bestDist = dist;
                again = seen;
            }
        }
        if (best)
            reactToShock(w, p, *best, bestDist, again);
    }
}

void PedestrianSystem::watchShocks()
{
    for (auto& pp : m_people) {
        Pedestrian& p = *pp;
        using R = ShockReaction;
        const R r = p.shockReaction;
        const bool looking = r == R::Watch || r == R::Film || r == R::Point || (r == R::Approach && !p.toPoint);
        if (p.state != Pedestrian::State::Idle || !looking || m_time >= p.shockUntil || !p.facePoint)
            continue;
        for (const ShockingEvent& e : m_shocks)
            if (e.id == p.shockId && shockInfo(e.kind, year()).keeps) {
                p.lookPoint = e.position + glm::vec3(0.0f, 0.5f, 0.0f);
                p.lookWant = std::max(p.lookWant, 1.5f);
                if (glm::length(flat(e.position) - flat(p.position)) > 1.5f) // (straight overhead: no spinning on the spot)
                    p.faceTo = flat(e.position);
                break;
            }
    }
}

void PedestrianSystem::faint(Pedestrian& p)
{
    // The knees go, and that's all: nobody hit them, and they come round.
    if (!p.wounds.canStand() || p.wounds.dead)
        return;
    int out = 0;
    for (const auto& o : m_people)
        out += m_time < o->outColdUntil;
    if (out >= 3)
        return; // (a street full of people on the ground is a massacre, not a fright)
    endActivity(p, true);
    p.beforeStagger = Pedestrian::State::Fleeing;
    if (!makeRagdoll(p, glm::vec3(p.velocity.x, 0.0f, p.velocity.y)))
        return;
    LocomotionState still = p.loco;
    still.speed = 0.0f;
    p.active->start(p.yaw, locomotionPose(still), uint32_t(p.seed));
    p.active->collapse();
    const float seconds = 9.0f + float((p.seed >> 9) % 8u);
    p.active->setStayDown(seconds);
    p.outColdUntil = m_time + seconds;
    p.state = Pedestrian::State::Ragdoll;
    p.stateTime = 0.0f;
    p.stillTime = 0.0f;
}

void PedestrianSystem::reactToShock(const World& w, Pedestrian& p, const ShockingEvent& e, float dist, bool again)
{
    using S = Pedestrian::State;
    using R = ShockReaction;
    const ShockInfo& info = shockInfo(e.kind, year());
    Random rng(again ? hashOf(p.seed, e.id, 0x5A0D, uint64_t(m_time * 4.0f)) : hashOf(p.seed, e.id, 0x5A0C));
    // Their own mix: nervous people back off, nosy ones stop and film, older people rarely film.
    float weight[size_t(R::Count)];
    for (size_t i = 0; i < size_t(R::Count); ++i)
        weight[i] = info.weights[i];
    if (nervous(p)) {
        weight[size_t(R::BackAway)] *= 2.5f;
        weight[size_t(R::Flee)] *= 2.0f;
        weight[size_t(R::Film)] *= 0.4f;
        weight[size_t(R::Approach)] *= 0.4f;
    }
    if (nosy(p)) {
        weight[size_t(R::Watch)] *= 1.8f;
        weight[size_t(R::Film)] *= 1.8f;
        weight[size_t(R::Approach)] *= 1.5f;
    }
    if (pedLooks()[size_t(p.look)].older)
        weight[size_t(R::Film)] *= 0.3f;
    if (e.byPlayer && p.playerMood < -0.4f)
        weight[size_t(R::Comment)] *= 2.0f; // they've had words with you before
    if (e.kind == Shock::FlyingCar || e.kind == Shock::OutOfNowhere) {
        // It's how near it is that frightens people. Down the street they stand and gape.
        const float near = std::clamp((42.0f - dist) / 28.0f, 0.0f, 1.0f);
        weight[size_t(R::Flee)] *= 0.25f + 1.1f * near;
        weight[size_t(R::BackAway)] *= 0.2f + near;
        weight[size_t(R::Faint)] *= near;
    }
    // A street that's become a disaster (bodies, the hurt, burning wrecks all around): nobody stops to
    // admire a crash or wonder whose car it is. They get away, or stand well back, and what they say is
    // frightened. REDLINE_OLD_CROWD_TALK = the old way.
    static const bool oldTalk = std::getenv("REDLINE_OLD_CROWD_TALK") != nullptr;
    int carnage = 0;
    for (const ShockingEvent& o : m_shocks)
        if ((o.kind == Shock::DeadBody || o.kind == Shock::Injured || o.kind == Shock::CarFire || o.kind == Shock::Crash) &&
            glm::length(flat(o.position) - flat(p.position)) < 50.0f)
            carnage += o.kind == Shock::DeadBody ? 2 : 1;
    const bool scared = p.fear > 0.35f && p.sinceScare < 25.0f;
    const bool disaster = !oldTalk && info.priority < 7 && (carnage >= 4 || scared);
    if (disaster) {
        for (R k : {R::Comment, R::Film, R::Approach})
            weight[size_t(k)] *= 0.15f;
        weight[size_t(R::Watch)] *= 0.5f;
        weight[size_t(R::Flee)] = weight[size_t(R::Flee)] * 2.5f + 0.8f;
        weight[size_t(R::BackAway)] = weight[size_t(R::BackAway)] * 2.0f + 0.6f;
    }
    if (again) {
        // Still there: they've done their running, and now they can't look away (or they've somewhere to be).
        weight[size_t(R::Ignore)] = std::max(weight[size_t(R::Ignore)], 2.0f);
        weight[size_t(R::Watch)] *= 1.4f;
        weight[size_t(R::Glance)] += 1.0f;
        weight[size_t(R::Flee)] *= 0.12f;
        weight[size_t(R::BackAway)] *= 0.3f;
        weight[size_t(R::Faint)] = 0.0f;
    }
    // In a scene (a bench, a group): a look or a remark, no more. (Unless it's something nobody sits through.)
    const bool settled = info.priority < 7 && (p.scene != 0 || p.seatHeight >= 0.0f || p.follow != 0);
    if (settled)
        for (size_t i = 0; i < size_t(R::Count); ++i)
            if (R(i) != R::Ignore && R(i) != R::Glance && R(i) != R::Comment)
                weight[i] = 0.0f;
    // Where they'd stop if they came over: on their own block, never out in the road.
    const glm::vec2 fromIt = dist > 1e-3f ? flat(p.position) - flat(e.position) : glm::vec2(0.0f, 1.0f);
    glm::vec2 closer = flat(e.position) + fromIt / std::max(glm::length(fromIt), 1e-3f) * info.standOff;
    if (info.keeps) {
        const int bx = w.blockX(p.position.x), bz = w.blockZ(p.position.z);
        const glm::vec2 lo = w.blockMin(bx, bz) + 0.7f, hi = w.blockMin(bx, bz) + w.settings().blockSize - 0.7f;
        const glm::vec2 here = flat(p.position);
        if (streets::hasSidewalk(w, bx, bz) && here.x > lo.x && here.y > lo.y && here.x < hi.x && here.y < hi.y)
            closer = glm::clamp(closer, lo, hi);
        else
            weight[size_t(R::Approach)] = 0.0f;
        if (glm::length(here - closer) < 1.0f)
            weight[size_t(R::Approach)] = 0.0f;
    }
    if (dist < info.standOff + 0.9f || dist > info.reach)
        weight[size_t(R::Approach)] = 0.0f; // right there already, or too far to walk over
    float total = 0.0f;
    for (float x : weight)
        total += x;
    R reaction = R::Ignore;
    float r = rng.range(0.0f, total);
    for (size_t i = 0; i < size_t(R::Count); ++i) {
        if (r < weight[i]) {
            reaction = R(i);
            break;
        }
        r -= weight[i];
    }

    p.shockId = e.id;
    if (std::find(p.shocksSeen.begin(), p.shocksSeen.end(), e.id) == p.shocksSeen.end()) {
        std::rotate(p.shocksSeen.rbegin(), p.shocksSeen.rbegin() + 1, p.shocksSeen.rend());
        p.shocksSeen[0] = e.id;
    }
    p.shockPriority = info.priority;
    p.shockReaction = reaction;
    ++m_shockReactions[size_t(reaction)];
    ++m_reactionsTo[size_t(e.kind)][size_t(reaction)];
    float busy = 3.0f;
    const glm::vec2 at = flat(e.position);
    // The words of their time, where it has any (timetravel/Era.h).
    const auto remark = [&] {
        static const char* const kFrightened[] = {"Oh my God, oh my God...", "We gotta get out of here!", "Get down! Get down!",
                                                  "Somebody help them!", "Go, go, go!", "This is insane!", "Where are the cops?!", "Run!"};
        if (disaster) {
            say(p, kFrightened[size_t(rng.range(0, int(std::size(kFrightened)) - 1))]);
            return;
        }
        if (const std::vector<const char*> own = era::lines(e.kind, today); !own.empty())
            say(p, own[size_t(rng.range(0, int(own.size()) - 1))]);
        else if (const char* line = pickLine(info.lines, 4, rng))
            say(p, line);
    };
    auto look = [&](float seconds) {
        p.lookPoint = e.position + glm::vec3(0.0f, 1.2f, 0.0f);
        p.lookWant = 1.0f + seconds; // > 1: held for a few seconds
    };
    auto stopAndFace = [&](Activity act, float seconds) {
        if (p.scene || p.seatHeight >= 0.0f || p.follow)
            endActivity(p, false); // up off the bench, out of the conversation
        if (p.pointKey)
            p.toPoint = false, p.pointKey = 0;
        p.state = S::Idle;
        p.stateTime = 0.0f;
        p.facePoint = true;
        p.faceTo = at;
        p.activity = act;
        p.activityTime = 0.0f;
        p.activityBlend = 0.0f;
        p.activityFor = seconds;
    };
    switch (reaction) {
    case R::Ignore:
        busy = info.keeps ? rng.range(3.0f, 6.0f) : 0.0f; // (still there in a moment: they may look up yet)
        break;
    case R::Glance:
        look(rng.range(1.0f, 2.5f));
        break;
    case R::Comment:
        look(2.0f);
        remark();
        break;
    case R::Watch:
        busy = rng.range(8.0f, 20.0f);
        stopAndFace(rng.chance(0.5f) ? Activity::Listen : Activity::Wait, busy);
        look(busy);
        if (info.keeps && rng.chance(0.3f))
            remark();
        break;
    case R::Point:
        // An arm out at it (pose() raises it), and usually something to go with it.
        busy = rng.range(5.0f, 11.0f);
        stopAndFace(Activity::Listen, busy);
        look(busy);
        if (rng.chance(0.7f))
            remark();
        break;
    case R::Faint:
        busy = 20.0f;
        faint(p);
        break;
    case R::Film:
        busy = rng.range(10.0f, 25.0f);
        stopAndFace(Activity::PhoneText, busy); // phone held up, filming
        look(busy);
        break;
    case R::Approach: {
        // Over for a closer look (or to help: someone hurt gets a call for an ambulance).
        if (p.scene || p.seatHeight >= 0.0f || p.follow)
            endActivity(p, false);
        p.state = S::Walking;
        p.stateTime = 0.0f;
        p.toPoint = true;
        p.pointKey = 0x80000000u | e.id;
        p.pointAt = closer;
        p.pointYaw = yawToward(at - p.pointAt);
        p.pointSeat = -1.0f;
        p.pointStay = rng.range(8.0f, 16.0f);
        p.pointAct = (e.kind == Shock::Injured || e.kind == Shock::DeadBody) && era::mobileCalls(year()) ? Activity::PhoneCall : Activity::Listen;
        busy = p.pointStay + dist / std::max(p.walkSpeed, 0.5f);
        if (e.kind == Shock::Injured || e.kind == Shock::Strange || (info.keeps && rng.chance(0.4f)))
            remark();
        break;
    }
    case R::BackAway:
        // Turn round and walk off the other way, with a look back.
        endActivity(p, false);
        p.state = S::Walking;
        p.stateTime = 0.0f;
        chooseNext(w, p, &e.position);
        look(1.5f);
        busy = 6.0f;
        break;
    case R::Flee:
        endActivity(p, false);
        p.threat = e.position;
        p.fear = std::max(p.fear, 0.6f);
        p.sinceScare = 0.0f;
        p.calmIn = 4.0f;
        if (e.kind == Shock::FlyingCar || e.kind == Shock::OutOfNowhere)
            p.panicHops = 2; // (everyone can see for themselves what they're running from: it doesn't spread)
        p.state = S::Fleeing;
        p.stateTime = 0.0f;
        chooseNext(w, p, &p.threat);
        busy = 8.0f;
        if (info.priority >= 7 && rng.chance(0.5f))
            remark();
        break;
    default:
        break;
    }
    p.shockUntil = m_time + busy;
}

PedestrianSystem::Exchange PedestrianSystem::playerSpeaks(const World& w, const glm::vec3& feet, glm::vec2 facing,
                                                          bool antagonize, bool armed)
{
    using S = Pedestrian::State;
    using O = Exchange::Outcome;
    Exchange out;
    // Who: the nearest calm person in front, within a few steps.
    Pedestrian* best = nullptr;
    float bestScore = 1e30f;
    if (glm::length(facing) > 1e-3f)
        facing = glm::normalize(facing);
    for (auto& pp : m_people) {
        Pedestrian& p = *pp;
        if (p.role != Pedestrian::Role::Civilian || p.hidden || p.stationed ||
            !(onFootCalm(p.state) || p.state == S::Watching || p.state == S::Startled))
            continue;
        const glm::vec2 to = flat(p.position) - flat(feet);
        const float d = glm::length(to);
        if (d > 6.5f || d < 0.2f || std::abs(p.position.y - feet.y) > 1.5f)
            continue;
        const float ahead = glm::dot(to / d, facing);
        if (ahead < 0.25f)
            continue;
        const float score = d - ahead * 2.0f;
        if (score < bestScore) {
            bestScore = score;
            best = &p;
        }
    }
    Random rng(hashOf(uint64_t(m_time * 10.0f), best ? best->id : 0u, antagonize ? 0xA9u : 0x6Eu));
    const int part = (hour >= 5.0f && hour < 12.0f) ? 0 : (hour >= 12.0f && hour < 18.0f) ? 1 : 2;
    static const char* const kGreet[3][3] = {{"Morning.", "Hey, how's it going?", "Hey there."},
                                             {"Afternoon.", "Hey, how's it going?", "How you doing?"},
                                             {"Evening.", "Hey.", "Night, huh?"}};
    static const char* const kNeedle[] = {"What are you looking at?", "Keep walking, pal.", "Nice outfit. You lose a bet?",
                                          "You got a problem?"};
    out.said = antagonize ? kNeedle[rng.range(0, 3)] : kGreet[part][rng.range(0, 2)];
    m_barks.push_back({0, out.said, m_time});
    if (!best)
        return out;
    Pedestrian& p = *best;
    out.who = p.id;
    const bool older = pedLooks()[size_t(p.look)].older;
    const int temper = older ? 0 : temperOf(p);
    // They look at you, and stop for a moment if they were only walking along.
    p.lookPoint = feet + glm::vec3(0.0f, 1.6f, 0.0f);
    p.lookWant = 3.5f;
    auto pause = [&](Activity act, float seconds) {
        if (p.scene || p.seatHeight >= 0.0f || p.follow)
            return; // they answer from where they are
        if (p.pointKey)
            p.toPoint = false, p.pointKey = 0;
        p.state = S::Idle;
        p.stateTime = 0.0f;
        p.facePoint = true;
        p.faceTo = flat(feet);
        p.activity = act;
        p.activityTime = 0.0f;
        p.activityBlend = 0.0f;
        p.activityFor = seconds;
    };
    auto walkOff = [&]() {
        if (p.scene || p.seatHeight >= 0.0f)
            return;
        endActivity(p, false);
        p.state = S::Walking;
        p.stateTime = 0.0f;
        chooseNext(w, p, &feet);
    };
    if (armed) {
        // A gun in your hand: nobody wants to chat.
        out.reply = antagonize ? "Please, I don't want any trouble!" : "Whoa, okay... okay.";
        out.outcome = O::Scared;
        p.playerMood -= 0.3f;
        p.fear = std::max(p.fear, 0.5f);
        walkOff();
    } else if (!antagonize) {
        static const char* const kFriendly[] = {"Hey.", "Hi there!", "Doing good, you?", "Hey, how's it going.", "Not bad, not bad."};
        static const char* const kCold[] = {"Yeah. Whatever.", "Don't talk to me.", "Oh, it's you again."};
        if (p.playerMood < -0.4f) {
            out.reply = kCold[rng.range(0, 2)];
            out.outcome = O::Cold;
        } else if (temper == 0 && nervous(p) && rng.chance(0.5f)) {
            out.reply = "Uh... hi.";
            out.outcome = O::Shrugged;
        } else {
            out.reply = older ? (part == 0 ? "Good morning to you." : "Hello there.") : kFriendly[rng.range(0, 4)];
            out.outcome = O::Friendly;
            pause(Activity::Wave, 2.2f);
        }
        p.playerMood = std::min(1.0f, p.playerMood + 0.3f);
    } else {
        // Needled: how it goes depends on who they are and how often you've done it.
        p.insults = uint8_t(m_time - p.lastInsult < 40.0f ? std::min(p.insults + 1, 9) : 1);
        p.lastInsult = m_time;
        p.playerMood = std::max(-1.0f, p.playerMood - 0.5f);
        if (older) {
            out.reply = rng.chance(0.5f) ? "Kids these days." : "Have some respect.";
            out.outcome = O::Shrugged;
            walkOff();
        } else if (temper == 0) {
            out.reply = rng.chance(0.5f) ? "Leave me alone, man." : "Okay, okay, I'm going.";
            out.outcome = O::BackedOff;
            walkOff();
        } else if (temper == 1) {
            if (p.insults >= 2) {
                out.reply = "Back off. I mean it.";
                out.outcome = O::BackedOff;
                walkOff();
            } else {
                out.reply = rng.chance(0.5f) ? "Excuse me?" : "Wow. Okay.";
                out.outcome = O::InsultedBack;
                pause(Activity::Argue, 2.5f);
            }
        } else {
            // Hotheads (and people who can fight) square up the second time.
            if (p.insults >= 2) {
                out.reply = rng.chance(0.5f) ? "That's it." : "You want some? Come on!";
                out.outcome = O::SquaresUp; // Simulation starts the fight
            } else {
                out.reply = rng.chance(0.5f) ? "Say that again." : "You talking to me?";
                out.outcome = O::InsultedBack;
                pause(Activity::Argue, 4.0f);
            }
        }
    }
    say(p, out.reply, true);
    return out;
}

} // namespace sandbox
