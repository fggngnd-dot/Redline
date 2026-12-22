// Headless checks: the typhoon pushes things about as hard as it is measured to.
//   LoadedDeckWindChecks [city.bin]
#include "tokyo/Aero.h"
#include "tokyo/Cloth.h"
#include "tokyo/Knock.h"
#include "tokyo/Hoardings.h"

#include <redline/Textures.h>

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

// Lin, Holmes and Letchford's fit to 180 plates let go in a wind tunnel: how far they had gone.
static void plates()
{
    std::puts("Flat plates against the wind tunnel");
    const float size = 0.6f, mass = 3.0f;
    for (float U : {15.0f, 22.0f, 30.0f}) {
        const float K = kAir * U * U * size * size / (2.0f * mass * kG);
        for (float kt : {1.0f, 2.0f, 3.0f}) {
            float sum = 0.0f;
            int n = 0;
            for (float a = -40.0f; a <= 90.0f; a += 10.0f, ++n) {
                aero::Flyer f;
                f.size = {size, size, 0.01f};
                f.mass = mass;
                f.turn = glm::angleAxis(radians(90.0f - a), glm::vec3(0, 0, 1)) * glm::angleAxis(radians(90.0f), glm::vec3(0, 1, 0));
                const float T = kt / K * U / kG;
                for (float t = 0; t < T; t += 1.0f / 120.0f)
                    f.step(1.0f / 120.0f, {U, 0, 0});
                sum += K * kG * f.at.x / (U * U);
            }
            const float fit = 0.456f * kt * kt - 0.148f * kt * kt * kt + 0.024f * std::pow(kt, 4.0f) - 0.0014f * std::pow(kt, 5.0f), got = sum / float(n);
            CHECK(got > fit * 0.7f && got < fit * 1.4f, "%2.0f m/s, K %.1f, K t %.0f: flew %.2f (measured fit %.2f)", U, K, kt, got, fit);
        }
    }
    aero::Flyer paper;
    paper.size = {0.4f, 0.55f, 0.002f};
    paper.mass = 0.05f;
    paper.turn = glm::angleAxis(0.3f, glm::vec3(1, 0, 0));
    float fastest = 0.0f;
    for (int i = 0; i < 1800; ++i) {
        paper.step(1.0f / 60.0f, {20.0f * float(i > 600), 0, 0});
        fastest = std::max(fastest, glm::length(paper.speed));
    }
    CHECK(std::isfinite(paper.at.x) && fastest < 45.0f && paper.speed.x > 10.0f, "a newspaper in 20 m/s stays finite, goes %.0f m/s (fastest %.0f)", paper.speed.x, fastest);
}

static void people()
{
    std::puts("People against the measurements and the Japanese wind scale");
    CHECK(std::abs(aero::dragOnPerson(15.0f) - 60.0f) < 5.0f, "15 m/s holds a walker back by %.0f N (60 measured)", aero::dragOnPerson(15.0f));
    auto pace = [](float wind, float go) {
        aero::Footing f;
        glm::vec2 v(0.0f);
        for (int i = 0; i < 300; ++i)
            v = f.step(1.0f / 60.0f, {wind, 0}, {go, 0});
        return v.x;
    };
    CHECK(-pace(8.0f, -1.9f) > 1.6f, "8 m/s: upwind at %.2f m/s, hardly slowed", -pace(8.0f, -1.9f));
    CHECK(-pace(12.5f, -1.9f) > 1.1f && -pace(12.5f, -1.9f) < 1.75f, "12.5 m/s: upwind at %.2f, hard going", -pace(12.5f, -1.9f));
    CHECK(-pace(26.0f, -1.9f) < 0.35f, "26 m/s: upwind at %.2f, next to nothing", -pace(26.0f, -1.9f));
    CHECK(pace(20.0f, 1.9f) > 1.9f, "20 m/s behind you: %.2f", pace(20.0f, 1.9f));
    auto shove = [](float from, float to, float over) {
        aero::Footing f;
        float far = 0.0f;
        for (int i = 0; i < 600; ++i) {
            const float t = float(i) / 60.0f - 5.0f, w = glm::mix(from, to, glm::clamp(t / over, 0.0f, 1.0f));
            far += f.step(1.0f / 60.0f, {w, 0}, {0, 0}).x / 60.0f * float(t > 0.0f);
        }
        return far;
    };
    const float slow = shove(12, 23, 8.0f), quick = shove(12, 23, 1.0f);
    CHECK(quick > 0.12f && quick < 1.5f && quick > slow, "12 to 23 m/s in a second moves you %.2f m; over eight, %.2f", quick, slow);
}

static void umbrellas()
{
    std::puts("Umbrellas");
    auto outcome = [](float wind, bool gusts) {
        int turned = 0;
        for (uint32_t s = 0; s < 200; ++s) {
            aero::Umbrella u;
            for (int i = 0; i < 3600 && u.shape == aero::Umbrella::Shape::Whole; ++i) {
                const float t = float(i) / 60.0f, a = gusts ? 1.2f * std::sin(t * 1.9f + float(s)) : 0.0f;
                u.step(1.0f / 60.0f, glm::vec3(std::cos(a), 0.12f * std::sin(t * 3.1f), std::sin(a)) * wind * (gusts ? 1.0f + 0.35f * std::sin(t * 1.3f) : 1.0f), s, s % 3 == 0);
            }
            turned += u.shape != aero::Umbrella::Shape::Whole;
        }
        return float(turned) / 200.0f;
    };
    const float light = outcome(7, true), hard = outcome(13, true), gale = outcome(20, true);
    CHECK(light < 0.02f, "7 m/s, gusting: %.0f%% turned in a minute", double(light * 100));
    CHECK(hard > 0.08f && hard < 0.95f, "13 m/s: %.0f%%", double(hard * 100));
    CHECK(gale > 0.95f, "20 m/s: %.0f%%", double(gale * 100));
}

static void vehicles()
{
    std::puts("Vehicles");
    const glm::mat3 r(1.0f);
    const float bus = aero::vehicle({22, 0, 0}, {0, 0, 11}, r, {2.45f, 3.0f, 9.0f}, 4.4f).force.x, van = aero::vehicle({22, 0, 0}, {0, 0, 11}, r, {1.3f, 1.6f, 2.99f}, 0.9f).force.x;
    CHECK(bus > 5000 && bus < 11000, "22 m/s across a bus doing 40 km/h: %.0f N", double(bus));
    CHECK(van > 800 && van < 2200, "and a kei van: %.0f N, %.2f of its weight", double(van), double(van / (640 * kG)));
    CHECK(glm::length(aero::vehicle({0, 0, 0}, {0, 0, 15}, r, {1.3f, 1.6f, 2.99f}, 0.9f).force) < 5.0f, "no wind, no push: the engine's own drag is left alone");
    // Lorries on the move go over at 35 m/s and up: when the push at half its height beats its weight on half its width.
    auto tips = [&](float w) { return aero::vehicle({w, 0, 0}, {0, 0, 14}, r, {2.3f, 3.2f, 8.0f}, 5.0f).force.x * 1.75f > 4500.0f * kG * 0.95f; };
    CHECK(!tips(26) && tips(48), "an empty high lorry stands at 26 m/s and goes over by 48");
}

static void streets(const City& city)
{
    std::puts("The wind among the buildings");
    using Clock = std::chrono::steady_clock;
    auto ms = [](Clock::time_point a) { return std::chrono::duration<double, std::milli>(Clock::now() - a).count(); };
    auto t0 = Clock::now();
    WindField w(city);
    std::printf("       worked out from %zu buildings in %.0f ms\n", city.lots.size(), ms(t0));
    w.now(26.0f, 100.0f, {0, 0, 0});
    double along = 0, across = 0;
    int na = 0, nx = 0, bad = 0;
    float most = 0.0f;
    const glm::vec2 north{0, -1};
    t0 = Clock::now();
    int asked = 0;
    for (const Road& r : city.roads)
        for (size_t i = 0; i + 1 < r.points.size(); ++i) {
            const glm::vec2 a = r.points[i], b = r.points[i + 1], d = b - a;
            if (glm::length(d) < 20.0f)
                continue;
            const glm::vec2 m = (a + b) * 0.5f, t = d / glm::length(d);
            const glm::vec3 s = w.share({m.x, 1.5f, m.y}, north);
            ++asked;
            bad += !std::isfinite(s.x + s.y + s.z);
            most = std::max(most, glm::length(s));
            if (std::abs(t.y) > 0.96f) along += glm::length(s), ++na;
            if (std::abs(t.x) > 0.96f) across += glm::length(s), ++nx;
        }
    std::printf("       %d spots asked in %.1f ms the first time\n", asked, ms(t0));
    along /= std::max(na, 1), across /= std::max(nx, 1);
    CHECK(bad == 0 && most < 1.5f, "never silly; %.2f of the open wind at the most", double(most));
    CHECK(along > across * 1.35, "%.2f of the wind gets down streets that run with it, %.2f across those that don't", along, across);
    // The Ginza crossing, all night.
    for (float h : {19.0f, 22.0f, 25.0f, 27.0f}) {
        float top = 0.0f, sum = 0.0f;
        for (int i = 0; i < 3000; ++i) {
            w.now(h, float(i) * 0.1f, {-13, 1.6f, 14});
            const float v = glm::length(w.at({-13, 1.6f, 14}));
            top = std::max(top, v), sum += v / 3000.0f;
        }
        std::printf("       Ginza 4-chome at %02.0f:00: %.1f m/s, gusts to %.0f\n", double(std::fmod(h, 24.0f)), double(sum), double(top));
    }
    t0 = Clock::now();
    glm::vec3 keep(0.0f);
    for (int i = 0; i < 100000; ++i)
        keep += w.at({float(i % 97) - 48.0f, 2.0f, float(i % 89) - 44.0f});
    std::printf("       %.2f microseconds a question (%.0f)\n", ms(t0) / 100.0, double(keep.y * 0.0f));

    std::puts("Signs");
    int total = 0, weak = 0, by[13] = {}, shape[4] = {};
    for (const Lot& l : city.lots) {
        int i = 0;
        for (const Hung& h : signsOn(l)) {
            const SignEntry& e = signCatalogue()[size_t(h.sign)];
            ++i;
            if (e.shape == SignShape::Window)
                continue;
            ++total;
            const aero::Fixings f = aero::fixingsFor(int(e.shape), e.size, l.seed * 31u + uint32_t(i));
            const glm::vec3 at(h.place[3]), face(h.place[2]);
            const glm::vec3 out = e.shape == SignShape::Fascia ? face * 1.0f : glm::vec3(0.0f);
            const float across = std::max(std::abs(glm::dot(w.share(at + out, north), face)), 0.35f * glm::length(w.share(at + out, north)));
            const float breaks = f.breaksAt();
            for (int k = 0; k < 13; ++k)
                if (weatherAt(18.0f + float(k), 0.0f).wind * 1.4f * across > breaks) {
                    ++by[k], ++weak, ++shape[int(e.shape)];
                    break;
                }
        }
    }
    std::printf("       coming down, by the hour from 18:");
    for (int n : by)
        std::printf(" %d", n);
    std::printf("\n       fascias %d, blades %d, rooftops %d\n", shape[0], shape[1], shape[2]);
    CHECK(weak > total / 250 && weak < total / 30, "%d of %d signs come down in the night (%.1f%%)", weak, total, 100.0 * weak / std::max(total, 1));
    CHECK(by[0] + by[1] + by[2] == 0, "none before nine");
}

void cloth()
{
    float last = 0.0f;
    for (float v : {0.0f, 8.0f, 16.0f, 30.0f}) {
        Cloth c;
        float most = 0.0f;
        for (int i = 0; i < 2400; ++i) {
            c.step(1.0f / 60.0f, v, v);
            most = std::max({most, std::abs(c.belly), std::abs(c.hang) * 0.1f});
        }
        CHECK(c.belly >= last && most < 0.3f && std::isfinite(c.phase), "cloth in %.0f m/s: belly %.3f m, edge swung %.2f, flap %.2f", v, c.belly, c.hang, c.flap);
        last = c.belly + 1e-4f;
    }
    Cloth slow;
    for (int i = 0; i < 600; ++i)
        slow.step(1.0f / 15.0f, 30.0f, 30.0f);
    CHECK(std::abs(slow.belly) < 0.3f, "and it holds together at 15 frames a second (%.3f m)", slow.belly);
}

void knocks()
{
    Night night;
    night.cash = 200;
    Knock k;
    float hour = 25.0f;
    CHECK(!k.hit({5, 0, 0}, night) && !k.down(), "a scrap doesn't stagger you");
    CHECK(!k.hit({30, 0, 0}, night) && !k.down() && glm::length(k.shove()) > 0.5f, "a roof tile staggers you, %.1f m/s", glm::length(k.shove()));
    CHECK(k.hit({900, -900, 0}, night) && k.down(), "a sign puts you down");
    int came = 0;
    for (int i = 0; i < 600; ++i)
        came += k.step(1.0f / 60.0f, hour, night);
    CHECK(came == 1 && !k.down() && night.cash == 160 && std::abs(hour - 25.5f) < 1e-3f && k.dark() == 0.0f, "you come to once, at %.2f, with $%d", hour, int(night.cash));
}

int main(int argc, char** argv)
{
    plates();
    people();
    umbrellas();
    vehicles();
    cloth();
    knocks();
    City city;
    if (!city.load(argc > 1 ? argv[1] : redline::assetPath("deck/city/tokyo.bin")))
        return 2;
    streets(city);
    std::printf(failures ? "%d FAILED\n" : "All good\n", failures);
    return failures ? 1 : 0;
}
