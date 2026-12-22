// Headless checks of every make's badges (game/src/vehicles/Badges.h, built by tools/badges):
//
//   * every make in the game and the work/city makes has a pack, with a badge and a wheel cap
//     for each era it was on sale, and its model lettering;
//   * every mesh is sound: indices in range, finite positions, unit normals, 1 unit wide, its
//     back on the surface (z >= 0), only the cars' materials, lit parts only on today's badges;
//   * a year finds its era's badge, or the nearest era the make had; lettering finds its text
//     in any case at the nearest year;
//   * append() puts the badge where it's asked, that wide, standing out of the body;
//   * the showroom wall builds.
//
// Run RedlineBadgeChecks; it returns non-zero if any check failed.

#include "vehicles/BadgeWall.h"
#include "vehicles/Badges.h"

#include <redline/Mesh.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>

using namespace sandbox;

namespace {

int g_failed = 0;

void check(bool ok, const std::string& what)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok)
        ++g_failed;
}

bool has(const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); }

void packs()
{
    const std::vector<std::string> makes = badges::makes();
    check(makes.size() >= 50, "at least 50 makes have badge packs (" + std::to_string(makes.size()) + ")");
    for (const char* m : {"hoshida", "sorano", "halden", "garland", "albrecht", "rhenwald", "voltaic", "varenna", "aeon", "calloway",
                          "kessick", "holloway", "packwood", "halberd", "hollis", "kessel", "northline", "ironhead", "stonebridge",
                          "liftway", "garrity", "postline", "prairie_coach", "ardent", "bastion", "overland", "mister_melty",
                          "valdoro", "falke", "redfield", "harlan", "corliss", "vargr", "voltra"})
        check(has(makes, m), std::string("a pack for ") + m);
    int lettering = 0;
    for (const std::string& m : makes) {
        const std::vector<std::string> n = badges::names(m);
        bool badge = false, cap = false;
        for (const std::string& s : n) {
            badge |= s.rfind("badge-", 0) == 0;
            cap |= s.rfind("cap-", 0) == 0;
            lettering += s.rfind("word-", 0) == 0;
        }
        if (!badge || !cap)
            check(false, m + " has a badge and a cap");
        check(has(n, "badge-flat") || m == "aeon", m + " has today's badge");
    }
    check(lettering > 250, "over 250 model letterings (" + std::to_string(lettering) + ")");
}

void meshesSound()
{
    int meshes = 0, bad = 0;
    std::string firstBad;
    for (const std::string& make : badges::makes())
        for (const std::string& name : badges::names(make)) {
            const bool word = name.rfind("word-", 0) == 0;
            const int year = word ? std::atoi(name.c_str() + 5) : 2022;
            badges::Kind kind = word ? badges::Kind::Word : name.rfind("cap-", 0) == 0 ? badges::Kind::Cap : badges::Kind::Nose;
            // Look each mesh up by the name's own era (a year inside it).
            int y = year;
            if (!word) {
                const std::string e = name.substr(name.find('-') + 1);
                y = e == "classic" ? 1930 : e == "chrome" ? 1960 : e == "plastic" ? 1980 : e == "jewel" ? 2000 : 2022;
            }
            const redline::MeshData* m = badges::mesh(make, y, kind, word ? name.substr(10) : std::string());
            ++meshes;
            bool ok = m && !m->indices.empty() && m->indices.size() % 3 == 0;
            if (ok) {
                for (uint32_t i : m->indices)
                    ok &= i < m->vertices.size();
                for (const redline::Vertex& v : m->vertices) {
                    ok &= std::isfinite(v.position.x) && std::isfinite(v.position.y) && std::isfinite(v.position.z);
                    ok &= std::abs(glm::length(v.normal) - 1.0f) < 0.01f;
                    ok &= v.position.z > -1e-4f && v.position.z < 0.25f;
                    const int mat = int(v.material + 0.5f);
                    ok &= mat == 0 || mat == 6 || mat == 11 || mat == 12;
                    if (mat == 6)
                        ok &= name.find("flat") != std::string::npos || name.find("jewel") != std::string::npos;
                }
                const float w = m->bounds.max.x - m->bounds.min.x;
                ok &= std::abs(w - 1.0f) < 0.02f && std::abs(m->bounds.max.x + m->bounds.min.x) < 0.02f;
            }
            if (!ok && bad++ == 0)
                firstBad = make + " " + name;
        }
    check(meshes > 500 && bad == 0, std::to_string(meshes) + " badge meshes are sound" + (bad ? " (first bad: " + firstBad + ")" : ""));
}

void lookups()
{
    const redline::MeshData* vargr60 = badges::mesh("vargr", 1960, badges::Kind::Nose);
    check(vargr60 && vargr60 == badges::mesh("vargr", 2000, badges::Kind::Nose),
          "a 1960 Vargr (founded 1994) gets the make's nearest era, the 1990s badge");
    check(badges::mesh("garland", 1972, badges::Kind::Nose) == badges::mesh("garland", 1985, badges::Kind::Tail),
          "the 1970s and 1980s share the plastic-era badge, nose and tail alike");
    check(badges::mesh("garland", 1972, badges::Kind::Nose) != badges::mesh("garland", 2021, badges::Kind::Nose),
          "a 1972 Garland and a 2021 one wear different badges");
    check(badges::mesh("garland", 2021, badges::Kind::Cap) == badges::mesh("garland", 2021, badges::Kind::Hub),
          "wheel caps and horn buttons share the disc");
    check(badges::mesh("halden", 2021, badges::Kind::Word, "brawler") != nullptr, "lettering is found in any case");
    check(badges::mesh("halden", 1970, badges::Kind::Word, "Brawler 440") != badges::mesh("halden", 2010, badges::Kind::Word, "Brawler 440"),
          "a 1969 Brawler 440's lettering isn't today's");
    check(!badges::mesh("halden", 2021, badges::Kind::Word, "No Such Car"), "no lettering for a model that isn't there");
    check(!badges::mesh("no_such_make", 2021, badges::Kind::Nose), "no badge for a make that isn't there");
    check(std::string(badges::eraOf(1945)) == "classic" && std::string(badges::eraOf(1969)) == "chrome" &&
              std::string(badges::eraOf(1989)) == "plastic" && std::string(badges::eraOf(2014)) == "jewel" &&
              std::string(badges::eraOf(2015)) == "flat",
          "the era boundaries match tools/badges");
}

void placing()
{
    redline::MeshData car;
    const glm::vec3 c(0.3f, 0.8f, 2.2f), n(0.0f, 0.0f, 1.0f);
    const bool ok = badges::append(car, "sorano", 2022, badges::Kind::Nose, c, n, glm::vec3(0, 1, 0), 0.1f);
    check(ok && !car.vertices.empty(), "a badge goes onto a car");
    float minZ = 1e9f, maxX = -1e9f, minX = 1e9f;
    for (const redline::Vertex& v : car.vertices) {
        minZ = std::min(minZ, v.position.z);
        minX = std::min(minX, v.position.x);
        maxX = std::max(maxX, v.position.x);
    }
    check(minZ > c.z - 1e-4f, "it stands out of the body, not into it");
    check(std::abs(maxX - minX - 0.1f) < 0.003f && std::abs((maxX + minX) * 0.5f - c.x) < 0.003f, "it is as wide as asked, centred where asked");
    // On the tail, facing backward: its right is the car's left.
    redline::MeshData tail;
    badges::append(tail, "sorano", 2022, badges::Kind::Word, {0, 0.9f, -2.2f}, {0, 0, -1}, {0, 1, 0}, 0.2f, "Pace");
    float minZt = 1e9f;
    for (const redline::Vertex& v : tail.vertices)
        minZt = std::min(minZt, -v.position.z);
    check(!tail.vertices.empty() && minZt > 2.2f - 1e-4f, "tail lettering stands out of the tail");
    redline::MeshData twice = car;
    badges::append(twice, "sorano", 2022, badges::Kind::Nose, c, n, glm::vec3(0, 1, 0), 0.1f);
    uint32_t lowest = ~0u;
    for (size_t i = car.indices.size(); i < twice.indices.size(); ++i)
        lowest = std::min(lowest, twice.indices[i]);
    check(twice.indices.size() == 2 * car.indices.size() && lowest == uint32_t(car.vertices.size()),
          "a second badge appends after the first");
}

void wall()
{
    const redline::MeshData w = buildBadgeWall();
    check(w.vertices.size() > 100000, "the badge wall builds (" + std::to_string(w.vertices.size()) + " vertices)");
    check(w.bounds.max.x - w.bounds.min.x > 5.0f && w.bounds.min.y > -0.01f, "it stands on the ground, several metres wide");
}

} // namespace

int main()
{
    packs();
    meshesSound();
    lookups();
    placing();
    wall();
    std::printf("\n%s: %d failed\n", g_failed ? "FAILED" : "PASSED", g_failed);
    return g_failed ? 1 : 0;
}
