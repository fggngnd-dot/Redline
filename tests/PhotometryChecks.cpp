// Real light fixtures (redline/Photometry.h): blackbody colours, white
// balance, sodium/mercury colours, fixture brightness against measured
// street-lighting values, and the dying-sodium cycle.
#include "redline/Photometry.h"

#include <cmath>
#include <cstdio>

using namespace redline::photometry;

namespace {
int failures = 0;
void check(bool ok, const char* what)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        ++failures;
}
float lum(glm::vec3 c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; }
bool near(float a, float b, float tol) { return std::abs(a - b) <= tol; }
} // namespace

int main()
{
    // Planckian locus against CIE tables: 2856 K (illuminant A) 0.4476, 0.4074;
    // 6504 K (near D65, which sits slightly off the locus) ~0.3135, 0.3237.
    glm::vec3 a = blackbodyXyY(2856.0f);
    check(near(a.x, 0.4476f, 0.002f) && near(a.y, 0.4074f, 0.002f), "2856 K lands on illuminant A");
    glm::vec3 d = blackbodyXyY(6504.0f);
    check(near(d.x, 0.3135f, 0.003f) && near(d.y, 0.3237f, 0.004f), "6504 K lands next to D65");

    // White balance: the chosen white comes out neutral; warmer is redder, cooler bluer.
    glm::vec3 w = kelvinToRgb(kNightWhiteKelvin);
    check(near(w.r, 1.0f, 0.01f) && near(w.g, 1.0f, 0.01f) && near(w.b, 1.0f, 0.01f), "the night white is neutral");
    glm::vec3 warm = kelvinToRgb(2700.0f), cool = kelvinToRgb(6500.0f);
    check(warm.r > warm.g && warm.g > warm.b, "2,700 K: red > green > blue");
    check(cool.b > cool.g && cool.b > cool.r, "6,500 K under the night white: blue");
    check(near(lum(warm), 1.0f, 0.01f) && near(lum(cool), 1.0f, 0.01f), "colours have luminance 1");
    glm::vec3 d65 = kelvinToRgb(6504.0f, 6504.0f);
    check(near(d65.r, 1.0f, 0.02f) && near(d65.b, 1.0f, 0.02f), "6504 K balanced to itself is white");

    // Fixtures: sodium amber with almost no blue, LPS deeper still, mercury green-blue.
    glm::vec3 hps = fixtureColor(Fixture::HpsPostTop70W) / (fixtureCandela(Fixture::HpsPostTop70W) * kEngineUnitsPerCandela);
    glm::vec3 lps = fixtureColor(Fixture::LowPressureSodium90W) / (fixtureCandela(Fixture::LowPressureSodium90W) * kEngineUnitsPerCandela);
    glm::vec3 hg = fixtureColor(Fixture::MercuryVapour175W) / (fixtureCandela(Fixture::MercuryVapour175W) * kEngineUnitsPerCandela);
    glm::vec3 led = fixtureColor(Fixture::LedPostTop4000K) / (fixtureCandela(Fixture::LedPostTop4000K) * kEngineUnitsPerCandela);
    std::printf("  hps %.2f %.2f %.2f  lps %.2f %.2f %.2f  hg %.2f %.2f %.2f  led4000 %.2f %.2f %.2f\n", hps.r, hps.g, hps.b,
                lps.r, lps.g, lps.b, hg.r, hg.g, hg.b, led.r, led.g, led.b);
    check(hps.r > 1.3f && hps.b < 0.4f * hps.r, "high-pressure sodium is amber");
    check(lps.b <= hps.b && lps.r / lps.g >= hps.r / hps.g * 0.95f, "low-pressure sodium is as yellow as it gets");
    check(hg.g > hg.r && hg.b > hg.r, "mercury vapour is green-blue white");
    check(std::abs(led.r - led.b) < 0.25f && led.b >= led.r, "a 4,000 K LED reads white, a touch cool, at night");

    // Brightness: the old lantern keeps the game's tuned value; the rest scale by lumens.
    check(near(lum(fixtureColor(Fixture::HpsPostTop70W)), 26.0f, 0.5f), "70 W sodium post top = the lantern's old brightness");
    check(lum(fixtureColor(Fixture::HpsCobra150W)) > 2.5f * lum(fixtureColor(Fixture::HpsPostTop70W)), "a 150 W cobra head is far brighter");
    check(lum(fixtureColor(Fixture::Incandescent60W)) < 0.25f * lum(fixtureColor(Fixture::LedPostTop3000K)), "a porch bulb is a fraction of a street lamp");
    // Illuminance below a 4,400 lm post top at 3.35 m: 700 cd / 11.2 m^2 = ~62 lux,
    // the right order for the pool under a pedestrian lantern (IES: 10-60 lux peak).
    const float under = fixtureCandela(Fixture::HpsPostTop70W) / (3.35f * 3.35f);
    check(under > 30.0f && under < 90.0f, "lux under the lantern in the measured range");
    // Efficacy (lm/W) sanity: LED > LPS-era claims aside, LED > HPS > mercury > incandescent.
    auto eff = [](Fixture f) { return fixtureInfo(f).lumens / fixtureInfo(f).watts; };
    check(eff(Fixture::LedPostTop4000K) > eff(Fixture::HpsPostTop70W) && eff(Fixture::HpsPostTop70W) > eff(Fixture::MercuryVapour175W) &&
              eff(Fixture::MercuryVapour175W) > eff(Fixture::Incandescent60W), "efficacy order LED > HPS > mercury > bulb");
    float r = fixtureRadius(Fixture::HpsPostTop70W);
    check(r >= 15.0f && r <= 30.0f, "lantern reach between 15 and 30 m");
    check(fixtureRadius(Fixture::Incandescent60W) >= 8.0f, "reach never under 8 m");

    // Dying sodium: dark part of the time, warms up, reaches full; never above 1.
    int dark = 0, full = 0, bad = 0;
    for (int s = 0; s < 600; ++s) {
        Cycling c = sodiumCycling(float(s), 17u);
        dark += c.brightness == 0.0f;
        full += c.brightness >= 0.999f;
        bad += c.brightness < 0.0f || c.brightness > 1.0f || !(lum(c.color) > 0.9f && lum(c.color) < 1.1f);
    }
    check(dark > 100 && dark < 300 && full > 30 && bad == 0, "a cycling sodium lamp goes dark, warms and burns full");
    Cycling early = sodiumCycling(0.0f, 17u);
    for (float s = 0.0f; s < 200.0f && !(early.brightness > 0.05f && early.brightness < 0.2f); s += 0.5f)
        early = sodiumCycling(s, 17u);
    check(early.color.b > 0.35f * early.color.r, "warming up starts pinkish, not amber");

    std::printf("%s (%d failed)\n", failures ? "FAILED" : "all passed", failures);
    return failures ? 1 : 0;
}
