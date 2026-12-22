// The physical sky (redline/Atmosphere.h): Hillaire 2020 / Bruneton 2008
// tables, computed on the CPU. See the header for what each table holds.
#include "redline/Atmosphere.h"

#include <glm/geometric.hpp>
#include <glm/common.hpp>
#include <glm/exponential.hpp>

#include <algorithm>
#include <cmath>

namespace redline::atmosphere {

namespace {
constexpr float kPi = 3.14159265358979f;

float clamp01(float x) { return std::min(std::max(x, 0.0f), 1.0f); }

float rayleighPhase(float c) { return 3.0f / (16.0f * kPi) * (1.0f + c * c); }

// Cornette-Shanks: Henyey-Greenstein with Rayleigh's (1 + c^2) shape.
float miePhase(float g, float c)
{
    const float k = 3.0f / (8.0f * kPi) * (1.0f - g * g) / (2.0f + g * g);
    return k * (1.0f + c * c) / std::pow(std::max(1.0f + g * g - 2.0f * g * c, 1e-4f), 1.5f);
}

glm::vec3 expv(const glm::vec3& v) { return {std::exp(v.x), std::exp(v.y), std::exp(v.z)}; }

// Bilinear lookup in an RGBA float table.
glm::vec3 sample(const std::vector<float>& t, int w, int h, float u, float v)
{
    const float x = clamp01(u) * float(w - 1), y = clamp01(v) * float(h - 1);
    const int x0 = int(x), y0 = int(y);
    const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
    const float fx = x - float(x0), fy = y - float(y0);
    auto at = [&](int xi, int yi) {
        const float* p = &t[(size_t(yi) * size_t(w) + size_t(xi)) * 4];
        return glm::vec3(p[0], p[1], p[2]);
    };
    return glm::mix(glm::mix(at(x0, y0), at(x1, y0), fx), glm::mix(at(x0, y1), at(x1, y1), fx), fy);
}
} // namespace

float rayToSphere(float r, float mu, float R)
{
    const float disc = r * r * (mu * mu - 1.0f) + R * R;
    if (disc < 0.0f)
        return -1.0f;
    const float s = std::sqrt(disc);
    const float t1 = -r * mu + s;
    return t1 >= 0.0f ? t1 : -1.0f;
}

// Distance to the ground along (r, mu), or -1 if the ray misses it.
static float rayToGround(float r, float mu, float R)
{
    const float disc = r * r * (mu * mu - 1.0f) + R * R;
    if (disc < 0.0f || mu >= 0.0f)
        return -1.0f;
    const float t = -r * mu - std::sqrt(disc);
    return t >= 0.0f ? t : -1.0f;
}

Params Params::weathered(float haze, float murk) const
{
    Params p = *this;
    haze = std::max(haze, 0.0f);
    murk = std::max(murk, 0.0f);
    // Murk is low, dense droplets: more Mie, held closer to the ground.
    p.mieScattering = mieScattering * haze + murk * 30e-6f;
    p.mieExtinction = mieExtinction * haze + murk * 33e-6f;
    p.mieScale = mieScale / (1.0f + 2.0f * murk);
    return p;
}

Model::Medium Model::mediumAt(float altitude) const
{
    const float h = std::max(altitude, 0.0f);
    const float rd = std::exp(-h / m_p.rayleighScale);
    const float md = std::exp(-h / m_p.mieScale);
    const float od = std::max(0.0f, 1.0f - std::abs(h - m_p.ozoneCenter) / (0.5f * m_p.ozoneWidth));
    Medium m;
    m.rayleighScattering = m_p.rayleighScattering * rd;
    m.mieScattering = m_p.mieScattering * md;
    m.scattering = m.rayleighScattering + glm::vec3(m.mieScattering);
    m.extinction = m.rayleighScattering + glm::vec3(m_p.mieExtinction * md) + m_p.ozoneAbsorption * od;
    return m;
}

glm::vec3 Model::lookupTrans(float r, float mu) const
{
    const float G = m_p.groundRadius, T = m_p.topRadius;
    const float H = std::sqrt(T * T - G * G);
    const float rho = std::sqrt(std::max(r * r - G * G, 0.0f));
    const float d = std::max(rayToSphere(r, mu, T), 0.0f);
    const float dMin = T - r, dMax = rho + H;
    const float xMu = dMax > dMin ? (d - dMin) / (dMax - dMin) : 0.0f;
    const float xR = rho / H;
    return sample(m_trans, kTransW, kTransH, xMu, xR);
}

glm::vec3 Model::lookupMs(float r, float muSun) const
{
    const float u = muSun * 0.5f + 0.5f;
    const float v = (r - m_p.groundRadius) / (m_p.topRadius - m_p.groundRadius);
    return sample(m_ms, kMsSize, kMsSize, u, v);
}

void Model::build(const Params& params)
{
    m_p = params;
    const float G = m_p.groundRadius, T = m_p.topRadius;
    const float H = std::sqrt(T * T - G * G);

    // Transmittance: optical depth to the top of the air, 40 steps.
    m_trans.assign(size_t(kTransW) * kTransH * 4, 1.0f);
    for (int y = 0; y < kTransH; ++y) {
        const float xR = (float(y) + 0.0f) / float(kTransH - 1);
        const float rho = H * xR;
        const float r = std::sqrt(rho * rho + G * G);
        for (int x = 0; x < kTransW; ++x) {
            const float xMu = float(x) / float(kTransW - 1);
            const float dMin = T - r, dMax = rho + H;
            const float d = dMin + xMu * (dMax - dMin);
            const float mu = d <= 0.0f ? 1.0f : std::clamp((H * H - rho * rho - d * d) / (2.0f * r * d), -1.0f, 1.0f);
            const int steps = 40;
            const float dt = d / float(steps);
            glm::vec3 depth(0.0f);
            for (int i = 0; i < steps; ++i) {
                const float t = (float(i) + 0.5f) * dt;
                const float ri = std::sqrt(r * r + t * t + 2.0f * r * mu * t);
                depth += mediumAt(ri - G).extinction * dt;
            }
            const glm::vec3 tr = expv(-depth);
            float* p = &m_trans[(size_t(y) * kTransW + size_t(x)) * 4];
            p[0] = tr.x; p[1] = tr.y; p[2] = tr.z; p[3] = 1.0f;
        }
    }

    // Multiple scattering (Hillaire 2020, section 5.5): from each height and
    // sun angle, gather second-order light over the sphere with an isotropic
    // phase, and the fraction f_ms re-scattered; Psi = L2 / (1 - f_ms).
    m_ms.assign(size_t(kMsSize) * kMsSize * 4, 0.0f);
    const int dirsSqrt = 8, steps = 20;
    for (int y = 0; y < kMsSize; ++y) {
        const float h = (float(y) + 0.5f) / float(kMsSize) * (T - G);
        const float r = G + h;
        for (int x = 0; x < kMsSize; ++x) {
            const float muSun = (float(x) + 0.5f) / float(kMsSize) * 2.0f - 1.0f;
            const glm::vec3 sunDir(std::sqrt(std::max(1.0f - muSun * muSun, 0.0f)), muSun, 0.0f);
            const glm::vec3 pos(0.0f, r, 0.0f);
            glm::vec3 L2(0.0f), fms(0.0f);
            for (int j = 0; j < dirsSqrt; ++j)
                for (int i = 0; i < dirsSqrt; ++i) {
                    // Uniform directions over the sphere.
                    const float cosT = 1.0f - 2.0f * (float(j) + 0.5f) / float(dirsSqrt);
                    const float phi = 2.0f * kPi * (float(i) + 0.5f) / float(dirsSqrt);
                    const float sinT = std::sqrt(std::max(1.0f - cosT * cosT, 0.0f));
                    const glm::vec3 dir(sinT * std::cos(phi), cosT, sinT * std::sin(phi));
                    const float mu = cosT;
                    const float tg = rayToGround(r, mu, G);
                    const float tMax = tg > 0.0f ? tg : std::max(rayToSphere(r, mu, T), 0.0f);
                    const float dt = tMax / float(steps);
                    glm::vec3 tr(1.0f), L(0.0f), f(0.0f);
                    const float iso = 1.0f / (4.0f * kPi);
                    for (int s = 0; s < steps; ++s) {
                        const float t = (float(s) + 0.5f) * dt;
                        const glm::vec3 p = pos + dir * t;
                        const float ri = glm::length(p);
                        const glm::vec3 up = p / ri;
                        const float muS = glm::dot(up, sunDir);
                        const Medium m = mediumAt(ri - G);
                        const glm::vec3 sunT = rayToGround(ri, muS, G) > 0.0f ? glm::vec3(0.0f) : lookupTrans(ri, muS);
                        const glm::vec3 stepT = expv(-m.extinction * dt);
                        const glm::vec3 ext = glm::max(m.extinction, glm::vec3(1e-12f));
                        const glm::vec3 S = m.scattering * iso * sunT;
                        L += tr * (S - S * stepT) / ext;
                        f += tr * (m.scattering - m.scattering * stepT) / ext;
                        tr *= stepT;
                    }
                    if (tg > 0.0f) { // the ground lit by the sun, seen at the end of the ray
                        const glm::vec3 p = pos + dir * tg;
                        const glm::vec3 up = glm::normalize(p);
                        const float muS = glm::dot(up, sunDir);
                        const glm::vec3 sunT = lookupTrans(G, muS);
                        L += tr * sunT * std::max(muS, 0.0f) * m_p.groundAlbedo / kPi;
                    }
                    L2 += L;
                    fms += f * iso;
                }
            const float n = float(dirsSqrt * dirsSqrt);
            // Each direction covers 4 pi / n of the sphere.
            L2 *= 4.0f * kPi / n;
            fms *= 4.0f * kPi / n;
            const glm::vec3 psi = L2 / (glm::vec3(1.0f) - glm::min(fms, glm::vec3(0.99f)));
            float* q = &m_ms[(size_t(y) * kMsSize + size_t(x)) * 4];
            q[0] = psi.x; q[1] = psi.y; q[2] = psi.z; q[3] = 1.0f;
        }
    }
}

glm::vec3 Model::transmittance(float altitude, float cosZenith) const
{
    const float r = m_p.groundRadius + std::max(altitude, 1.0f);
    if (rayToGround(r, cosZenith, m_p.groundRadius) > 0.0f)
        return glm::vec3(0.0f);
    return lookupTrans(r, cosZenith);
}

glm::vec3 Model::integrate(const glm::vec3& pos, const glm::vec3& dir, const glm::vec3& sunDir, float tMax, int steps,
                           glm::vec3& transmittance, bool withMs) const
{
    const float G = m_p.groundRadius;
    const float c = glm::dot(dir, sunDir);
    const float pR = rayleighPhase(c), pM = miePhase(m_p.mieG, c);
    glm::vec3 tr(1.0f), L(0.0f);
    float tPrev = 0.0f;
    for (int s = 0; s < steps; ++s) {
        // Steps grow with distance (finer near the camera).
        const float a = (float(s) + 0.3f) / float(steps);
        const float t = tMax * a * a;
        const float tNext = tMax * ((float(s) + 1.0f) / float(steps)) * ((float(s) + 1.0f) / float(steps));
        const float dt = tNext - tPrev;
        tPrev = tNext;
        const glm::vec3 p = pos + dir * t;
        const float ri = glm::length(p);
        const glm::vec3 up = p / ri;
        const float muS = glm::dot(up, sunDir);
        const Medium m = mediumAt(ri - G);
        const glm::vec3 sunT = rayToGround(ri, muS, G) > 0.0f ? glm::vec3(0.0f) : lookupTrans(ri, muS);
        glm::vec3 S = sunT * (m.rayleighScattering * pR + glm::vec3(m.mieScattering * pM));
        if (withMs)
            S += lookupMs(ri, muS) * m.scattering;
        const glm::vec3 stepT = expv(-m.extinction * dt);
        const glm::vec3 ext = glm::max(m.extinction, glm::vec3(1e-12f));
        L += tr * (S - S * stepT) / ext;
        tr *= stepT;
    }
    transmittance = tr;
    return L;
}

glm::vec3 Model::skyRadiance(const glm::vec3& dir, const glm::vec3& sunDir, float altitude, int steps) const
{
    const float G = m_p.groundRadius, T = m_p.topRadius;
    const float r = G + std::clamp(altitude, 1.0f, T - G - 1.0f);
    const glm::vec3 pos(0.0f, r, 0.0f);
    const float mu = dir.y;
    const float tg = rayToGround(r, mu, G);
    const float tMax = tg > 0.0f ? tg : std::max(rayToSphere(r, mu, T), 0.0f);
    glm::vec3 tr;
    return integrate(pos, dir, sunDir, tMax, steps, tr, true);
}

glm::vec4 Model::aerial(const glm::vec3& dir, const glm::vec3& sunDir, float altitude, float distance, int steps) const
{
    const float G = m_p.groundRadius, T = m_p.topRadius;
    const float r = G + std::clamp(altitude, 1.0f, T - G - 1.0f);
    const glm::vec3 pos(0.0f, r, 0.0f);
    const float tg = rayToGround(r, dir.y, G);
    const float tMax = tg > 0.0f ? std::min(distance, tg) : distance;
    glm::vec3 tr;
    const glm::vec3 L = integrate(pos, dir, sunDir, tMax, steps, tr, true);
    return {L, (tr.x + tr.y + tr.z) / 3.0f};
}

glm::vec3 Model::skyIrradianceUp(const glm::vec3& sunDir, float altitude) const
{
    glm::vec3 E(0.0f);
    const int n = 8, m = 16;
    for (int j = 0; j < n; ++j) {
        // Cosine-weighted: sin^2 theta uniform.
        const float s2 = (float(j) + 0.5f) / float(n);
        const float sinT = std::sqrt(s2), cosT = std::sqrt(1.0f - s2);
        for (int i = 0; i < m; ++i) {
            const float phi = 2.0f * kPi * (float(i) + 0.5f) / float(m);
            E += skyRadiance({sinT * std::cos(phi), cosT, sinT * std::sin(phi)}, sunDir, altitude, 12);
        }
    }
    return E * (kPi / float(n * m));
}

float Model::skyViewV(float elevation)
{
    const float l = std::clamp(elevation / (0.5f * kPi), -1.0f, 1.0f);
    return 0.5f + 0.5f * (l < 0.0f ? -std::sqrt(-l) : std::sqrt(l));
}

float Model::skyViewElevation(float v)
{
    const float x = v * 2.0f - 1.0f;
    return (x < 0.0f ? -x * x : x * x) * 0.5f * kPi;
}

void Model::buildSkyView(const glm::vec3& sunDir, float altitude, std::vector<float>& out) const
{
    out.assign(size_t(kSkyW) * kSkyH * 4, 1.0f);
    // The sun at azimuth 0: x toward it, z to the side.
    const float sunEl = std::asin(std::clamp(sunDir.y, -1.0f, 1.0f));
    const glm::vec3 sun(std::cos(sunEl), std::sin(sunEl), 0.0f);
    for (int y = 0; y < kSkyH; ++y) {
        const float el = skyViewElevation((float(y) + 0.5f) / float(kSkyH));
        for (int x = 0; x < kSkyW; ++x) {
            const float az = (float(x) + 0.5f) / float(kSkyW) * kPi;
            const glm::vec3 dir(std::cos(el) * std::cos(az), std::sin(el), std::cos(el) * std::sin(az));
            const glm::vec3 L = skyRadiance(dir, sun, altitude, 30);
            float* p = &out[(size_t(y) * kSkyW + size_t(x)) * 4];
            p[0] = L.x; p[1] = L.y; p[2] = L.z;
        }
    }
}

void Model::buildAerial(const glm::vec3& sunDir, float altitude, std::vector<float>& out) const
{
    const int W = kApSize * kApSize;
    out.assign(size_t(W) * kApSize * 4, 1.0f);
    const float G = m_p.groundRadius, T = m_p.topRadius;
    const float r = G + std::clamp(altitude, 1.0f, T - G - 1.0f);
    const glm::vec3 pos(0.0f, r, 0.0f);
    const float sunEl = std::asin(std::clamp(sunDir.y, -1.0f, 1.0f));
    const glm::vec3 sun(std::cos(sunEl), std::sin(sunEl), 0.0f);
    const float pi = kPi;
    for (int v = 0; v < kApSize; ++v) {
        const float el = ((float(v) + 0.5f) / float(kApSize) - 0.5f) * pi;
        for (int u = 0; u < kApSize; ++u) {
            const float az = (float(u) + 0.5f) / float(kApSize) * pi;
            const glm::vec3 dir(std::cos(el) * std::cos(az), std::sin(el), std::cos(el) * std::sin(az));
            const float c = glm::dot(dir, sun);
            const float pR = rayleighPhase(c), pM = miePhase(m_p.mieG, c);
            const float tg = rayToGround(r, dir.y, G);
            glm::vec3 tr(1.0f), L(0.0f);
            float t0 = 0.0f;
            for (int s = 0; s < kApSize; ++s) {
                const float f = (float(s) + 1.0f) / float(kApSize);
                float t1 = kApRange * f * f;
                if (tg > 0.0f)
                    t1 = std::min(t1, tg);
                const int sub = 4;
                const float dt = std::max(t1 - t0, 0.0f) / float(sub);
                for (int k = 0; k < sub && dt > 0.0f; ++k) {
                    const glm::vec3 p = pos + dir * (t0 + (float(k) + 0.5f) * dt);
                    const float ri = glm::length(p);
                    const glm::vec3 up = p / ri;
                    const float muS = glm::dot(up, sun);
                    const Medium m = mediumAt(ri - G);
                    const glm::vec3 sunT = rayToGround(ri, muS, G) > 0.0f ? glm::vec3(0.0f) : lookupTrans(ri, muS);
                    const glm::vec3 S = sunT * (m.rayleighScattering * pR + glm::vec3(m.mieScattering * pM))
                                      + lookupMs(ri, muS) * m.scattering;
                    const glm::vec3 stepT = expv(-m.extinction * dt);
                    const glm::vec3 ext = glm::max(m.extinction, glm::vec3(1e-12f));
                    L += tr * (S - S * stepT) / ext;
                    tr *= stepT;
                }
                t0 = std::max(t0, t1);
                float* p = &out[(size_t(v) * W + size_t(s) * kApSize + size_t(u)) * 4];
                p[0] = L.x; p[1] = L.y; p[2] = L.z;
                p[3] = (tr.x + tr.y + tr.z) / 3.0f;
            }
        }
    }
}

} // namespace redline::atmosphere

namespace redline::atmosphere {

SkyColours skyColours(const glm::vec3& sunDirIn)
{
    static const Model model = [] {
        Model m;
        m.build(Params::earth());
        return m;
    }();
    const glm::vec3 sunDir = glm::normalize(sunDirIn);
    const float altitude = 2.0f;
    SkyColours c;
    c.sun = model.transmittance(altitude, sunDir.y);
    c.zenith = model.skyRadiance(glm::vec3(0.0f, 1.0f, 0.0f), sunDir, altitude, 24);
    // The horizon 3 degrees up, at six azimuths from toward the sun to away.
    const float el = 0.0524f, ce = std::cos(el), se = std::sin(el);
    const float sunAz = std::atan2(sunDir.z, sunDir.x);
    // Weighted by brightness, as the eye takes in the horizon: the bright,
    // warm band toward the sun counts for more than the dim side away from it.
    glm::vec3 sum(0.0f);
    float weight = 0.0f;
    for (int k = 0; k < 6; ++k) {
        const float az = sunAz + 3.14159265f * float(k) / 5.0f;
        const glm::vec3 r = model.skyRadiance(glm::vec3(ce * std::cos(az), se, ce * std::sin(az)), sunDir, altitude, 24);
        const float l = 0.2126f * r.x + 0.7152f * r.y + 0.0722f * r.z;
        sum += r * l;
        weight += l;
    }
    c.horizon = weight > 0.0f ? sum / weight : glm::vec3(0.0f);
    return c;
}

} // namespace redline::atmosphere
