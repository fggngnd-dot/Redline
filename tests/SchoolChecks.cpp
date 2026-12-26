// Headless checks for the shut schools and the scrapyards (schools/ShutSchools.h): Redline has
// no children, so its schools stand shut and its school buses rust in the scrapyards.
//
//   * every school on the map draft (and the children's museum) got a site, and Steinhaus High
//     is the main one;
//   * the main school's bus lane holds a parked bus clear of every solid part of the grounds,
//     nose out to the street;
//   * every school and scrapyard builds near and far meshes and colliders; every scrapyard has
//     its rusting buses;
//   * universities are not shut (they keep their own places).
//
// Prints what happened and returns non-zero if any check failed.

#include "World.h"
#include "map/MapPlaces.h"
#include "schools/ShutSchools.h"

#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <string>

using namespace sandbox;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

} // namespace

int main()
{
    WorldSettings settings;
    const World world(settings);

    std::printf("The shut schools:\n");
    int draftSchools = 0;
    for (const map::DraftPlace& dp : map::draftPlaces())
        if (std::string(dp.type) == "School" || std::string(dp.type) == "Kids museum")
            ++draftSchools;
    const auto& schools = world.schoolSites();
    check(int(schools.size()) == draftSchools, "every school and the children's museum has a site", double(schools.size()));
    const SchoolSite* main = nullptr;
    for (const SchoolSite& s : schools) {
        std::printf("    %s at (%.1f, %.1f), yaw %.2f, %.0f x %.0f m%s\n", s.name.c_str(), double(s.centre.x), double(s.centre.y), double(s.yaw),
                    double(s.half.x * 2.0f), double(s.half.y * 2.0f), s.main ? " (main)" : "");
        if (s.main)
            main = &s;
        const redline::MeshData near = schools::buildSchool(s, false), far = schools::buildSchool(s, true);
        std::vector<redline::Bounds> solid;
        schools::schoolColliders(s, solid);
        check(!near.vertices.empty() && !far.vertices.empty() && far.vertices.size() < near.vertices.size() && !solid.empty(),
              s.name + ": near and far meshes and colliders", double(near.indices.size() / 3));
    }
    check(main && main->name == "Steinhaus High School", "Steinhaus High is the main school", main ? 1.0 : 0.0);
    check(main && main->half.x * 2.0f >= 50.0f && main->half.y * 2.0f >= 44.0f, "the main school is big enough to walk round",
          main ? double(main->half.x * main->half.y * 4.0f) : 0.0);

    std::printf("The main school's bus lane:\n");
    if (main) {
        glm::vec2 bay{0.0f};
        float yaw = 0.0f;
        const bool has = schools::busBay(world, *main, bay, yaw);
        check(has, "it has a bus bay", has ? 1.0 : 0.0);
        std::printf("    bus bay (%.2f, %.2f), yaw %.3f (nose toward the street)\n", double(bay.x), double(bay.y), double(yaw));
        // The bus in the site's own frame: 11.5 x 2.6 m around the bay, along +z.
        const glm::mat3 R = schools::siteRotation(main->yaw);
        const glm::vec3 local = glm::transpose(R) * (glm::vec3(bay.x, 0.0f, bay.y) - glm::vec3(main->centre.x, 0.0f, main->centre.y));
        const glm::vec2 lo{local.x - 1.3f, local.z - 5.75f}, hi{local.x + 1.3f, local.z + 5.75f};
        std::vector<redline::Bounds> solid;
        schools::schoolColliders(*main, solid);
        int hits = 0;
        for (const redline::Bounds& b : solid)
            if (b.max.x > lo.x && b.min.x < hi.x && b.max.z > lo.y && b.min.z < hi.y)
                ++hits;
        check(hits == 0, "a parked bus there touches nothing solid", double(hits));
        // And the way out ahead of it to the street is open too.
        int ahead = 0;
        for (const redline::Bounds& b : solid)
            if (b.max.x > lo.x && b.min.x < hi.x && b.max.z > hi.y && b.min.z < main->half.y + 1.0f)
                ++ahead;
        check(ahead == 0, "nothing between its nose and the street", double(ahead));
        check(hi.y < main->half.y && hi.y > main->half.y - 3.0f, "its nose a little short of the sidewalk", double(main->half.y - hi.y));
        const glm::vec2 fwd{std::sin(yaw), std::cos(yaw)};
        const glm::vec2 street = glm::vec2(R[2].x, R[2].z); // the site's +z in the world
        check(glm::dot(fwd, street) > 0.99f, "parked nose out", double(glm::dot(fwd, street)));
    }

    std::printf("The scrapyards:\n");
    int draftScrap = 0;
    for (const map::DraftPlace& dp : map::draftPlaces())
        if (std::string(dp.type) == "Junkyard" || std::string(dp.type) == "Scrap yard")
            ++draftScrap;
    const auto& yards = world.scrapSites();
    check(yards.size() >= 3 && int(yards.size()) <= draftScrap, "scrapyards on the map", double(yards.size()));
    for (const ScrapSite& y : yards) {
        std::printf("    %s at (%.1f, %.1f), yaw %.2f, %.0f x %.0f m\n", y.name.c_str(), double(y.centre.x), double(y.centre.y), double(y.yaw),
                    double(y.half.x * 2.0f), double(y.half.y * 2.0f));
        const redline::MeshData near = schools::buildScrapyard(y, false);
        std::vector<redline::Bounds> solid;
        schools::scrapColliders(y, solid);
        // Its buses are the colliders as long as a bus (about 11 m one way).
        int buses = 0;
        for (const redline::Bounds& b : solid) {
            const glm::vec3 d = b.max - b.min;
            if (std::max(d.x, d.z) > 10.5f && std::max(d.x, d.z) < 12.5f && std::min(d.x, d.z) < 4.0f && d.y > 2.5f)
                ++buses;
        }
        check(!near.vertices.empty() && buses >= 2, y.name + ": its school buses rusting", double(buses));
    }

    std::printf("Colleges stay open:\n");
    bool shutCollege = false;
    for (const SchoolSite& s : schools)
        shutCollege |= s.name.find("University") != std::string::npos || s.name.find("Institute") != std::string::npos;
    check(!shutCollege, "no university or institute is shut", shutCollege ? 1.0 : 0.0);
    check(schools::schoolDay(0) && schools::schoolDay(4) && !schools::schoolDay(5) && !schools::schoolDay(6), "school days are Monday to Friday", 0.0);

    if (g_failures)
        std::printf("%d school check(s) FAILED\n", g_failures);
    else
        std::printf("All school checks passed\n");
    return g_failures ? 1 : 0;
}
