#include "WindField.h"

#include <algorithm>

namespace deck::tokyo {

namespace {
constexpr float kStep = 8.0f; // m between the gusts kept
float hash(float x, float y, float z) { return glm::fract(std::sin(x * 127.1f + y * 311.7f + z * 74.7f) * 43758.5453f); }
float eddy(const glm::vec3& p) // -1..1, smooth
{
    const glm::vec3 i = glm::floor(p), f = p - i, u = f * f * (3.0f - 2.0f * f);
    auto row = [&](float y, float z) { return glm::mix(hash(i.x, i.y + y, i.z + z), hash(i.x + 1, i.y + y, i.z + z), u.x); };
    return glm::mix(glm::mix(row(0, 0), row(1, 0), u.y), glm::mix(row(0, 1), row(1, 1), u.y), u.z) * 2.0f - 1.0f;
}
bool inside(const std::vector<glm::vec2>& poly, glm::vec2 p)
{
    bool in = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++)
        if ((poly[i].y > p.y) != (poly[j].y > p.y) && p.x < (poly[j].x - poly[i].x) * (p.y - poly[i].y) / (poly[j].y - poly[i].y) + poly[i].x)
            in = !in;
    return in;
}
glm::vec2 way(int k, int of) { const float a = kTau * float(k) / float(of); return {std::sin(a), std::cos(a)}; }
} // namespace

WindField::WindField(const City& city)
{
    glm::vec2 lo(1e9f), hi(-1e9f);
    for (const Lot& l : city.lots)
        for (const glm::vec2& p : l.points)
            lo = glm::min(lo, p), hi = glm::max(hi, p);
    if (lo.x > hi.x)
        lo = hi = glm::vec2(0.0f);
    m_from = lo - kTile * 2.0f;
    m_wide = std::min(int((hi.x - m_from.x) / kTile) + 3, 8000);
    m_deep = std::min(int((hi.y - m_from.y) / kTile) + 3, 8000);
    m_roof.assign(size_t(m_wide) * size_t(m_deep), 0);
    for (const Lot& l : city.lots) {
        if (l.height <= 0.0f || l.points.size() < 3)
            continue;
        glm::vec2 a(1e9f), b(-1e9f);
        for (const glm::vec2& p : l.points)
            a = glm::min(a, p), b = glm::max(b, p);
        const glm::ivec2 i0((a - m_from) / kTile), i1((b - m_from) / kTile);
        const uint8_t h = uint8_t(std::clamp(l.height * 2.0f, 1.0f, 255.0f));
        for (int z = i0.y; z <= i1.y; ++z)
            for (int x = i0.x; x <= i1.x; ++x)
                if (inside(l.points, m_from + (glm::vec2(float(x), float(z)) + 0.5f) * kTile)) {
                    uint8_t& r = m_roof[size_t(z) * size_t(m_wide) + size_t(x)];
                    r = std::max(r, h);
                }
    }
}

float WindField::roof(glm::vec2 p) const
{
    const glm::vec2 q = glm::floor((p - m_from) / kTile);
    return tile(int(q.x), int(q.y));
}

glm::vec2 WindField::outOf(glm::vec2 p) const
{
    glm::vec2 out(0.0f);
    for (int k = 0; k < 8; ++k)
        if (roof(p + way(k, 8) * 2.6f) > 0.0f)
            out -= way(k, 8);
    return glm::length(out) > 0.1f ? glm::normalize(out) : glm::vec2(0.0f);
}

const WindField::Spot& WindField::spot(glm::vec2 p) const
{
    const glm::vec2 q = glm::clamp(glm::floor((p - m_from) / kTile), glm::vec2(0.0f), glm::vec2(float(m_wide), float(m_deep)));
    const int x = int(q.x), z = int(q.y);
    auto [it, fresh] = m_spots.try_emplace(uint32_t(z) << 13 | uint32_t(x));
    Spot& s = it->second;
    if (!fresh)
        return s;
    for (int k = 0; k < kWays; ++k) {
        const glm::vec2 d = way(k, kWays);
        int n = 1;
        float h = 0.0f;
        for (; n < kFar && h < 2.0f; ++n)
            h = tile(x + int(std::lround(d.x * float(n))), z + int(std::lround(d.y * float(n))));
        s.clear[size_t(k)] = uint8_t(n - (h >= 2.0f ? 1 : 0));
        s.tall[size_t(k)] = uint8_t(std::min(h * 2.0f, 255.0f));
    }
    // The street runs the way you can see furthest, both ways along it.
    int longest = 0, best = 0;
    for (int k = 0; k < kWays / 2; ++k)
        if (const int n = s.clear[size_t(k)] + s.clear[size_t(k + kWays / 2)]; n > longest)
            longest = n, best = k;
    s.along = way(best, kWays);
    float across = 0.0f, high = 0.0f;
    for (int k : {best + kWays / 4 - 1, best + kWays / 4, best + kWays / 4 + 1, best + 3 * kWays / 4 - 1, best + 3 * kWays / 4, best + 3 * kWays / 4 + 1}) {
        across += float(s.clear[size_t(k % kWays)]) / 3.0f;
        high += float(s.tall[size_t(k % kWays)]) * 0.5f / 6.0f;
    }
    s.walls = high;
    // Half as high as it is wide already keeps the wind over the roofs; a square does not.
    s.canyon = glm::smoothstep(0.12f, 0.75f, high / std::max(across * kTile, 1.0f)) * glm::smoothstep(1.2f, 2.2f, float(longest) / std::max(across, 1.0f));
    return s;
}

void WindField::now(float hour, float seconds, const glm::vec3& ear)
{
    m_ear = ear;
    m_seconds = seconds;
    const Weather w = weatherAt(hour, seconds);
    m_mean = w.wind;
    m_toward = w.toward;
    for (int k = -kPast; k <= kPast; ++k)
        m_gusts[size_t(k + kPast)] = weatherAt(hour, seconds - float(k) * kStep / std::max(w.wind, 3.0f)).gust;
}

float WindField::gust(const glm::vec3& p) const
{
    const float d = glm::clamp(glm::dot(glm::vec2(p.x - m_ear.x, p.z - m_ear.z), m_toward) / kStep + float(kPast), 0.0f, float(2 * kPast) - 0.001f);
    const int i = int(d);
    return glm::mix(m_gusts[size_t(i)], m_gusts[size_t(i) + 1], d - float(i));
}

glm::vec3 WindField::share(const glm::vec3& p, glm::vec2 toward) const
{
    const Spot& s = spot({p.x, p.z});
    // Slower near the ground than at ten metres, quicker above (a town's profile, power 0.2).
    const float high = std::pow(std::max(p.y, 1.0f) / 10.0f, 0.2f), low = p.y < 10.0f ? glm::mix(1.0f, high, 0.35f) : high;
    // In the lee: look upwind, and to each side of it.
    const float a = std::atan2(-toward.x, -toward.y) / kTau * float(kWays);
    float lee = 0.0f;
    for (int k = -1; k <= 1; ++k) {
        const size_t i = size_t((int(std::lround(a)) + k + 2 * kWays) % kWays);
        const float d = float(s.clear[i]) * kTile, h = float(s.tall[i]) * 0.5f;
        if (h > 0.0f)
            lee += (k ? 0.25f : 0.5f) * glm::clamp(1.15f - d / (8.0f * h), 0.0f, 1.0f) * glm::smoothstep(1.15f, 0.7f, p.y / h);
    }
    const float slot = s.canyon * glm::smoothstep(1.2f, 0.75f, p.y / std::max(s.walls, 1.0f));
    const glm::vec2 side{-s.along.y, s.along.x};
    const float down = glm::dot(toward, s.along), over = glm::dot(toward, side);
    // Along the street it keeps nearly all its strength; across it the wind rides over the roofs
    // and a roller turns beneath, blowing back at street level at about a third.
    // Where streets meet there is no roller: what comes is what the longest one brings.
    const glm::vec2 open = glm::mix(toward, s.along * (down * 1.04f) + side * (over * 0.12f), 0.92f * lee);
    const float turned = glm::mix(-0.33f, 0.45f, glm::smoothstep(0.35f, 0.95f, p.y / std::max(s.walls, 1.0f)));
    const glm::vec2 street = s.along * (down * (1.0f - 0.10f * lee) * 1.04f) + side * (over * turned);
    glm::vec2 v = glm::mix(open, street, slot);
    // Round a corner: a wall begins just downwind on one side, and it's clear upwind.
    if (lee < 0.3f) {
        auto near = [&](float off) { return s.clear[size_t((int(std::lround(a + off)) + 4 * kWays) % kWays)]; };
        for (float sign : {-1.0f, 1.0f})
            if (near(sign * 6.0f) <= 2 && near(sign * 3.0f) > 4)
                v *= 1.22f;
    }
    // The roller goes down the wall that faces the wind and up the other one.
    float lift = 0.0f;
    if (slot > 0.05f && std::abs(over) > 0.1f) {
        const size_t k = size_t(std::lround(std::atan2(side.x * over, side.y * over) / kTau * float(kWays)) + kWays) % kWays;
        const float ahead = float(s.clear[k]), back = float(s.clear[(k + kWays / 2) % kWays]);
        lift = slot * std::abs(over) * 0.28f * (ahead - back) / std::max(ahead + back, 1.0f) * glm::smoothstep(0.3f, 3.0f, p.y);
    }
    return glm::vec3(v.x, lift, v.y) * low;
}

glm::vec3 WindField::at(const glm::vec3& p) const
{
    glm::vec3 v = share(p, m_toward) * (m_mean * gust(p));
    // Eddies a few metres across, carried along: about a fifth of the wind (turbulence in towns).
    const glm::vec3 q = (p - glm::vec3(m_toward.x, 0, m_toward.y) * (m_mean * 0.7f * m_seconds)) * 0.16f;
    const float e = 0.24f * m_mean * std::max(0.35f, glm::length(v) / std::max(m_mean, 1.0f));
    v += e * glm::vec3(eddy(q), 0.45f * eddy(q + 31.7f) * glm::smoothstep(0.0f, 2.0f, p.y), eddy(q + 77.1f));
    return v;
}

} // namespace deck::tokyo
