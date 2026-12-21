#include "FlagCloth.h"

#include <algorithm>
#include <cmath>

namespace sandbox::weather {

namespace {
constexpr float kRho = 1.2f;      // air, kg/m3
constexpr float kCd = 1.2f;       // pressure drag across a cloth panel
constexpr float kCf = 0.03f;      // skin friction along it
constexpr float kStep = 1.0f / 90.0f;
constexpr int kIterations = 14;
} // namespace

void FlagCloth::hang(const glm::vec3& top, const glm::vec3& down, const glm::vec3& out, float phase)
{
    m_top = top;
    m_down = glm::normalize(down);
    m_phase = phase;
    const float dx = fly / float(kNx - 1), dy = hoist / float(kNy - 1);
    // Start draped: out a little from the pole, then hanging down.
    glm::vec3 o = out - m_down * glm::dot(out, m_down);
    o = glm::length(o) > 1e-4f ? glm::normalize(o) : glm::vec3(1.0f, 0.0f, 0.0f);
    // (Flat, square to the pole: out from it a little, then down the way gravity
    // pulls across the pole, so the cloth starts unstretched.)
    glm::vec3 hangDir = glm::vec3(0.0f, -1.0f, 0.0f) - m_down * (-m_down.y);
    hangDir = glm::length(hangDir) > 1e-3f ? glm::normalize(hangDir) : o;
    glm::vec3 outDir = o - m_down * glm::dot(o, m_down);
    outDir = glm::length(outDir) > 1e-3f ? glm::normalize(outDir) : hangDir;
    for (int j = 0; j < kNy; ++j)
        for (int i = 0; i < kNx; ++i) {
            const glm::vec3 base = top + m_down * (dy * float(j));
            const float s = dx * float(i);
            const glm::vec3 p = base + hangDir * s + glm::normalize(glm::cross(m_down, hangDir)) * (0.02f * std::sin(s * 9.0f + phase)); // (a soft ripple)
            m_p[size_t(j * kNx + i)] = m_prev[size_t(j * kNx + i)] = p;
        }
    m_links.clear();
    auto link = [&](int i0, int j0, int i1, int j1, float k) {
        if (i1 < 0 || i1 >= kNx || j1 < 0 || j1 >= kNy)
            return;
        const float rx = dx * float(i1 - i0), ry = dy * float(j1 - j0);
        m_links.push_back({uint16_t(j0 * kNx + i0), uint16_t(j1 * kNx + i1), std::sqrt(rx * rx + ry * ry), k});
    };
    for (int j = 0; j < kNy; ++j)
        for (int i = 0; i < kNx; ++i) {
            link(i, j, i + 1, j, 1.0f);      // structural
            link(i, j, i, j + 1, 1.0f);
            link(i, j, i + 1, j + 1, 0.7f);  // shear
            link(i, j, i - 1, j + 1, 0.7f);
            link(i, j, i + 2, j, 0.12f);     // bend: nylon folds easily
            link(i, j, i, j + 2, 0.12f);
        }
    m_left = 0.0f;
}

void FlagCloth::step(float dt, const glm::vec3& wind, float wet)
{
    m_left += std::min(dt, 0.1f);
    while (m_left >= kStep) {
        substep(kStep, wind, wet);
        m_left -= kStep;
    }
}

void FlagCloth::substep(float h, const glm::vec3& wind, float wet)
{
    m_time += h;
    const float dx = fly / float(kNx - 1), dy = hoist / float(kNy - 1);
    const float area = dx * dy; // each mass's share of the cloth
    const float mass = areaDensity * (1.0f + 1.5f * std::clamp(wet, 0.0f, 1.0f)) * area;
    const float U = glm::length(wind);
    const glm::vec3 windDir = U > 0.05f ? wind / U : glm::vec3(0.0f);
    // Flutter: waves running from the pole to the free end at the shedding frequency.
    const float freq = 0.3f * U / fly + 0.2f, lambda = 0.75f * fly;
    const float wavePressure = 0.5f * kRho * U * U * 0.12f; // Pa at the free end
    for (int j = 0; j < kNy; ++j)
        for (int i = 1; i < kNx; ++i) { // (column 0 rides the pole)
            const size_t k = size_t(j * kNx + i);
            glm::vec3 v = (m_p[k] - m_prev[k]) / h;
            // The cloth's normal here, from its neighbours.
            const glm::vec3 du = at(std::min(i + 1, kNx - 1), j) - at(i - 1, j);
            const glm::vec3 dv = at(i, std::min(j + 1, kNy - 1)) - at(i, std::max(j - 1, 0));
            glm::vec3 n = glm::cross(du, dv);
            const float nl = glm::length(n);
            n = nl > 1e-6f ? n / nl : glm::vec3(0.0f, 0.0f, 1.0f);
            v.y -= 9.81f * h;
            // Pressure drag, implicit: the normal part of the relative wind decays toward zero.
            const glm::vec3 rel = wind - v;
            const float vn = glm::dot(rel, n);
            const float kn = 0.5f * kRho * kCd * area * std::abs(vn) / mass;
            v += n * (vn * (1.0f - std::exp(-kn * h)));
            const glm::vec3 vt = rel - n * vn;
            const float kt = 0.5f * kRho * kCf * area * glm::length(vt) / mass;
            v += vt * (1.0f - std::exp(-kt * h));
            // The shed vortices' travelling pressure wave, stronger toward the free end
            // and across the wind (no wave on cloth already edge-on and streaming).
            const float s = float(i) / float(kNx - 1);
            const float side = 1.0f - std::abs(glm::dot(n, windDir)) * 0.5f;
            const float wave = std::sin(6.2831853f * (freq * m_time - s * fly / lambda) + m_phase + 0.6f * float(j) / float(kNy));
            v += n * (wavePressure * area * s * side * wave / mass * h);
            v *= std::exp(-0.3f * h); // the cloth's own damping
            m_prev[k] = m_p[k];
            m_p[k] += v * h;
        }
    // Column 0 on the pole.
    for (int j = 0; j < kNy; ++j) {
        const size_t k = size_t(j * kNx);
        m_p[k] = m_prev[k] = m_top + m_down * (dy * float(j));
    }
    for (int it = 0; it < kIterations; ++it)
        for (const Link& l : m_links) {
            glm::vec3& a = m_p[l.a];
            glm::vec3& b = m_p[l.b];
            const float wa = (l.a % kNx) == 0 ? 0.0f : 1.0f, wb = (l.b % kNx) == 0 ? 0.0f : 1.0f;
            if (wa + wb == 0.0f)
                continue;
            const glm::vec3 d = b - a;
            const float len = glm::length(d);
            if (len < 1e-6f)
                continue;
            // Cloth resists stretching but not bunching up: the soft links only pull.
            float c = (len - l.rest) / len;
            if (l.stiffness < 0.5f && c < 0.0f)
                c *= 0.3f;
            const glm::vec3 corr = d * (c * l.stiffness / (wa + wb));
            a += corr * wa;
            b -= corr * wb;
        }
}

float FlagCloth::worstStretch() const
{
    float worst = 0.0f;
    for (const Link& l : m_links)
        if (l.stiffness >= 1.0f)
            worst = std::max(worst, glm::length(m_p[l.b] - m_p[l.a]) / l.rest - 1.0f);
    return worst;
}

} // namespace sandbox::weather
