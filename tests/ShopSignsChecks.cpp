// Headless checks for the shops of Springfield's past (springfield/ShopSigns.h):
//
//   * every shop is lettered once, in business for some years, and open in the
//     year it is picked for; every kind of front finds one in 1955;
//   * a front keeps its shop while that shop is open; Commercial Street and
//     downtown have their own;
//   * no neon before 1930 or after 1967; in 1955 there is plenty, all of it
//     over 3 m up, off the wall, below the roof and seen from both sides;
//   * today's town, and the crime game's, has the game's modern brands.

#include "World.h"
#include "WorldMeshes.h"
#include "springfield/ShopSigns.h"
#include "timetravel/TimeTravelGame.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <glm/geometric.hpp>
#include <redline/Mesh.h>

using namespace sandbox;
using namespace sandbox::springfield;

namespace {

int g_failed = 0;

void check(bool ok, const char* what, double value = 0.0)
{
    std::printf("[%s] %s (%.4g)\n", ok ? " ok " : "FAIL", what, value);
    if (!ok)
        ++g_failed;
}

std::vector<ShopFront> fronts(int year, int x0, int x1, int z0, int z1)
{
    const World w(WorldSettings::springfield(1987, timetravel::worldEpoch(year)));
    std::vector<ShopFront> out;
    for (int z = z0; z < z1; ++z)
        for (int x = x0; x < x1; ++x)
            shopFronts(w.planBlock(x, z), w.settings().kerbHeight, out);
    return out;
}

} // namespace

int main()
{
    std::set<std::string> names;
    int bad = 0;
    for (const Shop& s : shops()) {
        names.insert(s.brand.name);
        bad += s.from > s.to || s.from < 1900 || s.to > 1984 || s.brand.bg == s.brand.fg || s.brand.face < 0 || s.brand.face > 4;
    }
    check(names.size() == shops().size() && bad == 0, "every shop has a name of its own and its years", double(names.size()));

    const float downtown = 7.0f, commercial = -2300.0f;
    int closed = 0, elsewhere = 0, moved = 0;
    for (const SignKind kind : {SignKind::Store, SignKind::Food, SignKind::Clothing, SignKind::Street})
        for (uint64_t seed = 0; seed < 300; ++seed)
            for (const float z : {downtown, commercial}) {
                const Shop& s = shopFor(kind, seed, 1955, z);
                closed += s.from > 1955 || s.to < 1955;
                elsewhere += s.where == (z == downtown ? Quarter::Commercial : Quarter::Downtown);
                for (const int year : {1953, 1957}) { // moved out only for someone who opened since, or because it closed
                    const Shop& other = shopFor(kind, seed, year, z);
                    moved += &other != &s && year >= s.from && year <= s.to && other.from <= 1955 && other.to >= 1955;
                }
            }
    check(closed == 0, "every front in 1955 has a shop that was open then", closed);
    check(elsewhere == 0, "downtown and Commercial Street have their own", elsewhere);
    check(moved == 0, "and a shop stays where it is while it is open", moved);
    check(shopYear(1955) && shopYear(1905) && !shopYear(0) && !shopYear(1999), "today has the game's modern brands");

    const std::vector<ShopFront> then = fronts(1955, 95, 105, 95, 105);
    check(then.size() > 400, "shop fronts downtown in 1955", double(then.size()));
    int hung = 0, low = 0, high = 0, inWall = 0, unlit = 0;
    std::map<std::string, int> kinds;
    for (const ShopFront& f : then) {
        std::vector<redline::neon::Sign> signs;
        shopNeon(f, 1955, signs);
        if (signs.empty())
            continue;
        ++hung;
        bad = signs.size() != 2 || glm::dot(glm::vec3(signs[0].transform[2]), glm::vec3(signs[1].transform[2])) > -0.99f;
        unlit += bad;
        for (const redline::neon::Sign& s : signs) {
            unlit += s.tubes.empty() || redline::neon::switchedOn(s, 21.0f) < 1.0f || redline::neon::switchedOn(s, 12.0f) > 0.0f;
            const float bottom = s.transform[3].y - s.backingSize.y * 0.5f - f.origin.y;
            low += bottom < 3.0f;
            high += bottom + s.backingSize.y > f.height;
            inWall += glm::dot(glm::vec3(s.transform[3]) - f.origin, f.n) - s.backingSize.x * 0.5f < 0.2f;
        }
    }
    size_t triangles = 0, most = 0;
    for (size_t i = 0; i < 400 && i < then.size(); ++i) {
        std::vector<redline::neon::Sign> signs;
        shopNeon(then[i], 1955, signs);
        for (const redline::neon::Sign& s : signs) {
            redline::MeshData mesh;
            redline::neon::buildMesh(s, mesh);
            triangles += mesh.indices.size() / 3;
            most = std::max(most, mesh.indices.size() / 3);
        }
    }
    check(triangles > 0 && most < 12000, "triangles in the largest face of a sign", double(most));
    check(hung > 150, "neon signs over the pavement downtown", hung);
    check(unlit == 0, "each with two faces, lit in the evening and dark at noon", unlit);
    check(low == 0 && high == 0, "over people's heads and under the roof", low + high);
    check(inWall == 0, "and clear of the wall", inWall);

    std::vector<redline::neon::Sign> early, late;
    for (const ShopFront& f : fronts(1924, 97, 103, 97, 103))
        shopNeon(f, 1924, early);
    for (const ShopFront& f : fronts(1970, 97, 103, 97, 103))
        shopNeon(f, 1970, late);
    check(early.empty() && late.empty(), "no neon in 1924, and none left in 1970", double(early.size() + late.size()));

    std::printf(g_failed ? "%d checks failed\n" : "All shop sign checks passed\n", g_failed);
    return g_failed ? 1 : 0;
}
