// Headless: can the courses be driven, and what are each driver's chances?
//   LoadedDeckRaceChecks            the checks
//   LoadedDeckRaceChecks odds 200   races 200 nights on each course and prints who wins
//   LoadedDeckRaceChecks talk       one night on each, every ten seconds of it (talk 60 shiba: that course, every second)
//   LoadedDeckRaceChecks map x.txt  the courses' points, to draw
#include "tokyo/Race.h"

#include <redline/Textures.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>

using namespace deck;
using namespace deck::tokyo;

namespace {
int g_failed = 0;
void check(bool ok, const char* what)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    g_failed += !ok;
}
// The twin by itself on a flat road: how it pulls, stops, corners and falls.
void ride(bool print)
{
    constexpr float dt = 1 / 60.0f;
    redline::physics::PhysicsWorld world;
    world.addStatic(new JPH::BoxShape(JPH::Vec3(900, 1, 900)), {0.0f, -1.0f, 0.0f});
    redline::physics::DriverInput in;
    for (float wet : {0.0f, 1.0f}) {
        Motorbike b(world, {0, 0.03f, -800}, 0.0f, {});
        auto step = [&] {
            b.drive(in, dt, wet);
            world.step(dt);
            b.settle(dt);
        };
        in = {};
        for (int k = 0; k < 90; ++k)
            step();
        const bool stands = !b.fallen() && std::abs(b.lean()) < 0.05f;
        in.throttle = 1.0f;
        float t = 0.0f, hundred = 0.0f, most = 0.0f;
        for (; t < 30.0f && !b.fallen(); t += dt) {
            step();
            if (hundred <= 0.0f && b.state().forwardSpeed > 27.78f)
                hundred = t;
            most = std::max(most, b.state().forwardSpeed);
        }
        in = {};
        while (b.state().forwardSpeed > 27.78f)
            step();
        const float z = b.state().position.z;
        in.brake = 1.0f;
        for (int k = 0; k < 900 && b.state().forwardSpeed > 0.3f && !b.fallen(); ++k) {
            step();
            if (print && k % 12 == 0)
                std::printf("    braking %.1f s, %.1f m/s, steer %.3f lean %.2f slip %.2f\n", k * dt, b.state().forwardSpeed, b.steer(), b.lean(), b.slip());
        }
        const float stop = b.state().position.z - z;
        std::printf("twin, %s: stands %d, 0-100 in %.1f s, %.0f km/h, 100-0 in %.0f m%s%s\n", wet > 0 ? "wet" : "dry", stands, double(hundred), double(most) * 3.6, double(stop), b.fallen() ? ", FELL: " : "", b.why());
        check(stands && !b.fallen(), "it stands, pulls and stops on its wheels");
        check(hundred > 5.0f && hundred < 13.0f && most > 36.0f && most < 47.0f, "about as quick as a 305 twin");
        for (float v : {6.0f, 12.0f, 20.0f, 30.0f}) {
            b.lift({0, 0.03f, -500}, 0.0f);
            in = {};
            in.steer = 0.0f;
            float held = 0.0f, lean = 0.0f;
            int n = 0;
            for (int k = 0; k < 60 * 16 && !b.fallen(); ++k) {
                in.throttle = std::clamp((v - b.state().forwardSpeed) * 3.0f, 0.0f, 1.0f);
                in.steer = b.state().forwardSpeed > v - 0.6f || n ? 1.0f : 0.0f;
                const glm::vec3 was = b.state().velocity;
                step();
                if (print && k > 60 * 15 && k % 15 == 0)
                    std::printf("    %4.1f s at %.0f %.2f %.0f, %.1f m/s, steer %.3f lean %.2f slip %.2f gear %d wheels %d yaw %.2f\n", k * dt, b.state().position.x, b.state().position.y, b.state().position.z, b.state().forwardSpeed, b.steer(), b.lean(), b.slip(), b.state().gear, b.state().wheelsOnGround, glm::degrees(std::atan2(b.state().velocity.x, b.state().velocity.z) - std::atan2((b.state().rotation * glm::vec3(0, 0, 1)).x, (b.state().rotation * glm::vec3(0, 0, 1)).z)));
                if (in.steer > 0.0f && ++n > 150) {
                    const glm::vec3 a = (b.state().velocity - was) / dt;
                    held += (glm::length(glm::vec2(a.x, a.z)) / 9.81f - held) * 0.03f;
                    lean = b.lean();
                }
            }
            if (print || b.fallen())
                std::printf("  bars hard over at %.0f km/h: %.2f g, leaning %.0f degrees, slip %.2f, now %.0f km/h%s%s\n", double(v) * 3.6, double(held), double(lean) * 57.3, double(b.slip()), double(b.state().forwardSpeed) * 3.6, b.fallen() ? ", FELL: " : "", b.why());
            check(!b.fallen(), "hard over, it corners and stays up");
        }
    }
}
} // namespace

int main(int argc, char** argv)
{
    City city;
    if (!city.load(redline::assetPath("deck/city/tokyo.bin")))
        return 2;
    Expressway road(city);
    const Network net(city);
    const Course courses[2] = {shibaCourse(road), ginzaCourse(city, net, 3)};
    const Garage garage; // unloaded: only the numbers
    if (argc > 2 && !std::strcmp(argv[1], "map")) {
        std::ofstream f(argv[2]);
        for (const Course& c : courses)
            for (size_t i = 0; i < c.mid.points.size(); ++i) {
                const float s = c.mid.along[i];
                const glm::vec2 m = c.mid.points[i], l = c.at(s, -c.left[i]), r = c.at(s, c.right[i]), o = c.at(s, c.line[i]);
                f << c.id << ' ' << m.x << ' ' << m.y << ' ' << l.x << ' ' << l.y << ' ' << r.x << ' ' << r.y << ' ' << o.x << ' ' << o.y << ' ' << c.bend[i] << '\n';
            }
        for (const glm::vec2& p : road.slip().points)
            f << "slip " << p.x << ' ' << p.y << '\n';
        return 0;
    }
    if (argc < 2 || !std::strcmp(argv[1], "ride")) {
        ride(argc > 1);
        if (argc > 1)
            return g_failed != 0;
    }
    const bool odds = argc > 1 && !std::strcmp(argv[1], "odds"), talk = argc > 1 && !std::strcmp(argv[1], "talk");
    const int nights = odds && argc > 2 ? std::max(1, std::atoi(argv[2])) : talk ? 1 : 4;
    constexpr float dt = 1 / 60.0f, wet = 1.0f;
    const int every = argc > 2 && talk ? std::max(1, std::atoi(argv[2])) : 600;
    for (const Course& c : courses) {
        if (argc > 3 && c.id != argv[3])
            continue;
        float narrow = 99.0f;
        for (size_t i = 0; i < c.left.size(); ++i)
            narrow = std::min(narrow, c.left[i] + c.right[i]);
        std::printf("%s: %.0f m, narrowest %.1f m\n", c.id.c_str(), double(c.distance()), double(narrow));
        redline::physics::PhysicsWorld world;
        road.solid(world);
        world.addStatic(new JPH::BoxShape(JPH::Vec3(560, 1, 480)), {-150.0f, -1.0f, 350.0f}); // Ginza, flat
        std::vector<int> wins(racers().size(), 0), out(racers().size(), 0);
        double time = 0.0, last = 0.0, cost = 0.0;
        long steps = 0;
        int finished = 0, won = 0;
        for (int n = 0; n < nights; ++n) {
            Rng rng(uint64_t(n) * 31u + 5u);
            std::vector<int> field;
            for (int i = 0; i < int(racers().size()); ++i)
                if (racers()[size_t(i)].rides == c.bikes)
                    field.push_back(i);
            for (size_t i = field.size(); i-- > 1;)
                std::swap(field[i], field[rng.below(uint32_t(i + 1))]);
            Race race(world, garage, c, field, false, uint64_t(n) + 1000u, wet);
            auto step = [&] {
                race.drive(dt, wet, {});
                world.step(dt);
                race.settle(dt, nullptr);
            };
            for (int k = 0; k < 90; ++k)
                step();
            race.go();
            const auto t0 = std::chrono::steady_clock::now();
            for (int k = 0; k < 60 * 400 && race.phase() != Race::Phase::Over; ++k, ++steps) {
                step();
                if (talk)
                    for (const auto& r : race.runners())
                        if (r.bike && !r.bike->fallen() && r.stuck > 1.0f && r.stuck < 1.0f + dt)
                            std::printf("  %s is stuck at %.1f %.2f %.1f (s %.0f off %.1f), lean %.2f, wheels %d\n", racers()[size_t(r.racer)].name, r.at.x, r.at.y, r.at.z, r.s, r.off, r.bike->lean(), r.state().wheelsOnGround);
                        else if (r.bike && r.bike->fallen() && r.bike->down() < dt * 0.5f)
                            std::printf("  %s falls (%s): s %.0f off %.1f, %.0f km/h, limit %.0f, room %.1f %.1f\n", racers()[size_t(r.racer)].name, r.bike->why(), double(r.s), double(r.off), double(glm::length(r.bike->thrown())) * 3.6, double(r.limit[c.index(r.s)]) * 3.6, double(c.room(r.s, -1)), double(c.room(r.s, 1)));
                if (talk && k % every == 0) {
                    std::printf("%5.0f s", double(race.clock()));
                    for (const auto& r : race.runners())
                        std::printf("  %d:%-6.6s s%5.0f o%+4.1f %3.0f%s", r.place, racers()[size_t(r.racer)].name, double(r.s), double(r.off), double(r.speed) * 3.6, r.out ? "X" : r.time >= 0 ? "F" : r.bike && r.bike->fallen() ? "v" : " ");
                    std::printf("\n");
                }
            }
            cost += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            for (const auto& r : race.runners()) {
                out[size_t(r.racer)] += r.time < 0.0f;
                finished += r.time >= 0.0f;
                last = std::max(last, double(r.time));
            }
            if (race.winner() >= 0) {
                const auto& w = race.runners()[size_t(race.winner())];
                ++wins[size_t(w.racer)];
                ++won;
                time += double(w.time);
            }
        }
        std::printf("  %d nights: the winner takes %.0f s, the last ever in took %.0f s; %.2f ms a step\n", nights, time / std::max(won, 1), last, cost / double(std::max(steps, 1L)));
        for (size_t i = 0; i < wins.size(); ++i)
            if (racers()[i].rides == c.bikes)
                std::printf("  %-12s won %5.1f%%, didn't finish %5.1f%%\n", racers()[i].name, 100.0 * wins[i] / nights, 100.0 * out[i] / nights);
        if (!odds)
            check(finished >= nights * 4, "at least four in five get home");
    }
    if (g_failed)
        std::printf("%d checks failed\n", g_failed);
    return g_failed != 0;
}
