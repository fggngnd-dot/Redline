#include "CharacterGrime.h"

#include <redline/Parallel.h>

#include <redline/physics/Humanoid.h>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_inverse.hpp>

#include <algorithm>
#include <cmath>

namespace sandbox {

using redline::physics::Bone;

namespace {

float sat(float x) { return std::clamp(x, 0.0f, 1.0f); }
float smooth(float a, float b, float x)
{
    const float t = sat((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
float hash01(uint32_t h)
{
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return float(h & 0xffffffu) / float(0xffffff);
}
// The bind pose is in the base mesh's units (decimetres for MakeHuman bodies);
// the inverse binds scale it to metres. The layout here is worked out in metres.
float unitsToMetres(const redline::SkinnedMeshData& skin)
{
    if (skin.inverseBind.empty())
        return 1.0f;
    const float s = glm::length(glm::vec3(skin.inverseBind[0][0]));
    return s > 1e-6f ? s : 1.0f;
}
glm::vec3 jointOf(const redline::SkinnedMeshData& skin, int bone)
{
    if (bone < 0 || bone >= int(skin.inverseBind.size()))
        return glm::vec3(0.0f);
    return glm::vec3(glm::inverse(skin.inverseBind[size_t(bone)])[3]) * unitsToMetres(skin);
}

// How fast each kind of surface soaks up rain and dries (seconds).
constexpr float kSoak[] = {14.0f, 110.0f, 40.0f, 1.0f, 1.0f};   // Skin, Cloth, Hair, Eye, Other
constexpr float kDry[] = {150.0f, 900.0f, 420.0f, 1.0f, 1.0f};

const glm::vec3 kFreshBlood{0.37f, 0.015f, 0.02f};
const glm::vec3 kDryBlood{0.16f, 0.03f, 0.024f};

} // namespace

void CharacterGrime::bind(const redline::SkinnedMeshData& skin)
{
    const auto& verts = skin.bindPose.vertices;
    const size_t n = verts.size();
    m_kind.assign(n, Other);
    m_height.assign(n, 0.0f);
    m_sweatZone.assign(n, 0.0f);
    m_absorb.assign(n, 1.0f);
    m_rest.resize(n);
    m_wet.assign(n, 0.0f);
    m_dirt.assign(n, 0.0f);
    m_blood.assign(n, 0.0f);
    m_bloodPeak.assign(n, 0.0f);
    m_bloodAge.assign(n, 1e6f);
    m_bruise.assign(n, 0.0f);
    m_red.assign(n, 0.0f);
    m_hole.assign(n, 0.0f);
    m_dirtTint.assign(n, glm::vec3(0.3f, 0.25f, 0.2f));
    m_wounds.clear();
    m_heat = m_sweat = 0.0f;
    if (n == 0)
        return;

    // The body's directions at rest.
    const glm::vec3 pelvis = jointOf(skin, Bone::Pelvis), head = jointOf(skin, Bone::Head);
    const glm::vec3 chest = jointOf(skin, Bone::Chest);
    const glm::vec3 armL = jointOf(skin, Bone::UpperArmL), armR = jointOf(skin, Bone::UpperArmR);
    glm::vec3 up = glm::length(head - pelvis) > 1e-4f ? glm::normalize(head - pelvis) : glm::vec3(0, 1, 0);
    glm::vec3 right = armR - armL;
    right -= up * glm::dot(right, up);
    right = glm::length(right) > 1e-4f ? glm::normalize(right) : glm::vec3(1, 0, 0);
    glm::vec3 fwd = glm::cross(up, right);
    const float unit = unitsToMetres(skin);
    for (size_t i = 0; i < n; ++i)
        m_rest[i] = verts[i].position * unit;
    glm::vec3 eyeSum(0.0f);
    int eyes = 0;
    for (size_t i = 0; i < n; ++i)
        if (int(verts[i].material + 0.5f) == int(redline::Material::Eye))
            eyeSum += m_rest[i], ++eyes;
    const glm::vec3 eyeMid = eyes ? eyeSum / float(eyes) : head + up * 0.1f + fwd * 0.08f;
    if (eyes && glm::dot(eyeMid - head, fwd) < 0.0f)
        fwd = -fwd;
    m_upDir = up;
    m_rightDir = right;

    float lo = 1e9f, hi = -1e9f;
    for (const glm::vec3& r : m_rest) {
        lo = std::min(lo, glm::dot(r, up));
        hi = std::max(hi, glm::dot(r, up));
    }
    const float tall = std::max(hi - lo, 0.5f);
    const float shoulderY = glm::dot((armL + armR) * 0.5f, up);
    const glm::vec3 core = chest + up * (shoulderY - glm::dot(chest, up));
    const float eyeY = glm::dot(eyeMid, up), eyeZ = glm::dot(eyeMid - core, fwd);
    const glm::vec3 pitL = armL - up * 0.075f + right * 0.035f, pitR = armR - up * 0.075f - right * 0.035f;

    for (size_t i = 0; i < n; ++i) {
        const redline::Vertex& v = verts[i];
        const glm::vec3 r = m_rest[i];
        const int m = int(v.material + 0.5f);
        Kind k = Cloth;
        if (m == int(redline::Material::Skin))
            k = Skin;
        else if (m == int(redline::Material::Strands) || m == int(redline::Material::Hair))
            k = Hair;
        else if (m == int(redline::Material::Eye))
            k = Eye;
        else if (m == int(redline::Material::Blood) || m == int(redline::Material::Emissive))
            k = Other;
        m_kind[i] = k;
        const float y = glm::dot(r, up);
        m_height[i] = sat((y - lo) / tall);
        const glm::vec3 d = r - core;
        const float x = glm::dot(d, right), z = glm::dot(d, fwd);
        const float ax = std::abs(x);
        // Where sweat comes through.
        float zone = 0.0f;
        const float pit = std::min(glm::length(r - pitL), glm::length(r - pitR));
        zone = std::max(zone, 1.0f - smooth(0.03f, 0.09f, pit));
        const float torso = smooth(shoulderY - 0.62f, shoulderY - 0.5f, y) * (1.0f - smooth(shoulderY - 0.02f, shoulderY + 0.04f, y));
        if (z > 0.0f) // down the breastbone
            zone = std::max(zone, 0.8f * (1.0f - smooth(0.03f, 0.075f, ax)) * torso * smooth(shoulderY - 0.42f, shoulderY - 0.3f, y));
        else // the spine, wider between the shoulder blades
            zone = std::max(zone, 0.9f * (1.0f - smooth(0.04f, 0.1f, ax)) * torso);
        if (k == Skin) {
            zone = std::max(zone, 0.3f); // a sheen all over when hot
            const bool front = z > eyeZ - 0.04f;
            if (y > eyeY + 0.012f && y < eyeY + 0.075f && front)
                zone = std::max(zone, 1.0f); // forehead
            if (y > eyeY - 0.01f && y < eyeY + 0.06f && ax > 0.05f && z > eyeZ - 0.07f)
                zone = std::max(zone, 0.75f); // temples
            if (y > eyeY - 0.08f && y < eyeY - 0.05f && ax < 0.028f && front)
                zone = std::max(zone, 0.7f); // upper lip
            if (y > eyeY - 0.055f && y < eyeY - 0.005f && ax < 0.018f && z > eyeZ)
                zone = std::max(zone, 0.6f); // nose
            if (y > shoulderY - 0.01f && y < eyeY - 0.1f)
                zone = std::max(zone, 0.65f); // neck
        } else if (k == Hair) {
            zone = y < eyeY + 0.11f ? 0.55f : 0.2f; // damp at the hairline and the sides
        } else if (k == Cloth) {
            if (m_height[i] < 0.075f)
                m_absorb[i] = 0.5f; // shoes: leather and rubber barely darken
            zone *= 0.85f;
        } else {
            zone = 0.0f;
        }
        m_sweatZone[i] = zone;
    }

    // Cloth: which vertices touch (water creeps through the weave).
    m_neighbours.assign(n, {});
    const auto& idx = skin.bindPose.indices;
    for (size_t t = 0; t + 2 < idx.size(); t += 3) {
        const uint32_t a = idx[t], b = idx[t + 1], c = idx[t + 2];
        if (a >= n || b >= n || c >= n || m_kind[a] != Cloth || m_kind[b] != Cloth || m_kind[c] != Cloth)
            continue;
        const uint32_t tri[3] = {a, b, c};
        for (int e = 0; e < 3; ++e) {
            auto& list = m_neighbours[tri[e]];
            for (int f = 1; f <= 2; ++f) {
                const uint32_t o = tri[(e + f) % 3];
                if (list.size() < 8 && std::find(list.begin(), list.end(), o) == list.end())
                    list.push_back(o);
            }
        }
    }
}

void CharacterGrime::wick(float dt)
{
    // Water (and sweat already in it) spreads out through the cloth.
    const size_t n = m_wet.size();
    std::vector<float> next(m_wet);
    const float k = std::min(1.0f, dt * 0.35f);
    redline::parallelFor(n, 2048, [&](size_t first, size_t last, size_t) {
        for (size_t i = first; i < last; ++i) {
            const auto& nb = m_neighbours[i];
            if (nb.empty())
                continue;
            float s = 0.0f;
            for (uint32_t o : nb)
                s += m_wet[o];
            const float avg = s / float(nb.size());
            // Wet cloth pulls water from wetter cloth (never pushes it uphill: a little bias down).
            next[i] = m_wet[i] + (avg - m_wet[i]) * k;
        }
    });
    m_wet.swap(next);
}

void CharacterGrime::step(const GrimeInputs& in, const std::vector<redline::Vertex>& skinned, const glm::vec3& anchor)
{
    const size_t n = m_kind.size();
    if (n == 0 || in.dt <= 0.0f)
        return;
    const float dt = in.dt;

    // Body heat and sweat.
    const float hot = (in.temperature - 24.0f) / 12.0f;
    const float targetHeat = sat(in.effort + hot + in.sun * 0.15f);
    m_heat += (targetHeat - m_heat) * std::min(1.0f, dt / (targetHeat > m_heat ? 55.0f : 140.0f));
    float targetSweat = smooth(0.35f, 0.85f, m_heat);
    if (in.temperature < 5.0f)
        targetSweat *= 0.5f;
    m_sweat += (targetSweat - m_sweat) * std::min(1.0f, dt / (targetSweat > m_sweat ? 22.0f : 160.0f));

    // Posed: the skinned body, or its first part (the light body, BodyLod.h: only those are stepped;
    // the rest take their grime from them when the full body is drawn again, inherit()).
    const bool posed = !skinned.empty();
    const size_t live = posed ? std::min(n, skinned.size()) : n;
    const glm::vec3 fall = glm::normalize(glm::vec3(in.wind.x / 9.0f, -1.0f, in.wind.z / 9.0f));
    const float rain = std::max(in.rainRate, 0.0f);
    const float wind = glm::length(in.wind);
    float dryRate = std::clamp(0.3f + (in.temperature - 5.0f) / 15.0f, 0.08f, 2.5f) * (1.0f + 0.12f * wind) * (1.0f + in.sun);
    // Every vertex on its own (it only touches its own entries): in pieces on the worker pool.
    // Its vertices a slice at a time (setSlices): each slice steps by the time since its last turn.
    // Wetting, drying and dirt change over seconds, so a few frames' wait is never seen.
    const size_t slices = size_t(std::clamp(m_slices, 1, int(m_sliceDt.size())));
    for (size_t k = 0; k < slices; ++k)
        m_sliceDt[k] += dt;
    const size_t slice = m_slice++ % slices;
    const float vdt = m_sliceDt[slice];
    m_sliceDt[slice] = 0.0f;
    const size_t from = live * slice / slices, to = live * (slice + 1) / slices;
    redline::parallelFor(to - from, 2048, [&](size_t first, size_t last, size_t) {
        first += from;
        last += from;
        for (size_t i = first; i < last; ++i) {
            const Kind k = Kind(m_kind[i]);
            if (k == Eye || k == Other)
                continue;
            float exposure = 0.0f;
            float y = 1e9f;
            if (posed) {
                const redline::Vertex& v = skinned[i];
                y = v.position.y + anchor.y;
                const float facing = sat(-glm::dot(v.normal, fall) * 1.15f);
                exposure = facing;
                if (m_height[i] < 0.16f && in.groundWet > 0.1f) // splashes off the ground
                    exposure = std::max(exposure, 0.3f * (1.0f - m_height[i] / 0.16f) * in.groundWet);
            } else {
                exposure = 0.0f; // in a car or hiding: dry
            }
            float& w = m_wet[i];
            // Rain soaks in.
            if (rain > 0.0f && exposure > 0.0f)
                w = std::min(1.0f, w + vdt * (rain / 6.0f) * exposure / kSoak[k]);
            // In the water: soaked to the waterline, rinsed off.
            const bool under = posed && y < in.waterLevel;
            if (under) {
                w = 1.0f;
                m_dirt[i] *= std::exp(-vdt / 4.0f);
                if (k == Skin || k == Hair)
                    m_blood[i] *= std::exp(-vdt / 6.0f);
                else
                    m_blood[i] = std::max(m_blood[i] * std::exp(-vdt / 25.0f), m_bloodPeak[i] * 0.35f);
            } else {
                // Drying (not while the rain keeps it topped up).
                const float shelter = 1.0f - std::min(1.0f, rain * exposure);
                w = std::max(0.0f, w - vdt * dryRate * shelter / kDry[k]);
                // Rain rinses skin.
                if (rain > 0.0f && exposure > 0.0f && (k == Skin || k == Hair)) {
                    const float rinse = std::exp(-vdt * rain / 8.0f * exposure / 90.0f);
                    m_dirt[i] *= rinse;
                    m_blood[i] *= rinse;
                }
            }
            // The ground: lying on it, or splashing through it.
            if (posed && in.groundY > -1e8f) {
                const float above = y - in.groundY;
                float pick = 0.0f;
                if (in.lying)
                    pick = (1.0f - smooth(0.02f, 0.08f, above)) * vdt * 2.5f;
                if (m_height[i] < 0.13f && in.speed > 0.5f)
                    pick = std::max(pick, vdt * in.speed * 0.0025f * (1.0f - m_height[i] / 0.13f) * (0.3f + in.groundWet));
                const float amount = pick * in.groundDirt * (0.6f + 0.8f * in.groundWet);
                if (amount > 0.0f) {
                    const glm::vec3 tint = glm::mix(in.groundTint, in.groundTint * 0.55f + glm::vec3(0.02f, 0.015f, 0.01f), in.groundWet);
                    const float d0 = m_dirt[i];
                    const float add = std::min(amount, (in.lying ? 0.95f : 0.6f) - d0);
                    if (add > 0.0f) {
                        m_dirt[i] = d0 + add;
                        m_dirtTint[i] = glm::mix(m_dirtTint[i], tint, add / std::max(m_dirt[i], 1e-4f));
                    }
                    if (in.lying && in.groundWet > 0.0f)
                        w = std::max(w, (1.0f - smooth(0.02f, 0.08f, above)) * in.groundWet * 0.8f);
                }
            }
            m_bloodAge[i] += vdt;
        }
    });
    m_wickTimer += dt;
    if (m_wickTimer > 0.25f) {
        wick(m_wickTimer);
        m_wickTimer = 0.0f;
    }

    // Wounds: blood spreads out and runs down while they bleed.
    for (Wound& wd : m_wounds) {
        wd.age += dt;
        if (in.bleeding && wd.bullet)
            wd.target = std::min(1.0f, wd.target + dt * 0.006f);
        const float before = wd.amount;
        const float speed = wd.bullet ? 0.035f : 0.4f;
        wd.amount = std::min(wd.target, wd.amount + dt * speed);
        const bool spreading = wd.amount > before + 1e-6f;
        for (size_t j = 0; j < wd.vertex.size(); ++j) {
            const uint32_t i = wd.vertex[j];
            const float reach = wd.reach[j];
            if (wd.bullet || wd.severity > 0.6f) {
                const float b = sat((wd.amount - reach) / 0.12f);
                if (spreading && b > m_blood[i] + 0.01f) {
                    m_blood[i] = b;
                    m_bloodAge[i] = 0.0f;
                }
                m_bloodPeak[i] = std::max(m_bloodPeak[i], m_blood[i]);
            }
            if (!wd.bullet && m_kind[i] == Skin) {
                // A blow: red at once, a bruise coming up over a couple of minutes, fading over half an hour.
                const float s = wd.severity * (1.0f - reach);
                m_red[i] = std::max(m_red[i] * std::exp(-dt / 90.0f), s * std::exp(-wd.age / 90.0f));
                const float bruise = s * smooth(20.0f, 150.0f, wd.age) * (1.0f - smooth(600.0f, 1800.0f, wd.age));
                m_bruise[i] = std::max(m_bruise[i] * std::exp(-dt / 900.0f), bruise);
            }
        }
    }
    m_wounds.erase(std::remove_if(m_wounds.begin(), m_wounds.end(), [](const Wound& w) { return w.age > 1800.0f; }),
                   m_wounds.end());
}

void CharacterGrime::hit(const glm::vec3& worldPoint, float severity, bool bullet, const std::vector<redline::Vertex>& skinned,
                         const glm::vec3& anchor)
{
    const size_t n = m_kind.size();
    if (n == 0 || skinned.empty() || skinned.size() > n)
        return;
    // The nearest surface to the hit (a jacket before the skin under it), of the vertices posed.
    const glm::vec3 p = worldPoint - anchor;
    size_t best = n;
    float bestD = 0.25f * 0.25f;
    for (size_t i = 0; i < skinned.size(); ++i) {
        if (m_kind[i] == Eye || m_kind[i] == Other || m_kind[i] == Hair)
            continue;
        const glm::vec3 d = skinned[i].position - p;
        const float dd = glm::dot(d, d);
        if (dd < bestD)
            bestD = dd, best = i;
    }
    if (best == n)
        return;
    if (m_wounds.size() >= 16)
        m_wounds.erase(m_wounds.begin());
    Wound w;
    w.bullet = bullet;
    w.severity = sat(severity);
    w.target = bullet ? 0.35f + 0.25f * w.severity : 0.6f;
    const glm::vec3 c = m_rest[best];
    const float radius = bullet ? 0.13f + 0.06f * w.severity : 0.045f + 0.03f * w.severity;
    const glm::vec3 fwd = glm::cross(m_upDir, m_rightDir);
    for (size_t i = 0; i < n; ++i) {
        if (m_kind[i] == Eye || m_kind[i] == Other)
            continue;
        const glm::vec3 d = m_rest[i] - c;
        if (glm::dot(d, d) > 0.4f * 0.4f)
            continue;
        const float upAlong = glm::dot(d, m_upDir);
        const glm::vec3 lat = d - m_upDir * upAlong;
        float lateral = glm::length(lat);
        float e;
        if (bullet && upAlong < -0.02f) {
            // Running down in rivulets: narrow channels, some reaching further.
            const float across = glm::dot(lat, m_rightDir) + glm::dot(lat, fwd) * 0.7f;
            const float lane = hash01(uint32_t(int(std::floor(across / 0.011f)) + 7919) * 2654435761u);
            const float narrow = 1.0f + 3.5f * smooth(0.02f, 0.12f, -upAlong) * (1.0f - lane);
            e = std::sqrt(lateral * lateral * narrow * narrow + (upAlong * 0.32f) * (upAlong * 0.32f));
        } else {
            e = std::sqrt(lateral * lateral + (upAlong * 1.5f) * (upAlong * 1.5f));
        }
        // Cloth soaks a bit wider than skin.
        if (m_kind[i] == Cloth)
            e *= 0.85f;
        const float reach = e / radius;
        if (reach >= 1.0f)
            continue;
        w.vertex.push_back(uint32_t(i));
        w.reach.push_back(reach);
        if (bullet && e < 0.012f)
            m_hole[i] = std::max(m_hole[i], 1.0f - e / 0.012f);
    }
    if (!bullet && severity > 0.6f)
        w.target = 0.18f; // a hard punch: a split lip, a cut brow
    m_wounds.push_back(std::move(w));
}

float CharacterGrime::shownWet(size_t i) const
{
    if (i >= m_kind.size())
        return 0.0f;
    const Kind k = Kind(m_kind[i]);
    const float fresh = m_blood[i] * (1.0f - smooth(40.0f, 300.0f, m_bloodAge[i]));
    switch (k) {
    case Skin: return std::max({m_wet[i], m_sweat * m_sweatZone[i] * 0.9f, fresh * 0.9f, m_hole[i] * 0.8f});
    case Cloth: return std::max({m_wet[i], m_sweat * m_sweatZone[i] * 0.6f, fresh * 0.8f}) * m_absorb[i];
    case Hair: return std::max(m_wet[i], m_sweat * m_sweatZone[i] * 0.6f);
    default: return 0.0f;
    }
}

void CharacterGrime::paint(std::vector<redline::Vertex>& vertices) const
{
    const size_t n = std::min(vertices.size(), m_kind.size());
    redline::parallelFor(n, 2048, [&](size_t first, size_t last, size_t) {
        for (size_t i = first; i < last; ++i) {
            redline::Vertex& v = vertices[i];
            const Kind k = Kind(m_kind[i]);
            if (k == Other)
                continue;
            if (k == Eye) {
                v.material = redline::withOwnWetness(v.material, 0.0f);
                continue;
            }
            glm::vec3 c = v.color;
            if (m_dirt[i] > 0.002f) {
                // Dirt sits on top: on pale things it shows as its own colour, on dark ones as dust.
                const float a = m_dirt[i] * (k == Hair ? 0.35f : 0.8f);
                c = glm::mix(c, m_dirtTint[i] * (k == Skin ? 1.15f : 1.0f), a);
            }
            if (m_red[i] > 0.002f)
                c = glm::mix(c, c * glm::vec3(1.18f, 0.78f, 0.78f), m_red[i] * 0.8f);
            if (m_bruise[i] > 0.002f)
                c = glm::mix(c, c * glm::vec3(0.55f, 0.36f, 0.6f), m_bruise[i] * 0.75f);
            if (m_blood[i] > 0.002f) {
                const float fresh = 1.0f - smooth(40.0f, 300.0f, m_bloodAge[i]);
                const glm::vec3 col = glm::mix(kDryBlood, kFreshBlood, fresh);
                c = glm::mix(c, col, m_blood[i] * (k == Hair ? 0.7f : 0.93f));
            }
            if (m_hole[i] > 0.002f)
                c = glm::mix(c, glm::vec3(0.06f, 0.0f, 0.005f), m_hole[i]);
            v.color = c;
            v.material = redline::withOwnWetness(v.material, shownWet(i));
        }
    });
}

void CharacterGrime::inherit(const std::vector<uint32_t>& nearest, size_t from)
{
    const size_t n = std::min(m_kind.size(), nearest.size());
    for (size_t i = from; i < n; ++i) {
        const uint32_t j = nearest[i];
        if (j >= from)
            continue;
        m_wet[i] = m_wet[j];
        m_dirt[i] = m_dirt[j];
        m_dirtTint[i] = m_dirtTint[j];
        m_blood[i] = std::max(m_blood[i], m_blood[j]);
        m_bloodPeak[i] = std::max(m_bloodPeak[i], m_bloodPeak[j]);
        m_bloodAge[i] = m_bloodAge[j];
        m_bruise[i] = std::max(m_bruise[i], m_bruise[j]);
        m_red[i] = std::max(m_red[i], m_red[j]);
    }
}

void CharacterGrime::clean()
{
    std::fill(m_wet.begin(), m_wet.end(), 0.0f);
    std::fill(m_dirt.begin(), m_dirt.end(), 0.0f);
    std::fill(m_blood.begin(), m_blood.end(), 0.0f);
    std::fill(m_bloodPeak.begin(), m_bloodPeak.end(), 0.0f);
    std::fill(m_bruise.begin(), m_bruise.end(), 0.0f);
    std::fill(m_red.begin(), m_red.end(), 0.0f);
    std::fill(m_hole.begin(), m_hole.end(), 0.0f);
    m_wounds.clear();
    m_heat = m_sweat = 0.0f;
}

void CharacterGrime::force(float wet, float sweat, float dirt, const glm::vec3& dirtTint)
{
    for (size_t i = 0; i < m_kind.size(); ++i) {
        m_wet[i] = std::max(m_wet[i], wet);
        if (dirt > 0.0f) {
            // Where dirt really gathers: low down, on the knees, the elbows and the back.
            const float h = m_height[i];
            const float lane = 0.5f + 0.5f * hash01(uint32_t(i) * 2246822519u);
            const float d = dirt * std::max({1.0f - smooth(0.02f, 0.3f, h), 0.55f * lane}) ;
            m_dirt[i] = std::max(m_dirt[i], d);
            m_dirtTint[i] = dirtTint;
        }
    }
    m_sweat = std::max(m_sweat, sweat);
    m_heat = std::max(m_heat, sweat);
}

float CharacterGrime::meanWet(Kind k) const
{
    double s = 0.0;
    size_t c = 0;
    for (size_t i = 0; i < m_kind.size(); ++i)
        if (m_kind[i] == k)
            s += shownWet(i), ++c;
    return c ? float(s / double(c)) : 0.0f;
}

float CharacterGrime::meanDirt(Kind k) const
{
    double s = 0.0;
    size_t c = 0;
    for (size_t i = 0; i < m_kind.size(); ++i)
        if (m_kind[i] == k)
            s += m_dirt[i], ++c;
    return c ? float(s / double(c)) : 0.0f;
}

float CharacterGrime::meanBlood(Kind k) const
{
    double s = 0.0;
    size_t c = 0;
    for (size_t i = 0; i < m_kind.size(); ++i)
        if (m_kind[i] == k)
            s += m_blood[i], ++c;
    return c ? float(s / double(c)) : 0.0f;
}

} // namespace sandbox
