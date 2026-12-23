// Headless checks for what the player changes in the past (no window):
//
//   * the record: a deed is known the day after it and never before, the
//     earliest one counts, and it comes back from a save as it went in;
//   * the town: with nothing changed it is the very same town, and what was
//     wrecked is a car park in every later year, nothing else moving;
//   * the boot shop burns on time, or doesn't;
//   * the newspaper: every day from 1900 to 2099 has a full front page, the
//     same day the same page, and each deed changes the pages after it only;
//   * three things done in 1955 are seen in 2026, in the running simulation.
//
// Run RedlinePastChecks; it returns non-zero if any check failed. With a folder
// as its argument it also writes a few front pages there as pictures.

#include "Simulation.h"
#include "World.h"
#include "springfield/Calendar.h"
#include "springfield/Springfield.h"
#include "springfield/Square.h"
#include "timetravel/Newspaper.h"
#include "timetravel/TownDeeds.h"

#include <redline/Image.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::timetravel;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value = 0.0)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

Date day(int stamp) { return springfield::fromStamp(stamp); }
WorldSettings town(const TownRecord& r, const Date& d) { return WorldSettings::springfield(1987, worldEpoch(d.year), r.changes(d)); }
int storyFlag(const std::string&) { return 0; }

bool mentions(const FrontPage& p, const std::string& words)
{
    return std::any_of(p.articles.begin(), p.articles.end(), [&](const Article& a) {
        return a.headline.find(words) != std::string::npos || a.deck.find(words) != std::string::npos || a.body.find(words) != std::string::npos;
    });
}

void record()
{
    Date back1 = day(20240301);
    back1.addDays(-1);
    check(back1.month == 2 && back1.day == 29, "a day before March 1, 2024 is February 29", back1.day);
    back1 = day(20000101);
    back1.addDays(-366);
    check(springfield::stamp(back1) == 19981231, "and 366 before the new century is 1998", springfield::stamp(back1));
    std::printf("The record\n");
    using springfield::BootShop;
    TownRecord r;
    check(r.empty() && !r.changes(day(19551105)).any(), "nothing done, nothing changed in 1955");
    check(r.changes(day(19551203)).bootShop == BootShop::Boarded && r.changes(day(19551202)).bootShop == BootShop::AsBuilt, "the boot shop burns on December 3, 1955");
    check(r.changes(day(19600601)).bootShop == BootShop::Gone && !r.changes(day(20261221)).any(), "it is let to others in 1960, and forgotten by today");
    check(!r.saveShop(day(19551203)) && r.saveShop(day(19551105)) && !r.saveShop(day(19551106)), "the sign can be shut off before the fire, once");
    check(r.changes(day(19551203)).bootShop == BootShop::AsBuilt && r.changes(day(19700601)).bootShop == BootShop::Kept && r.changes(day(20261221)).bootShop == BootShop::Kept,
          "then there is no fire, and the shop is there today");
    check(r.wreck(Front::Heers, day(19551105)) && !r.wreck(Front::Heers, day(19601105)) && r.wreck(Front::Heers, day(19520101)) && r.wrecked(Front::Heers) == 19520101,
          "a building falls once: the earliest time counts");
    check(r.changes(day(19520101)).wrecked == 0 && r.changes(day(19520102)).wrecked == 1u << unsigned(Front::Heers), "gone the day after, still there before");
    check(r.plant({10.0f, 20.0f}, day(19551105)) && !r.plant({12.0f, 20.0f}, day(19600101)) && r.plant({30.0f, 20.0f}, day(19600101)), "no tree on top of another");
    check(r.plant({31.0f, 20.0f}, day(19500101)) && r.trees().size() == 2, "one planted earlier takes the later one's place", double(r.trees().size()));
    story::StoryState s;
    r.save(s);
    TownRecord back;
    back.restore(s);
    check(back.trees() == r.trees() && back.shopSaved() == r.shopSaved() && back.changes(day(20261221)) == r.changes(day(20261221)), "a save brings it all back");
    check(treeHeight(0.0f) < 0.5f && treeHeight(10.0f) > 4.0f && treeHeight(10.0f) < 7.0f && treeHeight(71.0f) > 17.0f && treeHeight(71.0f) < 24.0f, "an oak of 71 years, m",
          treeHeight(71.0f));
    check(trunkRadius(71.0f) > 0.25f && trunkRadius(71.0f) < 0.46f && trunkRadius(180.0f) > trunkRadius(150.0f), "its trunk's radius, m", trunkRadius(71.0f));
}

void theSquare()
{
    std::printf("The square\n");
    const int c = springfield::kSquareLine;
    TownRecord none, some;
    const Date now = day(20261221);
    check(WorldSettings::springfield(1987, 0).key() == town(none, now).key(), "nothing changed: the same key as ever");
    some.saveShop(day(19551105));
    some.wreck(Front::Heers, day(19551105));
    some.wreck(Front::Landers, day(19551105));
    check(town(some, now).key() != town(none, now).key(), "a changed town is another town to the caches");
    const World before(town(none, now)), after(town(some, now));
    int moved = 0, cars = 0, gone = 0, kept = 0;
    size_t counted = 0;
    for (int z = c - 1; z <= c; ++z)
        for (int x = c - 1; x <= c; ++x) {
            const BlockPlan a = before.planBlock(x, z), b = after.planBlock(x, z);
            counted += a.lots.size() == b.lots.size();
            cars += int(b.parking.size()) - int(a.parking.size());
            for (size_t i = 0; i < std::min(a.lots.size(), b.lots.size()); ++i) {
                moved += a.lots[i].seed != b.lots[i].seed || a.lots[i].x0 != b.lots[i].x0;
                gone += b.lots[i].utility && !a.lots[i].utility;
                kept += b.lots[i].bootShop == springfield::BootShop::Kept;
                if (!b.lots[i].utility)
                    moved += a.lots[i].front != b.lots[i].front;
            }
        }
    check(counted == 4 && moved == 0, "every other building stays put, in the same place in the list", moved);
    check(gone == 2 && cars == 2, "two are car parks", cars);
    check(kept == 1, "and the boot shop is still the boot shop", kept);
}

void newspaper(const std::string& folder)
{
    std::printf("The newspaper\n");
    const std::vector<std::string> bad = newsProblems();
    for (const std::string& b : bad)
        std::printf("    %s\n", b.c_str());
    check(bad.empty(), "every story fits its page", double(bad.size()));
    TownRecord none, all;
    all.saveShop(day(19551105));
    all.plant({0.0f, 0.0f}, day(19551105));
    all.wreck(Front::Heers, day(19551105));
    all.wreck(Front::Holland, day(19551105));
    int thin = 0, early = 0, unlike = 0, same = 0, days = 0, braces = 0;
    for (int y = kFirstYear; y <= kLastYear; ++y)
        for (int m : {1, 4, 7, 11}) {
            const Date d = day(y * 10000 + m * 100 + 5);
            const FrontPage a = frontPage(d, none, storyFlag), again = frontPage(d, none, storyFlag), b = frontPage(d, all, storyFlag);
            ++days;
            thin += a.articles.size() < 4 || b.articles.size() < 4 || a.adverts.size() < 2 || a.articles[0].photo.empty();
            if (a.articles.size() < 4 || b.articles.size() < 4 || a.adverts.size() < 2)
                std::printf("    thin: %d-%02d, %d stories, %d adverts\n", y, m, int(std::min(a.articles.size(), b.articles.size())), int(a.adverts.size()));
            unlike += a.mark != again.mark;
            early += springfield::stamp(d) <= 19551105 && a.mark != b.mark;
            same += springfield::stamp(d) > 19551105 && a.mark == b.mark;
            braces += mentions(b, "{") || mentions(a, "{");
        }
    check(thin == 0, "a full front page every season for two hundred years, pages", days);
    check(unlike == 0, "the same day prints the same page");
    check(early == 0 && same == 0, "what he did changes every page after it, and none before", early + same);
    check(braces == 0, "no blanks left in the words");

    const Date now = day(20261221);
    const FrontPage was = frontPage(now, none, storyFlag), is = frontPage(now, all, storyFlag);
    check(mentions(was, "LAST PHOTO OF NEON BOOT") && mentions(was, "SQUARE WANTS SHADE") && mentions(was, "LIGHTS ON AGAIN"), "2026 as history left it");
    check(mentions(is, "STILL LIT TONIGHT") && mentions(is, "THE OAK NOBODY ADMITS") && mentions(is, "THE CORNER THAT NEVER CAME BACK"), "and 2026 with three things done in 1955");
    check(mentions(is, "71 years") && mentions(is, "November 5, 1955"), "it counts the years, and has the day");
    check(mentions(frontPage(day(19551204), none, storyFlag), "FIRE GUTS") && !mentions(frontPage(day(19551204), all, storyFlag), "FIRE GUTS"), "December 4, 1955: a fire, or none");
    check(mentions(frontPage(day(19551106), all, storyFlag), "HEER'S IS DOWN"), "the morning after");
    check(mentions(frontPage(day(19530817), none, storyFlag), "SNAKE"), "the calendar's cobras make the front page");
    auto saucer = [](const std::string& f) { return f == "tt.did.saucer" ? 19551105 : 0; };
    check(mentions(frontPage(day(19551107), none, saucer), "FLYING AUTOMOBILE"), "and so does a flying car");

    if (folder.empty())
        return;
    Typesetter type;
    check(type.load(), "the typefaces are there");
    auto write = [&](const char* name, const FrontPage& p) {
        const auto t0 = std::chrono::steady_clock::now();
        const redline::image::Rgba pic = type.setPage(p);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        check(redline::image::writeJpeg(folder + "/" + name + ".jpg", pic, 90), std::string("set in type: ") + name + ", ms", ms);
    };
    write("1905", frontPage(day(19050412), none, storyFlag));
    write("1926", frontPage(day(19260501), none, storyFlag));
    write("1953", frontPage(day(19530831), none, storyFlag));
    write("1955-heers", frontPage(day(19551106), all, storyFlag));
    write("1955-fire", frontPage(day(19551204), none, storyFlag));
    write("2026-before", was);
    write("2026-after", is);
    write("2075", frontPage(day(20750704), all, storyFlag));
}

void inTheStreet()
{
    std::printf("In the street\n");
    const Date then = day(19551105), now = day(20261221);
    TownDeeds deeds;
    auto world = std::make_shared<const World>(town(deeds.record, then));
    Simulation sim(world);
    sim.trafficEnabled = false;
    const glm::vec2 c = squareCentre(*world), bed = treeBed(*world);
    const float yard = world->settings().kerbHeight;
    check(plantable(*world, bed) && !plantable(*world, c), "a tree goes in the bed, not in the middle of the road");
    deeds.enter(sim, then);
    std::string prompt;
    DeedAct act = DeedAct::None;
    auto at = [&](float x, float z) {
        sim.spawnPlayer({x, yard + 0.05f, z}, 0.0f);
        prompt.clear();
        return deeds.offer(sim, then, prompt);
    };
    act = at(c.x + 39.2f, c.y + 30.9f);
    check(act == DeedAct::SwitchOff, "at the boot shop's door: " + prompt);
    deeds.act(DeedAct::SwitchOff, sim, then);
    check(at(c.x + 39.2f, c.y + 30.9f) == DeedAct::None && deeds.record.shopSaved() == 19551105, "the sign is off");
    act = at(bed.x + 3.4f, bed.y);
    check(act == DeedAct::TakeSeedling, "at the crate: " + prompt);
    deeds.act(DeedAct::TakeSeedling, sim, then);
    act = at(bed.x - 1.9f, bed.y);
    check(act == DeedAct::Plant, "at the bed: " + prompt);
    deeds.act(DeedAct::Plant, sim, then);
    check(deeds.record.trees().size() == 1 && !deeds.carryingSeedling(), "it's in the ground");
    // Bring Landers down the honest way, with the game's own explosives.
    const glm::vec3 landers{c.x - 33.0f, 0.0f, c.y - 49.0f};
    bool fell = false;
    sim.spawnPlayer({c.x + 30.0f, yard + 0.05f, c.y + 60.0f}, 0.0f);
    for (int round = 0; round < 12 && !fell; ++round) {
        for (float dx : {-5.0f, 0.0f, 5.0f})
            for (float dz : {-12.0f, -4.0f, 4.0f, 12.0f})
                sim.blastAt(landers + glm::vec3(dx, 2.0f, dz), 6.58f * std::cbrt(200.0f), 14.0f, true);
        for (int i = 0; i < 60 && !fell; ++i) {
            sim.update({}, 1.0f / 60.0f);
            fell = deeds.update(sim, then, 1.0f / 60.0f);
        }
    }
    for (int i = 0; i < 60 * 25 && !fell; ++i) {
        sim.update({}, 1.0f / 60.0f);
        fell = deeds.update(sim, then, 1.0f / 60.0f);
    }
    check(fell && deeds.record.wrecked(Front::Landers) == 19551105, "the Landers Building is down, and the record has it");
    // Seventy-one years later.
    auto later = std::make_shared<const World>(town(deeds.record, now));
    deeds.leave(sim);
    sim.setWorld(later);
    deeds.enter(sim, now);
    const std::vector<PlantedTree> trees = deeds.standing(*later, now);
    check(trees.size() == 1, "2026: the oak is there", double(trees.size()));
    const auto hit = sim.physics().castRay({bed.x - 6.0f, yard + 1.5f, bed.y}, {bed.x + 6.0f, yard + 1.5f, bed.y});
    check(hit.hit && std::abs(hit.point.x - (bed.x - 0.3f)) < 0.25f, "and solid: its trunk stops you, at m", hit.hit ? hit.point.x - bed.x : 99.0);
    sim.spawnPlayer({landers.x, yard + 0.05f, landers.z}, 0.0f);
    for (int i = 0; i < 90; ++i)
        sim.update({}, 1.0f / 60.0f);
    const auto gap = sim.physics().castRay({landers.x, 30.0f, landers.z}, {landers.x, -1.0f, landers.z});
    check(gap.hit && gap.point.y < 1.0f, "a car park where the Landers Building stood, ground at m", gap.point.y);
    check(deeds.record.changes(now).bootShop == springfield::BootShop::Kept, "and the boot shop's sign is lit");
    deeds.leave(sim);
}

} // namespace

int main(int argc, char** argv)
{
    record();
    theSquare();
    newspaper(argc > 1 ? argv[1] : "");
    inTheStreet();
    std::printf(g_failures ? "%d checks failed\n" : "All checks of the past passed\n", g_failures);
    return g_failures ? 1 : 0;
}
