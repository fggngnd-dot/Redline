// Headless checks: what's lying about tonight can be reached, carried and pawned.
#include "ship/Games.h"
#include "tokyo/City.h"
#include "tokyo/Furniture.h"
#include "tokyo/Lost.h"

#include <redline/Textures.h>

#include <cstdio>
#include <set>

using namespace deck;
using namespace deck::tokyo;

static int failures = 0;
static void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "  ok  " : " FAIL ", what);
    failures += !ok;
}

int main()
{
    City city;
    if (!city.load(redline::assetPath("deck/city/tokyo.bin")))
        return 2;
    const Network net(city);
    furnish(city, net);
    bool all = true, paved = true, apart = true;
    std::set<int> places;
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        const Lost l(city, seed);
        all &= l.things().size() == 14;
        for (const auto& a : l.things()) {
            paved &= city.pavement(a.at);
            places.insert(int(a.at.x) * 10000 + int(a.at.y));
            for (const auto& b : l.things())
                apart &= &a == &b || glm::distance(a.at, b.at) >= 140.0f;
        }
    }
    check(all, "fourteen things lie about every night");
    check(paved, "all of them on the pavement");
    check(apart, "never two within 140 m");
    check(places.size() > 150, "in other places on other nights");
    Lost l(city, 7);
    check(l.boxes().size() >= 2, "there are police boxes to hand things in at");
    Night night(1);
    night.cash = 0;
    std::string hint;
    int named = 0, plain = 0;
    size_t most = 0;
    for (const auto& t : l.things()) {
        const auto& k = Lost::kinds()[size_t(t.kind)];
        const glm::vec3 feet{t.at.x, 0.15f, t.at.y};
        check(t.from <= 18.0f || !l.use(feet, 17.9f, true, night, hint), "not there before it's dropped");
        l.use(feet, 27.0f, true, night, hint);
        most = std::max(most, l.carried().size());
        check(l.carried().size() == 1, k.name);
        const int before = night.cash;
        l.pawn(true, night, hint);
        if (k.named) {
            check(night.cash == before && l.carried().size() == 1, "he won't take what has a name in it");
            check(!l.pawn(true, night, hint), "and doesn't ask twice");
            const glm::vec2 b = l.boxes()[0];
            l.use({b.x, 0.15f, b.y}, 27.0f, true, night, hint);
            ++named;
        } else
            ++plain;
        check(night.cash == before + k.worth && l.carried().empty(), "paid for, once");
    }
    check(named == 3 && plain == 11, "three have somebody's name in them");
    std::printf("       everything together: $%d\n", night.cash);
    Lost full(city, 9);
    for (const auto& t : full.things())
        full.use({t.at.x, 0.15f, t.at.y}, 27.0f, true, night, hint);
    check(full.carried().size() == Lost::kHands, "you can only carry three");
    std::printf(failures ? "%d FAILED\n" : "All good\n", failures);
    return failures != 0;
}
