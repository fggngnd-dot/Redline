// Headless: an evening in the Fathom Club, played out by the clock. Nobody walks
// through anybody or anything, nobody gets stuck, luck draws a crowd and bad
// luck clears it, and the barman's book on the waves pays as it says.
#include "../src/Attire.h"
#include "../src/Night.h"
#include "../src/Ship.h"
#include "../src/ship/Company.h"
#include "../src/ship/Games.h"
#include "../src/ship/Gestures.h"

#include "Animation.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <map>

using namespace deck;

namespace {
int g_failed = 0;
void check(bool ok, const char* what, double value = 0.0)
{
    std::printf("%s  %s (%.3f)\n", ok ? "ok  " : "FAIL", what, value);
    g_failed += !ok;
}

// Your eye over a table: Table::seat().
glm::vec3 seat(const hall::Spot& s)
{
    using hall::Thing;
    const glm::vec3 eye = s.thing == Thing::Roulette ? glm::vec3(0.16f, 1.72f, 1.16f) : s.thing == Thing::Craps ? glm::vec3(-0.25f, 1.72f, 1.30f) : s.thing == Thing::Blackjack ? glm::vec3(0.0f, 1.42f, 1.02f) : glm::vec3(0.0f, 1.42f, 1.05f);
    return s.at + yawed(s.yaw) * eye;
}

void room(uint64_t seed)
{
    Company c(seed);
    Ship ship(seed);
    Night night(seed);
    Rng rng(seed * 31 + 7);
    night.cash = 5000;
    std::vector<int> tables;
    for (size_t i = 0; i < hall::spots().size(); ++i)
        if (const auto t = hall::spots()[i].thing; t == hall::Thing::Roulette || t == hall::Thing::Craps || t == hall::Thing::Blackjack || t == hall::Thing::Slot)
            tables.push_back(int(i));
    constexpr float dt = 1.0f / 30.0f;
    float worst = 1e9f, inside = 0.0f, stuck = 0.0f, most = 0.0f, least = 1e9f, held = 0.0f;
    std::string worstPair;
    std::map<size_t, float> still;
    Company::You you;
    float crowdWin = 0.0f, crowdLoss = 0.0f, wanted = 0.0f;
    int steps = 0;
    for (float t = 0.0f; t < 2400.0f; t += dt, ++steps) { // eight of the night's hours
        night.hour = 19.0f + t / 300.0f;
        const int leg = int(t / 200.0f);
        const float into = t - float(leg) * 200.0f;
        const int table = tables[size_t(leg * 5 + int(seed)) % tables.size()];
        const bool lucky = leg % 2 == 0;
        if (into < 170.0f) {
            you.at = table;
            you.eye = seat(hall::spots()[size_t(table)]);
            you.feet = you.eye - glm::vec3(0, 1.5f, 0);
            if (steps % 360 == 0) // a bet settles every twelve seconds
                night.collect((lucky ? rng.unit() < 0.85f : rng.unit() < 0.1f) ? 200 : 0, 100);
        } else { // up, and off through the doors
            you.at = -1;
            you.feet = {0, 0, 18.6f};
            you.eye = you.feet;
        }
        ship.setSea(3.0f);
        ship.step(dt);
        c.update(dt, you, ship, nullptr, night);
        if (into > 90.0f && into < 170.0f) {
            (lucky ? crowdWin : crowdLoss) += float(c.watching()) * dt / (6.0f * 80.0f);
            most = std::max(most, float(c.watching()));
            Regard r;
            r.set(c.buzz(), 0);
            const auto thing = hall::spots()[size_t(table)].thing;
            wanted += lucky ? float(r.onlookers(thing == hall::Thing::Slot ? 4 : 8)) * dt / (6.0f * 80.0f) : 0.0f;
        }
        const auto& all = c.bodies();
        for (size_t i = 0; i < all.size(); ++i) {
            const glm::vec2 p{all[i].who.at.x, all[i].who.at.z};
            if (all[i].walking()) {
                if (!c.floor().clear(p, 0.20f) && glm::distance(p, all[i].home) > 0.5f)
                    inside += dt;
                still[i] = all[i].held > 0.0f || all[i].who.speed < 0.05f ? still[i] + dt : 0.0f;
                if (still[i] > 12.0f && still[i] - dt <= 12.0f)
                    std::printf("  stuck: %d (job %d) at %.2f %.2f for %.2f %.2f, leg %d of %d, speed %.2f, held %.2f, t %.0f, you %d\n", int(i), int(all[i].job), p.x, p.y, all[i].goal.x, all[i].goal.y,
                                int(all[i].leg), int(all[i].way.size()), all[i].who.speed, all[i].held, t, you.at);
                stuck = std::max(stuck, still[i]);
            } else
                still[i] = 0.0f;
            if (!std::isfinite(p.x + p.y + all[i].who.yaw))
                check(false, "somebody has come undone");
            for (size_t j = i + 1; j < all.size(); ++j) {
                const float d = glm::distance(p, {all[j].who.at.x, all[j].who.at.z});
                if (d < worst && (all[i].walking() || all[j].walking() || t > 1.0f)) {
                    worst = d;
                    worstPair = std::to_string(int(all[i].job)) + " and " + std::to_string(int(all[j].job)) + " at " + std::to_string(p.x) + ", " + std::to_string(p.y) + " t " + std::to_string(t);
                }
                if (d < 0.42f)
                    held += dt;
            }
        }
        least = std::min(least, float(all.size()));
    }
    std::printf("Night %d: closest %s\n", int(seed), worstPair.c_str());
    check(worst > 0.40f, "nobody walks through anybody (metres, closest pair)", worst);
    check(held < 0.5f, "nor brushes shoulders for long (seconds under 0.42 m)", held);
    check(inside < 0.2f, "nobody walks through the furniture (seconds)", inside);
    check(stuck < 12.0f, "nobody stands stuck on the way (seconds)", stuck);
    check(crowdWin > 2.0f && crowdWin > 0.7f * wanted, "a lucky run draws people, and they find room", crowdWin / wanted);
    check(crowdLoss < crowdWin * 0.5f, "and a bad one loses them", crowdLoss);
    check(most <= 10.0f, "never a mob", most);
}

// Everybody the house sends when you're winning: do they come, and go home again?
// The crowd's in her way and you've stopped betting: she still gets through.
void thirsty()
{
    for (uint64_t seed : {1, 5, 9}) {
        Company c(seed);
        Ship ship(seed);
        Night night(seed);
        const glm::vec3 eye = seat(hall::spots()[0]);
        const Company::You you{eye - glm::vec3(0, 1.5f, 0), eye, 0.0f, 0, false};
        c.hearOf(0.9f, 5);
        float came = -1.0f;
        for (float t = 0.0f; t < 120.0f && came < 0.0f; t += 1.0f / 30.0f) {
            c.update(1.0f / 30.0f, you, ship, nullptr, night);
            if (std::getenv("TRACE") && std::fmod(t, 3.0f) < 1.0f / 30.0f)
                for (const auto& b : c.bodies())
                    if (b.job == Company::Job::Waitress)
                        std::printf("  %3.0f s: at %.1f %.1f, goal %.1f %.1f, leg %d/%d, held %.1f\n", t, b.who.at.x, b.who.at.z, b.goal.x, b.goal.y, int(b.leg), int(b.way.size()), b.held);
            if (c.offering())
                came = t;
        }
        check(came > 0.0f, "the whisky comes though you've stopped betting (seconds)", came);
    }
}

// However thick the crowd, at every table that draws one, with a rival or two sitting in.
void waited()
{
    float worst = 0.0f, sum = 0.0f, trapped = 0.0f;
    int n = 0;
    for (int table = 0; table < int(hall::spots().size()); ++table) {
        const auto thing = hall::spots()[size_t(table)].thing;
        if (thing != hall::Thing::Roulette && thing != hall::Thing::Craps && thing != hall::Thing::Blackjack)
            continue;
        for (uint64_t seed = 1; seed <= 20; ++seed) {
            Company c(seed);
            Ship ship(seed);
            Night night(seed);
            const glm::vec3 eye = seat(hall::spots()[size_t(table)]);
            const Company::You you{eye - glm::vec3(0, 1.5f, 0), eye, 0.0f, table, false};
            c.hearOf(0.95f, 5);
            for (float t = 0.0f; t < 25.0f; t += 1.0f / 30.0f) { // the crowd gathers first
                night.drunk = 1.0f;
                c.update(1.0f / 30.0f, you, ship, nullptr, night);
            }
            night.drunk = 0.0f;
            c.hearOf(0.95f, 5);
            float came = 120.0f;
            for (float t = 0.0f; t < 120.0f && came >= 120.0f; t += 1.0f / 30.0f) {
                c.update(1.0f / 30.0f, you, ship, nullptr, night);
                if (c.offering())
                    came = t;
            }
            float left = 0.0f; // and she's not trapped there with an empty tray
            const auto girl = std::find_if(c.bodies().begin(), c.bodies().end(), [](const auto& b) { return b.job == Company::Job::Waitress; });
            for (; left < 90.0f && (girl->watching || c.offering()); left += 1.0f / 30.0f)
                c.update(1.0f / 30.0f, you, ship, nullptr, night);
            trapped = std::max(trapped, left - 14.0f); // the offer stands for fourteen
            if (std::getenv("TRACE"))
                std::printf("  table %d (thing %d) seed %d: off again after %.0f, came %.0f s\n", table, int(thing), int(seed), left, came);
            worst = std::max(worst, came), sum += came, ++n;
        }
    }
    // The walk from the bar to the far table is 25 seconds of it.
    check(worst < 45.0f, "the whisky gets through any crowd (seconds, the slowest of all)", worst);
    check(trapped < 15.0f, "and she gets out again (seconds she's kept)", trapped);
    check(sum / float(n) < 30.0f, "and usually (seconds)", sum / float(n));
}

void staff()
{
    {
        const Floor f;
        float near = 1e9f;
        const auto door = [&](const std::vector<Floor::Slot>& all) {
            for (const auto& s : all)
                near = std::min(near, glm::distance(s.at, glm::vec2(10.45f, 0.0f)));
        };
        door(f.idling());
        for (int i = 0; i < int(hall::spots().size()); ++i)
            door(f.watching(i));
        check(near > 1.0f, "nobody stops in the deck doorway (metres)", near);
    }
    for (int table : {0, 1, 2}) {
        Company c(5);
        Ship ship(5);
        Night night(5);
        night.cash = 5000;
        c.hearOf(0.9f, 5);
        const glm::vec3 eye = seat(hall::spots()[size_t(table)]);
        Company::You you{eye - glm::vec3(0, 1.5f, 0), eye, 0.0f, table, false};
        float drink = -1.0f, near = 1e9f, boss = -1.0f;
        int dealers = 0;
        const auto jobs = [&](Company::Job j) { return std::find_if(c.bodies().begin(), c.bodies().end(), [&](const auto& b) { return b.job == j; }); };
        const uint32_t before = jobs(Company::Job::Relief)->who.seed;
        for (float t = 0.0f; t < 200.0f; t += 1.0f / 30.0f) {
            if (std::fmod(t, 10.0f) < 1.0f / 30.0f)
                night.collect(300, 100);
            c.update(1.0f / 30.0f, you, ship, nullptr, night);
            if (c.offering() && drink < 0.0f) {
                drink = t;
                const auto& w = *jobs(Company::Job::Waitress);
                near = glm::distance(glm::vec2(w.who.at.x, w.who.at.z), glm::vec2(eye.x, eye.z));
            }
            if (jobs(Company::Job::Boss)->watching && !jobs(Company::Job::Boss)->walking() && boss < 0.0f)
                boss = t;
        }
        dealers = jobs(Company::Job::Relief)->who.seed != before;
        check(drink > 0.0f && drink < 75.0f, "a whisky comes (seconds)", drink);
        check(near < 2.2f, "to your elbow (metres)", near);
        check(boss > 0.0f && boss < 60.0f, "the pit boss comes (seconds)", boss);
        check(dealers == 1, "and the dealer is changed", dealers);
        you.at = -1;
        you.eye = you.feet = {0, 0, 18.6f};
        for (float t = 0.0f; t < 90.0f; t += 1.0f / 30.0f)
            c.update(1.0f / 30.0f, you, ship, nullptr, night);
        float far = 0.0f;
        for (const auto& b : c.bodies())
            if (b.job != Company::Job::Guest && b.job != Company::Job::Regular)
                far = std::max(far, glm::distance(glm::vec2(b.who.at.x, b.who.at.z), b.home));
        for (const auto& b : c.bodies())
            if (b.job != Company::Job::Guest && b.job != Company::Job::Regular && (glm::distance(glm::vec2(b.who.at.x, b.who.at.z), b.home) > 0.1f))
                std::printf("  job %d at %.2f %.2f, home %.2f %.2f, goal %.2f %.2f, leg %d of %d, held %.2f\n", int(b.job), b.who.at.x, b.who.at.z, b.home.x, b.home.y, b.goal.x, b.goal.y, int(b.leg), int(b.way.size()), b.held);
        check(far < 0.1f, "when you leave they're all back at their posts (metres off)", far);
    }
}

void book()
{
    // Every mark at every bell for 150 nights, with nobody at the pumps.
    double bets[3] = {}, back[3] = {}, chance[3] = {}, hit[3] = {};
    for (uint64_t seed = 1; seed <= 150; ++seed) {
        WaveBook b(seed);
        while (!b.ready())
            b.step(18.4f, 2.0f, 0.0f, 0.0f);
        Ship ship(seed * 977);
        ship.jumpSea(1.0f);
        for (int i = 0; i < 60 * 30; ++i)
            ship.step(1.0f / 30.0f);
        constexpr float dt = 1.0f / 30.0f;
        std::array<WaveBook::Mark, 3> marks{};
        for (float hour = 18.45f; hour < 29.0f; hour += dt / 300.0f) {
            ship.setSea(weatherAt(hour, hour * 300.0f).sea);
            ship.step(dt);
            const auto news = b.step(hour, ship.sea(), ship.roll(), 0.0f);
            if (news == WaveBook::News::Closed)
                marks = b.marks();
            if (news == WaveBook::News::Settled && marks[0].degrees > 0.0f)
                for (int m = 0; m < 3; ++m) {
                    const auto& k = marks[size_t(m)];
                    bets[m] += 1.0;
                    chance[m] += k.chance;
                    if (b.reached() >= k.degrees) {
                        hit[m] += 1.0;
                        back[m] += 1.0 + double(k.pays) / k.to;
                    }
                }
        }
    }
    const char* names[] = {"the short mark", "the middle mark", "the long mark"};
    for (int m = 0; m < 3; ++m) {
        const double keeps = 1.0 - back[m] / bets[m];
        std::printf("  %s: he reckons %.1f%%, it comes %.1f%% of %.0f\n", names[m], 100.0 * chance[m] / bets[m], 100.0 * hit[m] / bets[m], bets[m]);
        check(keeps > 0.0 && keeps < 0.20, "he keeps a little of it, betting blind", keeps);
    }

    // With a tank flooded after he has turned the hands back, she leans past the mark, and he smells it.
    WaveBook b(9);
    while (!b.ready())
        b.step(18.4f, 2.0f, 0.0f, 0.0f);
    Ship ship(9);
    ship.jumpSea(2.0f);
    bool bet = false, settled = false;
    for (float hour = 20.0f; hour < 20.52f && !settled; hour += 1.0f / 9000.0f) {
        if (hour > 20.27f)
            ship.pump(1.0f);
        ship.step(1.0f / 30.0f);
        settled = b.step(hour, ship.sea(), ship.roll(), ship.ballast()) == WaveBook::News::Settled;
        if (!bet && b.stage() == WaveBook::Stage::Taking && b.refuses(1, 5).empty()) {
            b.bet(1, 5);
            bet = true;
        }
    }
    check(bet && settled && b.paid() > 5, "the pumps win it", b.paid());
    check(b.smelled(), "and he smells it", b.reached());
}

void clothes()
{
    Attire a;
    for (int i = 0; i < 30; ++i)
        a.step(1.0f, 26.0f);
    check(a.welcome(), "half a minute in the rain is forgiven", a.wet);
    for (int i = 0; i < 30; ++i)
        a.step(1.0f, 26.0f);
    check(!a.welcome(), "a minute isn't", a.wet);
    a.jacket = true;
    check(a.welcome(), "unless there's a jacket", a.wet);
    check(unsteady(0.1f, 3.0f) == glm::vec2(0.0f), "one sip doesn't spoil your aim");
    float far = 0.0f;
    for (float t = 0.0f; t < 200.0f; t += 0.1f)
        far = std::max(far, glm::length(unsteady(1.0f, t)));
    check(far > 0.03f && far < 0.08f, "a skinful does", far);
}

// The dealers' hands, worked out the way they're drawn: they get where they're
// sent, and no finger goes through the felt.
void dealing()
{
    using P = Handwork::Post;
    using namespace redline;
    struct Try { P post; glm::vec2 stand; float height, felt; std::vector<std::pair<const char*, glm::vec3>> cues; const char* name; };
    const float bj = layout::kBlackjackFelt, ro = layout::kRouletteFelt, cr = layout::kCrapsBed;
    const glm::vec3 spot{0, bj, 0.3564f}, own{layout::kDealerCards.x, bj, layout::kDealerCards.y}, wheel{layout::kWheelAt.x, 0.87f, layout::kWheelAt.y};
    const Try tries[] = {
        {P::Cards, {0.0f, -0.80f}, 1.77f, bj, {{"cards/deal", spot}, {"cards/deal", spot}, {"cards/flip", own}, {"cards/deal", own}, {"chips/slide", spot}, {"cards/slide", own}, {"cards/deal", spot}, {"chips/pile_push", spot}}, "a tall man dealing"},
        {P::Cards, {0.0f, -0.80f}, 1.65f, bj, {{"cards/deal", spot}, {"cards/deal", spot}, {"cards/flip", own}, {"cards/deal", own}, {"chips/slide", spot}, {"cards/slide", own}, {"cards/deal", spot}, {"chips/pile_push", spot}}, "a short woman dealing"},
        {P::Wheel, {0.04f, -0.76f}, 1.65f, ro, {{"roulette/ball_launch", wheel}, {"roulette/ball_drop", wheel}, {"roulette/ball_drop", wheel}, {"chips/slide", {0.5f, ro, 0.1f}}, {"roulette/ball_launch", wheel}, {"roulette/ball_drop", wheel}, {"roulette/ball_drop", wheel}, {"chips/pile_push", {0.5f, ro, 0.1f}}}, "at the wheel"},
        {P::Stick, {0.0f, -1.08f}, 1.77f, cr, {{"chips/stack", {-1.2f, cr + 0.3f, 0.3f}}, {"chips/slide", {0, cr, 0}}}, "the stickman"},
        {P::Base, {1.15f, -1.08f}, 1.77f, cr, {{"chips/stack", {-1.2f, cr + 0.3f, 0.3f}}, {"chips/pile_push", {0, cr, 0}}}, "the man on base"},
    };
    for (const Try& t : tries) {
        Handwork h(t.post, t.stand, 7919);
        const physics::HumanoidRig rig(t.height, 70.0f);
        const float s = t.height / 1.78f;
        const anim::DetailRig hands = anim::defaultDetailRig().scaled(s);
        glm::vec3 stood[2]{};
        float slid = 0.0f, out = 0.0f, short_ = 0.0f, resting = 0.0f, under = 0.0f, jump = 0.0f;
        glm::vec3 was[2]{};
        size_t cue = 0;
        std::string worst, deep;
        constexpr float dt = 1.0f / 60.0f;
        for (int f = 0; f < 60 * 160; ++f) {
            const float now = float(f) * dt;
            if (now > 60.0f && int(now / 4.0f) != int((now - dt) / 4.0f) && !t.cues.empty()) {
                const auto& [name, at] = t.cues[cue++ % t.cues.size()];
                h.listen(name, at);
            }
            h.step(dt, now > 30.0f);
            sandbox::LocomotionState l; // standing, the way People starts them off
            l.time = now;
            l.seed = 7919 + uint32_t(f / 1200) * 131; // eight ways of standing
            physics::HumanoidPose pose = sandbox::locomotionPose(l);
            gesture::Work work{&h, s};
            gesture::working = &work;
            gesture::work(pose, now, 1.0f);
            gesture::working = nullptr;
            std::array<physics::BoneTransform, physics::BoneCount> core;
            std::array<physics::BoneTransform, anim::DetailCount> detail;
            rig.poseToWorld(pose, {t.stand.x, 0.0f, t.stand.y}, {1, 0, 0, 0}, core);
            out = std::max(out, glm::distance(glm::vec2(core[physics::Pelvis].position.x, core[physics::Pelvis].position.z), t.stand));
            for (int i = 0; i < 2; ++i) {
                const glm::vec3 foot = core[i ? physics::FootR : physics::FootL].position;
                stood[i] = f ? stood[i] : foot;
                slid = std::max(slid, glm::distance(foot, stood[i]));
            }
            anim::DetailPose fingers = h.grips().pose(hands);
            fingers.left.hand = work.wrist[0];
            fingers.right.hand = work.wrist[1];
            anim::detailTransforms(core, fingers, hands, detail);
            for (int i = 0; i < 2; ++i) {
                const auto side = i ? anim::Side::Right : anim::Side::Left;
                const physics::BoneTransform& wrist = detail[size_t(anim::handBone(side))];
                const glm::vec3 pad = wrist.position + wrist.rotation * (h.reach(i).pad * glm::vec3(i ? -1.0f : 1.0f, 1.0f, 1.0f) * s);
                const float off = glm::distance(pad, h.side(i).at);
                if (off > (h.busy() ? short_ : resting)) {
                    (h.busy() ? short_ : resting) = off;
                    char where[120];
                    std::snprintf(where, sizeof where, "hand %d at %.1f s wants %.2f %.2f %.2f", i, now, h.side(i).at.x, h.side(i).at.y, h.side(i).at.z);
                    worst = where;
                }
                if (f && now > 1.0f)
                    jump = std::max(jump, glm::distance(wrist.position, was[i]) / dt);
                was[i] = wrist.position;
                for (int g = 0; g < 5; ++g) {
                    const physics::BoneTransform& last = detail[size_t(anim::fingerBone(side, g, 2))];
                    const glm::vec3 tip = last.position + last.rotation * (glm::normalize(hands.offset[size_t(anim::fingerBone(side, g, 2))]) * 0.024f * s);
                    if (tip.z > -0.44f && std::abs(tip.x) < 0.9f && t.felt - tip.y > under) {
                        under = t.felt - tip.y;
                        char where[120];
                        std::snprintf(where, sizeof where, "hand %d finger %d at %.1f s, %.2f %.2f", i, g, now, tip.x, tip.z);
                        deep = where;
                    }
                }
            }
        }
        std::printf("      %s: furthest %s; deepest %s; feet slide %.3f, off the post %.3f\n", t.name, worst.c_str(), deep.c_str(), slid, out);
        check(resting < 0.015f, "hands rest where they're put (m)", resting);
        check(short_ < 0.13f, "and get to the work, or near it (m)", short_);
        check(under < 0.006f, "no finger through the felt (m)", under);
        check(slid < 0.012f && out < 0.04f, "and they stay standing where they stood (m)", std::max(slid, out));
        check(jump < 5.5f, "nothing jerks (m/s)", jump);
    }
}
} // namespace

// Nobody in the hall stands in a way that walks them off their spot.
void standing(uint64_t seed)
{
    const Company c(seed);
    float far = 0.0f;
    for (const Company::Body& b : c.bodies())
        for (float t = 0.0f; t < 200.0f; t += 0.25f) {
            sandbox::LocomotionState l;
            l.time = t;
            l.seed = b.who.seed;
            const glm::vec3 o = sandbox::locomotionPose(l).pelvisOffset;
            far = std::max(far, glm::length(glm::vec2(o.x, o.z)));
        }
    check(far < 0.15f, "everybody keeps to their spot (m)", far);
}

int main()
{
    standing(1964);
    dealing();
    clothes();
    thirsty();
    waited();
    staff();
    book();
    for (uint64_t seed : {1964u, 3u, 11u})
        room(seed);
    std::printf(g_failed ? "%d failed\n" : "All good\n", g_failed);
    return g_failed ? 1 : 0;
}
