// The island's night sky glow grid (game/src/CityGlow.h): downtown brightest,
// neighbourhoods less, the country and the lake dark; sodium districts amber.
#include "CityGlow.h"
#include "StreetProps.h"

#include <chrono>
#include <string>
#include <cstdio>

namespace {
int failures = 0;
void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        ++failures;
}
} // namespace

int main()
{
    sandbox::WorldSettings settings;
    sandbox::World world(settings);
    const auto t0 = std::chrono::steady_clock::now();
    const sandbox::CityGlow glow = sandbox::buildCityGlow(world);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("  %d x %d cells of %.0f m, built in %.1f ms\n", glow.cells, glow.cells, glow.cellSize, ms);
    check(glow.cells >= 20 && glow.grid.size() == size_t(glow.cells) * size_t(glow.cells), "grid covers the island");

    // District centres: find a downtown, a sodium neighbourhood and the lake.
    glm::vec2 downtown(0.0f), neighbour(0.0f), industrial(0.0f);
    for (const sandbox::District& d : sandbox::shytown::districts()) {
        glm::vec2 c(0.0f);
        for (glm::vec2 p : d.poly)
            c += p;
        c = sandbox::shytown::toWorld(c / float(d.poly.size()), world.origin());
        if (d.kind == sandbox::DistrictKind::Downtown && downtown == glm::vec2(0.0f)) downtown = c;
        if (d.kind == sandbox::DistrictKind::Neighbour && neighbour == glm::vec2(0.0f)) neighbour = c;
        if (d.kind == sandbox::DistrictKind::Industrial && industrial == glm::vec2(0.0f)) industrial = c;
    }
    const glm::vec4 dt = glow.at(downtown), nb = glow.at(neighbour), in = glow.at(industrial);
    const glm::vec4 lake = glow.at(downtown + glm::vec2(6000.0f, 0.0f));
    std::printf("  downtown %.2f Mlm/km2 (%.2f %.2f %.2f)  neighbourhood %.2f (%.2f %.2f %.2f)  industrial %.2f  lake %.2f\n",
                dt.a * 1e-6f, dt.r, dt.g, dt.b, nb.a * 1e-6f, nb.r, nb.g, nb.b, in.a * 1e-6f, lake.a * 1e-6f);
    check(dt.a > 1.3f * nb.a, "downtown throws clearly more light up than a neighbourhood");
    check(nb.a > 1e5f, "a neighbourhood glows");
    // Kyba et al. 2015: city centres emit ~1-10 Mlm/km^2 up (VIIRS).
    check(dt.a > 0.5e6f && dt.a < 2.0e7f, "downtown's upward light in the measured range");
    check(lake.a < 0.05f * dt.a, "the open lake is dark");
    check(nb.r > nb.b * 1.5f, "sodium neighbourhoods glow amber");
    check(dt.b > nb.b, "downtown's LEDs are whiter");
    std::printf("%s (%d failed)\n", failures ? "FAILED" : "all passed", failures);
    return failures ? 1 : 0;
}
