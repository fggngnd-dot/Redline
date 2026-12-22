// Headless: the typhoon on the real streets with real bodies, without the game. Signs come
// down and stay down, nothing goes through the road, and nobody is blown into the sea.
//   LoadedDeckGaleChecks
#include "tokyo/Knock.h"
#include "tokyo/Tear.h"

#include <redline/physics/CollisionStreamer.h>

#include <algorithm>
#include <chrono>
#include <cstdio>

using namespace deck;
using namespace deck::tokyo;

static int failures = 0;
#define CHECK(cond, ...)                              \
    do {                                              \
        const bool ok_ = (cond);                      \
        std::printf("%s ", ok_ ? "  ok  " : " FAIL "); \
        std::printf(__VA_ARGS__);                     \
        std::printf("\n");                            \
        std::fflush(stdout);                          \
        failures += ok_ ? 0 : 1;                      \
    } while (0)

void knocks()
{
    deck::Night night(1);
    night.cash = 200;
    deck::tokyo::Knock k;
    float hour = 25.0f;
    CHECK(!k.hit({5, 0, 0}, night) && !k.down(), "a scrap doesn't stagger you");
    CHECK(!k.hit({30, 0, 0}, night) && !k.down() && glm::length(k.shove()) > 0.5f, "a roof tile staggers you, %.1f m/s", glm::length(k.shove()));
    CHECK(k.hit({900, -900, 0}, night) && k.down(), "a sign puts you down");
    int came = 0;
    for (int i = 0; i < 600; ++i)
        came += k.step(1.0f / 60.0f, hour, night);
    CHECK(came == 1 && !k.down() && night.cash == 160 && std::abs(hour - 25.5f) < 1e-3f && k.dark() == 0.0f, "you come to once, at %.2f, with $%d", hour, int(night.cash));
}

int main()
{
    knocks();
    City city;
    if (!city.load(redline::assetPath("deck/city/tokyo.bin")))
        return 2;
    const Network net(city);
    furnish(city, net);
    redline::TextureLibrary lib;
    Kit kit;
    if (!kit.load(lib, "tokyo_street.gltf"))
        return 2;
    redline::physics::PhysicsWorld physics;
    redline::physics::CollisionStreamerSettings cs;
    cs.chunkSize = kChunk;
    cs.minChunk = city.minCell;
    cs.maxChunk = city.maxCell;
    cs.loadRange = 180.0f;
    redline::physics::CollisionStreamer solid(physics, cs, [&](redline::ChunkCoord c) { return chunkCollision(city, c); });
    StreetThings things(city, net, kit);
    SignLights signs(city);
    Gale gale(city, physics, kit);
    Tear tear(city, physics, signs, gale);
    tear.pictures = false;
    Crowd crowd(city, net, 24);
    crowd.wind = [&](Person& p, float dt) { return gale.carry(p, dt); };
    std::printf("       at the start: %s\n", tear.roll().c_str());

    constexpr float dt = 1.0f / 60.0f;
    float seconds = 0.0f;
    using Clock = std::chrono::steady_clock;
    double worst = 0.0, total = 0.0, slow = 0.0;
    int steps = 0;
    auto run = [&](const glm::vec3& at, float hour, float lasts, auto&& each) {
        solid.preload(at, 160.0f);
        for (float t = 0.0f; t < lasts; t += dt, seconds += dt) {
            const auto from = Clock::now();
            gale.update(dt, at, at + glm::vec3(0, 1.6f, 0), hour + t / 300.0f, seconds, true, things);
            tear.update(dt, at, at + glm::vec3(0, 1.6f, 0), hour + t / 300.0f, seconds);
            const double knocking = gale.slowest();
            slow = std::max(slow, knocking);
            const double ms = std::chrono::duration<double, std::milli>(Clock::now() - from).count();
            worst = std::max(worst, ms), total += ms, ++steps;
            crowd.update(dt, at, hour, seconds, 0.6f);
            physics.step(dt);
            if (!each())
                break;
        }
    };

    std::puts("A few minutes of the night at Ginza and in Shimbashi");
    for (const auto& [name, at] : {std::pair{"Ginza", glm::vec3(-13, 0.2f, 14)}, std::pair{"Shimbashi", glm::vec3(-520, 0.2f, 640)}, std::pair{"The pier", glm::vec3(772, 0.2f, 2206)}, std::pair{"On the way there", glm::vec3(1118, 0.2f, 1306)}})
        for (float hour : {19.0f, 23.0f, 26.0f, 29.0f}) {
            worst = total = slow = 0.0, steps = 0;
            gale.again();
            run(at, hour, 60.0f, [] { return true; });
            std::printf("       %s, %02.0f:00: %s\n         %s\n         %zu people; %.2f ms a step, %.2f at the worst (%.2f of it looking for things to knock over)\n", name, double(std::fmod(hour, 24.0f)), gale.roll().c_str(), tear.roll().c_str(),
                        crowd.size(), total / steps, worst, slow);
        }

    std::puts("Signs brought down");
    int down = 0, stuck = 0, wrong = 0, tried = 0;
    float fastest = 0.0f, furthest = 0.0f;
    for (SignShape shape : {SignShape::Blade, SignShape::Fascia, SignShape::Rooftop})
        for (const glm::vec3 spot : {glm::vec3(-13, 0.2f, 14), glm::vec3(60, 0.2f, -90), glm::vec3(-160, 0.2f, 60), glm::vec3(150, 0.2f, 120), glm::vec3(-520, 0.2f, 640)}) {
            tear.again();
            gale.again();
            run(spot, 26.0f, 0.5f, [] { return true; });
            const glm::vec3 hung = tear.drop(spot, shape);
            if (hung == glm::vec3(0.0f))
                continue;
            ++tried;
            const glm::vec3 by{hung.x, 0.2f, hung.z + 6.0f};
            Tear::Look last;
            float took = 0.0f;
            run(by, 26.0f, 75.0f, [&] {
                last = tear.look(hung);
                took += dt;
                fastest = std::max(fastest, glm::length(last.speed));
                return !(last.down && took > 3.0f);
            });
            const float far = glm::distance(glm::vec2(last.at.x, last.at.z), glm::vec2(hung.x, hung.z));
            furthest = std::max(furthest, far);
            const bool sane = std::isfinite(last.at.x + last.at.y + last.at.z) && last.at.y > -0.05f && last.at.y < hung.y + 1.0f;
            down += last.down && sane;
            stuck += !last.down;
            wrong += !sane;
            std::printf("       %s of %.0f kg from %.1f m: %s after %.1f s, %.1f m off, now at %.2f m\n", shape == SignShape::Blade ? "blade" : shape == SignShape::Fascia ? "board" : "roof sign", double(last.mass),
                        double(hung.y), last.down ? "down" : "NOT down", double(took), double(far), double(last.at.y));
        }
    CHECK(wrong == 0, "none went through the road or off the map");
    CHECK(down >= tried - 1, "%d of %d came to rest (%d still moving)", down, tried, stuck);
    CHECK(fastest > 6.0f && fastest < 45.0f, "the fastest hit %.0f m/s", double(fastest));
    CHECK(furthest < 40.0f, "the furthest landed %.0f m from its wall", double(furthest));

    std::puts("The timetable's own sign");
    for (bool cable : {false, true})
        for (bool now : {true, false}) {
            tear.again();
            gale.again();
            run({-13, 0.2f, 14}, 26.0f, 0.5f, [] { return true; });
            tear.order({-13, 14}, cable, now);
            run({-13, 0.2f, 14}, 26.0f, 40.0f, [] { return true; });
            const std::string roll = tear.roll();
            const bool hangs = roll.find(" 1 hanging") != std::string::npos;
            float y = 99.0f;
            if (const size_t i = roll.find(" kg, at "); i != std::string::npos)
                std::sscanf(roll.c_str() + i + 8, "%*f %f", &y);
            CHECK(hangs == cable && (cable || y < 6.0f), "%s, %s: %s", cable ? "by its cable" : "in the street", now ? "watched" : "found so", roll.c_str());
        }
    std::printf(failures ? "%d FAILED\n" : "All good\n", failures);
    return failures ? 1 : 0;
}
