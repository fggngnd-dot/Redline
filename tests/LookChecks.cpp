// Headless checks of how the picture is developed (no window):
//
//   * the filmic curve: the default ColorGrade reproduces the old fixed ACES
//     fit (so turning the grade off gives the old look), 18% grey lands on
//     midGrey and the white point on white, the curve only ever rises;
//   * every time of day's grade is sane (colour casts within a few percent,
//     contrast and saturation in range) and night has the most contrast;
//   * the weather grade: overcast and rain take saturation out and cool the
//     picture, haze warms it, and nothing drifts far from the time of day's.
//
// Run RedlineLookChecks; non-zero exit if any check failed.

#include "Weather.h"
#include "redline/Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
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

    std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nAll checks passed\n", g_failures);
    return g_failures ? 1 : 0;
}
