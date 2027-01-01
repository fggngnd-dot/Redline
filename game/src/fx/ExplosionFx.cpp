#include "fx/ExplosionFx.h"

#include "fx/EffectBudget.h"
#include "fx/SmokeColumn.h"
#include "Surfaces.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <redline/MeshBuilder.h>

namespace sandbox::fx {

using redline::LocalLight;
using redline::Material;
using redline::MeshBuilder;
using redline::MeshInstance;

namespace {

float hash01(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return float(x & 0xffffffu) / float(0x1000000u);
}

// How long a blast's cloud hangs about, by its size: a small blast's one minute, a burning car's a minute and three quarters, a big charge's two.
float cloudLife(float R) { return std::clamp(40.0f + 16.0f * R, 60.0f, 120.0f); }

float smooth01(float x)
{
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

// A rotation whose z axis points along `dir`.
glm::mat3 alongZ(const glm::vec3& dir)
{
    const glm::vec3 z = glm::normalize(dir);
    const glm::vec3 helper = std::abs(z.y) < 0.95f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 x = glm::normalize(glm::cross(helper, z));
    return glm::mat3(x, glm::cross(z, x), z);
}

glm::mat3 yawMat(float a) { return glm::mat3_cast(glm::angleAxis(a, glm::vec3(0, 1, 0))); }

constexpr float kGravity = 9.81f;

} // namespace

ExplosionFx::ExplosionFx()
{
    {
        MeshBuilder mb; // fire: colour comes from the shader (fire flag), so the albedo doesn't matter
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, {1.0f, 0.5f, 0.1f}, Material::Plain, 14, 10);
        m_puff = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb; // burning fuel and rubber: black smoke
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {1.0f, 0.85f, 1.0f}, {0.03f, 0.03f, 0.032f}, Material::Plain, 12, 8);
        m_smoke = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb; // a spark streak, along +z, 1 m long
        mb.ellipsoid({0.0f, 0.0f, 0.5f}, {0.025f, 0.025f, 0.5f}, {1.0f, 0.78f, 0.42f}, Material::Emissive, 6, 4);
        m_spark = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb; // an ember streak, along +z, 1 m long: deep orange, thinner
        mb.ellipsoid({0.0f, 0.0f, 0.5f}, {0.018f, 0.018f, 0.5f}, {1.0f, 0.42f, 0.1f}, Material::Emissive, 6, 4);
        m_ember = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        // A torn piece of sheet metal (a charge or a tank going off, not a car: a car throws its own pieces):
        // thin, folded once and twisted, with a ragged outline, scorched dark at the torn edges and bare grey
        // steel between. (It was a solid block, 24 cm thick.)
        MeshBuilder mb;
        const int nu = 6, nv = 4;
        auto at = [&](int i, int j) {
            const float u = float(i) / float(nu) - 0.5f, v = float(j) / float(nv) - 0.5f;
            const bool rim = i == 0 || i == nu || j == 0 || j == nv;
            const float rag = rim ? 1.0f - 0.2f * hash01(uint32_t(i * 31 + j * 7) + 101u) : 1.0f;
            return glm::vec3(u * rag, std::abs(u) * 0.55f - 0.12f + u * v * 0.35f, v * 0.7f * rag); // folded, twisted
        };
        for (int j = 0; j < nv; ++j)
            for (int i = 0; i < nu; ++i) {
                const glm::vec3 a = at(i, j), b = at(i + 1, j), c = at(i, j + 1), e = at(i + 1, j + 1);
                const bool edge = i == 0 || i == nu - 1 || j == 0 || j == nv - 1;
                const float g = 0.15f + 0.1f * hash01(uint32_t(i * 13 + j * 17) + 7u);
                const glm::vec3 col = edge ? glm::vec3(0.04f, 0.036f, 0.032f) : glm::vec3(g, g, g * 1.03f);
                const glm::vec3 under(0.0f, -0.015f, 0.0f); // 1.5 cm sheet
                mb.quad(a, c, e, b, col, Material::Plain);
                mb.quad(a + under, b + under, e + under, c + under, col * 0.8f, Material::Plain);
            }
        m_chunk = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb; // scorch: a flat black disc, a little ragged (two overlapping)
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {1.0f, 0.02f, 1.0f}, {0.018f, 0.016f, 0.014f}, Material::Plain, 20, 4);
        mb.ellipsoid({0.35f, 0.004f, 0.2f}, {0.7f, 0.02f, 0.85f}, {0.03f, 0.026f, 0.022f}, Material::Plain, 16, 4);
        mb.ellipsoid({-0.4f, 0.006f, -0.3f}, {0.6f, 0.02f, 0.5f}, {0.012f, 0.011f, 0.01f}, Material::Plain, 14, 4);
        m_scorch = std::make_unique<redline::Mesh>(mb.data());
    }
}

ExplosionFx::~ExplosionFx() = default;

void ExplosionFx::clear()
{
    m_blasts.clear();
    m_scorches.clear();
    m_lying.clear();
}

void ExplosionFx::add(const glm::vec3& centre, float radius, float strength, float groundY, float time, bool vehicle)
{
    Blast b;
    b.centre = centre;
    b.radius = std::max(radius, 1.0f);
    b.strength = std::max(strength, 0.1f);
    b.groundY = std::min(groundY, centre.y);
    b.born = time - std::max(testAge, 0.0f);
    b.seed = 0x9E3779B9u * ++m_count;
    const int sparks = 18;
    for (int i = 0; i < sparks; ++i) {
        // A star, mostly sideways and up (the ground stops the rest).
        const float a = 6.2831853f * (float(i) + hash01(b.seed + uint32_t(i) * 7u)) / float(sparks);
        const float up = -0.15f + 0.95f * hash01(b.seed + uint32_t(i) * 13u + 1u);
        b.sparks.push_back(glm::normalize(glm::vec3(std::cos(a), up, std::sin(a))));
    }
    const int pieces = vehicle ? 0 : 7 + int(std::min(b.radius, 8.0f) * 0.5f);
    for (int i = 0; i < pieces; ++i) {
        Debris d;
        const float a = 6.2831853f * hash01(b.seed + uint32_t(i) * 31u + 5u);
        const float out = (4.0f + 7.0f * hash01(b.seed + uint32_t(i) * 17u + 3u)) * std::sqrt(std::min(b.strength, 3.0f));
        d.velocity = glm::vec3(std::cos(a) * out, 6.0f + 9.0f * hash01(b.seed + uint32_t(i) * 23u + 9u), std::sin(a) * out);
        d.spin = (hash01(b.seed + uint32_t(i) * 41u) - 0.5f) * 14.0f;
        d.size = 0.25f + 0.45f * hash01(b.seed + uint32_t(i) * 43u + 2u);
        d.burning = hash01(b.seed + uint32_t(i) * 47u + 11u) < 0.7f;
        b.debris.push_back(d);
    }
    m_blasts.push_back(std::move(b));
    if (m_blasts.size() > kMaxBlasts) {
        layDown(m_blasts.front());
        m_blasts.erase(m_blasts.begin());
    }

    Scorch s;
    s.at = glm::vec3(centre.x, b.groundY + 0.025f, centre.z);
    s.radius = std::clamp(2.2f + radius * 0.3f, 2.0f, 6.5f);
    s.born = time;
    s.yaw = 6.2831853f * hash01(m_count * 97u);
    // A new mark on an old one replaces it.
    m_scorches.erase(std::remove_if(m_scorches.begin(), m_scorches.end(),
                                    [&](const Scorch& o) { return glm::length(o.at - s.at) < s.radius * 0.6f; }),
                     m_scorches.end());
    m_scorches.push_back(s);
    if (m_scorches.size() > kMaxScorches)
        m_scorches.erase(m_scorches.begin());
}

void ExplosionFx::layDown(const Blast& b)
{
    for (const Debris& d : b.debris) {
        const float t = 60.0f; // long since landed (or fallen out of sight: those aren't kept)
        const glm::vec3 p = debrisAt(b, d, t);
        if (p.y < b.groundY - 1.0f || b.centre.y - b.groundY > 250.0f)
            continue;
        const glm::mat3 spin = glm::mat3_cast(glm::angleAxis(d.spin * 2.0f, glm::normalize(glm::vec3(0.3f, 1.0f, 0.5f))));
        m_lying.push_back({p, spin * glm::mat3(d.size), b.born});
    }
    if (m_lying.size() > kMaxLying)
        m_lying.erase(m_lying.begin(), m_lying.begin() + std::ptrdiff_t(m_lying.size() - kMaxLying));
}

void ExplosionFx::step(float time)
{
    for (const Blast& b : m_blasts)
        if (time - b.born > kLife)
            layDown(b);
    m_blasts.erase(std::remove_if(m_blasts.begin(), m_blasts.end(),
                                  [&](const Blast& b) { return time - b.born > kLife || time < b.born - 1.0f; }),
                   m_blasts.end());
    // Pieces lying about go with the scorch marks (minutes later), never while the blast still shows.
    m_lying.erase(std::remove_if(m_lying.begin(), m_lying.end(),
                                 [&](const Lying& l) { return time - l.born > kScorchLife || time < l.born - 1.0f; }),
                  m_lying.end());
    m_scorches.erase(std::remove_if(m_scorches.begin(), m_scorches.end(),
                                    [&](const Scorch& s) { return time - s.born > kScorchLife || time < s.born - 1.0f; }),
                     m_scorches.end());
}

glm::vec3 ExplosionFx::debrisAt(const Blast& b, const Debris& d, float t)
{
    const glm::vec3 start = b.centre + glm::vec3(0.0f, 0.3f, 0.0f);
    const float floor = b.groundY + d.size * 0.15f;
    // Lands when start.y + vy t - g t^2 / 2 = floor.
    const float A = 0.5f * kGravity, B = -d.velocity.y, C = floor - start.y;
    const float land = (-B + std::sqrt(std::max(B * B - 4.0f * A * C, 0.0f))) / (2.0f * A);
    const float tt = std::min(t, land);
    glm::vec3 p = start + d.velocity * tt + glm::vec3(0.0f, -0.5f * kGravity * tt * tt, 0.0f);
    if (t >= land)
        p.y = floor;
    return p;
}

void ExplosionFx::draw(const glm::vec3& viewPos, float time, std::vector<MeshInstance>& out, std::vector<LocalLight>* lights) const
{
    // Scorch marks: they sink out of sight over their last half minute.
    // (With the blast-marks atlas loaded, destruction/BlastMarks lays a soft soot decal instead of this disc.)
    for (const Scorch& s : m_scorches) {
        if (surfaces().blastMarks >= 0)
            break;
        if (glm::length(s.at - viewPos) > 300.0f)
            continue;
        const float age = time - s.born;
        const float sink = std::max(0.0f, age - (kScorchLife - 30.0f)) / 30.0f * 0.08f;
        out.push_back({m_scorch.get(), yawMat(s.yaw) * glm::mat3(glm::vec3(s.radius, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, s.radius)),
                       s.at - glm::vec3(0.0f, sink, 0.0f)});
    }

    for (const Lying& l : m_lying)
        if (glm::length(l.at - viewPos) < 200.0f)
            out.push_back({m_chunk.get(), l.shape, l.at});

    int lit = 0;
    int oldClouds = 0; // (newest first: the latest clouds keep their lobes)
    for (auto it = m_blasts.rbegin(); it != m_blasts.rend(); ++it) {
        const Blast& b = *it;
        const float t = time - b.born;
        if (t < 0.0f || glm::length(b.centre - viewPos) > 900.0f)
            continue;
        const float R = std::clamp(b.radius * 0.45f, 1.6f, 6.0f);
        const glm::vec3 c = b.centre + glm::vec3(0.0f, 0.4f, 0.0f);

        // Light: a white-orange flash over the whole street, then the fireball's glow.
        if (lights && lit < 4) {
            if (t < 2.4f) {
                LocalLight l;
                l.position = c + glm::vec3(0.0f, 1.5f, 0.0f);
                const float flash = t < 0.25f ? (1.0f - t / 0.25f) : 0.0f;
                // (The glow dies with the fireball's heat: held for 2.4 s it lit the haze round the blast's
                // cloud orange long after the fire had gone.)
                const float glow = std::pow(std::clamp(1.2f * std::exp(-t / 0.9f) - 0.06f, 0.0f, 1.0f), 1.5f);
                l.radius = 18.0f + b.radius * 4.0f + 25.0f * flash;
                l.color = glm::vec3(1.0f, 0.72f, 0.42f) * (260.0f * flash * flash) + glm::vec3(1.0f, 0.45f, 0.12f) * (60.0f * glow);
                l.color *= 0.12f + 0.88f * std::clamp(darkness, 0.0f, 1.0f);
                lights->push_back(l);
                ++lit;
            }
        }

        if (std::vector<redline::SmokeVolume>* vols = smokeVolumeSink()) {
            // As ray-marched volumes (smoke round 8): the fireball one burning mass (a stem under it as it
            // rises into a mushroom), then the blast's grey-brown cloud hanging over the street with a skirt
            // of dust at its foot, spreading and thinning for about 40 s.
            const float grow = smooth01(t / 0.3f);
            const float late = std::max(0.0f, t - 0.45f);
            const float rise = t < 0.45f ? 0.9f * t : 0.4f + late * 1.6f + late * late * 0.25f;
            const float heatNow = 1.2f * std::exp(-t / 0.9f) - 0.06f;
            if (t < 3.4f) {
                const float fade = t < 1.6f ? 1.0f : 1.0f - smooth01((t - 1.6f) / 1.8f); // (the cloud takes over)
                redline::SmokeVolume ball;
                ball.centre = c + glm::vec3(0.0f, R * 0.35f + rise, 0.0f);
                ball.radius = R * (0.45f + 0.6f * grow) * (1.0f + 0.35f * late);
                ball.stretch = 0.9f;
                ball.albedo = glm::mix(glm::vec3(0.16f, 0.145f, 0.13f), glm::vec3(0.06f, 0.05f, 0.045f), std::clamp(heatNow * 1.5f, 0.0f, 1.0f)); // (soot while it burns, the cloud's grey-brown as it cools)
                ball.density = 2.2f * fade;
                ball.heat = std::clamp(heatNow, 0.0f, 1.25f);
                ball.seed = float(b.seed % 97u) * 0.53f;
                vols->push_back(ball);
                if (late > 0.0f) {
                    redline::SmokeVolume stem = ball;
                    stem.centre = c + glm::vec3(0.0f, R * 0.3f + rise * 0.45f, 0.0f);
                    stem.radius = R * 0.45f;
                    stem.stretch = 1.6f;
                    stem.heat *= 0.6f;
                    stem.density = 1.6f * fade;
                    stem.seed += 3.3f;
                    vols->push_back(stem);
                }
            }
            if (t > 0.5f) {
                // The cloud hangs over the street and drifts off downwind for a minute or two (a big charge's
                // two minutes, a car tank's under one), rising slowly as it goes, spreading and flattening
                // into a pale haze that thins away. Cut at 24 s it had simply vanished, still half there.
                const float age = t - 0.5f;
                const float life = cloudLife(R);
                const float k = std::min(1.0f, age / 40.0f); // (the dust skirt's clock)
                // On the wind (most of its speed once the cloud is above the roofs; at least a light drift
                // in calm air, capped so a gale doesn't fling it off in seconds).
                const float windSpeed = glm::length(glm::vec2(wind.x, wind.z));
                const glm::vec3 downwind = windSpeed > 0.3f ? glm::vec3(wind.x, 0.0f, wind.z) / windSpeed : glm::vec3(0.94f, 0.0f, 0.34f);
                const float carry = std::clamp(windSpeed * 0.7f, 0.45f, 5.0f);
                const float drift = age * carry * (0.6f + 0.4f * smooth01(age / 20.0f));
                const float inNow = smooth01((age - 0.3f) / 1.2f); // (in as the fireball cools into it)
                const float rise = 18.0f * (1.0f - std::exp(-age * 0.55f / 18.0f)); // (0.55 m/s at first, levelling off)
                const glm::vec3 mid = c + downwind * drift + glm::vec3(0.0f, R * 1.1f + rise, 0.0f);
                // Spreading wider, paler and softer as it ages (by 8 s a broad grey-brown haze, not dark blobs).
                const float aged = smooth01(age / 9.0f);
                const float old = smooth01((age - 10.0f) / 50.0f); // (the long tail: flatter, paler, trailing)
                const float size = std::min(R * (1.1f + 1.3f * std::sqrt(k)) + age * 0.4f, 18.0f) + 10.0f * std::sqrt(old);
                // How much light it stops: near full for 6 s (it had thinned to a faint haze by 8 s), then as e^(-age/45),
                // divided by its growth (spreading out mustn't thicken it), faded out over its last fifth.
                const float size8 = std::min(R * (1.1f + 1.3f * std::sqrt(0.2f)) + 3.2f, 18.0f);
                const float thin = age < 6.0f ? 1.0f - 0.02f * age
                                              : 0.88f * std::exp(-(age - 6.0f) / 45.0f) * std::min(1.0f, std::sqrt(size8 / size));
                const float ending = 1.0f - smooth01((age - 0.8f * life) / (0.2f * life));
                redline::SmokeVolume cloud;
                cloud.stretch = 0.8f - 0.15f * aged - 0.2f * old;
                cloud.albedo = glm::mix(glm::mix(glm::vec3(0.16f, 0.145f, 0.13f), glm::vec3(0.32f, 0.3f, 0.28f), aged),
                                        glm::vec3(0.4f, 0.385f, 0.37f), old);
                cloud.density = 1.4f * thin * ending * inNow * (1.0f - 0.15f * aged);
                cloud.edge = -0.4f * aged - 0.3f * old;
                cloud.seed = float(b.seed % 89u) * 0.71f;
                const float spin = float(b.seed % 360u) * 0.01745f;
                // Many old clouds at once (a pile-up's chain) each go to one broad volume: each one a ray
                // passes through costs a share of the pass.
                const bool merged = age > 20.0f && oldClouds >= 3;
                if (age > 20.0f)
                    ++oldClouds;
                for (int lobe = 0; lobe < (merged ? 1 : 3) && cloud.density > 0.005f; ++lobe) {
                    redline::SmokeVolume l = cloud;
                    const float a = spin + 2.094f * float(lobe);
                    const float spread = size * (0.25f + 0.3f * smooth01(age / 6.0f));
                    // Three lobes round one centre, drifting apart as it spreads, so the cloud is a lumpy mass
                    // several billows across rather than one ball; later the two lower ones trail upwind of it.
                    l.centre = mid + glm::vec3(std::cos(a) * spread, (lobe == 0 ? 0.35f : -0.1f) * size, std::sin(a) * spread) -
                               downwind * (lobe == 0 ? 0.0f : size * 0.5f * old);
                    l.radius = merged ? size * 1.15f : size * (lobe == 0 ? 0.8f : 0.68f);
                    if (merged) { l.centre = mid; l.density *= 0.8f; }
                    l.seed = cloud.seed + 2.3f * float(lobe);
                    vols->push_back(l);
                }
                redline::SmokeVolume skirt;
                skirt.centre = c + downwind * (drift * 0.6f) + glm::vec3(0.0f, R * 0.35f, 0.0f);
                skirt.radius = std::min(R * 1.3f * (1.0f + 0.6f * std::sqrt(k)), 12.0f);
                skirt.stretch = 0.45f;
                skirt.albedo = glm::vec3(0.21f, 0.19f, 0.17f);
                skirt.density = 0.7f * (1.0f - k) * (1.0f - k) * inNow;
                skirt.edge = -0.6f * aged;
                skirt.seed = cloud.seed + 5.1f;
                if (skirt.density > 0.01f)
                    vols->push_back(skirt);
            }
            // (sparks, debris and the light still draw below)
        }
        // The fireball's puffs: the smoke puff card burnt by the shader (z = 4 + heat), so the fire, the
        // soot folding through it and the cloud it leaves are one torn mass cut from one field.
        const redline::Mesh* fireCard = smokePuffCard(2);
        // The flash: a white-hot core for a few frames.
        if (t < 0.12f && fireCard && !smokeVolumeSink()) {
            const float k = 1.0f - t / 0.12f;
            pushSmokePuff(fireCard, c + glm::vec3(0.0f, R * 0.25f, 0.0f), R * (0.4f + 0.3f * t / 0.12f), 1.0f, float(b.seed % 7u), 4.0f + 1.0f + 0.25f * k, viewPos, out);
        } else if (t < 0.18f && !fireCard) {
            const float k = 1.0f - t / 0.18f;
            out.push_back({m_puff.get(), glm::mat3(R * (0.45f + 0.4f * t / 0.18f)), c, fireParams(1.0f, 1.0f, 6.0f * k + 3.0f)});
        }
        // Sparks: a star of streaks shooting out, gone in under half a second.
        if (t < 0.45f) {
            const float k = 1.0f - t / 0.45f;
            for (size_t i = 0; i < b.sparks.size(); ++i) {
                const float speed = 28.0f + 18.0f * hash01(b.seed + uint32_t(i) * 3u + 77u);
                const glm::vec3 dir = b.sparks[i];
                const float len = (1.2f + speed * 0.05f) * k;
                const glm::vec3 head = c + dir * (speed * t * (1.0f - 0.35f * t));
                out.push_back({m_spark.get(), alongZ(dir) * glm::mat3(glm::vec3(k, 0, 0), glm::vec3(0, k, 0), glm::vec3(0, 0, len)),
                               head - dir * len});
            }
        }
        // The fireball: one rolling mass of fire and soot that swells in a fifth of a second, then rises
        // into a mushroom as it burns out. Its puffs overlap deeply and share the shader's field, so it
        // reads as one torn mass with a ragged outline; the inner ones burn hottest (orange-yellow, white
        // only at the core for the first few frames), the outer ones cooler, so dark soot folds round and
        // through the fire, and as it cools the whole of it turns to the grey-brown cloud left behind.
        if (t < 3.4f && fireCard && !smokeVolumeSink()) {
            const float grow = smooth01(t / 0.3f);
            const float late = std::max(0.0f, t - 0.45f);
            const float rise = t < 0.45f ? 0.9f * t : 0.4f + late * 2.2f + late * late * 0.45f;
            const float heatNow = 1.2f * std::exp(-t / 0.9f) - 0.06f; // (1.2 white-hot .. ~0.5 at 0.8 s .. soot by 2.5 s)
            const float opacity = t < 1.6f ? 1.0f : 1.0f - smooth01((t - 1.6f) / 1.8f); // (the blast's cloud takes over)
            const int puffs = 10 + int(10.0f * effectDetail()); // (fewer, when the frame's effects are over budget)
            const float grown = std::sqrt(20.0f / float(puffs)); // (the ones left cover what the others did)
            for (int i = 0; i < puffs; ++i) {
                const uint32_t s = b.seed + uint32_t(i) * 101u;
                const float a = 6.2831853f * hash01(s);
                const float el = std::asin(std::clamp(hash01(s + 1u) * 1.6f - 0.6f, -1.0f, 1.0f)); // (more of it up than down)
                const float u = std::cbrt(hash01(s + 2u));                                         // how far out (0 core .. 1 rim)
                const glm::vec3 dir(std::cos(a) * std::cos(el), std::sin(el), std::sin(a) * std::cos(el));
                glm::vec3 o = dir * (R * (0.1f + 0.7f * u) * (0.35f + 0.65f * grow));
                // Rolling: each puff turns slowly round the mass's middle, outward over the top.
                const float roll = t * (0.9f + 0.6f * hash01(s + 5u));
                o += glm::vec3(std::cos(a), 0.0f, std::sin(a)) * (std::sin(roll) * 0.18f * R * u) + glm::vec3(0.0f, std::cos(roll) * 0.12f * R * u, 0.0f);
                // The cap spreads as it climbs (the mushroom), the stem pinches in.
                o.x *= 1.0f + 0.5f * late;
                o.z *= 1.0f + 0.5f * late;
                const glm::vec3 at = c + o + glm::vec3(0.0f, R * 0.3f + rise * (0.8f + 0.4f * hash01(s + 3u)), 0.0f);
                const float size = R * (0.36f + 0.24f * hash01(s + 4u)) * (0.35f + 0.65f * grow) * (1.0f + 0.45f * late) * grown;
                const float heat = std::clamp(heatNow * (1.08f - 0.6f * u), 0.0f, 1.25f);
                const float turn = 6.2831853f * hash01(s + 6u) + t * (hash01(s + 7u) - 0.5f);
                pushSmokePuff(fireCard, at, size, opacity, turn, 4.0f + heat, viewPos, out);
            }
        } else if (t < 2.2f && !fireCard) {
            // (Textures off: the old fire balls.)
            const float grow = smooth01(t / 0.35f);
            const float late = std::max(0.0f, t - 0.6f);
            const float rise = t < 0.5f ? 0.6f * t : 0.3f + late * 2.4f + late * late * 0.9f;
            const float heatBase = std::clamp(0.95f - t / 0.9f, 0.0f, 1.0f);
            const float opacity = t < 1.1f ? 0.95f : std::max(0.0f, 0.95f - (t - 1.1f) / 1.0f);
            for (int i = 0; i < 8; ++i) {
                const uint32_t s = b.seed + uint32_t(i) * 101u;
                const float a = 6.2831853f * hash01(s);
                const float r = 0.55f * R * std::sqrt(hash01(s + 1u));
                glm::vec3 o(std::cos(a) * r * (1.0f + 0.55f * late), (hash01(s + 2u) - 0.25f) * R * 0.6f, std::sin(a) * r * (1.0f + 0.55f * late));
                const glm::vec3 at = c + o + glm::vec3(0.0f, R * 0.35f + rise * (0.8f + 0.4f * hash01(s + 3u)), 0.0f);
                const float size = R * (0.42f + 0.28f * hash01(s + 4u)) * (0.35f + 0.65f * grow) * (1.0f + 0.4f * late);
                const float heat = std::clamp(heatBase * (1.1f - 0.5f * r / std::max(R, 0.1f)), 0.0f, 1.0f);
                if (opacity > 0.01f)
                    out.push_back({m_puff.get(), yawMat(a + t * 0.8f) * glm::mat3(size), at, fireParams(opacity, heat, 2.0f)});
            }
        }
        // Smoke: the blast's cloud rising off the fireball, spreading, thinning and drifting off for
        // ~20 s (fx/SmokeColumn), its foot lifting away from the ground as the fire under it dies.
        // Lighter soot than a car fire's: lit by the sun and sky it reads grey-brown with its folds.
        if (t > 0.5f && smokeColumnReady() && !smokeVolumeSink()) {
            const float age = t - 0.5f;
            const float k = std::min(1.0f, age / 22.0f);
            SmokeColumn col;
            col.base = c + glm::vec3(0.0f, R * 0.9f + std::min(age * (0.8f + 0.04f * age), 22.0f), 0.0f) +
                       glm::vec3(0.94f, 0.0f, 0.34f) * (age * 0.45f); // (drifting off downwind)
            col.width = R * (0.8f + 1.3f * k);
            col.thickness = 1.35f * std::pow(1.0f - k, 1.6f) * smooth01((age - 0.4f) / 1.4f); // (in as the fireball cools into it)
            col.glow = std::max(0.0f, 1.0f - age / 1.5f);
            col.blast = true;
            col.segments = 5; // (a squat, dense cloud rather than a tall thin column)
            col.seed = float(b.seed % 97u) * 0.37f;
            if (col.thickness > 0.01f)
                drawSmokeColumn(col, viewPos, wind, time, out);
        }
        if (t > 0.5f && !smokeColumnReady() && !smokeVolumeSink()) {
            const int puffs = 12;
            const float last = std::min(t - 0.5f, kLife - 1.0f);
            for (int i = 0; i < puffs; ++i) {
                const float life = 7.0f;
                const float bornAt = float(i) * 0.45f; // a puff every half second for ~5 s
                const float age = last - bornAt;
                if (age < 0.0f || age > life)
                    continue;
                const float k = age / life;
                const uint32_t s = b.seed + uint32_t(i) * 53u;
                const glm::vec3 at = c + glm::vec3(std::sin(float(i) * 1.9f) * k * 2.5f + k * k * 6.0f,
                                                   R * 1.4f + age * 2.6f,
                                                   std::cos(float(i) * 2.7f) * k * 2.5f + k * k * 2.0f);
                const float size = R * (0.6f + 1.6f * k) * (0.8f + 0.4f * hash01(s));
                const float op = 0.8f * (1.0f - k * k) * std::min(1.0f, age * 3.0f);
                out.push_back({m_smoke.get(), glm::mat3(size), at, glm::vec4(op, 2.0f, 0.0f, kSmokeFlags)});
            }
        }
        // Fire left on the ground where it went up (spilt fuel), dying down.
        if (t > 0.15f && t < 6.0f) {
            const float k = 1.0f - smooth01((t - 1.5f) / 4.5f);
            for (int i = 0; i < 5; ++i) {
                const uint32_t s = b.seed + uint32_t(i) * 211u;
                const float a = 6.2831853f * hash01(s);
                const float r = R * 0.8f * hash01(s + 1u);
                const float h = (0.7f + 0.6f * hash01(s + 2u)) * k * (0.85f + 0.15f * std::sin(time * 11.0f + float(i)));
                const glm::vec3 at(b.centre.x + std::cos(a) * r, b.groundY + h * 0.7f, b.centre.z + std::sin(a) * r);
                if (drawFireCard(i % 2 ? FireSim::Small : FireSim::Licks, glm::vec3(at.x, b.groundY, at.z), 0.5f + h * 0.5f,
                                 float(b.seed % 61u) + float(i) * 9.1f, i % 2 == 1, glm::vec3(0.0f), 0.9f * std::min(1.0f, k * 2.0f), 2.2f,
                                 viewPos, time, out))
                    continue;
                out.push_back({m_puff.get(), glm::mat3(glm::vec3(0.6f * k + 0.1f, 0, 0), glm::vec3(0, h, 0), glm::vec3(0, 0, 0.6f * k + 0.1f)),
                               at, fireParams(0.9f, 0.7f, 6.0f)});
            }
        }
        // Debris: torn, burning pieces arcing out on smoke trails, smouldering where they land.
        for (size_t i = 0; i < b.debris.size(); ++i) {
            const Debris& d = b.debris[i];
            const glm::vec3 p = debrisAt(b, d, t);
            const glm::mat3 spin = glm::mat3_cast(glm::angleAxis(d.spin * std::min(t, 2.0f), glm::normalize(glm::vec3(0.3f, 1.0f, 0.5f))));
            out.push_back({m_chunk.get(), spin * glm::mat3(d.size), p});
            if (!d.burning)
                continue;
            const float burn = 1.0f - smooth01((t - 2.0f) / 4.0f);
            if (burn > 0.02f) {
                // Burning: a streak of embers along its flight, short and thin (a glowing ball round
                // the piece read as a white egg floating in the air); where it has landed, a small
                // flame from the baked fire licking up off it.
                const glm::vec3 was = debrisAt(b, d, std::max(0.0f, t - 0.06f));
                const glm::vec3 step = p - was;
                const float moved = glm::length(step);
                const float flick = 0.75f + 0.25f * std::sin(time * 13.0f + float(i) * 2.0f);
                if (moved > 0.02f) {
                    const glm::vec3 along = step / moved;
                    const float len = std::min(1.6f, moved * 4.0f) * burn;
                    const float k = (0.5f + 0.5f * d.size) * flick * burn;
                    for (int e = 0; e < 3; ++e) { // the piece's own streak and two embers shed off it
                        const float off = float(e) * 0.22f;
                        const glm::vec3 jit(hash01(b.seed + uint32_t(i) * 61u + uint32_t(e)) - 0.5f, 0.3f * float(e),
                                            hash01(b.seed + uint32_t(i) * 67u + uint32_t(e)) - 0.5f);
                        const float ke = k * (e == 0 ? 1.0f : 0.45f);
                        out.push_back({m_ember.get(), alongZ(along) * glm::mat3(glm::vec3(ke, 0, 0), glm::vec3(0, ke, 0), glm::vec3(0, 0, len * (1.0f - 0.3f * float(e)))),
                                       p - along * (len + off) + jit * (0.25f * float(e))});
                    }
                } else if (!drawFireCard(FireSim::Small, p, (0.35f + 0.5f * d.size) * burn * flick, float(b.seed % 53u) + float(i) * 7.7f, i % 2 == 1,
                                         glm::vec3(0.0f), 0.9f, 2.0f, viewPos, time, out)) {
                    const float fs = d.size * 0.6f * burn;
                    out.push_back({m_puff.get(), glm::mat3(glm::vec3(0.3f * fs, 0, 0), glm::vec3(0, 0.6f * flick * fs, 0), glm::vec3(0, 0, 0.3f * fs)),
                                   p + glm::vec3(0.0f, d.size * 0.3f, 0.0f), fireParams(0.8f, 0.55f, 3.0f)});
                }
            }
            // The trail: where it was a moment ago, in thinning smoke.
            for (int k = 1; k <= 3; ++k) { // (three: each counts in the effect budget)
                const float back = float(k) * 0.14f;
                if (t - back < 0.05f)
                    break;
                const glm::vec3 q = debrisAt(b, d, t - back);
                if (glm::length(q - p) < 0.05f)
                    break; // landed: no trail
                const float op = 0.55f * (1.0f - float(k) / 4.0f) * burn;
                out.push_back({m_smoke.get(), glm::mat3(0.25f + 0.12f * float(k)), q + glm::vec3(0.0f, 0.15f * float(k), 0.0f),
                               glm::vec4(op, 2.0f, 0.0f, kSmokeFlags)});
            }
        }
    }
}

float ExplosionFx::screenFlash(const glm::vec3& viewPos, float time) const
{
    float best = 0.0f;
    for (const Blast& b : m_blasts) {
        const float t = time - b.born;
        // The flash of the detonation itself: a blink, over in a fifth of a second (it hung for 0.4 s as a
        // red-pink wash over the whole screen, 12-31 PC check), strongest close up.
        if (t < 0.0f || t > 0.2f)
            continue;
        const float reach = b.radius * 3.0f + 8.0f;
        const float near = 1.0f - std::clamp(glm::length(b.centre - viewPos) / reach, 0.0f, 1.0f);
        const float fade = 1.0f - t / 0.2f;
        best = std::max(best, near * near * fade * fade);
    }
    return best;
}

} // namespace sandbox::fx
