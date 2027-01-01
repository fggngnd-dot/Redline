// Headless checks of the HUD's sums (no window):
//
//   * directions: something ahead is at the top of the screen, behind at the
//     bottom, to your right on the right, whichever way the camera faces;
//   * edge points land on the screen's border;
//   * the edge glow: police behind you light the bottom edge (red/blue
//     channel), a caller on your right lights the right edge (yellow channel),
//     nothing beyond range lights anything, and things in view glow less;
//   * damage arrows: repeated hits from one attacker refresh one arrow, they
//     fade and are dropped, gun and fist stay apart;
//   * the 3D minimap: downtown lots give real building boxes with heights;
//   * pop-ups (HUD H1): a street pill only once a name holds, one per kind,
//     timing out; satnav turns left/right/around and its distances; toasts
//     refresh in place and stack to three; events restart;
//   * moments: a hard landing is spotted once and flashes, then settles in 1.2 s;
//   * the camera hand-off: starts at the old camera, lands on the new, rides
//     with a moving car, eases (no jolt at either end).
//
// Run RedlineHudChecks; non-zero exit if any check failed.

#include "World.h"
#include "WorldMeshes.h"
#include "camera/CameraHandoff.h"
#include "hud/DeathScreen.h"
#include "hud/HudLogic.h"
#include "hud/Popups.h"
#include "hud/ScreenMoments.h"
#include "hud/WeaponGrid.h"
#include "body/Body.h"
#include "body/Workouts.h"
#include "ui/Captions.h"
#include "redline/Audio.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <glm/geometric.hpp>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::hud;

namespace {

int g_failures = 0;
constexpr float kPi = 3.14159265f;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

int sampleAt(float angle, int n)
{
    float a = angle;
    while (a < 0.0f)
        a += 2.0f * kPi;
    return int(std::lround(a / (2.0f * kPi) * float(n))) % n;
}

} // namespace

int main()
{
    std::printf("Directions\n");
    {
        const glm::vec2 me(100.0f, 200.0f);
        const glm::vec2 north(0.0f, -1.0f), east(1.0f, 0.0f);
        check(std::abs(relativeAngle(me, north, me + glm::vec2(0, -10))) < 1e-4f, "ahead is 0", relativeAngle(me, north, me + glm::vec2(0, -10)));
        check(std::abs(relativeAngle(me, north, me + glm::vec2(10, 0)) - kPi * 0.5f) < 1e-4f, "east while facing north is right (+90)",
              relativeAngle(me, north, me + glm::vec2(10, 0)));
        check(std::abs(std::abs(relativeAngle(me, north, me + glm::vec2(0, 10))) - kPi) < 1e-4f, "behind is 180",
              relativeAngle(me, north, me + glm::vec2(0, 10)));
        check(std::abs(relativeAngle(me, east, me + glm::vec2(0, 10)) - kPi * 0.5f) < 1e-4f, "south while facing east is right",
              relativeAngle(me, east, me + glm::vec2(0, 10)));
        const glm::vec2 up = screenDirection(0.0f), right = screenDirection(kPi * 0.5f), down = screenDirection(kPi);
        check(up.y < -0.99f && right.x > 0.99f && down.y > 0.99f, "screen: ahead up, right right, behind down", up.y);
        const glm::vec2 screen(1920.0f, 1080.0f);
        const glm::vec2 e = edgePoint(screen, screenDirection(kPi));
        check(std::abs(e.y - 1080.0f) < 0.5f && std::abs(e.x - 960.0f) < 0.5f, "behind meets the bottom edge's middle", e.y);
        const glm::vec2 c = edgePoint(screen, glm::normalize(glm::vec2(1.0f, -1.0f)));
        check(std::abs(c.y) < 0.5f && c.x > 960.0f, "up-right meets the top edge (wide screen)", c.x);
    }

    std::printf("Edge glow\n");
    {
        const int n = 96;
        const glm::vec2 me(0.0f), fwd(0.0f, -1.0f);
        std::vector<EdgeSample> out;
        edgeGlow({{me + glm::vec2(0.0f, 20.0f), ThreatKind::Police, 1.0f}}, me, fwd, n, out);
        const float behind = out[size_t(sampleAt(kPi, n))].police;
        const float ahead = out[size_t(sampleAt(0.0f, n))].police;
        check(behind > 0.9f, "a cop 20 m behind lights the bottom edge", behind);
        check(ahead < 0.01f, "...and not the top", ahead);
        check(out[size_t(sampleAt(kPi, n))].caller == 0.0f, "...in the police colour only", out[size_t(sampleAt(kPi, n))].caller);

        edgeGlow({{me + glm::vec2(25.0f, 0.0f), ThreatKind::Caller, 1.0f}}, me, fwd, n, out);
        check(out[size_t(sampleAt(kPi * 0.5f, n))].caller > 0.6f, "a caller on the right lights the right edge yellow",
              out[size_t(sampleAt(kPi * 0.5f, n))].caller);
        check(out[size_t(sampleAt(-kPi * 0.5f, n))].caller < 0.01f, "...not the left", out[size_t(sampleAt(-kPi * 0.5f, n))].caller);

        edgeGlow({{me + glm::vec2(0.0f, kPoliceRange + 5.0f), ThreatKind::Police, 1.0f}}, me, fwd, n, out);
        float most = 0.0f;
        for (const EdgeSample& s : out)
            most = std::max(most, s.police);
        check(most == 0.0f, "a cop beyond range lights nothing", most);

        edgeGlow({{me + glm::vec2(0.0f, -15.0f), ThreatKind::Police, 1.0f}}, me, fwd, n, out);
        float inView = 0.0f;
        for (const EdgeSample& e : out)
            inView = std::max(inView, e.police);
        check(inView == 0.0f, "a cop in front of you (on screen) lights no edge at all", inView);
        check(hiddenWeight(0.0f) == 0.0f && hiddenWeight(0.5f) == 0.0f && hiddenWeight(kPi * 0.5f) == 1.0f &&
                  hiddenWeight(kPi) == 1.0f && hiddenWeight(-kPi * 0.5f) == 1.0f,
              "the edge is for what's off screen: none ahead, full to the side and behind", hiddenWeight(0.75f));

        edgeGlow({{me + glm::vec2(-12.0f, 30.0f), ThreatKind::Shooter, 1.0f}}, me, fwd, n, out);
        const float shotFrom = relativeAngle(me, fwd, me + glm::vec2(-12.0f, 30.0f));
        const EdgeSample& sh = out[size_t(sampleAt(shotFrom, n))];
        check(sh.shooter > 0.9f, "someone shooting from behind-left lights that edge red", sh.shooter);
        check(sh.police == 0.0f && sh.caller == 0.0f, "...in the gunfire red only", sh.police + sh.caller);
        edgeGlow({{me + glm::vec2(0.0f, 140.0f), ThreatKind::Shooter, 1.0f}}, me, fwd, n, out);
        check(out[size_t(sampleAt(kPi, n))].shooter > 0.0f, "a shooter is felt further off than a cop (140 m)",
              out[size_t(sampleAt(kPi, n))].shooter);
        edgeGlow({{me + glm::vec2(2.0f, -40.0f), ThreatKind::Shooter, 1.0f}}, me, fwd, n, out);
        float aheadShot = 0.0f;
        for (const EdgeSample& e : out)
            aheadShot = std::max(aheadShot, e.shooter);
        check(aheadShot == 0.0f, "someone shooting from in front of you (on screen) lights nothing", aheadShot);

        edgeGlow({{me + glm::vec2(0.0f, 20.0f), ThreatKind::Police, 1.0f}, {me + glm::vec2(1.0f, 21.0f), ThreatKind::Police, 1.0f}}, me,
                 fwd, n, out);
        check(out[size_t(sampleAt(kPi, n))].police <= 1.0f, "two together never pass full", out[size_t(sampleAt(kPi, n))].police);
        check(falloff(10.0f, 80.0f) == 1.0f && falloff(79.0f, 80.0f) < 0.05f && falloff(50.0f, 80.0f) > 0.0f, "falloff: full close, fading out",
              falloff(50.0f, 80.0f));
    }

    std::printf("Damage arrows\n");
    {
        DamageIndicators d;
        d.add({{0, 0, 10}, AttackKind::Gun, 10.0f, 7}, 1.0f);
        d.add({{0, 0, 12}, AttackKind::Gun, 10.0f, 7}, 1.5f);
        check(d.arrows().size() == 1, "two shots from one shooter: one arrow", double(d.arrows().size()));
        check(d.arrows()[0].hits == 2.0f && d.arrows()[0].attack.from.z == 12.0f, "...thicker, pointing where they are now",
              d.arrows()[0].hits);
        d.add({{0, 0, 12}, AttackKind::Melee, 3.0f, 7}, 1.6f);
        d.add({{5, 0, 0}, AttackKind::Gun, 10.0f, 0}, 1.6f);
        check(d.arrows().size() == 3, "a punch and an unknown shooter get their own arrows", double(d.arrows().size()));
        check(DamageIndicators::alpha(d.arrows()[0], 1.6f) == 1.0f, "fresh arrow fully shown", DamageIndicators::alpha(d.arrows()[0], 1.6f));
        const float later = 1.5f + DamageIndicators::kLife * 0.8f;
        const float a = DamageIndicators::alpha(d.arrows()[0], later);
        check(a > 0.0f && a < 1.0f, "...fading later", a);
        d.prune(1.5f + DamageIndicators::kLife + 0.05f);
        check(d.arrows().size() == 2, "the oldest is dropped once its time is up", double(d.arrows().size()));
        d.prune(10.0f);
        check(d.arrows().empty(), "all gone after a while", double(d.arrows().size()));
        for (int i = 0; i < 20; ++i)
            d.add({{float(i), 0, 0}, AttackKind::Gun, 1.0f, 0}, 20.0f);
        check(d.arrows().size() <= DamageIndicators::kMax, "never more than a handful at once", double(d.arrows().size()));
    }

    std::printf("3D minimap buildings\n");
    {
        WorldSettings settings;
        const World world(settings);
        // The densest blocks round the downtown spawn.
        glm::vec3 spawn, look;
        world.findSpawn(spawn, look);
        int boxes = 0, tall = 0, bad = 0;
        float highest = 0.0f;
        const int bx = world.blockX(spawn.x), bz = world.blockZ(spawn.z);
        for (int z = bz - 3; z <= bz + 3; ++z)
            for (int x = bx - 3; x <= bx + 3; ++x) {
                if (world.blockKind(x, z) != BlockKind::Urban)
                    continue;
                const BlockPlan plan = world.planBlock(x, z);
                std::vector<BuildingBox> out;
                for (const Lot& lot : plan.lots)
                    buildingShape(lot, plan.density, out);
                for (const BuildingBox& b : out) {
                    ++boxes;
                    highest = std::max(highest, b.y1);
                    tall += b.y1 > 40.0f;
                    bad += !(b.max.x > b.min.x && b.max.y > b.min.y && b.y1 > b.y0);
                }
            }
        check(boxes > 40, "downtown blocks give buildings", boxes);
        check(tall > 3, "...some of them towers over 40 m", tall);
        check(bad == 0, "...every box the right way round", bad);
        check(highest < 600.0f, "...no absurd heights", highest);
    }


    std::printf("Location pills\n");
    {
        LocationPills lp;
        for (int i = 0; i < 20; ++i) // 0.2 s on Michigain: not yet
            lp.update("Michigain Avenue", "The Ring", "", 0.01f);
        check(lp.pills().empty(), "no pill before the name has held 0.6 s", double(lp.pills().size()));
        for (int i = 0; i < 60; ++i)
            lp.update("Michigain Avenue", "The Ring", "", 0.01f);
        check(lp.pills().size() == 2, "then the street and the district", double(lp.pills().size()));
        // Crossing a junction: a cross street for 0.3 s doesn't show.
        for (int i = 0; i < 30; ++i)
            lp.update("Madcap Street", "The Ring", "", 0.01f);
        for (int i = 0; i < 30; ++i)
            lp.update("Michigain Avenue", "The Ring", "", 0.01f);
        int streets = 0;
        for (const auto& p : lp.pills())
            streets += p.kind == PillKind::Street;
        check(streets == 1, "a junction crossed doesn't flash the cross street", streets);
        for (int i = 0; i < 100; ++i)
            lp.update("Madcap Street", "The Ring", "", 0.01f);
        streets = 0;
        std::string shown;
        for (const auto& p : lp.pills())
            if (p.kind == PillKind::Street) {
                ++streets;
                shown = p.text;
            }
        check(streets == 1 && shown == "Madcap Street", "turning onto a new street replaces the pill", streets);
        for (int i = 0; i < 500; ++i)
            lp.update("Madcap Street", "The Ring", "", 0.01f);
        check(lp.pills().empty(), "pills time out", double(lp.pills().size()));
        for (int i = 0; i < 100; ++i)
            lp.update("", "", "Lake Kaskaw", 0.01f);
        check(lp.pills().size() == 1 && lp.pills()[0].kind == PillKind::Water, "out on the lake: a water pill", double(lp.pills().size()));
        LocationPills::Pill p{PillKind::Area, "x", 0.0f, 3.5f};
        check(p.alpha() < 0.01f, "a pill fades in", p.alpha());
        p.age = 1.0f;
        check(p.alpha() > 0.99f, "...is solid in the middle", p.alpha());
        p.age = 3.4f;
        check(p.alpha() < 0.3f, "...and fades out", p.alpha());
    }

    std::printf("Satnav\n");
    {
        // Heading north (-z) up a street, then right (east, +x) after 120 m.
        const std::vector<glm::vec2> right = {{0, 0}, {0, -60}, {0, -120}, {80, -120}, {160, -120}};
        TurnInstruction t = nextTurn(right, {0, -1});
        check(t.kind == TurnKind::Right && std::abs(t.metres - 120.0f) < 0.5f, "a right turn 120 m ahead", t.metres);
        const std::vector<glm::vec2> left = {{0, 0}, {0, -50}, {-90, -50}};
        t = nextTurn(left, {0, -1});
        check(t.kind == TurnKind::Left && std::abs(t.metres - 50.0f) < 0.5f, "a left turn 50 m ahead", t.metres);
        t = nextTurn(right, {0, 1});
        check(t.kind == TurnKind::TurnAround, "heading the wrong way: turn around", double(int(t.kind)));
        const std::vector<glm::vec2> bend = {{0, 0}, {0, -100}, {20, -200}, {30, -300}};
        t = nextTurn(bend, {0, -1});
        check(t.kind == TurnKind::Arrive && t.metres > 290.0f, "gentle bends don't count: arrive at the end", t.metres);
        check(satnavDistance(11.3f, false) == "35 ft", "11 m reads 35 ft", 0.0);
        check(satnavDistance(137.0f, false) == "450 ft", "137 m reads 450 ft", 0.0);
        check(satnavDistance(800.0f, false) == "0.5 mi", "800 m reads 0.5 mi", 0.0);
        check(satnavDistance(137.0f, true) == "140 m", "metric: 140 m", 0.0);
        check(satnavDistance(2400.0f, true) == "2.4 km", "metric: 2.4 km", 0.0);
    }

    std::printf("Toasts and events\n");
    {
        ToastQueue q;
        q.toast(ToastIcon::Cardio, "Cardio workout", "+2%", 0.2f);
        q.toast(ToastIcon::Cardio, "Cardio workout", "+4%", 0.4f);
        check(q.toasts().size() == 1 && q.toasts()[0].line == "+4%", "the same toast refreshes in place", double(q.toasts().size()));
        q.toast(ToastIcon::Food, "Hungry", "Health recovers slowly");
        q.toast(ToastIcon::Phone, "Text", "From Roz");
        q.toast(ToastIcon::Money, "Paid", "$40");
        check(q.toasts().size() == 3 && q.toasts()[0].title == "Hungry", "at most three, oldest drop first", double(q.toasts().size()));
        for (int i = 0; i < 520; ++i)
            q.step(0.01f);
        check(q.toasts().empty(), "toasts time out after about 5 s", double(q.toasts().size()));
        q.event("Engine damaged");
        q.step(2.0f);
        q.event("Engine damaged");
        q.step(2.0f);
        check(q.events().size() == 1, "an event raised again restarts instead of stacking", double(q.events().size()));
    }

    std::printf("Hard landings\n");
    {
        LandingDetector d;
        d.threshold = 7.0f;
        int hits = 0;
        float speed = 0.0f;
        // Falling, speeding up at g, then the ground.
        float vy = 0.0f;
        for (int i = 0; i < 70; ++i) {
            vy -= 9.81f / 60.0f;
            const float h = d.feed(vy, 1.0f / 60.0f);
            hits += h > 0.0f;
        }
        for (int i = 0; i < 30; ++i) {
            const float h = d.feed(0.0f, 1.0f / 60.0f);
            hits += h > 0.0f;
            speed = std::max(speed, h);
        }
        check(hits == 1 && speed > 11.0f, "a 1.2 s fall lands once at ~11 m/s", speed);
        LandingDetector soft;
        soft.threshold = 7.0f;
        int softHits = 0;
        for (int i = 0; i < 20; ++i)
            softHits += soft.feed(-3.0f, 1.0f / 60.0f) > 0.0f;
        softHits += soft.feed(0.0f, 1.0f / 60.0f) > 0.0f;
        check(softHits == 0, "a hop off a kerb doesn't count", softHits);
        ScreenMoments m;
        m.landing(speed, 7.0f);
        redline::ScreenEffects fx;
        m.apply(fx, false);
        check(fx.flash > 0.6f && fx.fringe > 0.5f && fx.tintAmount > 0.2f, "the landing frame blows out teal with fringing", fx.flash);
        m.step(0.3f);
        redline::ScreenEffects mid;
        m.apply(mid, false);
        check(mid.flash < 0.2f && mid.fringe > 0.05f, "the flash is one frame; the fringe lingers", mid.flash);
        m.step(1.0f);
        redline::ScreenEffects after;
        m.apply(after, false);
        check(!after.any(), "settled after 1.2 s", after.flash + after.fringe);
        ScreenMoments calm;
        calm.landing(speed, 7.0f);
        redline::ScreenEffects rm;
        calm.apply(rm, true);
        check(rm.fringe == 0.0f && rm.flash < 0.5f, "Reduce motion: no fringe, a gentler flash", rm.flash);
    }

    std::printf("Camera hand-off\n");
    {
        using sandbox::cam::CameraHandoff;
        using sandbox::cam::CameraPose;
        CameraHandoff h;
        const CameraPose shoulder{{0.4f, 1.7f, 3.3f}, glm::normalize(glm::vec3(0.0f, -0.17f, -1.0f)), 62.0f};
        h.begin(shoulder, {0.0f, 1.0f, 0.0f}, CameraHandoff::kEnterSeconds);
        // The chase view, 7 m back and 4 m up behind a car driving north at 5 m/s.
        glm::vec3 car(0.0f, 1.0f, 0.0f);
        CameraPose first{}, last{};
        float maxStep = 0.0f;
        glm::vec3 prev(0.0f);
        const int steps = int(CameraHandoff::kEnterSeconds * 60.0f) + 2;
        for (int i = 0; i < steps; ++i) {
            car.z -= 5.0f / 60.0f;
            const CameraPose chase{car + glm::vec3(0.0f, 4.0f, 7.0f), glm::normalize(glm::vec3(0.0f, -0.47f, -1.0f)), 58.0f};
            const CameraPose p = h.apply(chase, car, 1.0f / 60.0f);
            if (i == 0)
                first = p;
            else
                maxStep = std::max(maxStep, glm::length((p.position - prev) - glm::vec3(0.0f, 0.0f, -5.0f / 60.0f)));
            prev = p.position;
            last = p;
            if (i == steps - 1)
                check(glm::distance(p.position, chase.position) < 1e-3f, "lands exactly on the chase camera", glm::distance(p.position, chase.position));
        }
        check(glm::distance(first.position, shoulder.position + glm::vec3(0.0f, 0.0f, -5.0f / 60.0f)) < 0.01f,
              "starts at the shoulder (riding with the car)", glm::distance(first.position, shoulder.position));
        check(maxStep < 0.12f, "no frame jumps more than 12 cm beyond the car's own motion", maxStep);
        check(!h.active(), "done after 1.7 s", h.progress());
        check(CameraHandoff::ease(0.02f) < 0.001f && CameraHandoff::ease(0.98f) > 0.999f && std::abs(CameraHandoff::ease(0.5f) - 0.5f) < 1e-4f,
              "eases in and out", CameraHandoff::ease(0.5f));
    }


    std::printf("One subtitle stack\n");
    {
        using sandbox::ui::Captions;
        Captions c;
        for (int i = 0; i < 30; ++i) { // a mission line repeated every frame while it's said
            c.subtitle("ROZ", "Keep the engine running.", 0.35f);
            c.update(1.0f / 60.0f, glm::vec3(0.0f), {0, 0, -1});
        }
        check(c.showing().size() == 1, "a line repeated each frame is one line", double(c.showing().size()));
        c.queued(1, "Dispatch", "All units, shots fired.", 2.0f, redline::Rgba::white());
        c.queued(1, "Dispatch", "Suspect heading north.", 2.0f, redline::Rgba::white());
        check(c.showing().size() == 2, "the dispatcher's second call waits for the first", double(c.showing().size()));
        for (int i = 0; i < 150; ++i)
            c.update(1.0f / 60.0f, glm::vec3(0.0f), {0, 0, -1});
        bool second = false;
        for (const auto& l : c.showing())
            second |= l.second == "Suspect heading north.";
        check(second, "...then comes up as the first ends", double(c.showing().size()));
        c.clear();
        c.sound(Captions::Sound::Horn, {10, 0, 0});
        c.subtitle("Stranger", "Hey!");
        c.subtitle("Woman", "Watch it!");
        c.subtitle("Teo", "Back off.");
        bool horn = false;
        for (const auto& l : c.showing())
            horn |= l.first.empty();
        check(c.showing().size() == 3 && !horn, "three lines at most; a sound caption gives way to speech", double(c.showing().size()));
        const auto rows = Captions::wrap("one two three four five six", 9.0f, [](const std::string& r) { return float(r.size()); });
        check(rows.size() == 4 && rows[0] == "one two" && rows[2] == "four five", "long lines wrap by width", double(rows.size()));
    }


    std::printf("Death screen\n");
    {
        DeathScreen d;
        const glm::vec3 body(10.0f, 0.9f, 20.0f);
        d.begin(DeathScreen::Kind::Death, body, body + glm::vec3(0.4f, 0.8f, 3.3f), {0.0f, -0.2f, -1.0f}, nullptr);
        check(d.active() && std::abs(d.timeScale() - 0.25f) < 1e-4f, "the world drops to a quarter speed on the cut", d.timeScale());
        const auto low = d.camera(body);
        check(low.position.y < body.y + 0.6f && glm::distance(glm::vec2(low.position.x, low.position.z), glm::vec2(body.x, body.z)) > 2.5f,
              "the cut is a low side angle, a few metres off", low.position.y);
        redline::ScreenEffects red;
        d.step(0.1f);
        d.screenEffects(red, false);
        check(red.tintAmount > 0.7f && red.tint.g < 0.4f && red.tint.r > 0.9f, "the first moment is flooded deep red", red.tintAmount);
        d.step(1.0f); // 1.1 s
        redline::ScreenEffects grey;
        d.screenEffects(grey, false);
        check(grey.desaturate > 0.6f && grey.tintAmount < 0.2f, "then drains to near grey", grey.desaturate);
        check(d.wordIn() == 0.0f, "no word yet at 1.1 s", d.wordIn());
        d.step(0.8f); // 1.9 s
        const auto wide = d.camera(body);
        check(wide.position.y > body.y + 3.0f && glm::distance(wide.position, body) > 7.0f, "cut to the wide at 1.8 s", glm::distance(wide.position, body));
        check(d.wordIn() > 0.0f, "the word lands", d.wordIn());
        d.step(1.0f);
        check(std::abs(d.timeScale() - 1.0f) < 1e-3f, "the world is back to full speed behind the word", d.timeScale());
        check(std::string(DeathScreen::word(DeathScreen::Kind::Death)) == "FLATLINED" &&
              std::string(DeathScreen::word(DeathScreen::Kind::Arrest)) == "CUFFED", "our own words", 0.0);
        DeathScreen a;
        a.begin(DeathScreen::Kind::Arrest, body, body + glm::vec3(0, 2, 4), {0, 0, -1}, nullptr);
        check(a.timeScale() == 1.0f, "an arrest has no slow motion", a.timeScale());
        a.step(1.3f);
        check(a.wordIn() > 0.9f, "...and its word lands sooner", a.wordIn());
        DeathScreen calm;
        calm.begin(DeathScreen::Kind::Death, body, body + glm::vec3(0, 2, 4), {0, 0, -1}, nullptr);
        calm.step(0.05f);
        redline::ScreenEffects rm;
        calm.screenEffects(rm, true);
        check(rm.fringe == 0.0f, "Reduce motion: no fringing on the cut", rm.fringe);
    }

    std::printf("Pausing the game pauses its sounds:\n");
    {
        // A steady tone on a bus: counts how many frames it has played.
        struct Tone final : redline::audio::Voice {
            redline::audio::Bus which;
            int played = 0;
            explicit Tone(redline::audio::Bus b) : which(b) {}
            redline::audio::Bus bus() const override { return which; }
            void render(float* out, int frames, float) override
            {
                for (int i = 0; i < frames * 2; ++i)
                    out[i] += 0.1f;
                played += frames;
            }
        };
        redline::audio::AudioDevice device(false);
        auto world = std::make_shared<Tone>(redline::audio::Bus::Effects);
        auto radio = std::make_shared<Tone>(redline::audio::Bus::Radio);
        auto menu = std::make_shared<Tone>(redline::audio::Bus::Interface);
        device.add(world);
        device.add(radio);
        device.add(menu);
        std::vector<float> buf(512 * 2, 0.0f);
        device.mix(buf.data(), 512);
        device.paused = true;
        std::fill(buf.begin(), buf.end(), 0.0f);
        device.mix(buf.data(), 512);
        check(world->played == 512 && radio->played == 512, "the world's sounds and the radio hold while paused", world->played + radio->played);
        check(menu->played == 1024, "the menu still makes its sounds", menu->played);
        device.paused = false;
        device.mix(buf.data(), 512);
        check(world->played == 1024 && radio->played == 1024, "and carry on from the same spot when play resumes", world->played);
    }


    std::printf("Weapon grid\n");
    {
        using combat::WeaponId;
        // Directions: up is handguns, clockwise round to throwables up-left.
        check(slotToward({0.0f, -50.0f}, 22.0f) == int(GridSlot::Handgun) && slotToward({50.0f, 0.0f}, 22.0f) == int(GridSlot::Unarmed) &&
                  slotToward({-50.0f, 0.0f}, 22.0f) == int(GridSlot::Longarm) && slotToward({-40.0f, -40.0f}, 22.0f) == int(GridSlot::Throwable) &&
                  slotToward({35.0f, 35.0f}, 22.0f) == int(GridSlot::Equipment) && slotToward({5.0f, 5.0f}, 22.0f) == -1,
              "a push toward a slot points at it; a nudge inside the dead zone doesn't", 0);
        bool cellsOk = true;
        for (int i = 0; i < kGridSlots; ++i) {
            const glm::ivec2 c = slotCell(GridSlot(i));
            for (int j = 0; j < i; ++j)
                cellsOk = cellsOk && slotCell(GridSlot(j)) != c;
            cellsOk = cellsOk && c != glm::ivec2(1, 1);
        }
        check(cellsOk, "eight slots, each its own cell round the middle", 0);
        check(slotOf(WeaponId::Shotgun) == GridSlot::Longarm && slotOf(WeaponId::Bow) == GridSlot::Longarm &&
                  slotOf(WeaponId::Grenade) == GridSlot::Throwable && slotOf(WeaponId::Rocket) == GridSlot::Heavy,
              "long guns share the longarm slot, grenades are throwables, the rocket is heavy", 0);
        const GridStats shotgun = weaponStats(WeaponId::Shotgun), sniper = weaponStats(WeaponId::HuntingRifle),
                        pistol = weaponStats(WeaponId::Pistol), smg = weaponStats(WeaponId::Smg);
        check(shotgun.damage > pistol.damage && sniper.range > shotgun.range && sniper.accuracy > smg.accuracy &&
                  pistol.handling > sniper.handling,
              "the bars rank sensibly: shotgun hits hardest, the scoped rifle reaches and aims best, a pistol handles best", shotgun.damage);
        bool inRange = true;
        for (int i = 0; i < combat::kWeaponCount; ++i) {
            const GridStats st = weaponStats(WeaponId(i));
            for (float v : {st.damage, st.accuracy, st.handling, st.range, st.mods})
                inRange = inRange && v >= 0.0f && v <= 1.0f;
        }
        check(inRange, "every bar stays between empty and full", 0);

        GridHands hands;
        hands.owned[int(WeaponId::Pistol)] = hands.owned[int(WeaponId::Shotgun)] = hands.owned[int(WeaponId::HuntingRifle)] = true;
        hands.owned[int(WeaponId::Grenade)] = true;
        hands.magazine[int(WeaponId::Pistol)] = 15;
        hands.current = int(WeaponId::Shotgun);
        std::vector<GearEntry> gear{{"flashlight", "Beam Me Up", "Flashlight", "EQUIPMENT", 0, true, -1}};
        std::vector<ItemEntry> items{{1, "Bandage", 3}, {2, "Painkillers", 2}};
        WeaponGrid g;
        WeaponGrid::Input in;
        in.held = true;
        g.update(in, hands, gear, items, 1.0f / 60.0f);
        check(g.open() && g.hovered() == int(GridSlot::Longarm) && g.hoveredEntry() && g.hoveredEntry()->weapon == int(WeaponId::Shotgun),
              "it opens pointing at the gun in your hands", g.hovered());
        check(g.entries(GridSlot::Longarm).size() == 2 && g.entries(GridSlot::Smg).empty() && g.entries(GridSlot::Equipment).size() == 1,
              "only what you own fills the slots; gear goes under equipment", double(g.entries(GridSlot::Longarm).size()));
        const float t0 = g.timeScale();
        for (int i = 0; i < 9; ++i)
            g.update(in, hands, gear, items, 1.0f / 60.0f);
        const float tMid = g.timeScale();
        for (int i = 0; i < 12; ++i)
            g.update(in, hands, gear, items, 1.0f / 60.0f);
        check(t0 > 0.9f && tMid < t0 && tMid > 0.2f && std::abs(g.timeScale() - WeaponGrid::kSlowTo) < 1e-3f,
              "the world eases down to a tenth over 0.3 s, not at once", g.timeScale());
        check(g.backdrop() > 0.99f, "and blurs behind it", g.backdrop());
        WeaponGrid::Input cyc = in;
        cyc.cycle = 1;
        g.update(cyc, hands, gear, items, 1.0f / 60.0f);
        check(g.hoveredEntry() && g.hoveredEntry()->weapon == int(WeaponId::HuntingRifle), "Q / E cycles the long guns kept in the slot", 0);
        WeaponGrid::Input up = in;
        up.mouse = {0.0f, -80.0f};
        g.update(up, hands, gear, items, 1.0f / 60.0f);
        check(g.hovered() == int(GridSlot::Handgun) && g.hoveredEntry()->weapon == int(WeaponId::Pistol), "pushing up points at the handgun", g.hovered());
        WeaponGrid::Input drop = in;
        drop.drop = true;
        const auto dr = g.update(drop, hands, gear, items, 1.0f / 60.0f);
        check(dr.dropWeapon == int(WeaponId::Pistol), "X drops the weapon pointed at", dr.dropWeapon);
        WeaponGrid::Input right = in;
        right.mouse = {200.0f, 80.0f}; // swing round to the right (cursor sits at the reach)
        g.update(right, hands, gear, items, 1.0f / 60.0f);
        const auto noFists = g.update(drop, hands, gear, items, 1.0f / 60.0f);
        check(g.hovered() == int(GridSlot::Unarmed) && noFists.dropWeapon < 0, "you can't drop your fists", g.hovered());
        WeaponGrid::Input dn = in;
        dn.stick = {0.0f, 1.0f};
        g.update(dn, hands, gear, items, 1.0f / 60.0f);
        check(g.hovered() == int(GridSlot::Heavy) && g.hoveredEntry() == nullptr, "a stick points too; an empty slot shows nothing to take", g.hovered());
        WeaponGrid::Input back = in;
        back.stick = {-1.0f, 0.0f};
        g.update(back, hands, gear, items, 1.0f / 60.0f);
        WeaponGrid::Input let;
        const auto rel = g.update(let, hands, gear, items, 1.0f / 60.0f);
        check(!g.open() && rel.selectWeapon == int(WeaponId::HuntingRifle), "letting go takes out the long gun pointed at", rel.selectWeapon);
        for (int i = 0; i < 20; ++i)
            g.update(let, hands, gear, items, 1.0f / 60.0f);
        check(g.timeScale() > 0.999f && g.shown() == 0.0f, "and the world is back to full speed a moment later", g.timeScale());

        // Equipment and the ITEMS tab.
        WeaponGrid h;
        WeaponGrid::Input eq = in;
        eq.stick = {0.7f, 0.7f};
        h.update(eq, hands, gear, items, 1.0f / 60.0f);
        const auto gearPick = h.update(let, hands, gear, items, 1.0f / 60.0f);
        check(gearPick.equipGear == "flashlight" && gearPick.selectWeapon < 0, "letting go on equipment takes the gear out, not a weapon", 0);
        WeaponGrid::Input tab = in;
        tab.switchTab = true;
        h.update(tab, hands, gear, items, 1.0f / 60.0f);
        WeaponGrid::Input useFirst = in;
        useFirst.stick = {-0.7f, -0.7f}; // the first item sits top left, like a page
        useFirst.click = true;
        const auto used = h.update(useFirst, hands, gear, items, 1.0f / 60.0f);
        check(h.tab() == WeaponGrid::Tab::Items && used.useItem == 1, "RMB flips to ITEMS; a click uses the item pointed at", used.useItem);
        check(itemLabel("Wallgreed Bandages (3)") == "Wallgreed Bandages" && itemLabel("Beer") == "Beer",
              "pocket items lose the pack size in the grid", 0);
        const auto nothing = h.update(let, hands, gear, items, 1.0f / 60.0f);
        check(nothing.selectWeapon < 0 && nothing.equipGear.empty(), "letting go on the ITEMS tab takes nothing out", 0);
    }


    std::printf("Workouts and needs\n");
    {
        using body::Workouts;
        using body::WorkoutKind;
        const float hourPerSec = 1.0f / body::kSecondsPerGameHour;
        Workouts w;
        Workouts::Doing run;
        run.running = true;
        // 19 s of running: nothing yet; the 20th second earns the first chunk.
        for (int i = 0; i < 19 * 60; ++i)
            w.step(run, 1.0f / 60.0f, hourPerSec / 60.0f);
        check(w.takeNotes().empty(), "under 20 s of running says nothing", 0);
        for (int i = 0; i < 61; ++i)
            w.step(run, 1.0f / 60.0f, hourPerSec / 60.0f);
        auto notes = w.takeNotes();
        check(notes.size() == 1 && notes[0].title == "Cardio Workout" && notes[0].line == "+2%" && std::abs(notes[0].progress - 0.2f) < 0.01f,
              "20 s of running: \"Cardio Workout +2%\" with the ring a fifth round", notes.empty() ? -1.0 : notes[0].progress);
        Workouts::Doing swim;
        swim.swimming = true;
        for (int i = 0; i < 30 * 60 + 1; ++i)
            w.step(swim, 1.0f / 60.0f, hourPerSec / 60.0f);
        notes = w.takeNotes();
        check(notes.size() == 1 && notes[0].line == "+4%", "30 s of swimming earns +4%", notes.size());
        for (int i = 0; i < 40 * 60 + 1; ++i)
            w.step(run, 1.0f / 60.0f, hourPerSec / 60.0f);
        notes = w.takeNotes();
        check(!notes.empty() && notes.back().line.find("Workout complete") == 0 && w.levelProgress(WorkoutKind::Cardio) > 0.09f &&
                  w.sessionsToday(WorkoutKind::Cardio) == 1,
              "reaching 10% finishes the session and banks it toward the next level", w.levelProgress(WorkoutKind::Cardio));
        check(w.takeFitness() > 0.0f, "a finished session makes Teo fitter", 0);

        // Started, then left: the window runs out.
        Workouts w2;
        for (int i = 0; i < 20 * 60 + 1; ++i)
            w2.step(run, 1.0f / 60.0f, hourPerSec / 60.0f);
        w2.takeNotes();
        w2.passHours(Workouts::kWindowHours * 0.8f);
        notes = w2.takeNotes();
        check(notes.size() == 1 && notes[0].line == "Workout window closing...", "three quarters through the window: a reminder", notes.size());
        w2.passHours(Workouts::kWindowHours * 0.3f);
        notes = w2.takeNotes();
        check(notes.size() == 1 && notes[0].title == "Workout incomplete" && notes[0].line == "Gains lost." && notes[0].bad &&
                  w2.levelProgress(WorkoutKind::Cardio) == 0.0f,
              "the window runs out: \"Workout incomplete - Gains lost\", nothing banked", notes.size());

        // Strength: blows landed; neglect costs a level.
        Workouts w3;
        w3.setLevel(WorkoutKind::Strength, 4);
        Workouts::Doing hit;
        hit.blowsLanded = 1;
        w3.step(hit, 0.1f, 0.0f);
        check(w3.takeNotes().empty(), "one blow alone says nothing", 0);
        w3.step(hit, 0.1f, 0.0f);
        notes = w3.takeNotes();
        check(notes.size() == 1 && notes[0].title == "Strength Workout" && notes[0].line == "+2%", "every second blow landed: Strength +2%", notes.size());
        w3.passHours(Workouts::kNeglectHours + 1.0f);
        notes = w3.takeNotes();
        bool lost = false;
        for (const auto& n : notes)
            lost = lost || (n.title == "Strength Workout" && n.line == "You lost a level." && n.bad);
        check(lost && w3.level(WorkoutKind::Strength) == 3, "two game days without training: \"You lost a level\"", w3.level(WorkoutKind::Strength));
        check(w3.level(WorkoutKind::Cardio) == 1, "and a stat never drops below level 1", w3.level(WorkoutKind::Cardio));

        // The gym: a whole session; three a day at most.
        Workouts w4;
        for (int i = 0; i < 3; ++i)
            w4.gymSession();
        w4.takeNotes();
        w4.gymSession();
        notes = w4.takeNotes();
        check(w4.sessionsToday(WorkoutKind::Strength) == 3 && notes.size() == 1 && notes[0].line == "You've trained enough for today.",
              "three sessions a day count; the fourth is turned away", w4.sessionsToday(WorkoutKind::Strength));
        w4.passHours(24.0f);
        w4.gymSession();
        check(w4.sessionsToday(WorkoutKind::Strength) == 1, "and a new day starts the count again", w4.sessionsToday(WorkoutKind::Strength));
        // Ten sessions make a level.
        Workouts w5;
        for (int d = 0; d < 4; ++d) {
            for (int i = 0; i < 3; ++i)
                w5.gymSession();
            w5.passHours(24.0f);
        }
        check(w5.level(WorkoutKind::Strength) == 2, "ten finished sessions: a level up", w5.level(WorkoutKind::Strength));
        // Saving.
        std::ostringstream out;
        w5.save(out);
        Workouts w6;
        std::istringstream in(out.str());
        std::string line;
        int loaded = 0;
        while (std::getline(in, line))
            if (line.rfind("body workout ", 0) == 0 && w6.loadLine(line.substr(13)))
                ++loaded;
        check(loaded == 2 && w6.level(WorkoutKind::Strength) == 2 && std::abs(w6.levelProgress(WorkoutKind::Strength) - w5.levelProgress(WorkoutKind::Strength)) < 1e-4f,
              "levels and progress survive a save", loaded);

        // The body: running builds cardio, the gym builds strength, both through Body.
        body::Body b;
        body::Activity a;
        a.speed = 5.0f;
        for (int i = 0; i < 21 * 60; ++i)
            b.step(a, 1.0f / 60.0f);
        bool cardio = false;
        for (const auto& n : b.workouts().takeNotes())
            cardio = cardio || n.title == "Cardio Workout";
        check(cardio, "Body: a jog through town ticks the cardio workout", 0);

        // Needs: hunger and tiredness only on the way down.
        using body::needNotes;
        auto nn = needNotes({}, {"Hungry"});
        check(nn.size() == 1 && nn[0].title == "Hungry" && nn[0].line == "Health recovery is affected until fed.",
              "getting hungry: \"Hungry - Health recovery is affected until fed.\"", nn.size());
        check(needNotes({"Hungry"}, {"Hungry"}).empty() && needNotes({"Starving"}, {"Hungry"}).empty(),
              "said once, and not again on the way back up from starving", 0);
        nn = needNotes({"Hungry"}, {"Starving", "Tired"});
        check(nn.size() == 2 && nn[0].title == "Starving" && nn[1].title == "Tired", "starving and tired each get their own", nn.size());
    }

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll HUD checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
