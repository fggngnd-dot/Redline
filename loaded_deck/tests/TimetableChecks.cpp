// Headless checks: the night's events make sense, on every night.
//   LoadedDeckTimetableChecks [nights]
//   LoadedDeckTimetableChecks night <seed>   (prints that night)
#include "Night.h"
#include "Timetable.h"
#include "tokyo/City.h"

#include <redline/Textures.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>

using namespace deck;
using Stage = Tonight::Stage;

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

static void printNight(const Timetable& t, uint64_t seed)
{
    const Tonight n(t, seed);
    std::vector<Tonight::Entry> all = n.entries();
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.start < b.start; });
    for (const auto& x : all) {
        const Event& e = n.eventOf(x);
        std::printf("%8s to %8s  %-26s %s%s%s\n", clockText(x.start).c_str(), clockText(x.end).c_str(), t.places()[size_t(e.route[0])].name.c_str(),
                    e.title.c_str(), x.outcome >= 0 ? ": " : "", x.outcome >= 0 ? e.outcomes[size_t(x.outcome)].id.c_str() : "");
    }
}

static void reading()
{
    std::puts("Reading");
    auto fails = [](const char* text, const char* says) {
        Timetable t;
        const bool ok = !t.parse(text) && t.error().find(says) != std::string::npos;
        CHECK(ok, "refused: %s", t.error().c_str());
    };
    fails("event a\n at nowhere\n", "line 2: no place nowhere");
    fails("place p street 0 0 \"P\"\nevent a\n at p\n start 13:00\n", "line 4");
    fails("place p street 0 0 \"P\"\nevent a\n at p\n lasts 5\n", "line 4");
    fails("place p street 0 0 \"P\"\nevent a\n at p\n after a end 5m\n", "line 4");
    fails("place p street 0 0 \"P\"\nevent a\nevent b\n at p\n", "a has no place");
    fails("place p street 0 0 \"P\"\nplace q ship 0 0 \"Q\"\nevent a\n along p q\n", "both ashore and aboard");
    CHECK(clockText(24.5f) == "12:30 am" && clockText(18.0f) == "6:00 pm" && clockText(29.9999f) == "6:00 am", "clock: %s", clockText(24.5f).c_str());
}

// Small made-up nights, where every answer is known.
static void rules()
{
    std::puts("Rules");
    const char* text = "place p street 0 0 \"P\"\nplace q street 100 0 \"Q\"\n"
                       "event walk\n along p q\n start 20:00\n lasts 1h\n known 30m barman\n clears 1h\n effect lamp red\n outcome 1 won\n outcome 1 lost\n"
                       "event next\n at q\n after walk end 10m\n lasts 1h\n"
                       "event third\n at q\n after next start 5m\n lasts 10m\n"
                       "event boat\n at p\n start 18:00\n every 30m until 5:00\n lasts 10m\n stops 15\n"
                       "event ferry\n at p\n start 22:50\n lasts 30m\n grounded 15\n"
                       "event gale\n at p\n needs 20\n start 23:00\n lasts 5m\n"
                       "event wreck\n at p\n needs 20\n start 23:00..3:00\n lasts 5m\n"
                       "event den\n at p\n start 1:00\n lasts 3h\n"
                       "event after_den\n at p\n after den end 6m\n lasts 5m\n"
                       "event raid\n at p\n start 2:00\n lasts 5m\n ends den\n";
    Timetable t;
    CHECK(t.parse(text), "a good table reads %s", t.error().c_str());
    const Storm rising = [](float h) { return (h - 18.0f) * 3.0f; }; // 15 m/s at 11 pm, 20 at 12:40
    Tonight n(t, 7, rising);
    const int walk = n.find("walk"), next = n.find("next"), third = n.find("third");
    auto near = [](float a, float b) { return std::abs(a - b) < 0.03f; };
    auto entry = [](const Tonight& of, int i) { return of.entries()[size_t(i)]; };
    CHECK(near(entry(n, next).start, 21.167f) && near(entry(n, third).start, 21.25f), "followers come after their leaders");
    CHECK(near(entry(n, n.last("boat")).start, 22.5f), "the last boat leaves before the wind gets up: %s", clockText(entry(n, n.last("boat")).start).c_str());
    CHECK(near(entry(n, n.find("ferry")).end, 23.333f), "one that left in time still gets there");
    CHECK(n.find("gale") < 0 && entry(n, n.find("wreck")).start > 24.64f, "damage waits for the wind, or doesn't come");
    CHECK(near(entry(n, n.find("den")).end, 26.0f) && near(entry(n, n.find("after_den")).start, 26.1f), "a raid ends the den, and what follows moves up");

    CHECK(n.talk("barman").empty(), "nobody talks of it at 6");
    n.advance(19.75f);
    CHECK(n.talk("barman").size() == 1 && n.talk("driver").empty(), "the barman knows half an hour before, the driver doesn't");
    n.advance(20.5f);
    CHECK(near(n.where(walk, 20.5f).x, 50.0f) && n.onNear({50, 0}, 5).size() == 1 && n.onNear({50, 0}, 5, true).empty(), "half way along at half time");
    CHECK(n.effects().size() == 1 && n.effects()[0].value == "red", "its effect is on");

    const std::string kept = n.save();
    Tonight again(t, 7, rising);
    CHECK(again.restore(kept) && again.save() == kept, "a saved night comes back the same");
    CHECK(!Tonight(t, 8, rising).restore(kept) && !again.restore("tonight 1 7") && !again.restore(kept + "walk 0 21"), "another night's save, or a torn one, is refused");
    CHECK(again.save() == kept, "and a refused save changes nothing");

    CHECK(n.settle(walk, "lost") && !n.settle(walk, "drawn"), "the player settles how it comes out");
    CHECK(n.endNow(walk) && !n.callOff(walk), "ended early, too late to call off");
    CHECK(near(entry(n, next).start, 20.667f) && near(entry(n, third).start, 20.75f), "what follows moves up");
    const auto c = n.advance(20.51f);
    CHECK(c.size() == 1 && c[0].entry == walk && c[0].to == Stage::Over, "the end is reported once");
    CHECK(n.bring(next, 21.0f) && near(entry(n, third).start, 21.083f) && !n.bring(next, 19.0f), "put back, not into the past");
    CHECK(n.callOff(next) && entry(n, third).stage == Stage::Off, "called off with all that hangs on it");
    CHECK(n.advance(30.0f).size() > 10 && n.advance(18.0f).empty() && n.hour() == 30.0f, "a jump gives everything; time doesn't run back");
}

static void map(const Timetable& t)
{
    std::puts("Places on the map");
    tokyo::City city;
    if (!city.load(redline::assetPath("deck/city/tokyo.bin"))) {
        CHECK(false, "the city loads");
        return;
    }
    int bad = 0;
    std::set<int> visited;
    for (const Event& e : t.events())
        visited.insert(e.route.begin(), e.route.end());
    for (const Place& p : t.places()) {
        if (p.where == Place::Where::Ship)
            continue;
        const bool wet = city.overWater(p.at);
        bool ok = true;
        float d = 0.0f;
        if (p.where == Place::Where::Water) {
            ok = wet;
        } else if (p.where == Place::Where::Expressway) {
            d = 1e9f;
            for (const auto& r : city.raised)
                for (size_t k = 0; r.kind == 0 && k + 1 < r.points.size(); ++k) {
                    const glm::vec2 a = r.points[k], ab = r.points[k + 1] - a;
                    const float u = glm::clamp(glm::dot(p.at - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
                    d = std::min(d, glm::distance(p.at, a + ab * u));
                }
            ok = d < 3.0f;
        } else {
            d = city.nearestRoad(p.at).distance;
            // The monorail station stands by the railway, off the street.
            ok = !wet && d < (p.id == "monorail" ? 110.0f : p.room ? 30.0f : 3.0f);
        }
        if (!ok)
            std::printf("        %s: %s, %.1f m from its road\n", p.id.c_str(), wet ? "water" : "land", d);
        bad += !ok;
    }
    CHECK(bad == 0, "%d places ashore out of place", bad);
    CHECK(visited.size() == t.places().size(), "%zu of %zu places are used", visited.size(), t.places().size());
}

static void nights(const Timetable& t, int count)
{
    std::printf("%d nights\n", count);
    const size_t n = t.events().size();
    std::vector<int> seen(n, 0);
    int order = 0, twice = 0, wild = 0, quiet = 0, lonely = 0, idleShip = 0, most = 0, mostShip = 0, tooShort = 0, uncut = 0, looks = 0;
    float quietAt = 0.0f, mostAt = 0.0f, lastLo = 99.0f, lastHi = 0.0f;
    size_t fewest = 1000, longest = 0;
    std::set<std::string> plans;
    for (int s = 0; s < count; ++s) {
        Tonight night(t, uint64_t(s));
        const std::string plan = night.save().substr(night.save().find('\n'));
        plans.insert(plan);
        const std::string again = Tonight(t, uint64_t(s)).save();
        wild += plan != again.substr(again.find('\n'));
        std::set<int> kinds;
        for (const auto& x : night.entries()) {
            kinds.insert(x.event);
            const Event& e = night.eventOf(x);
            wild += !(x.start >= kNightFrom && x.end <= kNightTo && x.end >= x.start) || (!e.outcomes.empty() && x.outcome < 0);
            // What starts must run long enough to be seen (20 real seconds), the bell aside.
            if (e.id != "bell" && x.end - x.start < 4.0f / 60.0f - 1e-3f)
                ++tooShort;
            for (const auto& y : night.entries())
                uncut += e.ends == y.event && y.start < x.start && y.end > x.start;
        }
        for (int k : kinds)
            ++seen[size_t(k)];
        fewest = std::min(fewest, kinds.size());
        longest = std::max(longest, night.entries().size());
        const float last = night.entries()[size_t(night.last("launch_out"))].start;
        lastLo = std::min(lastLo, last);
        lastHi = std::max(lastHi, last);

        std::map<int, Stage> at;
        float then = kNightFrom;
        for (int m = 0; m <= 12 * 60; ++m) {
            const float hour = kNightFrom + float(m) / 60.0f;
            for (const auto& c : night.advance(hour)) {
                order += c.hour < then - 1e-4f || c.hour > hour + 1e-4f;
                then = c.hour;
                Stage& was = at[c.entry];
                twice += int(c.to) != int(was) + 1;
                was = c.to;
            }
            if (m < 15 || m > 11 * 60 + 40)
                continue;
            ++looks;
            std::vector<glm::vec2> spots;
            int aboard = 0, aboardCrowd = 0;
            for (int i : night.onNow()) {
                const Event& e = night.eventOf(night.entries()[size_t(i)]);
                if (night.kindOf(i) == Place::Where::Ship) {
                    aboard += e.id != "bell";
                    aboardCrowd += e.crowd;
                } else if (e.crowd > 0) {
                    spots.push_back(night.where(i, hour));
                }
            }
            bool apart = false;
            for (const auto& a : spots)
                for (const auto& b : spots)
                    apart = apart || glm::distance(a, b) > 400.0f;
            if (spots.empty()) {
                ++quiet;
                quietAt = hour;
            }
            lonely += !apart;
            idleShip += aboard == 0;
            mostShip = std::max(mostShip, aboardCrowd);
            for (const auto& a : spots) {
                int crowd = 0;
                for (int i : night.onNear(a, 200.0f))
                    crowd += night.eventOf(night.entries()[size_t(i)]).crowd;
                if (crowd > most) {
                    most = crowd;
                    mostAt = hour;
                }
            }
        }
    }
    CHECK(wild == 0, "every plan is whole, and the same from the same seed");
    CHECK(int(plans.size()) == count, "%zu different nights", plans.size());
    CHECK(order == 0 && twice == 0, "changes come in order, each once");
    CHECK(tooShort == 0, "%d events over before anyone could see them", tooShort);
    CHECK(uncut == 0, "whatever ends another event does end it");
    CHECK(fewest * 10 >= n * 8, "at least %zu of %zu events a night, up to %zu entries with repeats", fewest, n, longest);
    CHECK(quiet == 0, "%d quiet moments ashore (last at %s)", quiet, clockText(quietAt).c_str());
    CHECK(lonely * 20 < looks, "something on in two parts of town at once %.1f%% of the time", 100.0 - 100.0 * lonely / looks);
    std::printf("        something special aboard %.1f%% of the time, up to %d people for it\n", 100.0 - 100.0 * idleShip / looks, mostShip);
    CHECK(lastLo >= 24.0f && lastHi < 25.5f, "the last launch goes between %s and %s", clockText(lastLo).c_str(), clockText(lastHi).c_str());
    CHECK(most <= 90, "never more than %d event people within 200 m (at %s)", most, clockText(mostAt).c_str());
    int off = 0;
    for (size_t k = 0; k < n; ++k) {
        float want = t.events()[k].chance;
        for (int a = t.events()[k].after; a >= 0; a = t.events()[size_t(a)].after)
            want *= t.events()[size_t(a)].chance;
        const float got = float(seen[k]) / float(count), slack = 4.0f * std::sqrt(want * (1.0f - want) / float(count)) + 1e-6f;
        if (std::abs(got - want) > slack) {
            std::printf("        %s: %.3f of nights, meant %.3f\n", t.events()[k].id.c_str(), got, want);
            ++off;
        }
    }
    CHECK(off == 0, "every event comes as often as it says");
}

int main(int argc, char** argv)
{
    Timetable t;
    if (!t.load(redline::assetPath("deck/data/timetable.txt"))) {
        std::printf(" FAIL timetable.txt: %s\n", t.error().c_str());
        return 1;
    }
    if (argc > 2 && std::string(argv[1]) == "night") {
        printNight(t, std::strtoull(argv[2], nullptr, 10));
        return 0;
    }
    reading();
    rules();
    map(t);
    nights(t, argc > 1 ? std::max(1, std::atoi(argv[1])) : 1000);
    std::printf("%s\n", failures ? "FAILED" : "All good");
    return failures ? 1 : 0;
}
