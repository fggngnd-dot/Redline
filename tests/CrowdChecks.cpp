// Headless checks of the crowds (game/src/crowds/, milestone C1, game day):
//
//   * the venues: Wriggly Field and Shoulder Field have thousands of seats,
//     every seat on one of the landmark's own seating steps, facing the field;
//   * the poses: every crowd pose builds, sitting poses keep the hips at seat
//     height and standing ones on the feet, cheering arms go up;
//   * the games: over many seeded ballgames the scoring, strikeouts, walks and
//     home runs land near real major-league rates; games end properly (no
//     bottom of the 9th when the home side leads, walk-offs end it); the same
//     day plays the same game; football Sundays score like the NFL;
//   * the day: the bowl fills from the gates opening to the first pitch, to
//     how many tickets sold (summer weekend > April weeknight), and empties
//     after the last out;
//   * the crowd: a Grubs home run puts most home fans on their feet and the
//     road fans' hands on their heads; a close call draws boos; the
//     seventh-inning stretch stands nearly everyone up; the wave runs at
//     ~12 m/s (about 20 seats a second) and dies out after a few laps;
//   * cost: a full bowl steps in well under a millisecond.
//
// Run RedlineCrowdChecks; it returns non-zero if any check failed.

#include "Landmarks.h"
#include "World.h"
#include "crowds/Ballgame.h"
#include "crowds/CrowdPoses.h"
#include "crowds/Crowds.h"
#include "life/Life.h"
#include "motion/Motion.h"

#include <redline/physics/Humanoid.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::crowds;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

double ms(std::chrono::steady_clock::time_point t0)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

int countPose(const Venue& v, float now, std::initializer_list<Pose> poses, bool visitors)
{
    int n = 0;
    for (const Fan& f : v.fans) {
        if (f.visitor != visitors || now < f.poseStart)
            continue;
        for (Pose p : poses)
            if (f.pose == p)
                ++n;
    }
    return n;
}

int countFans(const Venue& v, bool visitors)
{
    int n = 0;
    for (const Fan& f : v.fans)
        n += f.visitor == visitors ? 1 : 0;
    return n;
}

} // namespace

int main()
{
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    life::LifeSystem life(*world);

    std::printf("Venues:\n");
    CrowdSystem crowds(*world, &life);
    check(crowds.venues().size() == 2, "two venues (Wriggly Field, Shoulder Field)", double(crowds.venues().size()));
    for (const Venue& v : crowds.venues()) {
        std::printf("    %s: %zu seats in %zu sections, %.0f m round, field at (%.0f, %.0f, %.0f), ground (%.0f, %.0f)-(%.0f, %.0f)\n", v.name.c_str(), v.seats.size(), v.sections.size(), v.ringLength, v.focus.x, v.focus.y, v.focus.z, v.min.x, v.min.y, v.max.x, v.max.y);
        check(v.seats.size() > 4000, v.name + " has thousands of seats", double(v.seats.size()));
        // Every seat on a step of the landmark's own seating, facing the field.
        const LandmarkPlacement* lp = nullptr;
        for (const LandmarkPlacement& l : world->landmarks())
            if (l.id == v.landmark)
                lp = &l;
        const auto banks = landmarkSeating(*lp, world->settings().kerbHeight);
        int onStep = 0, facing = 0;
        for (const Seat& s : v.seats) {
            const glm::vec2 p{s.feet.x, s.feet.z};
            for (const SeatingBank& b : banks) {
                const glm::vec2 t = glm::normalize(b.b - b.a);
                const float along = glm::dot(p - b.a, t), back = glm::dot(p - b.a, b.back);
                if (along < -0.1f || along > glm::length(b.b - b.a) + 0.1f || back < -0.05f || back > b.depth + 0.05f)
                    continue;
                const int row = std::min(b.rows - 1, int(back / (b.depth / float(b.rows))));
                const float top = b.y0 + (b.y1 - b.y0) / float(b.rows) * float(row + 1);
                if (std::abs(top - s.feet.y) < 0.02f) {
                    ++onStep;
                    const glm::vec2 fwd{std::sin(s.yaw), std::cos(s.yaw)};
                    if (glm::dot(fwd, -b.back) > 0.99f)
                        ++facing;
                    break;
                }
            }
        }
        check(onStep == int(v.seats.size()), v.name + ": every seat on a step of its seating", double(onStep));
        check(facing == int(v.seats.size()), v.name + ": every seat faces the field", double(facing));
        // Seats don't overlap: no two within 0.5 m.
        int tooClose = 0;
        for (size_t i = 1; i < v.seats.size(); ++i)
            if (glm::length(v.seats[i].feet - v.seats[i - 1].feet) < 0.5f)
                ++tooClose;
        check(tooClose == 0, v.name + ": neighbouring seats at least 0.5 m apart", double(tooClose));
    }

    std::printf("Poses:\n");
    {
        redline::physics::HumanoidRig rig;
        int built = 0, sane = 0;
        float sitHip = 0.0f, standHip = 0.0f, cheerHand = 0.0f, sitHand = 0.0f;
        for (int p = 0; p < int(Pose::Count); ++p)
            for (int v = 0; v < kPoseVariants; ++v) {
                redline::physics::HumanoidPose hp;
                crowdPose(Pose(p), 0.4f, v, 0.45f, 1.0f, hp);
                std::array<redline::physics::BoneTransform, redline::physics::BoneCount> w;
                rig.poseToWorld(hp, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), w);
                ++built;
                bool ok = true;
                for (const auto& b : w)
                    ok = ok && std::isfinite(b.position.x) && b.position.y > -0.2f && b.position.y < 2.6f;
                sane += ok ? 1 : 0;
                if (Pose(p) == Pose::Sit && v == 0) {
                    sitHip = w[redline::physics::Pelvis].position.y;
                    sitHand = w[redline::physics::ForeArmR].position.y;
                }
                if (Pose(p) == Pose::Stand && v == 0)
                    standHip = w[redline::physics::Pelvis].position.y;
                if (Pose(p) == Pose::StandCheer && v == 0)
                    cheerHand = w[redline::physics::ForeArmR].position.y;
            }
        check(sane == built, "every crowd pose builds a sane body", double(sane));
        check(sitHip > 0.42f && sitHip < 0.7f, "sitting: hips just above the seat (m)", sitHip);
        check(standHip > 0.85f && standHip < 1.12f, "standing: hips at standing height (m)", standHip);
        check(cheerHand > sitHand + 0.5f && cheerHand > 1.5f, "cheering: elbows up above the head (m)", cheerHand);
    }

    std::printf("Ballgames (500 seeded games):\n");
    {
        int games = 0, homeWins = 0, pa = 0, k = 0, bb = 0, hr = 0, runs = 0, walkOffs = 0, badEnds = 0, extras = 0;
        for (int g = 0; g < 500; ++g) {
            Ballgame bg;
            bg.paceSeconds = 0.0f;
            bg.begin(uint64_t(g) * 17 + 3, 13.33f, 16.38f);
            std::vector<Play> plays;
            float hour = 13.33f;
            for (int i = 0; i < 20000 && !bg.over(); ++i) {
                hour += 3.05f / 600.0f;
                bg.step(hour, 1.0f, true, plays);
            }
            ++games;
            homeWins += bg.homeScore() > bg.awayScore() ? 1 : 0;
            runs += bg.homeScore() + bg.awayScore();
            if (bg.homeScore() == bg.awayScore() || !bg.over())
                ++badEnds;
            if (bg.inning() > 9)
                ++extras;
            for (const Play& p : plays) {
                if (p.kind == PlayKind::InningOver || p.kind == PlayKind::Stretch || p.kind == PlayKind::GameOver ||
                    p.kind == PlayKind::CloseCall || p.kind == PlayKind::PitchingChange)
                    continue;
                ++pa;
                k += p.kind == PlayKind::Strikeout;
                bb += p.kind == PlayKind::Walk;
                hr += p.kind == PlayKind::HomeRun;
                walkOffs += p.walkOff;
                // The Grubs never bat in the bottom of the 9th already ahead.
                if (p.homeBatting && p.inning >= 9 && p.homeScore - p.runs > p.awayScore && !p.walkOff)
                    ++badEnds;
            }
        }
        const double rpg = double(runs) / double(games) / 2.0;
        std::printf("    %.2f runs a team a game, K %.1f%%, BB %.1f%%, HR %.1f%% of %d PA, home wins %.0f%%, %d walk-offs, %d extra-inning games\n",
                    rpg, 100.0 * k / pa, 100.0 * bb / pa, 100.0 * hr / pa, pa, 100.0 * homeWins / games, walkOffs, extras);
        check(rpg > 3.6 && rpg < 5.6, "runs per team per game near MLB's ~4.5", rpg);
        check(double(k) / pa > 0.19 && double(k) / pa < 0.26, "strikeout rate near 22.7%", double(k) / pa);
        check(double(bb) / pa > 0.065 && double(bb) / pa < 0.105, "walk rate near 8.6%", double(bb) / pa);
        check(double(hr) / pa > 0.022 && double(hr) / pa < 0.04, "home run rate near 3.1%", double(hr) / pa);
        check(double(pa) / games > 66.0 && double(pa) / games < 86.0, "about 76 plate appearances a game", double(pa) / games);
        check(badEnds == 0, "every game ends with a winner, no needless bottom of the 9th", badEnds);
        check(walkOffs > 10, "walk-offs happen", walkOffs);
        // The same day, the same game.
        Ballgame a, b;
        a.begin(99, 13.33f, 16.38f);
        b.begin(99, 13.33f, 16.38f);
        std::vector<Play> pa1, pb1;
        a.step(17.0f, 1.0f, false, pa1);
        b.step(17.0f, 1.0f, false, pb1);
        check(a.homeScore() == b.homeScore() && a.awayScore() == b.awayScore() && a.over() && b.over(),
              "the same seed plays the same game", double(a.homeScore()));
    }
    {
        int total = 0, games = 0;
        for (int g = 0; g < 200; ++g) {
            FootballGame fg;
            fg.begin(uint64_t(g), 12.0f, 15.25f);
            std::vector<FootballGame::Play> plays;
            fg.step(16.5f, 1.0f, false, plays);
            if (fg.over())
                ++games;
            std::sscanf(fg.scoreLine().c_str(), "Final: Bores %*d"); // (format check below)
            int h = 0, aw = 0;
            char name[64] = {};
            if (std::sscanf(fg.scoreLine().c_str(), "Final: Bores %d, %63[^0-9] %d", &h, name, &aw) == 3)
                total += h + aw;
        }
        const double ppg = double(total) / 200.0 / 2.0;
        std::printf("    football: %.1f points a team a game\n", ppg);
        check(games == 200, "every football game finishes", games);
        check(ppg > 14.0 && ppg < 32.0, "football points per team near the NFL's ~22", ppg);
    }

    std::printf("Game day at Wriggly Field:\n");
    {
        // A summer Saturday afternoon.
        life.setTime(5 * 24.0 + 11.0, 190.0f, 0.0f);
        CrowdSystem c(*world, &life);
        c.forceGame(0, 13.33f);
        const glm::vec3 inStands = c.venues()[0].focus + glm::vec3(-20.0f, 8.0f, 20.0f);
        auto run = [&](double from, double to, float dt) {
            for (double h = from; h < to; h += double(dt) / 120.0)
                c.step(5 * 24.0 + h, dt, inStands);
        };
        run(11.0, 11.5, 0.5f);
        const Venue& v = c.venues()[0];
        check(v.gameDay, "a game today", v.gameDay);
        const size_t early = v.fans.size();
        run(11.5, 13.33, 0.5f);
        const size_t atFirstPitch = v.fans.size();
        std::printf("    %zu fans at 11:30, %zu at the first pitch, %.0f%% of tickets sold, %zu seats\n", early, atFirstPitch,
                    100.0f * v.attendance, v.seats.size());
        check(early < atFirstPitch / 2, "the bowl fills as the gates open (half full by 11:30 at most)", double(early));
        check(atFirstPitch > size_t(0.6f * float(v.seats.size())), "mostly full by the first pitch", double(atFirstPitch));
        check(countFans(v, true) > 0 && countFans(v, true) < int(v.fans.size() / 4), "a share of road fans", countFans(v, true));

        // A Grubs home run: home fans up, road fans down.
        auto t0 = std::chrono::steady_clock::now();
        run(13.33, 14.0, 1.0f / 60.0f);
        const double stepMs = ms(t0) / ((14.0 - 13.33) * 120.0 * 60.0);
        std::printf("    step with %zu fans: %.3f ms\n", v.fans.size(), stepMs);
        check(stepMs < 0.5, "a full bowl steps in under half a millisecond", stepMs);
        CrowdSystem& cm = c;
        Venue& vm = cm.venues()[0];
        // A Grubs home run (as the game would report it).
        {
            cm.takeMoments();
            const int homeFans = countFans(vm, false);
            cm.reactNow(0, 1.0f, 0.95f, false, "Home run!");
            for (int i = 0; i < 40; ++i)
                cm.step(5 * 24.0 + 14.0, 1.0f / 60.0f, inStands);
            const float now = cm.time();
            const int homeUp = countPose(vm, now, {Pose::StandCheer, Pose::StandClap, Pose::SitCheer, Pose::SitClap}, false);
            const int roadDown = countPose(vm, now, {Pose::SitGroan, Pose::StandGroan, Pose::SitBoo}, true);
            std::printf("    a home run: %d of %d home fans cheering, %d of %d road fans groaning\n", homeUp, homeFans, roadDown,
                        countFans(vm, true));
            check(homeUp > homeFans / 2, "most home fans cheer a Grubs home run", homeUp);
            check(roadDown > countFans(vm, true) / 3, "road fans groan at it", roadDown);
            bool roar = false;
            for (const CrowdMoment& m : cm.takeMoments())
                roar = roar || m.kind == CrowdMoment::Kind::Roar;
            check(roar, "a home run is a roar for the sound", roar);
            // Back in their seats ten seconds later.
            for (int i = 0; i < 60 * 12; ++i)
                cm.step(5 * 24.0 + 14.0, 1.0f / 60.0f, inStands);
            const int stillUp = countPose(vm, cm.time(), {Pose::StandCheer}, false);
            check(stillUp < homeFans / 4, "and back down in their seats soon after", stillUp);
        }
        // The wave.
        {
            cm.startWave(0);
            const float start = cm.time();
            std::vector<std::pair<float, float>> passes; // (time, around) as seats rise
            float lastT = start;
            for (int i = 0; i < 60 * 240; ++i) {
                cm.step(5 * 24.0 + 14.1, 1.0f / 60.0f, inStands);
                for (const Fan& f : vm.fans)
                    if (f.pose == Pose::StandWave && std::abs(f.poseStart - cm.time()) < 1e-4f)
                        passes.push_back({cm.time(), vm.seats[f.seat].around});
                if (!vm.waveOn) {
                    lastT = cm.time();
                    break;
                }
                lastT = cm.time();
            }
            // Speed: a fit of position against time over the first half lap.
            double st = 0, sa = 0, stt = 0, sta = 0;
            int n = 0;
            const float a0 = passes.empty() ? 0.0f : passes.front().second;
            for (const auto& [t, a] : passes) {
                float d = a - a0;
                if (d < 0.0f)
                    d += vm.ringLength;
                if (t - start > vm.ringLength * 0.5f / 12.0f)
                    break;
                st += t; sa += d; stt += double(t) * t; sta += double(t) * d;
                ++n;
            }
            const double speed = n > 2 ? (n * sta - st * sa) / (n * stt - st * st) : 0.0;
            std::printf("    the wave: %zu seats rose, %.1f m/s, lasted %.0f s\n", passes.size(), speed, lastT - start);
            check(speed > 10.0 && speed < 14.0, "the wave runs at ~12 m/s", speed);
            check(passes.size() > vm.fans.size() / 2, "most of the crowd joins the wave", double(passes.size()));
            check(!vm.waveOn, "the wave dies out after a few laps", vm.waveOn);
        }
        // The stretch, then the end of the game.
        {
            cm.stretchNow(0);
            for (int i = 0; i < 60 * 4; ++i)
                cm.step(5 * 24.0 + 14.2, 1.0f / 60.0f, inStands);
            const int up = countPose(vm, cm.time(), {Pose::StandSing, Pose::StandClap}, false) +
                           countPose(vm, cm.time(), {Pose::StandSing, Pose::StandClap}, true);
            std::printf("    the stretch: %d of %zu standing to sing\n", up, vm.fans.size());
            check(up > int(vm.fans.size()) * 3 / 4, "nearly everyone stands for the stretch", up);
            bool stretch = false;
            for (int i = 0; i < 60 * 60 * 8 && !stretch && !vm.ballgame.over(); ++i) {
                cm.step(5 * 24.0 + 14.2 + double(i) / (60.0 * 120.0), 1.0f / 60.0f, inStands);
                for (const CrowdMoment& m : cm.takeMoments())
                    stretch = stretch || m.kind == CrowdMoment::Kind::Stretch;
            }
            check(stretch, "the game itself calls the seventh-inning stretch", stretch);
            run(15.9, 18.5, 1.0f);
            check(vm.ballgame.over(), "the game's over by 6:30", vm.ballgame.over());
            check(vm.fans.empty(), "the bowl has emptied by 6:30", double(vm.fans.size()));
        }
    }
    {
        // Ticket sales: a summer Saturday vs an April Tuesday night.
        life.setTime(5 * 24.0 + 11.0, 190.0f, 0.0f);
        CrowdSystem a(*world, &life);
        a.forceGame(0, 13.33f);
        a.step(5 * 24.0 + 12.0, 0.1f, glm::vec3(0.0f));
        life.setTime(1 * 24.0 + 11.0, 100.0f, 0.0f);
        CrowdSystem b(*world, &life);
        b.forceGame(0, 19.08f);
        b.step(1 * 24.0 + 18.0, 0.1f, glm::vec3(0.0f));
        std::printf("    tickets: %.0f%% summer Saturday, %.0f%% April Tuesday night\n", 100.0f * a.venues()[0].attendance,
                    100.0f * b.venues()[0].attendance);
        check(a.venues()[0].attendance > b.venues()[0].attendance + 0.1f, "a summer Saturday sells more than an April weeknight",
              a.venues()[0].attendance - b.venues()[0].attendance);
    }
    {
        // A close call: boos from the home crowd.
        life.setTime(5 * 24.0 + 11.0, 190.0f, 0.0f);
        CrowdSystem c(*world, &life);
        c.forceGame(0, 13.33f);
        const glm::vec3 inStands = c.venues()[0].focus;
        int boos = 0;
        for (int i = 0; i < 60 * 60 * 20; ++i) {
            c.step(5 * 24.0 + 13.33 + double(i) / (60.0 * 120.0), 1.0f / 60.0f, inStands);
            for (const CrowdMoment& m : c.takeMoments())
                boos += m.kind == CrowdMoment::Kind::Boo;
        }
        check(boos > 0, "the crowd boos a call now and then", boos);
    }

    std::printf("\n%s: %d check(s) failed\n", g_failures ? "FAILED" : "PASSED", g_failures);
    return g_failures ? 1 : 0;
}
