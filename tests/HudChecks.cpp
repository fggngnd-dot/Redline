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
//   * the 3D minimap: downtown lots give real building boxes with heights.
//
// Run RedlineHudChecks; non-zero exit if any check failed.

#include "World.h"
#include "WorldMeshes.h"
#include "hud/HudLogic.h"
#include "redline/Audio.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <glm/geometric.hpp>
#include <cstdio>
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

        // Surrounded (the Monday night playtest: six stars, the Guard on every
        // side): the rim must not fill up red and blue; only what stands out shows.
        std::vector<Threat> ring;
        for (int k = 0; k < 24; ++k) {
            const float a = 2.0f * kPi * float(k) / 24.0f;
            ring.push_back({me + 40.0f * glm::vec2(std::sin(a), std::cos(a)), ThreatKind::Police, 1.0f});
        }
        edgeGlow(ring, me, fwd, n, out);
        float cover = 0.0f;
        for (const EdgeSample& e : out)
            cover += e.police / float(n);
        check(cover <= kMaxEdgeCover + 1e-4f, "surrounded by police, the glow covers little of the rim", cover);
        ring.push_back({me + glm::vec2(0.0f, 8.0f), ThreatKind::Police, 1.0f});
        ring.push_back({me + glm::vec2(-12.0f, 30.0f), ThreatKind::Shooter, 1.0f});
        edgeGlow(ring, me, fwd, n, out);
        check(out[size_t(sampleAt(shotFrom, n))].shooter > 0.9f, "...but a shooter among them still lights his edge",
              out[size_t(sampleAt(shotFrom, n))].shooter);
        cover = 0.0f;
        for (const EdgeSample& e : out)
            cover += e.police / float(n);
        check(cover <= kMaxEdgeCover + 1e-4f, "...and the police glow stays thin", cover);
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

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll HUD checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
