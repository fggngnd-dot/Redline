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
//
// Run RedlineLookChecks; non-zero exit if any check failed.

#include "Weather.h"
#include "redline/Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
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

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
