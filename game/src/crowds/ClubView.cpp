#include "crowds/ClubView.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::crowds {

using redline::LocalLight;
using redline::Material;
using redline::MeshBuilder;
using redline::MeshInstance;

namespace {

constexpr float kPi = 3.14159265f;

// The rig's colours: magenta, cyan, violet, red, amber, green, blue, white.
const glm::vec3 kColour[ClubView::kColours] = {{1.0f, 0.06f, 0.62f}, {0.05f, 0.85f, 1.0f}, {0.48f, 0.12f, 1.0f}, {1.0f, 0.05f, 0.06f},
                                               {1.0f, 0.5f, 0.05f},  {0.1f, 1.0f, 0.35f},  {0.1f, 0.2f, 1.0f},   {1.0f, 0.95f, 0.9f}};
// Each song's palette: three of them (the third the breakdown's).
const int kPalette[6][3] = {{0, 1, 2}, {3, 4, 7}, {2, 5, 1}, {6, 7, 0}, {0, 4, 2}, {1, 6, 5}};
const float kLevel[ClubView::kLevels] = {0.55f, 0.26f, 0.11f, 0.04f};

uint32_t hashBits(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}
float hashUnit(uint32_t x) { return float(hashBits(x) & 0xFFFFFFu) / 16777216.0f; }

// A rotation (with scale) that lays the unit tile's +X along `a`, +Y along `b`, facing `n`.
glm::mat3 tileBasis(glm::vec3 a, glm::vec3 b, const glm::vec3& n)
{
    if (glm::dot(glm::cross(a, b), n) < 0.0f)
        a = -a;
    return glm::mat3(a, b, n);
}

} // namespace

glm::vec3 clubColour(int palette, int index)
{
    return kColour[kPalette[((palette % 6) + 6) % 6][((index % 3) + 3) % 3]];
}

void ClubView::build()
{
    m_ready = true;
    for (int c = 0; c < kColours; ++c) {
        for (int l = 0; l < kLevels; ++l) {
            MeshBuilder mb;
            mb.quad({-0.5f, -0.5f, 0.0f}, {0.5f, -0.5f, 0.0f}, {0.5f, 0.5f, 0.0f}, {-0.5f, 0.5f, 0.0f}, kColour[c] * kLevel[l], Material::Emissive);
            m_tile[c][l] = std::make_unique<redline::Mesh>(mb.data());
        }
        // The beam: an open cone, apex at the head, 1 m long, 1 m radius at its end (scaled per frame).
        MeshBuilder mb;
        const int n = 14;
        for (int i = 0; i < n; ++i) {
            const float a0 = 2.0f * kPi * float(i) / float(n), a1 = 2.0f * kPi * float(i + 1) / float(n);
            const glm::vec3 p0(std::cos(a0), -1.0f, std::sin(a0)), p1(std::cos(a1), -1.0f, std::sin(a1));
            mb.triangle({0.0f, 0.0f, 0.0f}, p1, p0, kColour[c] * 0.32f, Material::Emissive);
            mb.triangle({0.0f, 0.0f, 0.0f}, p0, p1, kColour[c] * 0.32f, Material::Emissive); // (seen from inside too)
        }
        m_beam[c] = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.box({-0.17f, -0.05f, -0.17f}, {0.17f, 0.3f, 0.17f}, {0.02f, 0.02f, 0.025f}, Material::Metal);       // the base on the truss
        mb.box({-0.14f, -0.38f, -0.14f}, {0.14f, -0.05f, 0.14f}, {0.03f, 0.03f, 0.035f}, Material::Metal);     // the head
        mb.box({-0.08f, -0.4f, -0.08f}, {0.08f, -0.38f, 0.08f}, {1.2f, 1.2f, 1.25f}, Material::Emissive);      // the lens
        m_head = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.box({-0.3f, -0.1f, -0.06f}, {0.3f, 0.1f, 0.06f}, {2.6f, 2.6f, 2.8f}, Material::Emissive);
        m_strobe = std::make_unique<redline::Mesh>(mb.data());
    }
}

void ClubView::draw(const Clubs& clubs, const glm::vec3& viewPos, float time, std::vector<MeshInstance>& out,
                    std::vector<LocalLight>& lights)
{
    m_stats = {};
    if (!m_ready)
        build();
    for (const ClubFloor& c : clubs.floors()) {
        const ClubLayout& L = c.layout;
        const glm::vec3 mid = (L.room.min + L.room.max) * 0.5f;
        if (glm::length(mid - viewPos) > drawDistance || c.fill <= 0.01f)
            continue;
        const float bp = beatPhase(c);
        const float bar = barsIn(c);
        const int beat = int(std::floor(c.beats));
        const float pulse = std::exp(-bp * 5.0f);
        const float prog = partProgress(c);
        const int pal = c.palette;
        auto palCol = [&](int i) { return kPalette[pal % 6][((i % 3) + 3) % 3]; };
        glm::vec3 wash(0.0f);
        int washN = 0;

        // --- The LED wall.
        {
            const int cols = 32, rows = 12;
            const glm::vec3 across = (L.wallB - L.wallA) / float(cols);
            const glm::vec3 up(0.0f, L.wallHeight / float(rows), 0.0f);
            const glm::mat3 rot = tileBasis(across * 0.93f, up * 0.93f, L.wallNormal);
            for (int j = 0; j < rows; ++j)
                for (int i = 0; i < cols; ++i) {
                    const float u = (float(i) + 0.5f) / float(cols), y = (float(j) + 0.5f) / float(rows);
                    const float du = (u - 0.5f) * 2.6f, dy = (y - 0.5f);
                    const float r = std::sqrt(du * du + dy * dy);
                    int level = -1, col = palCol(0);
                    switch (c.part) {
                    case SetPart::Intro: {
                        const float s = u * 3.0f + y * 1.5f - bar * 0.5f;
                        const float f = s - std::floor(s);
                        col = palCol(int(std::floor(s)));
                        level = f < 0.45f ? (f < 0.12f ? 1 : 2) : -1;
                        break;
                    }
                    case SetPart::Build: {
                        // Filling from the bottom up to the drop; the last two bars flash on every half beat.
                        const bool lit = y < prog;
                        col = palCol(j / 3);
                        level = lit ? (prog > 0.75f ? (std::fmod(c.beats * 2.0f, 1.0f) < 0.5f ? 0 : 2) : 1) : (j % 3 == 0 ? 3 : -1);
                        break;
                    }
                    case SetPart::Drop: {
                        // Rings bursting out of the middle on each beat, the colour stepping with the beat.
                        const float ring = bp * 1.3f;
                        const float d = std::abs(r - ring);
                        col = palCol(beat + (r > ring ? 1 : 0));
                        level = d < 0.07f ? 0 : d < 0.16f ? 1 : (r < ring ? 3 : -1);
                        if (bp < 0.08f && beat % 4 == 0)
                            level = 0; // the downbeat: the whole wall
                        break;
                    }
                    case SetPart::Breakdown: {
                        const float w = std::sin(u * 5.0f + time * 0.7f) * 0.5f + 0.5f;
                        col = palCol(2);
                        level = w * (1.0f - y) > 0.45f ? 2 : (w > 0.3f ? 3 : -1);
                        break;
                    }
                    case SetPart::Outro: {
                        col = palCol(i + j);
                        level = hashUnit(uint32_t(i * 977 + j * 131) ^ uint32_t(beat)) < 0.14f ? 1 : -1;
                        break;
                    }
                    }
                    if (level < 0)
                        continue;
                    const glm::vec3 at = L.wallA + across * (float(i) + 0.5f) + up * (float(j) + 0.5f) + L.wallNormal * 0.03f;
                    out.push_back({m_tile[col][level].get(), rot, at});
                    ++m_stats.tiles;
                    wash += kColour[col] * kLevel[level];
                    ++washN;
                }
        }
        // --- The floor.
        {
            const glm::vec3 au = L.floorB - L.floorA, av = L.floorC - L.floorA;
            const int nu = std::max(1, int(glm::length(au) / 0.92f)), nv = std::max(1, int(glm::length(av) / 0.92f));
            const glm::vec3 su = au / float(nu), sv = av / float(nv);
            const glm::mat3 rot = tileBasis(su * 0.94f, sv * 0.94f, glm::vec3(0.0f, 1.0f, 0.0f));
            // (the unit tile faces +Z: turn it to lie flat)
            for (int j = 0; j < nv; ++j)
                for (int i = 0; i < nu; ++i) {
                    int level = -1, col = palCol(0);
                    switch (c.part) {
                    case SetPart::Drop: col = palCol((i + j + beat) & 1); level = ((i + j + beat) & 1) ? 2 : 3; break;
                    case SetPart::Build: level = float(j) / float(nv) < prog ? 2 : 3; col = palCol(1); break;
                    case SetPart::Breakdown: level = 3; col = palCol(2); break;
                    default: {
                        const int chase = int(std::floor(bar * 2.0f)) % (nu + nv);
                        level = (i + j) % (nu + nv) == chase ? 2 : 3;
                        col = palCol(j);
                        break;
                    }
                    }
                    if (level < 0)
                        continue;
                    const glm::vec3 at = L.floorA + su * (float(i) + 0.5f) + sv * (float(j) + 0.5f) + glm::vec3(0.0f, 0.012f, 0.0f);
                    out.push_back({m_tile[col][level].get(), rot, at});
                    ++m_stats.tiles;
                }
        }
        if (washN > 0) {
            // The wall lights the crowd in its colour.
            LocalLight w;
            w.position = (L.wallA + L.wallB) * 0.5f + glm::vec3(0.0f, L.wallHeight * 0.5f, 0.0f) + L.wallNormal * 2.5f;
            w.color = wash / float(washN) * (3.0f + 4.0f * c.energy);
            w.radius = 20.0f;
            lights.push_back(w);
            ++m_stats.lights;
        }
        // --- The moving heads.
        const glm::vec3 au = L.floorB - L.floorA, av = L.floorC - L.floorA;
        const glm::vec3 centre = L.floorA + au * 0.5f + av * 0.5f;
        const float trussY = L.floorY + L.truss - 0.35f;
        const glm::vec3 heads[8] = {L.floorA, L.floorA + au, L.floorA + av, L.floorA + au + av,
                                    L.floorA + au * 0.5f, L.floorA + av * 0.5f, L.floorA + au + av * 0.5f, L.floorA + av + au * 0.5f};
        const glm::vec3 uu = glm::normalize(au), vv = glm::normalize(av);
        const float halfAngle = 0.12f; // radians (about 7 degrees)
        for (int h = 0; h < 8; ++h) {
            const glm::vec3 pos(heads[h].x, trussY, heads[h].z);
            glm::vec3 target = centre;
            bool on = true;
            const float phase = float(h) * kPi * 0.25f;
            switch (c.part) {
            case SetPart::Intro:
            case SetPart::Outro: {
                const float w = 2.0f * kPi * bar / 8.0f + phase;
                target = centre + uu * std::cos(w) * 4.5f + vv * std::sin(w) * 3.0f;
                on = c.part == SetPart::Intro || (h & 1) == 0;
                break;
            }
            case SetPart::Build: {
                const float rate = 0.5f + 3.5f * prog;
                const float s = std::sin(c.beats * kPi * 0.5f * rate + phase);
                target = centre + uu * s * 6.0f + vv * ((h & 1) ? 2.5f : -2.5f);
                break;
            }
            case SetPart::Drop: {
                const uint32_t k = uint32_t(beat) * 8u + uint32_t(h);
                target = L.floorA + au * hashUnit(k) + av * hashUnit(k ^ 0xABCu);
                if (h >= 4 && (beat & 2))
                    target = glm::vec3(L.dj.x, L.dj.y + 1.5f, L.dj.z); // a pair on the DJ
                break;
            }
            case SetPart::Breakdown:
                target = L.mirrorBall;
                on = h < 2;
                break;
            }
            glm::vec3 dir = target - pos;
            const float len = glm::length(dir);
            if (len < 0.1f)
                continue;
            dir /= len;
            const glm::mat3 yawOnly(1.0f);
            out.push_back({m_head.get(), yawOnly, pos + glm::vec3(0.0f, 0.3f, 0.0f)});
            if (!on)
                continue;
            int col = c.part == SetPart::Breakdown ? 7 : palCol(h + beat / 4);
            if (col == 7 && c.part != SetPart::Breakdown)
                col = palCol(h + beat / 4 + 1); // (white beams only for the ball)
            const float bright = (c.part == SetPart::Drop ? 1.0f : 0.6f) * (0.6f + 0.4f * (c.part == SetPart::Drop ? pulse : 1.0f));
            LocalLight s;
            s.position = pos + dir * 0.4f;
            s.direction = dir;
            s.cosOuter = std::cos(halfAngle);
            s.cosInner = std::cos(halfAngle * 0.6f);
            s.radius = std::max(10.0f, len + 4.0f);
            s.color = kColour[col] * (16.0f * bright);
            lights.push_back(s);
            ++m_stats.lights;
            // The beam in the haze.
            glm::vec3 side = glm::normalize(glm::cross(dir, std::abs(dir.y) > 0.95f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0)));
            const glm::vec3 side2 = glm::cross(dir, side);
            const float rr = std::tan(halfAngle) * len;
            MeshInstance beam{m_beam[col].get(), glm::mat3(side * rr, -dir * len, side2 * rr), pos + dir * 0.4f};
            beam.params = glm::vec4(haze * bright * (0.4f + 0.6f * c.energy), 0.0f, 0.0f, 288.0f);
            out.push_back(beam);
            ++m_stats.beams;
        }
        // --- The mirror ball in the breakdown: specks of white wheeling round the room.
        if (c.part == SetPart::Breakdown) {
            for (int k = 0; k < 10; ++k) {
                const float a = time * 0.35f + float(k) * 2.0f * kPi / 10.0f;
                const float down = -0.15f - 0.5f * hashUnit(uint32_t(k) * 31u);
                LocalLight s;
                s.position = L.mirrorBall;
                s.direction = glm::normalize(glm::vec3(std::cos(a), down, std::sin(a)));
                s.cosOuter = std::cos(0.03f);
                s.cosInner = std::cos(0.015f);
                s.radius = 22.0f;
                s.color = glm::vec3(6.0f);
                lights.push_back(s);
                ++m_stats.lights;
            }
        }
        // --- Strobes: the first four bars of a drop, one flash a beat.
        const bool strobing = strobes && c.part == SetPart::Drop && bar - c.partFrom < 4.0f && bp < 0.09f;
        if (strobing) {
            m_stats.strobing = true;
            for (int k = 0; k < 4; ++k) {
                const glm::vec3 p = glm::vec3(heads[4 + k].x, trussY + 0.2f, heads[4 + k].z);
                LocalLight s;
                s.position = p;
                s.radius = 26.0f;
                s.color = glm::vec3(9.0f, 9.0f, 9.5f);
                lights.push_back(s);
                out.push_back({m_strobe.get(), glm::mat3(1.0f), p});
                ++m_stats.lights;
            }
        }
        // A low glow so the room's shape reads between the beams: the bar's underlight and the DJ's booth.
        {
            LocalLight a;
            a.position = (L.barA + L.barB) * 0.5f + glm::vec3(0.0f, 0.4f, 0.0f) + L.barFacing * 0.6f;
            a.color = glm::vec3(1.2f, 0.25f, 1.6f);
            a.radius = 9.0f;
            lights.push_back(a);
            LocalLight d;
            d.position = L.dj + glm::vec3(0.0f, 1.4f, 0.0f) - L.wallNormal * 1.2f;
            d.color = kColour[palCol(1)] * 2.5f;
            d.radius = 7.0f;
            lights.push_back(d);
            m_stats.lights += 2;
        }
    }
}

} // namespace sandbox::crowds
