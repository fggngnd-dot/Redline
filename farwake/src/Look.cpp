#include "Look.h"

#include <glm/geometric.hpp>

namespace farwake {

Look Look::add(redline::TextureLibrary& t)
{
    // tile: metres a repeat covers. Ground tiles must divide 300 (Material::PlanetGround's wrap).
    auto set = [&](const char* name, float tile, float bumps = 1.0f, float rough = 1.0f) {
        redline::TextureLayerDesc d;
        const std::string base = std::string("textures/") + name + "/" + name;
        d.name = std::string("farwake_") + name;
        d.albedo = redline::assetPath(base + "_diff.jpg");
        d.normal = redline::assetPath(base + "_nor_gl.jpg");
        d.arm = redline::assetPath(base + "_arm.jpg");
        d.tileMetres = tile;
        d.normalStrength = bumps;
        d.roughness = rough;
        return t.add(d);
    };
    Look l;
    l.ground.soil = {set("leafy_grass", 3.0f, 1.2f), set("tarred_gravel", 2.0f, 1.3f), set("coast_sand_01", 3.0f, 1.2f), 0};
    l.ground.soil[3] = l.ground.soil[2];
    l.ground.rock = {set("aerial_rocks_02", 12.0f, 1.6f), 0};
    l.ground.rock[1] = l.ground.rock[0];
    l.plate = set("metal_plate", 1.2f, 0.8f);
    l.panel = set("painted_metal_shutter", 1.5f, 0.6f);
    l.concrete = set("brushed_concrete", 2.5f);
    l.bark = set("bark_brown_02", 1.0f, 1.4f);
    l.floor = set("concrete_floor_painted", 2.0f, 0.6f);
    l.leather = set("brown_leather", 0.6f);
    return l;
}

redline::Environment lightAt(const StarSystem& s, const Universe& u, const Galaxy& g, int near, const glm::dvec3& eye, const Frame& f,
                             double time, const SkyState& sky, const Look& look)
{
    redline::Environment e;
    const glm::dvec3 star = s.toStar(time);
    e.sunDirection = f.dirToLocal(star);
    e.sunColor = s.starColor;
    e.sunIntensity = 2.5f * s.starPower;
    e.time = float(std::fmod(time, 7200.0));
    e.fogDensity = 0.0f;
    e.cloudCover = 0.0f;
    e.cloudDensity = 0.0f;
    e.wind = {3.0f, 1.5f};
    e.season.x = 1.0f;
    auto& p = e.planet;
    p.on = true;
    p.toSystem = glm::mat3(f.axes);
    p.nebulaA = g.nebulaA;
    p.nebulaB = g.nebulaB;
    p.nebulaSeed = g.skySeed;
    p.weirdness = u.weirdness;
    p.sunSize = 0.99985f;
    glm::vec3 zenith = (g.nebulaA + g.nebulaB) * 0.05f + 0.006f, horizon = zenith, bounce(0.01f);
    float night = 1.0f, air = 0.0f;
    if (near >= 0) {
        const Planet& pl = s.planets[size_t(near)];
        p.center = f.toLocal(pl.center);
        p.radius = float(pl.radius);
        p.rayleigh = pl.air;
        p.mie = pl.haze;
        p.scaleHeight = pl.airHeight;
        p.cloudRadius = float(pl.radius) + pl.cloudHeight;
        p.cloudCover = pl.airless() ? 0.0f : std::min(pl.cloudCover + 0.35f * sky.stormAmount, 0.95f);
        p.cloudOpacity = 0.92f;
        p.cloudColor = toLinear(pl.clouds) * (1.0f - 0.45f * sky.stormAmount);
        p.cloudDrift = float(std::fmod(time * 0.0012, 1000.0));
        p.rockLayer = look.ground.rock[size_t(std::clamp(pl.rockTexture, 0, 1))];
        const double alt = std::max(pl.altitude(eye), 0.0);
        const float sun = float(glm::dot(pl.up(eye), star));
        const float day = smooth(-0.16f, 0.35f, sun);
        air = pl.airless() ? 0.0f : float(std::exp(-alt / (pl.airHeight * 2.0)));
        const float hug = float(std::exp(-alt / 9000.0));
        const glm::vec3 tau = pl.air * pl.airHeight;
        const glm::vec3 blue = tau / std::max({tau.r, tau.g, tau.b, 1e-6f});
        const glm::vec3 low = glm::mix(s.starColor * glm::vec3(1.0f, 0.55f, 0.32f), s.starColor, smooth(0.0f, 0.35f, sun));
        zenith += air * day * s.starPower * (blue * 0.52f + 0.06f);
        horizon += air * day * s.starPower * glm::mix(low * 0.7f, blue * 0.7f + 0.12f, 0.5f);
        const glm::vec3 dirt = toLinear(glm::mix(pl.soil, pl.soil2, 0.5f));
        bounce += hug * day * dirt * s.starColor * s.starPower * 0.75f;
        // Night: the sky's own faint light, enough to walk by.
        zenith += hug * (1.0f - day) * glm::vec3(0.018f, 0.024f, 0.04f);
        horizon += hug * (1.0f - day) * glm::vec3(0.016f, 0.02f, 0.032f);
        bounce += hug * (1.0f - day) * 0.012f;
        night = 1.0f - day;
        if (sky.stormAmount > 0.0f) {
            static const glm::vec3 tint[] = {{0.5f, 0.5f, 0.5f}, {0.62f, 0.42f, 0.25f}, {0.75f, 0.8f, 0.88f}, {0.42f, 0.5f, 0.2f}, {0.2f, 0.16f, 0.15f}, {0.6f, 0.35f, 0.6f}, {0.4f, 0.45f, 0.5f}};
            static const float thick[] = {0, 0.014f, 0.016f, 0.006f, 0.011f, 0.008f, 0.004f};
            p.stormColor = tint[int(sky.storm)];
            if (sky.storm == Storm::Dust)
                p.stormColor = glm::mix(p.stormColor, toLinear(pl.soil), 0.6f);
            p.stormDensity = thick[int(sky.storm)] * sky.stormAmount * hug;
            e.sunIntensity *= 1.0f - 0.7f * sky.stormAmount * hug;
            e.wind = glm::vec2(9.0f, 5.0f) * (0.4f + sky.stormAmount);
            if (sky.storm == Storm::Rain || sky.storm == Storm::Acid) {
                e.rain = sky.stormAmount;
                e.wetness = sky.stormAmount * 0.7f;
            } else if (sky.storm == Storm::Blizzard) {
                e.rain = sky.stormAmount;
                e.snow.w = 1.0f; // every drop a flake
            }
        }
        zenith += sky.flash * glm::vec3(0.8f, 0.85f, 1.0f);
        if (sky.underwater > 0) {
            p.underwater = 0.035f;
            p.underwaterColor = toLinear(pl.water) + glm::vec3(0.01f, 0.05f, 0.06f);
        }
    }
    int n = 0;
    for (size_t i = 0; i < s.planets.size(); ++i) {
        const Planet& o = s.planets[i];
        if (int(i) == near || o.airless() || n >= redline::Environment::Planetary::kOthers)
            continue;
        const glm::vec3 tau = o.air * o.airHeight * 2.0f;
        p.others[n] = glm::vec4(f.toLocal(o.center), float(o.radius));
        p.otherAir[n++] = glm::vec4(tau * 0.8f, o.airHeight);
    }
    e.skyZenith = zenith;
    e.skyHorizon = horizon;
    e.groundBounce = bounce;
    e.ambientIntensity = 0.75f;
    e.nightLights = night * 0.8f;
    e.exposure = 1.0f;
    e.exposureKey = lerp(0.16f, 0.36f, air * (1.0f - night));
    e.grade.saturation = 1.16f;
    return e;
}

} // namespace farwake
