// Headless checks of how the picture is developed (no window):
//
//   * the filmic curve: the default ColorGrade reproduces the old fixed ACES
//     fit (so turning the grade off gives the old look), 18% grey lands on
//     midGrey and the white point on white, the curve only ever rises;
//   * every time of day's grade is sane (colour casts within a few percent,
//     contrast and saturation in range) and night has the most contrast;
//   * the weather grade: overcast and rain take saturation out and cool the
//     picture, haze warms it, and nothing drifts far from the time of day's.
//   * the clustered light grid: looking a point up the way the shaders do
//     finds every light that reaches it, among thousands.
//   * police light bars' wash on the walls: pulses instead of strobing
//     (no big jump from one frame to the next), one side at a time, and by
//     day it's faint next to the sun (vvslov 12-19: buildings "constantly
//     flashing" around police cars).
//
// Run RedlineLookChecks; non-zero exit if any check failed.

#include "Clutter.h"
#include "HolidayDecor.h"
#include "PorchFlags.h"
#include "weather/Holidays.h"
#include "weather/SunPath.h"
#include "Streets.h"
#include "Weather.h"
#include "World.h"
#include "redline/Renderer.h"
#include "services/ServiceView.h"
#include "fx/EffectBudget.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>
#include <random>
#include <string>

using redline::ColorGrade;
using redline::Environment;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.4f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

double curveAt(const ColorGrade& g, double x)
{
    const glm::vec4 c = g.curve();
    const double y = std::pow(x, double(c.x)) / (std::pow(x, double(c.x) * double(c.y)) * double(c.z) + double(c.w));
    return std::clamp(y, 0.0, 1.0);
}

double acesFit(double x)
{
    return std::clamp(x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

float maxCast(const glm::vec3& v) { return std::max({std::abs(v.x - 1.0f), std::abs(v.y - 1.0f), std::abs(v.z - 1.0f)}); }

} // namespace

int main()
{
    std::printf("Filmic curve\n");
    {
        const ColorGrade g;
        double worst = 0.0;
        for (int i = 0; i <= 120; ++i) {
            const double x = std::exp2(-8.0 + 13.0 * i / 120.0);
            worst = std::max(worst, std::abs(std::pow(curveAt(g, x), 1 / 2.2) - std::pow(acesFit(x), 1 / 2.2)));
        }
        check(worst < 0.01, "default curve matches the old ACES fit (largest difference after gamma)", worst);
        check(std::abs(curveAt(g, 0.18) - g.midGrey) < 1e-4, "18% grey lands on midGrey", curveAt(g, 0.18));
        check(curveAt(g, g.whitePoint) > 0.999, "the white point becomes white", curveAt(g, g.whitePoint));
        check(curveAt(g, 0.0) == 0.0, "black stays black", curveAt(g, 0.0));
    }
    std::printf("Time-of-day grades\n");
    float nightContrast = 0.0f, maxOther = 0.0f;
    for (int t = 0; t < int(Environment::TimeOfDay::Count); ++t) {
        const Environment e = Environment::preset(Environment::TimeOfDay(t));
        const ColorGrade& g = e.grade;
        const std::string name = Environment::timeOfDayName(Environment::TimeOfDay(t));
        bool rises = true;
        double prev = -1.0;
        for (int i = 0; i <= 200; ++i) {
            const double y = curveAt(g, std::exp2(-10.0 + 15.0 * i / 200.0));
            rises = rises && y >= prev - 1e-9;
            prev = y;
        }
        check(rises, name + ": the curve only ever rises", prev);
        check(std::abs(curveAt(g, 0.18) - g.midGrey) < 1e-4, name + ": mid grey where asked", curveAt(g, 0.18));
        const float cast = std::max({maxCast(g.whiteBalance), maxCast(g.shadows), maxCast(g.highlights)});
        check(cast <= 0.13f, name + ": colour casts stay subtle", cast);
        check(g.saturation > 0.9f && g.saturation < 1.35f, name + ": saturation in range", g.saturation);
        check(e.exposureKey > 0.02f && e.exposureKey < 1.0f, name + ": auto exposure key in range", e.exposureKey);
        if (t == int(Environment::TimeOfDay::Night))
            nightContrast = g.contrast;
        else
            maxOther = std::max(maxOther, g.contrast);
    }
    check(nightContrast > maxOther, "night has the punchiest contrast", nightContrast);

    std::printf("Weather grades\n");
    {
        const Environment base = Environment::preset(Environment::TimeOfDay::Noon);
        sandbox::SkyHere clear;
        clear.cloudCover = 0.2f;
        clear.haze = 0.0f;
        sandbox::SkyHere overcast = clear;
        overcast.cloudCover = 1.0f;
        sandbox::SkyHere hazy = clear;
        hazy.haze = 1.0f;
        Environment a = base, b = base, c = base, w = base;
        sandbox::gradeForWeather(clear, a);
        sandbox::gradeForWeather(overcast, b);
        sandbox::gradeForWeather(hazy, c);
        w.wetness = 1.0f;
        sandbox::gradeForWeather(clear, w);
        check(b.grade.saturation < a.grade.saturation - 0.1f, "overcast is less colourful", b.grade.saturation);
        check(b.grade.whiteBalance.z / b.grade.whiteBalance.x > a.grade.whiteBalance.z / a.grade.whiteBalance.x,
              "overcast is cooler", b.grade.whiteBalance.z / b.grade.whiteBalance.x);
        check(c.grade.whiteBalance.x / c.grade.whiteBalance.z > a.grade.whiteBalance.x / a.grade.whiteBalance.z,
              "haze is warmer", c.grade.whiteBalance.x / c.grade.whiteBalance.z);
        check(c.grade.contrast < a.grade.contrast, "haze is softer", c.grade.contrast);
        check(w.grade.saturation < a.grade.saturation, "wet streets are less colourful", w.grade.saturation);
        check(std::abs(a.grade.saturation - base.grade.saturation) < 0.02f, "a clear day keeps the time of day's grade",
              a.grade.saturation);
        const float drift = maxCast(b.grade.whiteBalance / base.grade.whiteBalance);
        check(drift < 0.06f, "weather never pushes white balance far", drift);
    }

    std::printf("Clustered lights\n");
    {
        using redline::Renderer;
        using G = Renderer::LightGrid;
        std::mt19937 rng(7);
        std::uniform_real_distribution<float> u(0.0f, 1.0f);
        // A street at night: thousands of lamps, signs and headlights around the camera.
        std::vector<redline::LocalLight> lights;
        for (int i = 0; i < 2000; ++i) {
            redline::LocalLight l;
            l.position = {u(rng) * 600.0f - 300.0f, u(rng) * 12.0f, u(rng) * 600.0f - 300.0f};
            l.radius = 4.0f + u(rng) * 36.0f;
            l.color = glm::vec3(1.0f);
            lights.push_back(l);
        }
        redline::CameraView cam;
        cam.position = {3.0f, 2.0f, 5.0f};
        cam.view = glm::lookAt(cam.position, cam.position + glm::vec3(0.4f, -0.1f, -1.0f), glm::vec3(0, 1, 0));
        cam.projection = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 16000.0f);
        const glm::ivec2 size(1920, 1080);
        G grid;
        Renderer::buildLightGrid(lights, cam, size, cam.position, grid);
        check(grid.lights == 2000, "every light kept (under the limit)", grid.lights);
        auto cell = [&](uint32_t at, uint32_t base) { return grid.rows[base + at / 4][int(at % 4)]; };
        auto asFloat = [](uint32_t b) { float f; std::memcpy(&f, &b, 4); return f; };
        const glm::mat4 vp = cam.projection * cam.view;
        const glm::vec3 fwd = -glm::vec3(glm::transpose(cam.view)[2]);
        int points = 0, missed = 0;
        size_t visits = 0;
        while (points < 4000) {
            const glm::vec3 p = cam.position + glm::vec3(u(rng) * 400.0f - 200.0f, u(rng) * 14.0f - 2.0f, u(rng) * 400.0f - 200.0f);
            const glm::vec4 clip = vp * glm::vec4(p, 1.0f);
            if (clip.w <= 0.1f || std::abs(clip.x) > clip.w || std::abs(clip.y) > clip.w)
                continue;
            ++points;
            // The shader's lookup (OpenGL: pixel y counts up from the bottom).
            const glm::vec2 px = (glm::vec2(clip) / clip.w * 0.5f + 0.5f) * glm::vec2(size);
            const float depth = glm::dot(p - cam.position, fwd);
            const int x = std::min(int(px.x / float(size.x) * 16.0f), 15), y = std::min(int(px.y / float(size.y) * 9.0f), 8);
            const int z = depth < 1.0f ? 0 : std::min(1 + int(std::floor(std::log(depth) * G::sliceScale())), 23);
            const uint32_t h = cell(uint32_t((z * 9 + y) * 16 + x), grid.headerRow);
            std::vector<bool> listed(lights.size(), false);
            for (uint32_t k = 0; k < (h & 4095u); ++k) {
                const uint32_t li = cell((h >> 12) + k, grid.indexRow);
                const glm::uvec4 row = grid.rows[li * 3];
                const glm::vec3 at = glm::vec3(asFloat(row.x), asFloat(row.y), asFloat(row.z)) + cam.position;
                for (size_t j = 0; j < lights.size(); ++j)
                    if (glm::length(lights[j].position - at) < 1e-3f)
                        listed[j] = true;
                ++visits;
            }
            for (size_t j = 0; j < lights.size(); ++j)
                if (glm::length(lights[j].position - p) < lights[j].radius && !listed[j])
                    ++missed;
        }
        check(missed == 0, "every light reaching a point is in its cluster", missed);
        const double perPixel = double(visits) / points;
        check(perPixel < 60.0, "a pixel walks a short list", perPixel);
        // Past the limit: the nearest are the ones kept.
        std::vector<redline::LocalLight> many = lights;
        for (int i = 0; i < 1000; ++i) {
            redline::LocalLight l;
            l.position = {u(rng) * 8000.0f + 2000.0f, 5.0f, u(rng) * 8000.0f};
            l.radius = 10.0f;
            many.push_back(l);
        }
        Renderer::buildLightGrid(many, cam, size, cam.position, grid);
        int nearKept = 0;
        for (uint32_t i = 0; i < grid.lights; ++i) {
            const glm::uvec4 row = grid.rows[i * 3];
            nearKept += glm::length(glm::vec3(asFloat(row.x), asFloat(row.y), asFloat(row.z))) < 600.0f ? 1 : 0;
        }
        check(grid.lights == Renderer::kMaxLocalLights && nearKept == 2000, "over the limit, the nearest are kept", nearKept);
    }

    std::printf("Fog that follows the clouds (step 8)\n");
    {
        Environment noon = Environment::preset(Environment::TimeOfDay::Noon);
        noon.cloudCover = 0.3f;
        const sandbox::FogHere clear = sandbox::fogAt({0.0f, 2.0f, 0.0f}, noon);
        Environment grey = noon;
        grey.cloudCover = 0.97f;
        grey.rain = 0.6f;
        const sandbox::FogHere peak = sandbox::fogAt({-4500.0f, 720.0f, 0.0f}, grey);
        const sandbox::FogHere street = sandbox::fogAt({0.0f, 2.0f, 0.0f}, grey);
        std::printf("  cloud base: %.0f m on a fair day, %.0f m in heavy rain\n", double(clear.cloudBase), double(peak.cloudBase));
        check(clear.inCloud == 0.0f && clear.mist < 0.05f, "a fair noon: no cloud at the ground, no mist", clear.mist);
        check(peak.cloudBase < 700.0f && peak.inCloud > 0.8f, "a downpour: a mountain top at 720 m is inside the cloud", peak.inCloud);
        check(street.inCloud == 0.0f, "...while the street below isn't", street.inCloud);
        Environment applied = grey, plain = grey;
        sandbox::applyCloudFog({-4500.0f, 720.0f, 0.0f}, applied);
        check(applied.fogDensity > plain.fogDensity * 5.0f && applied.fogHeightFalloff < 0.001f,
              "in the cloud the fog is thick and the same at every height", applied.fogDensity);
        Environment night = Environment::preset(Environment::TimeOfDay::Night);
        night.wetness = 1.0f;
        float mist = 0.0f;
        for (int i = 0; i < 8; ++i) // its banks drift: the most of a few places
            mist = std::max(mist, sandbox::fogAt({float(i) * 900.0f, 2.0f, 300.0f}, night).mist);
        const sandbox::FogHere upHigh = sandbox::fogAt({0.0f, 400.0f, 300.0f}, night);
        check(mist > 0.35f, "a wet night: mist lies in the low ground", mist);
        check(upHigh.mist < 0.05f, "...but not up on a 400 m ridge", upHigh.mist);
        Environment overcast = noon;
        overcast.cloudCover = 0.9f;
        Environment fair = noon;
        sandbox::applyCloudFog({0.0f, 2.0f, 0.0f}, overcast);
        sandbox::applyCloudFog({0.0f, 2.0f, 0.0f}, fair);
        check(overcast.fogDensity > fair.fogDensity * 1.5f, "an overcast sky thickens the haze", overcast.fogDensity / fair.fogDensity);
        Environment clearNight = Environment::preset(Environment::TimeOfDay::Night);
        clearNight.cloudCover = 0.1f;
        clearNight.wetness = 0.0f;
        clearNight.rain = 0.0f;
        Environment rainyNight = clearNight;
        rainyNight.rain = 0.7f;
        rainyNight.wetness = 1.0f;
        rainyNight.cloudCover = 0.95f;
        Environment clearBase = clearNight;
        sandbox::applyCloudFog({0.0f, 2.0f, 300.0f}, clearNight);
        sandbox::applyCloudFog({0.0f, 2.0f, 300.0f}, rainyNight);
        std::printf("  night haze: clear %.5f, rain %.5f; lamp halo reach %.2f / %.2f, strength %.2f / %.2f\n",
                    double(clearNight.fogDensity), double(rainyNight.fogDensity), double(clearNight.lampHaloReach),
                    double(rainyNight.lampHaloReach), double(clearNight.lampHaloStrength), double(rainyNight.lampHaloStrength));
        check(clearNight.fogDensity <= clearBase.fogDensity * 0.7f, "a dry, clear night: thin haze, the blacks stay black",
              clearNight.fogDensity / clearBase.fogDensity);
        check(clearNight.lampHaloReach < 0.3f && clearNight.lampHaloStrength < 0.6f,
              "...and lamp halos stay small and close to the lamp", clearNight.lampHaloReach);
        check(rainyNight.lampHaloReach > 0.45f && rainyNight.lampHaloStrength > 0.9f &&
                  rainyNight.fogDensity > clearNight.fogDensity * 3.0f,
              "a rainy night keeps the thick haze and wide halos", rainyNight.fogDensity / clearNight.fogDensity);
    }

    std::printf("Street clutter (step 8)\n");
    {
        const sandbox::World world{sandbox::WorldSettings{}};
        glm::vec3 spawn, look;
        world.findSpawn(spawn, look);
        const glm::vec2 o = world.origin();
        int pieces = 0, cells = 0, littered = 0, rural = 0;
        size_t firstVerts = 0;
        // A few blocks of city around the spawn point.
        const int cx0 = int(std::floor((spawn.x - o.x) / sandbox::ClutterField::kCell));
        const int cz0 = int(std::floor((spawn.z - o.y) / sandbox::ClutterField::kCell));
        float worstFloat = 0.0f;
        for (int dz = -12; dz <= 12; ++dz)
            for (int dx = -12; dx <= 12; ++dx) {
                int n = 0;
                const redline::MeshData d = sandbox::clutterCell(world, cx0 + dx, cz0 + dz, &n);
                if (dx == 0 && dz == 0)
                    firstVerts = d.vertices.size();
                pieces += n;
                littered += n > 0 ? 1 : 0;
                ++cells;
                // Everything lies on the street or the sidewalk, never floating or sunk.
                for (const redline::Vertex& v : d.vertices) {
                    const glm::vec2 p(v.position.x, v.position.z);
                    const float road = sandbox::streets::roadHeight(world, p);
                    const float lift = std::min(std::abs(v.position.y - road), std::abs(v.position.y - road - world.settings().kerbHeight));
                    worstFloat = std::max(worstFloat, lift);
                }
            }
        if (std::getenv("REDLINE_CLUTTER_AT")) {
            float x = 0, z = 0;
            std::sscanf(std::getenv("REDLINE_CLUTTER_AT"), "%f,%f", &x, &z);
            int n = 0, total = 0;
            for (int dz = -3; dz <= 3; ++dz)
                for (int dx = -3; dx <= 3; ++dx) {
                    sandbox::clutterCell(world, int(std::floor((x - o.x) / 8.0f)) + dx, int(std::floor((z - o.y) / 8.0f)) + dz, &n);
                    total += n;
                }
            std::printf("  around %.0f,%.0f: %d pieces, litter %.2f, block kind %d\n", double(x), double(z), total,
                        double(sandbox::litterAmount(world, {x, z})), int(world.blockKind(world.blockX(x), world.blockZ(z))));
        }
        int again = 0;
        const redline::MeshData d2 = sandbox::clutterCell(world, cx0, cz0, &again);
        std::printf("  %d pieces in %d of %d cells around the spawn point (city, %.0f %.0f)\n", pieces, littered, cells,
                    double(spawn.x), double(spawn.z));
        check(pieces > 60, "city streets have litter in the gutters", pieces);
        check(worstFloat < 0.2f, "every piece lies on the street or the sidewalk", worstFloat);
        check(d2.vertices.size() == firstVerts, "a cell comes out the same every time", double(d2.vertices.size()));
        // Out in the country: nothing.
        for (int k = 0; k < 40; ++k) {
            int n = 0;
            sandbox::clutterCell(world, 40 + k * 17, 1500 - k * 3, &n);
            rural += n;
        }
        check(rural == 0, "none out on the open country (no kerbs)", rural);
        check(sandbox::litterAmount(world, glm::vec2(spawn.x, spawn.z)) > 0.1f, "the city counts as littered", 0.0);

        // Wind-blown paper: over a minute of gusts it moves, and stays on the ground.
        sandbox::ClutterField field(false);
        float time = 0.0f, worstY = 0.0f;
        for (int i = 0; i < 60 * 60; ++i, time += 1.0f / 60.0f) {
            field.update(world, spawn, time, 1.0f / 60.0f, i == 0 ? 1000 : 2);
            for (const glm::vec3& p : field.loosePositions())
                worstY = std::max(worstY, std::abs(p.y - spawn.y));
        }
        std::printf("  a minute of wind: %zu loose pieces, %.1f m blown in all, cells %zu\n", field.looseCount(),
                    double(field.looseTravel()), field.cellCount());
        check(field.cellCount() > 40, "cells built all round the camera", double(field.cellCount()));
        check(field.looseTravel() > 2.0f, "the wind blows loose paper and cups along", field.looseTravel());
        check(worstY < 3.0f, "loose pieces stay at street level", worstY);

        // Autumn S11: leaves coming off the street trees at the peak of the drop.
        sandbox::ClutterField autumn(false);
        autumn.setAutumn(0.8f, 0.5f, 0.9f, 0.6f, 0.8f, 0.0f);
        int mostInAir = 0;
        float t2 = 0.0f;
        for (int i = 0; i < 60 * 40; ++i, t2 += 1.0f / 60.0f) {
            autumn.update(world, spawn, t2, 1.0f / 60.0f, i == 0 ? 1000 : 2);
            mostInAir = std::max(mostInAir, autumn.leavesInAir());
        }
        const int landed = int(autumn.leafCount()) - autumn.leavesInAir();
        std::printf("  forty seconds of leaf fall: %zu leaves, %d in the air at most, %d down, %.1f m skittered\n", autumn.leafCount(), mostInAir,
                    landed, double(autumn.leafTravel()));
        check(mostInAir > 10, "leaves flutter down round the camera", double(mostInAir));
        check(landed > 5, "they land and lie a while", double(landed));
        check(int(autumn.leafCount()) <= sandbox::ClutterField::kMaxLeaves, "never more than the cap", double(autumn.leafCount()));
        sandbox::ClutterField none(false);
        none.setAutumn(0.0f, 0.0f, 0.9f, 0.0f, 0.0f, 0.0f);
        for (int i = 0; i < 60 * 10; ++i)
            none.update(world, spawn, float(i) / 60.0f, 1.0f / 60.0f, i == 0 ? 1000 : 2);
        check(none.leafCount() == 0, "no leaves in summer or under bare trees", double(none.leafCount()));
    }

    std::printf("Holiday decorations (S12)\n");
    {
        // A street of houses near the start.
        const sandbox::World world{sandbox::WorldSettings{}};
        glm::vec3 spawn, look;
        world.findSpawn(spawn, look);
        glm::vec3 at = spawn;
        bool found = false;
        for (int r = 0; r < 30 && !found; ++r)
            for (int dz = -r; dz <= r && !found; ++dz)
                for (int dx = -r; dx <= r && !found; ++dx) {
                    const int bx = world.blockX(spawn.x) + dx, bz = world.blockZ(spawn.z) + dz;
                    const sandbox::BlockPlan plan = world.planBlock(bx, bz);
                    int houses = 0;
                    for (const sandbox::Lot& l : plan.lots)
                        houses += l.house ? 1 : 0;
                    if (houses >= 6 && plan.coastTown == sandbox::CoastTown::None) {
                        const glm::vec2 c = world.blockMin(bx, bz) + glm::vec2(world.settings().blockSize * 0.5f);
                        at = glm::vec3(c.x, 0.0f, c.y);
                        found = true;
                    }
                }
        check(found, "a street of houses to look at", found ? 1.0 : 0.0);
        std::printf("  houses round %.0f %.0f\n", double(at.x), double(at.z));
        using namespace sandbox::weather;
        const float sunset = sunsetHour(354.0f);
        sandbox::HolidayDecor dec(false);
        dec.update(world, at, float(dayOfYearOf({2026, 12, 20})), 100000);
        const sandbox::HolidayDecor::Counts c = dec.counts();
        std::printf("  20 December: %d houses decorated, %d strings, %d bulbs, %d wreaths, %d snowmen; lit at 17:30: %d\n", c.houses, c.lightStrings,
                    c.bulbs, c.wreaths, c.snowmen, dec.bulbsLit(17.5f, sunset));
        check(c.houses > 10 && c.bulbs > 500 && c.wreaths > 3, "Christmas lights on most houses", double(c.houses));
        check(dec.bulbsLit(14.0f, sunset) == 0 && dec.bulbsLit(17.5f, sunset) > 300, "off by day, lit at dusk", double(dec.bulbsLit(17.5f, sunset)));
        check(dec.bulbsLit(3.0f, sunset) < dec.bulbsLit(21.0f, sunset) / 4, "most off in the small hours", double(dec.bulbsLit(3.0f, sunset)));
        sandbox::HolidayDecor oct(false);
        oct.update(world, at, float(dayOfYearOf({2027, 10, 28})), 100000);
        const sandbox::HolidayDecor::Counts h = oct.counts();
        std::printf("  28 October: %d houses, %d pumpkins, %d jack-o'-lanterns\n", h.houses, h.pumpkins, h.lanterns);
        check(h.pumpkins > 10 && h.lanterns > 3 && h.wreaths == 0, "pumpkins and jack-o'-lanterns, no wreaths yet", double(h.pumpkins));
        sandbox::HolidayDecor jul(false);
        jul.update(world, at, float(dayOfYearOf({2027, 7, 15})), 100000);
        check(jul.counts().houses == 0, "nothing up in mid July", double(jul.counts().houses));
        std::printf("  20 December: %d window candles; 28 October: %d autumn porches\n", c.candles, h.autumnPorches);
        check(c.candles > 20, "electric candles in the front windows at Christmas", double(c.candles));
        check(h.autumnPorches > 3, "mums, straw bales and corn stalks on autumn porches", double(h.autumnPorches));
        // Hanukkah 2026 (first night 4 December): a menorah with one more bulb each night.
        int litNight2 = 0, litNight6 = 0, menorahs = 0;
        for (int night : {2, 6}) {
            sandbox::HolidayDecor hk(false);
            hk.update(world, at, float(dayOfYearOf({2026, 12, 4})) + float(night - 1), 100000);
            menorahs = std::max(menorahs, hk.counts().menorahs);
            (night == 2 ? litNight2 : litNight6) = hk.counts().menorahs ? hk.counts().menorahLit / hk.counts().menorahs : 0;
        }
        std::printf("  Hanukkah: %d menorahs here, %d lit on the 2nd night, %d on the 6th (with the shamash)\n", menorahs, litNight2, litNight6);
        check(menorahs == 0 || (litNight2 == 3 && litNight6 == 7), "the menorah: one more light each night, and the shamash", double(litNight6));
        // Lunar New Year in the Lantern Quarter: red lanterns under the eaves.
        glm::vec3 quarter{0.0f};
        bool inQuarter = false;
        for (float z = -9000.0f; z < 9000.0f && !inQuarter; z += 60.0f)
            for (float x = -9000.0f; x < 9000.0f && !inQuarter; x += 60.0f) {
                const sandbox::District* d = world.districtAt({x, z});
                if (d && !std::strcmp(d->id, "lantern")) {
                    inQuarter = true;
                    quarter = {x, 0.0f, z};
                }
            }
        if (inQuarter) {
            sandbox::HolidayDecor lny(false);
            lny.update(world, quarter, float(dayOfYearOf(lunarNewYear(2027))) + 1.0f, 100000);
            if (std::getenv("LNY_DEBUG")) {
                const sandbox::BlockPlan pl = world.planBlock(world.blockX(quarter.x + 60.0f), world.blockZ(quarter.z + 60.0f));
                std::printf("  plan %.1f %.1f %.1f %.1f lots %zu coast %d\n", double(pl.x0), double(pl.z0), double(pl.x1), double(pl.z1), pl.lots.size(), int(pl.coastTown));
                for (size_t i = 0; i < pl.lots.size() && i < 6; ++i)
                    std::printf("   lot %.1f %.1f %.1f %.1f house %d util %d place %d\n", double(pl.lots[i].x0), double(pl.lots[i].z0), double(pl.lots[i].x1),
                                double(pl.lots[i].z1), int(pl.lots[i].house), int(pl.lots[i].utility), int(pl.lots[i].place));
            }
            std::printf("  Lunar New Year round %.0f %.0f: %d red lanterns\n", double(quarter.x), double(quarter.z), lny.counts().redLanterns);
            sandbox::HolidayDecor summer(false);
            summer.update(world, quarter, float(dayOfYearOf({2027, 7, 15})), 100000);
            check(lny.counts().redLanterns > summer.counts().redLanterns * 2 && summer.counts().redLanterns > 0,
                  "red lanterns along the Lantern Quarter's shopfronts for the New Year, a few all year", double(lny.counts().redLanterns));
        } else {
            std::printf("  (no Lantern Quarter found)\n");
        }

        // Flags on the houses: more for the Fourth, and the near ones are cloth.
        sandbox::PorchFlags fourth, feb;
        fourth.headless();
        feb.headless();
        fourth.update(world, at + glm::vec3(0.0f, 2.0f, 0.0f), float(dayOfYearOf({2027, 7, 4})), 0.1f, 100000, {4.0f, 0.0f, 2.0f}, 0.0f);
        feb.update(world, at + glm::vec3(0.0f, 2.0f, 0.0f), float(dayOfYearOf({2027, 2, 10})), 0.1f, 100000, {4.0f, 0.0f, 2.0f}, 0.0f);
        std::printf("  flags: %zu out on the Fourth (%d as cloth), %zu in February\n", fourth.flagCount(), fourth.clothCount(), feb.flagCount());
        check(fourth.flagCount() > feb.flagCount() * 2 && feb.flagCount() > 0, "flags out for the Fourth, a few all year", double(fourth.flagCount()));
        check(fourth.clothCount() > 0 && fourth.clothCount() <= sandbox::PorchFlags::kMaxCloth, "the near ones fly as cloth", double(fourth.clothCount()));
    }

    std::printf("Light bar wash\n");
    {
        float worstStep = 0.0f, nightPeak = 0.0f, dayPeak = 0.0f;
        bool oneSide = true;
        for (int unit = 0; unit < 6; ++unit) {
            glm::vec2 prev = sandbox::lightBarWash(0.0f, unit, 1.0f);
            for (int f = 1; f < 60 * 10; ++f) {
                const float t = float(f) / 60.0f;
                const glm::vec2 w = sandbox::lightBarWash(t, unit, 1.0f);
                worstStep = std::max({worstStep, std::abs(w.x - prev.x), std::abs(w.y - prev.y)});
                nightPeak = std::max({nightPeak, w.x, w.y});
                const glm::vec2 d = sandbox::lightBarWash(t, unit, 0.0f);
                dayPeak = std::max({dayPeak, d.x, d.y});
                oneSide = oneSide && (w.x <= 0.0f || w.y <= 0.0f);
                prev = w;
            }
        }
        check(worstStep < 0.25f, "the wash eases in and out (largest change between frames at 60 fps)", worstStep);
        check(nightPeak > 0.75f, "at night it reaches full strength", nightPeak);
        check(oneSide, "red and blue take turns (one side at a time)", oneSide ? 1.0 : 0.0);
        // A wall 5 m from the bar, the way the shaders fall a light off (lightAt).
        auto at = [](float d) {
            const float r2 = sandbox::kLightBarWashRadius * sandbox::kLightBarWashRadius, fall = 1.0f - d * d / r2;
            return fall * fall / (d * d + 0.5f);
        };
        const float noonSun = Environment::preset(Environment::TimeOfDay::Noon).sunIntensity;
        const float dayWall = sandbox::kLightBarWashPower * dayPeak * at(5.0f);
        check(dayWall < 0.1f * noonSun, "by day a wall 5 m away gets under a tenth of the sun's light", dayWall / noonSun);
        const float nightWall = sandbox::kLightBarWashPower * nightPeak * at(2.0f);
        check(nightWall < 6.0f, "at night even a wall 2 m away isn't blown out", nightWall);
    }

    // Smoke, spray and fire stay within their GPU budget of overdraw
    // (fx/EffectBudget.h): a bad pile-up's worth of puffs close to the camera.
    {
        std::mt19937 rng(7);
        std::uniform_real_distribution<float> u(0.0f, 1.0f);
        const float tanHalf = std::tan(glm::radians(60.0f) * 0.5f), aspect = 16.0f / 9.0f;
        std::vector<sandbox::fx::EffectCost> pile;
        for (int i = 0; i < 400; ++i) {
            const float radius = 0.4f + 2.6f * u(rng), distance = 3.0f + 20.0f * u(rng);
            pile.push_back({sandbox::fx::screenCoverage(radius, distance, tanHalf, aspect), 0.05f + 0.6f * u(rng)});
        }
        sandbox::fx::EffectBudgetStats st;
        const std::vector<char> drop = sandbox::fx::chooseDrops(pile, sandbox::fx::kEffectScreens, st);
        float kept = 0.0f, faintestKept = 1.0f, strongestDropped = 0.0f;
        for (size_t i = 0; i < pile.size(); ++i) {
            if (drop[i])
                strongestDropped = std::max(strongestDropped, pile[i].opacity);
            else {
                kept += pile[i].cover;
                faintestKept = std::min(faintestKept, pile[i].opacity);
            }
        }
        check(st.coverage > 2.0f * sandbox::fx::kEffectScreens, "the test pile-up starts well over budget (screens)", st.coverage);
        check(kept <= sandbox::fx::kEffectScreens + 1e-3f, "after budgeting the effects cover at most 5 screens", kept);
        check(std::abs(kept - st.kept) < 0.01f, "the budget's own count matches", st.kept);
        check(st.dropped > 0 && st.dropped < pile.size(), "some puffs go, not all", double(st.dropped));
        check(strongestDropped <= faintestKept, "the faintest puffs go first", strongestDropped);
        std::vector<sandbox::fx::EffectCost> light(pile.begin(), pile.begin() + 6);
        sandbox::fx::EffectBudgetStats few;
        const std::vector<char> none = sandbox::fx::chooseDrops(light, sandbox::fx::kEffectScreens, few);
        check(few.coverage <= sandbox::fx::kEffectScreens && std::count(none.begin(), none.end(), 1) == 0,
              "a light scene keeps every puff", few.coverage);
        check(sandbox::fx::screenCoverage(1.0f, 1000.0f, tanHalf, aspect) < 1e-5f, "far smoke costs next to nothing",
              sandbox::fx::screenCoverage(1.0f, 1000.0f, tanHalf, aspect));
        check(sandbox::fx::screenCoverage(5.0f, 1.0f, tanHalf, aspect) <= 1.0f, "a puff around the camera counts as one screen at most",
              sandbox::fx::screenCoverage(5.0f, 1.0f, tanHalf, aspect));
    }

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
