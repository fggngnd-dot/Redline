#include "Weather.h"
#include "weather/WeatherSystem.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

namespace sandbox {

namespace {

float hash2(int x, int y)
{
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float((h ^ (h >> 16)) & 0xFFFFFF) / 16777215.0f;
}

float noise2(glm::vec2 p)
{
    const glm::vec2 f = glm::floor(p), t = p - f;
    const glm::vec2 u = t * t * (3.0f - 2.0f * t);
    const int x = int(f.x), y = int(f.y);
    const float a = hash2(x, y), b = hash2(x + 1, y), c = hash2(x, y + 1), d = hash2(x + 1, y + 1);
    return glm::mix(glm::mix(a, b, u.x), glm::mix(c, d, u.x), u.y);
}

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

const weather::WeatherSystem* g_active = nullptr;

} // namespace

void setActiveWeather(const weather::WeatherSystem* system) { g_active = system; }
const weather::WeatherSystem* activeWeather() { return g_active; }

float rainAmount(float rainRate)
{
    return std::clamp(std::log(1.0f + std::max(rainRate, 0.0f)) / std::log(61.0f), 0.0f, 1.0f);
}

void applyWeather(const weather::WeatherHere& here, const weather::GroundWater& ground, float lightning, redline::Environment& env)
{
    env.rain = std::max(env.rain, rainAmount(here.rainRate));
    env.wetness = std::max(env.wetness, ground.wet);
    // Wetness W5: what soaked in, drops on glass, how fast it's drying, the air's humidity.
    env.wetFx = glm::vec4(std::max(env.wetFx.x, std::clamp(ground.porous, 0.0f, 1.0f)), std::max(env.wetFx.y, std::clamp(ground.glass, 0.0f, 1.0f)),
                          std::max(ground.evap, 0.0f), std::clamp(ground.humid, 0.0f, 1.0f));
    // Winter (S1): falling snow (flakes in the same particle box as the rain,
    // murk from snowfall), snow on the ground, the roads' slush and ice.
    {
        const float snowMMh = std::max(here.snowRate, 0.0f);
        // Blowing snow: a gale lifts fresh, dry powder off the ground (a whiteout in a blizzard).
        const float wind = glm::length(glm::vec2(here.wind.x, here.wind.z));
        const float blowing = smooth(8.0f, 16.0f, wind) * smooth(0.02f, 0.1f, ground.snowDepth) * smooth(-1.0f, -4.0f, here.temperature) *
                              (0.4f + 0.6f * ground.fresh);
        const float murk = snowMMh + 2.5f * blowing;
        const float falling = here.rainRate + snowMMh;
        env.rain = std::max(env.rain, std::max(rainAmount(here.rainRate), std::clamp(std::log(1.0f + 8.0f * murk) / std::log(41.0f), 0.0f, 1.0f)));
        env.snow = glm::vec4(murk, ground.snowDepth, ground.fresh, falling > 0.01f ? snowMMh / falling : (blowing > 0.05f ? 1.0f : 0.0f));
        const float roadCover = smooth(0.0f, 2.5f, ground.roadSnow);
        const float slush = smooth(0.0f, 1.5f, ground.slush);
        float line = 580.0f;
        if (const weather::WeatherSystem* w = activeWeather())
            line = w->snowLine();
        env.winter = glm::vec4(roadCover, slush, std::clamp(ground.ice, 0.0f, 1.0f), line);
        // Winter S7: the grass's season, hoar frost, frozen puddles; spring S9:
        // mud (soft and wet above freezing, hard frozen ruts with a dusting below).
        const float green = activeWeather() ? activeWeather()->grassGreen() : 1.0f;
        const float mud = std::clamp(ground.mud, 0.0f, 1.0f) * smooth(-3.0f, 0.5f, here.temperature) * (1.0f - smooth(0.02f, 0.08f, ground.snowDepth));
        env.season = glm::vec4(green, std::clamp(ground.frost, 0.0f, 1.0f),
                               std::clamp(ground.puddleIce, 0.0f, 1.0f) * smooth(0.0f, 0.3f, ground.puddles + 0.15f), mud);
        if (murk > 0.05f) {
            // Snow light: the cloud deck and the white ground bounce light around,
            // flat and shadowless; the snow murk is bright, not grey.
            const float k = smooth(0.1f, 3.0f, murk);
            env.sunIntensity *= 1.0f - 0.6f * k;
        }
        // Snow falls from a deep, even deck (nimbostratus, base often under the
        // tower tops): no sun disc and no shadows, the whole sky one pale grey
        // that is brighter than a rain sky (snow and ice crystals scatter, the
        // white ground throws it back), cool and colourless. The look of every
        // snowy Shy Town street photo: white ground, grey-white air, dark wet
        // trunks and cars the only contrast.
        const float deck = smooth(0.05f, 0.8f, snowMMh) * smooth(0.4f, 0.85f, here.cloudCover);
        if (deck > 0.0f) {
            const float lum = glm::dot(env.skyHorizon, glm::vec3(0.2126f, 0.7152f, 0.0722f));
            const glm::vec3 grey = glm::vec3(0.94f, 0.96f, 1.0f) * lum * 0.78f;
            env.skyHorizon = glm::mix(env.skyHorizon, grey, deck);
            env.skyZenith = glm::mix(env.skyZenith, grey * 0.86f, deck);
            env.sunIntensity *= 1.0f - 0.93f * deck;
            env.ambientIntensity *= 1.0f + 0.7f * deck;
            env.groundBounce = glm::mix(env.groundBounce, glm::vec3(0.78f, 0.8f, 0.84f), deck * smooth(0.0f, 0.05f, ground.snowDepth));
            env.sunColor = glm::mix(env.sunColor, glm::vec3(0.92f, 0.95f, 1.0f), deck);
        }
        // White ground throws light back up (snow reflects ~80% where grass takes ~20%).
        env.groundBounce = glm::mix(env.groundBounce, glm::vec3(0.7f, 0.72f, 0.76f), 0.6f * smooth(0.0f, 0.1f, ground.snowDepth));
    }
    // Summer S10: road heat. Dark asphalt in full sun runs 20-30 C above the air
    // (it soaks ~95% of the sunlight), so a mirage layer forms on any clear,
    // warm afternoon and is strongest past ~30 C; cloud, a wet road or snow
    // takes it away, and a stiff wind stirs the layer so it shimmers less.
    {
        const float sunUp = smooth(0.2f, 0.7f, env.sunDirection.y);
        const float clear = 1.0f - 0.85f * smooth(0.4f, 0.95f, here.cloudCover);
        const float dry = (1.0f - std::clamp(ground.wet, 0.0f, 1.0f)) * (1.0f - smooth(0.0f, 0.02f, ground.snowDepth));
        const float heat = sunUp * clear * dry * smooth(14.0f, 31.0f, here.temperature);
        const float wind = glm::length(glm::vec2(here.wind.x, here.wind.z));
        const float feels = weather::WeatherSystem::heatIndex(here.temperature, here.humidity);
        env.summer = glm::vec4(heat, heat * (1.0f - 0.75f * smooth(2.0f, 9.0f, wind)), smooth(26.0f, 38.0f, feels),
                               smooth(13.0f, 22.0f, here.dewPoint));
    }
    // Autumn S11: the fallen leaves under foot, how fresh, wet, and how hard they're coming down.
    env.autumn = glm::vec4(std::clamp(ground.leaves, 0.0f, 1.0f), std::clamp(ground.leafFresh, 0.0f, 1.0f),
                           std::clamp(std::max(ground.wet, ground.puddles), 0.0f, 1.0f), env.autumn.w); // w: set by the caller (WeatherSystem::leafFall)
    // Storms are dark: the cloud overhead takes most of the sun and some of the sky.
    const float sev = std::clamp(here.severity, 0.0f, 1.0f);
    const float overcast = smooth(0.6f, 1.0f, here.cloudCover);
    env.sunIntensity *= 1.0f - 0.85f * overcast * std::max(sev, 0.4f * here.stratus);
    // Under a solid deck pouring rain no direct sun gets through at all: a
    // cloudburst (nimbostratus or a storm's core, several km of wet cloud) has an
    // optical depth in the hundreds, so there are no shadows, only the grey glow.
    // A sun shower stays possible: that's a broken sky (cover well under 0.9).
    env.sunIntensity *= 1.0f - 0.97f * smooth(0.85f, 0.98f, here.cloudCover) * smooth(1.5f, 12.0f, here.rainRate);
    env.ambientIntensity *= 1.0f - 0.2f * sev;
    // True fog (lake fog, valley fog): ~150 m of sight at its thickest.
    if (here.fog > 0.0f) {
        env.fogDensity = glm::mix(env.fogDensity, 0.02f, here.fog * here.fog);
        env.fogHeightFalloff = glm::mix(env.fogHeightFalloff, 0.012f, here.fog);
        const float lum = glm::dot(env.skyHorizon, glm::vec3(0.3f, 0.59f, 0.11f));
        env.skyHorizon = glm::mix(env.skyHorizon, glm::vec3(lum * 1.05f), 0.6f * here.fog);
        env.sunIntensity *= 1.0f - 0.6f * here.fog;
    }
    // What the shaders need for the storm's clouds and rain (W2): a low, heavy deck,
    // towers, murk from the rain rate, water on the roads.
    env.storm = glm::vec4(sev, std::clamp(here.towering, 0.0f, 1.0f), std::clamp(here.stratus, 0.0f, 1.0f), std::clamp(lightning, 0.0f, 1.0f));
    env.rainFx = glm::vec4(std::max(here.rainRate, 0.0f), here.cloudBase, std::max(env.rainFx.z, std::clamp(ground.puddles, 0.0f, 1.0f)), std::max(ground.film, 0.0f));
    // Under a storm the whole sky closes into one dark, blue-grey dome, like a real
    // thunderstorm. Only under a strong supercell (the sky before a tornado) does
    // the light turn green: deep, water-laden cloud soaks up the red.
    // Steady rain under a grey deck (nimbostratus) gets a milder, greyer version.
    const float rainDeck = (0.6f + 0.3f * smooth(12.0f, 50.0f, here.rainRate)) * std::clamp(here.stratus, 0.0f, 1.0f) * smooth(1.0f, 12.0f, here.rainRate);
    const float dome = std::max(smooth(0.1f, 0.7f, sev), rainDeck) * smooth(0.5f, 0.9f, here.cloudCover);
    if (dome > 0.0f) {
        const float green = smooth(0.2f, 0.8f, here.tornadic);
        const glm::vec3 tint = glm::mix(glm::mix(glm::vec3(0.9f, 0.97f, 1.0f), glm::vec3(0.84f, 0.92f, 1.0f), smooth(0.1f, 0.6f, sev)),
                                        glm::vec3(0.7f, 1.0f, 0.68f), green);
        const float lum = glm::dot(env.skyHorizon, glm::vec3(0.2126f, 0.7152f, 0.0722f));
        const glm::vec3 storm = tint * lum * glm::mix(0.42f, 0.17f, sev);
        env.skyHorizon = glm::mix(env.skyHorizon, storm, dome);
        env.skyZenith = glm::mix(env.skyZenith, storm * 0.82f, dome);
        env.groundBounce = glm::mix(env.groundBounce, env.groundBounce * tint * 0.7f, dome);
        env.sunColor = glm::mix(env.sunColor, env.sunColor * tint, dome);
        // and the eye (auto exposure) must not lift it back to a bright day: a storm is dark.
        env.sunIntensity *= 1.0f - 0.9f * dome; // no shadows under the storm
        env.exposureKey *= 1.0f - 0.78f * dome;
        env.ambientIntensity *= 1.0f + 1.0f * dome; // all the light is the diffuse glow of the cloud
        env.exposure *= 1.0f - 0.45f * dome;
    }
    // Lightning: a flicker of hard white light over everything.
    if (lightning > 0.0f) {
        env.ambientIntensity += 1.6f * lightning;
        env.skyHorizon += glm::vec3(0.55f, 0.58f, 0.7f) * lightning;
        env.skyZenith += glm::vec3(0.45f, 0.48f, 0.6f) * lightning;
    }
}

SkyHere skyAt(const glm::vec3& p, float time, float baseCloudCover)
{
    SkyHere s;
    // Big, slowly drifting patches of cloudier and clearer sky (tens of km across).
    const glm::vec2 q = glm::vec2(p.x, p.z) / 9000.0f + glm::vec2(time, time * 0.4f) / 7200.0f;
    const float patches = noise2(q) * 0.7f + noise2(q * 2.3f + glm::vec2(5.2f, 1.3f)) * 0.3f; // 0..1
    float cover = baseCloudCover + (patches - 0.5f) * 0.35f;
    // Clouds pile up against the mountains in the west, and the north is greyer.
    cover += 0.12f * smooth(-3000.0f, -6000.0f, p.x);
    cover += 0.06f * smooth(-2500.0f, -6500.0f, p.z);
    s.cloudCover = std::clamp(cover, 0.0f, 1.0f);
    s.cloudDensity = 1.0f;
    // The northern lights: from about the latitude of the northern towns, strongest at the north coast.
    s.aurora = smooth(-3000.0f, -6500.0f, p.z);
    // Summer haze: drifting patches of it, thickest over the low, flat south
    // (the steel mills and rail yards south of Shy Town) and by the lake,
    // thinner up in the mountains and under heavy cloud.
    const glm::vec2 h = glm::vec2(p.x, p.z) / 6000.0f + glm::vec2(time * 0.3f, -time * 0.2f) / 7200.0f + glm::vec2(17.3f, 4.1f);
    float haze = 0.45f + (noise2(h) - 0.5f) * 0.5f;
    haze += 0.25f * smooth(0.0f, 2500.0f, p.z) * smooth(-4000.0f, -1000.0f, p.x);
    haze -= 0.35f * smooth(-3000.0f, -6000.0f, p.x) + 0.3f * smooth(0.55f, 0.9f, s.cloudCover);
    s.haze = std::clamp(haze, 0.0f, 1.0f);
    return s;
}

glm::vec3 windAt(const glm::vec3& p, float time)
{
    if (g_active)
        return g_active->windAt(p);
    // The prevailing wind turns slowly over the hours and from place to place.
    const glm::vec2 q = glm::vec2(p.x, p.z) / 12000.0f + glm::vec2(time, -time * 0.6f) / 9000.0f;
    const float heading = 6.2832f * (noise2(q + glm::vec2(3.7f, 9.1f)) * 1.3f);
    float speed = 2.0f + 5.0f * noise2(q * 1.7f + glm::vec2(11.0f, 2.0f));
    speed += 3.0f * smooth(-3000.0f, -6000.0f, p.x);            // the Ironback Mountains
    speed += 2.5f * smooth(2500.0f, 4500.0f, p.x);              // the lake shore
    speed *= 1.0f + 0.004f * std::max(p.y - 20.0f, 0.0f);       // more up high (rooftops, peaks)
    // Gusts: a few seconds each, rolling through.
    const float g = noise2(glm::vec2(time * 0.45f + p.x * 0.02f, p.z * 0.02f + 40.0f)) * 0.7f +
                    noise2(glm::vec2(time * 1.6f + p.z * 0.05f, p.x * 0.05f)) * 0.3f;
    speed *= 0.45f + 1.1f * g;
    const float wobble = (noise2(glm::vec2(time * 0.3f, 7.0f + p.x * 0.01f)) - 0.5f) * 0.6f;
    return glm::vec3(std::cos(heading + wobble), 0.0f, std::sin(heading + wobble)) * speed;
}

void applyRegionalSky(const glm::vec3& camera, redline::Environment& env, const weather::WeatherHere* here)
{
    SkyHere s = skyAt(camera, env.time, env.cloudCover);
    if (here)
        s.cloudCover = std::clamp(here->cloudCover + 0.3f * (s.cloudCover - env.cloudCover), 0.0f, 1.0f);
    env.cloudCover = s.cloudCover;
    env.cloudDensity = s.cloudDensity;
    env.aurora = s.aurora;
    // Summer S10: how much water the air holds decides the haze: crisp, deep
    // blue winter days (dew point well below freezing), milky, washed-out July
    // afternoons (dew point 18-22 C: sulphate and water swelling the aerosol).
    if (here)
        s.haze = std::clamp(s.haze * glm::mix(0.3f, 1.35f, smooth(-2.0f, 19.0f, here->dewPoint)) +
                                0.25f * smooth(18.0f, 23.0f, here->dewPoint),
                            0.0f, 1.0f);
    // Local weather W6c: the city's own air. Cities carry more aerosol than the
    // country round them (traffic, heating, industry: urban PM2.5 and light
    // extinction run roughly 1.5-3x the rural background in US Midwest
    // measurements, typical visual range ~15-25 km in town against 30-60 km
    // outside). It builds in still air (an inversion, light wind), is blown
    // downwind as a plume, and rain scavenges it. Sampled over ~2 km round the
    // camera so a downtown street and the view in from the expressway both see it.
    float smog = 0.0f;
    if (const weather::WeatherSystem* wx = activeWeather()) {
        const glm::vec2 c(camera.x, camera.z);
        const glm::vec2 wind = here ? glm::vec2(here->wind.x, here->wind.z) : glm::vec2(0.0f);
        const float speed = glm::length(wind);
        const glm::vec2 down = speed > 0.3f ? wind / speed : glm::vec2(0.0f);
        float sum = 0.0f;
        for (int k = 0; k < 9; ++k) {
            const float a = 0.6981f * float(k), r = k == 0 ? 0.0f : 1100.0f;
            // Look upwind too: the plume drifts out of town on the wind.
            const glm::vec2 q = c + r * glm::vec2(std::cos(a), std::sin(a)) - down * std::min(speed, 6.0f) * 250.0f;
            sum += wx->urbanAt(q);
        }
        const float city = sum / 9.0f;
        const float still = 1.0f - 0.65f * smooth(2.0f, 10.0f, speed);             // ventilation
        const float washed = here ? 1.0f - 0.8f * smooth(0.5f, 8.0f, here->rainRate + here->snowRate) : 1.0f; // scavenging
        smog = std::clamp(city * still * washed, 0.0f, 1.0f);
        s.haze = std::clamp(s.haze + 0.45f * smog, 0.0f, 1.0f);
    }
    // Haze scatters the sunlight: a warmer, softer sun, more light from the
    // whole sky (gentler shadows), and a paler, warmer distance.
    const float hz = s.haze;
    env.fogDensity *= 1.0f + 1.4f * hz;
    const float lum = glm::dot(env.skyHorizon, glm::vec3(0.3f, 0.59f, 0.11f));
    const float calm = 1.0f - std::clamp(env.storm.x, 0.0f, 1.0f); // a storm's dome keeps its own colour
    env.skyHorizon = glm::mix(env.skyHorizon, glm::vec3(1.0f, 0.96f, 0.88f) * lum * 1.08f, 0.6f * hz * calm);
    // City aerosol is soot and sulphate as much as water: greyer and a little
    // browner at the horizon than the country's milky haze.
    env.skyHorizon = glm::mix(env.skyHorizon, glm::vec3(0.93f, 0.9f, 0.84f) * lum, 0.35f * smog * calm);
    env.sunColor = glm::mix(env.sunColor, env.sunColor * glm::vec3(1.04f, 0.97f, 0.86f), hz);
    env.sunIntensity *= 1.0f - 0.12f * hz;
    env.ambientIntensity *= 1.0f + 0.18f * hz;
    gradeForWeather(s, env);
    // Local weather W6d: a rainbow, when the sun is low behind you and shining
    // where you are, and rain is falling in the other direction. The primary bow
    // stands 42 deg round the point opposite the sun, so with the sun higher than
    // ~42 deg it's all below the horizon. Shepherd (Rockstar) speaks of
    // "realistic, persistent rainbows" in GTA 6: here it lasts exactly as long as
    // the light and the shower do.
    env.rainbow = glm::vec4(0.0f);
    if (here) {
        if (const weather::WeatherSystem* wx = activeWeather()) {
            const glm::vec3 sun = glm::normalize(env.sunDirection);
            const float alt = glm::degrees(std::asin(std::clamp(sun.y, -1.0f, 1.0f)));
            const float low = smooth(0.5f, 4.0f, alt) * (1.0f - smooth(36.0f, 42.0f, alt));
            // The sun gets through here: not under the thick of the cloud, nor a downpour.
            const float shining = (1.0f - smooth(0.55f, 0.95f, here->cloudCover)) * (1.0f - smooth(4.0f, 15.0f, here->rainRate)) *
                                  std::clamp(env.sunIntensity, 0.0f, 1.0f);
            float rainAhead = 0.0f;
            if (low * shining > 0.0f) {
                glm::vec2 anti(-sun.x, -sun.z);
                anti = glm::length(anti) > 1e-3f ? glm::normalize(anti) : glm::vec2(1.0f, 0.0f);
                for (const float d : {400.0f, 1000.0f, 2000.0f, 3500.0f, 5500.0f}) {
                    const glm::vec3 q(camera.x + anti.x * d, camera.y, camera.z + anti.y * d);
                    const weather::WeatherHere w = wx->at(q);
                    rainAhead = std::max(rainAhead, smooth(0.3f, 4.0f, w.rainRate) * (1.0f - smooth(0.4f, 0.9f, w.snowFraction)));
                }
            }
            const float k = low * shining * rainAhead;
            // The secondary needs bright sun and big drops: heavier showers.
            env.rainbow = glm::vec4(k, smooth(0.4f, 0.9f, shining), 0.0f, 0.0f);
        }
    }
}

FogHere fogAt(const glm::vec3& camera, const redline::Environment& env)
{
    FogHere f;
    const float cover = std::clamp(env.cloudCover, 0.0f, 1.0f);
    const float rain = std::clamp(env.rain, 0.0f, 1.0f);
    const float wet = std::clamp(env.wetness, 0.0f, 1.0f);
    // The cloud base drops as the sky closes in, and further in rain.
    f.cloudBase = 1500.0f - 1050.0f * smooth(0.6f, 1.0f, cover) - 250.0f * rain;
    f.inCloud = smooth(f.cloudBase - 140.0f, f.cloudBase + 30.0f, camera.y) * smooth(0.55f, 0.8f, cover);
    // Ground mist: when the sun is low or down, more after rain, in drifting banks, only in the low ground.
    // (At night the "sun" is the moon, so night counts as low sun whatever its height.)
    const float lowSun = std::max(smooth(0.35f, 0.02f, env.sunDirection.y), std::clamp(env.nightLights, 0.0f, 1.0f));
    const glm::vec2 q = glm::vec2(camera.x, camera.z) / 1800.0f + glm::vec2(env.time * 0.002f, -env.time * 0.0013f);
    const float banks = 0.55f + 0.9f * (noise2(q + glm::vec2(31.0f, 7.0f)) - 0.5f);
    const float lowland = 1.0f - smooth(60.0f, 260.0f, camera.y);
    f.mist = std::clamp(lowSun * (0.25f + 0.55f * wet) * banks * lowland + 0.1f * rain * lowland, 0.0f, 1.0f);
    return f;
}

FogHere applyCloudFog(const glm::vec3& camera, redline::Environment& env)
{
    const FogHere f = fogAt(camera, env);
    const float overcast = smooth(0.5f, 0.95f, env.cloudCover);
    const float rain = std::clamp(env.rain, 0.0f, 1.0f);
    // A grey sky: thicker haze that reaches higher, in the sky's own grey.
    env.fogDensity *= 1.0f + 0.9f * overcast + 0.4f * rain; // the rain's own murk is in the shaders (rainSigma)
    env.fogHeightFalloff *= 1.0f - 0.45f * overcast;
    const float lum = glm::dot(env.skyHorizon, glm::vec3(0.3f, 0.59f, 0.11f));
    const float calm = 1.0f - std::clamp(env.storm.x, 0.0f, 1.0f); // a storm's dome keeps its own colour
    env.skyHorizon = glm::mix(env.skyHorizon, glm::vec3(lum), 0.45f * overcast * calm);
    // Mist: dense at the ground, thinning fast with height (halves every ~25 m).
    env.fogDensity *= 1.0f + 5.0f * f.mist;
    env.fogHeightFalloff = glm::mix(env.fogHeightFalloff, 0.028f, f.mist);
    // Inside the cloud: the same grey all round, ~150 m of sight, the sun a dim glow.
    env.fogDensity = glm::mix(env.fogDensity, 0.02f, f.inCloud);
    env.fogHeightFalloff = glm::mix(env.fogHeightFalloff, 0.0f, f.inCloud);
    env.skyHorizon = glm::mix(env.skyHorizon, glm::vec3(lum * 0.85f), f.inCloud); // a dull grey, not a white-out
    env.sunIntensity *= 1.0f - 0.75f * f.inCloud;
    env.ambientIntensity *= 1.0f + 0.3f * f.inCloud;
    return f;
}

void gradeForWeather(const SkyHere& s, redline::Environment& env)
{
    // The colour grade follows the weather and the region, like a film's
    // grade follows its scenes: overcast and rain flatten and cool the
    // picture, haze softens the contrast and warms it, the far north is
    // colder and cleaner.
    redline::ColorGrade& g = env.grade;
    const float overcast = smooth(0.5f, 0.95f, s.cloudCover);
    const float wet = std::clamp(env.wetness, 0.0f, 1.0f);
    const float hz = s.haze;
    const float north = s.aurora; // 0 .. 1 toward the north coast
    g.saturation *= 1.0f - 0.16f * overcast - 0.08f * wet - 0.05f * hz;
    g.contrast *= 1.0f - 0.05f * overcast + 0.03f * wet - 0.04f * hz;
    g.whiteBalance *= glm::mix(glm::vec3(1.0f), glm::vec3(0.97f, 0.995f, 1.04f), std::max(overcast, wet) * 0.8f);
    g.whiteBalance *= glm::mix(glm::vec3(1.0f), glm::vec3(1.025f, 1.0f, 0.965f), hz * (1.0f - overcast));
    g.whiteBalance *= glm::mix(glm::vec3(1.0f), glm::vec3(0.975f, 0.995f, 1.03f), north);
    g.shadows = glm::mix(g.shadows, glm::vec3(0.97f, 0.995f, 1.04f), 0.5f * std::max(overcast, wet));
    // A storm's light is cool and flat (the green before a tornado is in applyWeather's tint).
    const float storm = std::clamp(env.storm.x, 0.0f, 1.0f);
    g.whiteBalance *= glm::mix(glm::vec3(1.0f), glm::vec3(0.97f, 0.99f, 1.03f), storm);
    g.saturation *= 1.0f - 0.3f * storm;
    g.highlights = glm::mix(g.highlights, glm::vec3(1.0f), 0.5f * overcast);
}

} // namespace sandbox
