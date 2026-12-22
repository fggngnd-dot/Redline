// Headless: is the pile book fair to the gang and beatable by watching, can a
// rivet be caught in a gale, does a load stay on? `map x z` prints the ground round a place.
#include "tokyo/Sites.h"
#include "tokyo/City.h"

#include <redline/Textures.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace deck::tokyo;

namespace {
int g_failed = 0;
void check(bool ok, const char* what)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    g_failed += !ok;
}
void piles()
{
    const PileBook b = PileBook::chalk(1964);
    for (int k = 0; k < PileBook::kLines; ++k)
        std::printf("      %-14s chance %.3f pays %.1f\n", b.name(k).c_str(), double(b.chance[size_t(k)]), double(b.odds[size_t(k)]));
    deck::Rng rng(77);
    double blind = 0.0, sharp = 0.0;
    int bets = 0, most = 0, least = 999;
    for (int night = 0; night < 20000; ++night) {
        const Ground g = Ground::night(rng);
        const int a = Pile::count(g.here(rng)), c = Pile::count(g.here(rng)), n = Pile::count(g.here(rng));
        most = std::max(most, n);
        least = std::min(least, n);
        const int guess = night % PileBook::kLines, wise = b.line((a + c) / 2);
        blind += (b.line(n) == guess ? double(b.odds[size_t(guess)]) : 0.0) - 1.0;
        sharp += (b.line(n) == wise ? double(b.odds[size_t(wise)]) : 0.0) - 1.0;
        ++bets;
    }
    std::printf("      %d to %d blows; a blind dollar returns %.3f, one that follows the last two %.3f\n", least, most, 1.0 + blind / bets, 1.0 + sharp / bets);
    check(blind / bets < -0.10 && blind / bets > -0.25, "a stranger loses about the gang's share");
    check(sharp > 0.0, "watching the last two piles pays");
    check(least > 12 && most < 180, "a pile takes between a quarter of a minute and four");
}
void rivets()
{
    const glm::vec3 from(0, 1.5f, 0), to(9.0f, 1.3f, 0);
    for (float wind : {0.0f, 8.0f, 14.0f}) {
        Rivet r;
        r.at = from;
        r.v = Rivet::toss(from, to, 0.95f);
        float t = 0.0f, top = 0.0f;
        while (r.at.x < to.x && t < 3.0f) {
            r.step(1 / 240.0f, {0, 0, wind});
            top = std::max(top, r.at.y);
            t += 1 / 240.0f;
        }
        std::printf("      wind %2.0f m/s: %.2f s, rises to %.2f m, off by %.2f m across, %.2f m in height\n", double(wind), double(t), double(top), double(r.at.z), double(r.at.y - to.y));
        check(std::abs(r.at.z) < 0.7f && std::abs(r.at.y - to.y) < 0.35f, "it still comes within reach");
    }
}
void load()
{
    Load gentle, rough;
    gentle.take();
    rough.take();
    for (int i = 0; i < 60 * 240; ++i) {
        const float t = float(i) / 60.0f, bend = std::sin(t * 0.7f) > 0.8f ? 1.0f : 0.0f;
        gentle.shift(1 / 60.0f, 2.6f * bend, 2.0f, 0.5f, 1.0f);
        rough.shift(1 / 60.0f, 6.0f * bend, 5.0f, 2.0f, 1.0f);
    }
    std::printf("      after four minutes: %.2f left driven gently, %.2f driven hard\n", double(gentle.left), double(rough.left));
    check(gentle.left > 0.97f, "driven gently it stays on");
    check(rough.left < 0.7f, "driven hard it doesn't");
}
} // namespace

int main(int argc, char** argv)
{
    if (argc < 2) {
        piles();
        rivets();
        load();
        std::printf(g_failed ? "%d failed\n" : "all passed\n", g_failed);
        return g_failed ? 1 : 0;
    }
    City city;
    if (!city.load(redline::assetPath("deck/city/tokyo.bin")))
        return 2;
    if (argc >= 4 && !std::strcmp(argv[1], "map")) {
        const glm::vec2 c(std::atof(argv[2]), std::atof(argv[3]));
        const float step = argc > 4 ? float(std::atof(argv[4])) : 2.0f;
        std::vector<const Lot*> near;
        for (const Lot& l : city.lots)
            if (glm::distance(l.middle, c) < 120.0f * step)
                near.push_back(&l);
        for (int z = -24; z <= 24; ++z) {
            for (int x = -45; x <= 45; ++x) {
                const glm::vec2 p = c + glm::vec2(float(x), float(z)) * step;
                char ch = "~.,\""[city.groundAt(p) + 1];
                for (size_t i = 0; i < near.size(); ++i) {
                    bool in = false;
                    const auto& q = near[i]->points;
                    for (size_t a = 0, b = q.size() - 1; a < q.size(); b = a++)
                        if ((q[a].y > p.y) != (q[b].y > p.y) && p.x < (q[b].x - q[a].x) * (p.y - q[a].y) / (q[b].y - q[a].y) + q[a].x)
                            in = !in;
                    if (in)
                        ch = near[i]->height > 15.0f ? '#' : char('a' + i % 26);
                }
                std::putchar(x == 0 && z == 0 ? '@' : ch);
            }
            std::putchar('\n');
        }
        const auto r = city.nearestRoad(c);
        std::printf("nearest road %.1f m, class %d, %.1f wide, along %.2f %.2f at %.1f %.1f %s\n", r.distance, city.roads[size_t(r.road)].cls, city.roads[size_t(r.road)].width, r.along.x, r.along.y, r.at.x, r.at.y, city.roads[size_t(r.road)].name.c_str());
    }
    return 0;
}
