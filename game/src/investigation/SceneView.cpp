#include "investigation/SceneView.h"

#include "Simulation.h"
#include "investigation/Cases.h"
#include "memory/Revenge.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::investigation {

using redline::Material;
using redline::MeshBuilder;

namespace {

std::unique_ptr<redline::Mesh> upload(const redline::MeshData& d) { return std::make_unique<redline::Mesh>(d); }

// The seven segments of a digit (a b c d e f g), lit for 1..9.
constexpr uint8_t kSegments[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};

// A digit drawn on a sloping face: `o` the digit's lower-left corner, `right` and `up` its axes
// (unit), `h` its height, pushed out along `n` so it sits on the face.
void digit(MeshBuilder& mb, int d, glm::vec3 o, glm::vec3 right, glm::vec3 up, glm::vec3 n, float h)
{
    const float w = h * 0.55f, t = h * 0.14f;
    const glm::vec3 black{0.02f, 0.02f, 0.02f};
    const auto bar = [&](glm::vec2 a, glm::vec2 b) {
        // A segment from a to b (in digit space, 0..w across, 0..h up), t thick.
        const glm::vec2 dir = glm::normalize(b - a), side{-dir.y, dir.x};
        const auto at = [&](glm::vec2 p) { return o + right * p.x + up * p.y + n * 0.002f; };
        mb.quad(at(a - side * t * 0.5f), at(b - side * t * 0.5f), at(b + side * t * 0.5f), at(a + side * t * 0.5f), black, Material::Plain);
    };
    const uint8_t s = kSegments[d % 10];
    const float m = h * 0.5f;
    if (s & 0x01) bar({0, h}, {w, h});
    if (s & 0x02) bar({w, h}, {w, m});
    if (s & 0x04) bar({w, m}, {w, 0});
    if (s & 0x08) bar({0, 0}, {w, 0});
    if (s & 0x10) bar({0, m}, {0, 0});
    if (s & 0x20) bar({0, h}, {0, m});
    if (s & 0x40) bar({0, m}, {w, m});
}

} // namespace

SceneView::SceneView()
{
    {
        // Barricade tape: 7.5 cm wide, yellow, with black lettering bands along it (read as
        // "POLICE LINE DO NOT CROSS" from a few metres). Unit length along +Z, both faces.
        MeshBuilder mb;
        const glm::vec3 yellow{0.95f, 0.78f, 0.04f}, black{0.03f, 0.03f, 0.03f};
        const float hw = 0.0375f;
        mb.quad({0, -hw, 0}, {0, -hw, 1}, {0, hw, 1}, {0, hw, 0}, yellow, Material::Plain);
        mb.quad({0, hw, 0}, {0, hw, 1}, {0, -hw, 1}, {0, -hw, 0}, yellow, Material::Plain);
        for (int k = 0; k < 6; ++k) {
            const float z0 = 0.05f + float(k) * 0.16f, z1 = z0 + 0.1f;
            for (float x : {0.0015f, -0.0015f}) {
                const float s = x > 0 ? 1.0f : -1.0f;
                // (a run of "letters": a black band with gaps, on both faces)
                for (int l = 0; l < 4; ++l) {
                    const float a = z0 + float(l) * 0.025f, b = a + 0.017f;
                    if (s > 0)
                        mb.quad({x, -hw * 0.6f, a}, {x, -hw * 0.6f, b}, {x, hw * 0.6f, b}, {x, hw * 0.6f, a}, black, Material::Plain);
                    else
                        mb.quad({x, hw * 0.6f, a}, {x, hw * 0.6f, b}, {x, -hw * 0.6f, b}, {x, -hw * 0.6f, a}, black, Material::Plain);
                }
                (void)z1;
            }
        }
        m_tape = upload(mb.data());
    }
    {
        // A stake: a black steel post with a weighted base.
        MeshBuilder mb;
        mb.cylinder({0, 0, 0}, 0.16f, 0.05f, {0.05f, 0.05f, 0.05f}, Material::Metal, 12);
        mb.cylinder({0, 0.05f, 0}, 0.022f, 1.0f, {0.06f, 0.06f, 0.06f}, Material::Metal, 8);
        mb.cylinder({0, 0.98f, 0}, 0.03f, 0.06f, {0.9f, 0.75f, 0.05f}, Material::Plain, 8); // the tape's wound round here
        m_post = upload(mb.data());
    }
    for (int n = 1; n <= 9; ++n) {
        // An evidence tent: a folded yellow card, 10 cm high, the number on both faces.
        MeshBuilder mb;
        const glm::vec3 yellow{0.97f, 0.8f, 0.05f};
        const float h = 0.1f, d = 0.04f, w = 0.05f;
        const glm::vec3 top{0, h, 0};
        // Front face (towards +Z) and back face (-Z), each a quad from the ridge to the ground.
        mb.quad({-w, 0, d}, {w, 0, d}, {w, h, 0}, {-w, h, 0}, yellow, Material::Plain);
        mb.quad({w, 0, -d}, {-w, 0, -d}, {-w, h, 0}, {w, h, 0}, yellow, Material::Plain);
        mb.triangle({-w, 0, d}, {-w, h, 0}, {-w, 0, -d}, yellow * 0.85f, Material::Plain);
        mb.triangle({w, 0, -d}, {w, h, 0}, {w, 0, d}, yellow * 0.85f, Material::Plain);
        for (int side = 0; side < 2; ++side) {
            const float s = side == 0 ? 1.0f : -1.0f;
            const glm::vec3 up = glm::normalize(glm::vec3(0, h, -d * s));
            const glm::vec3 right{s, 0, 0};
            const glm::vec3 nrm = glm::normalize(glm::cross(right, up)) * 1.0f;
            const float dh = 0.055f;
            const glm::vec3 o = glm::vec3(-0.0151f * s, 0, d * s) + up * 0.018f;
            digit(mb, n, o, right, up, nrm, dh);
        }
        m_tents[n - 1] = upload(mb.data());
    }
    buildMemorialPieces();
}

SceneView::~SceneView() = default;

namespace {

// Small deterministic noise from the memorial's id and a piece number.
float hash01(uint32_t a, uint32_t b)
{
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return float(h & 0xFFFFFFu) / float(0x1000000);
}

} // namespace

void SceneView::buildMemorialPieces()
{
    {
        // Tall glass prayer candles (the 8-inch jars sold at every corner store, often with a
        // saint printed on them): the glass, the wax inside (a little lower than the rim, burnt
        // down), a printed label band, the wick.
        const glm::vec3 glass[4] = {{0.85f, 0.86f, 0.82f}, {0.72f, 0.08f, 0.07f}, {0.85f, 0.55f, 0.08f}, {0.12f, 0.25f, 0.6f}};
        for (int k = 0; k < 4; ++k) {
            MeshBuilder mb;
            mb.cylinder({0, 0, 0}, 0.031f, 0.2f, glass[k], Material::Glass, 14, false, false);
            mb.cylinder({0, 0.0f, 0}, 0.028f, 0.165f, glm::mix(glm::vec3(0.95f, 0.93f, 0.86f), glass[k], 0.35f), Material::Plain, 12, false, true);
            // The printed picture band round the middle (colour blocks: a saint in a robe, a halo).
            mb.cylinder({0, 0.05f, 0}, 0.0315f, 0.085f, glm::mix(glass[k], glm::vec3(0.9f, 0.85f, 0.7f), 0.5f), Material::Plain, 14, false, false);
            mb.box({-0.012f, 0.06f, 0.0305f}, {0.012f, 0.12f, 0.0325f}, {0.2f, 0.25f, 0.55f}, Material::Plain);
            mb.ellipsoid({0, 0.127f, 0.031f}, {0.01f, 0.01f, 0.002f}, {0.95f, 0.8f, 0.25f}, Material::Metal, 8, 4);
            mb.cylinder({0, 0.165f, 0}, 0.0012f, 0.012f, {0.05f, 0.04f, 0.03f}, Material::Plain, 4);
            m_candle[k] = upload(mb.data());
        }
        MeshBuilder fl;
        fl.ellipsoid({0, 0.009f, 0}, {0.0045f, 0.011f, 0.0045f}, {1.0f, 0.62f, 0.2f}, Material::Emissive, 8, 6);
        fl.ellipsoid({0, 0.006f, 0}, {0.0022f, 0.005f, 0.0022f}, {0.55f, 0.65f, 1.0f}, Material::Emissive, 6, 4);
        m_flame = upload(fl.data());
    }
    {
        // Bunches of flowers in cellophane or brown paper, lying on the ground stems to the wall.
        const glm::vec3 blooms[4][2] = {{{0.85f, 0.08f, 0.12f}, {0.9f, 0.2f, 0.25f}},   // red roses
                                        {{0.97f, 0.95f, 0.9f}, {0.95f, 0.9f, 0.3f}},    // lilies, white and yellow
                                        {{0.95f, 0.75f, 0.1f}, {0.85f, 0.35f, 0.08f}},  // sunflowers, orange gerberas
                                        {{0.9f, 0.45f, 0.65f}, {0.55f, 0.3f, 0.7f}}};   // pinks, purple stock
        for (int k = 0; k < 4; ++k) {
            MeshBuilder mb;
            const glm::vec3 wrap = k == 2 ? glm::vec3(0.55f, 0.42f, 0.28f) : glm::vec3(0.82f, 0.86f, 0.88f);
            // The wrap: a flattened cone along +Z (stems at z 0, blooms at z 0.42).
            std::vector<redline::LoftRing> rings = {{{0, 0.02f, 0.0f}, 0.015f, 0.012f, wrap},
                                                    {{0, 0.05f, 0.25f}, 0.07f, 0.04f, wrap},
                                                    {{0, 0.07f, 0.42f}, 0.12f, 0.06f, wrap}};
            mb.loft(rings, {1, 0, 0}, {0, 1, 0}, 10, k == 2 ? Material::Plain : Material::Glass, true, false);
            for (int b = 0; b < 9; ++b) {
                const float a = float(b) * 2.39996f, r = 0.025f + 0.07f * std::sqrt(float(b) / 9.0f);
                const glm::vec3 c = blooms[k][b % 3 == 0 ? 1 : 0] * (0.85f + 0.15f * float(b % 2));
                mb.ellipsoid({std::cos(a) * r, 0.075f + std::sin(a) * r * 0.45f, 0.41f + 0.02f * float(b % 3)}, {0.03f, 0.028f, 0.022f}, c,
                             Material::Plain, 8, 5);
            }
            for (int l = 0; l < 5; ++l) {
                const float a = float(l) * 1.3f;
                mb.ellipsoid({std::cos(a) * 0.08f, 0.06f, 0.36f}, {0.03f, 0.006f, 0.05f}, {0.12f, 0.32f, 0.1f}, Material::Foliage, 6, 3);
            }
            m_bouquet[k] = upload(mb.data());
        }
    }
    {
        // A framed photo (a print on a pale mat, in a black frame), leaning back on its stand.
        MeshBuilder mb;
        const float w = 0.13f, h = 0.18f, t = 0.018f;
        const glm::vec3 frame{0.04f, 0.035f, 0.03f};
        mb.box({-w, 0, -t}, {w, 2 * h, 0}, frame, Material::Plain);
        mb.box({-w * 0.8f, h * 0.2f, 0.0f}, {w * 0.8f, 2 * h - h * 0.2f, 0.002f}, {0.9f, 0.88f, 0.82f}, Material::Plain);
        // The picture: a smiling head-and-shoulders, in blocks (sky, shoulders, face, hair).
        mb.box({-w * 0.65f, h * 0.35f, 0.002f}, {w * 0.65f, 2 * h - h * 0.35f, 0.003f}, {0.45f, 0.58f, 0.72f}, Material::Plain);
        mb.box({-w * 0.55f, h * 0.35f, 0.003f}, {w * 0.55f, h * 0.85f, 0.004f}, {0.2f, 0.22f, 0.3f}, Material::Plain);
        mb.ellipsoid({0, h * 1.1f, 0.0035f}, {w * 0.24f, h * 0.27f, 0.0008f}, {0.62f, 0.45f, 0.35f}, Material::Plain, 10, 6);
        mb.ellipsoid({0, h * 1.32f, 0.0038f}, {w * 0.26f, h * 0.14f, 0.0008f}, {0.08f, 0.06f, 0.05f}, Material::Plain, 10, 6);
        mb.box({-w * 0.65f, h * 0.35f, 0.004f}, {w * 0.65f, 2 * h - h * 0.35f, 0.0048f}, {0.9f, 0.92f, 0.95f}, Material::Glass);
        // The stand at the back.
        mb.quad({-0.015f, 0, -t - 0.11f}, {0.015f, 0, -t - 0.11f}, {0.015f, h, -t}, {-0.015f, h, -t}, frame, Material::Plain);
        m_photo = upload(mb.data());
    }
    {
        // A card, folded and standing (white, a coloured front).
        MeshBuilder mb;
        const float w = 0.06f, h = 0.085f, d = 0.03f;
        const glm::vec3 white{0.93f, 0.92f, 0.88f};
        mb.quad({-w, 0, d}, {w, 0, d}, {w, h, 0}, {-w, h, 0}, {0.75f, 0.82f, 0.9f}, Material::Plain);
        mb.quad({w, 0, -d}, {-w, 0, -d}, {-w, h, 0}, {w, h, 0}, white, Material::Plain);
        mb.quad({w, 0, d}, {-w, 0, d}, {-w, h, 0}, {w, h, 0}, white, Material::Plain);
        mb.quad({-w, 0, -d}, {w, 0, -d}, {w, h, 0}, {-w, h, 0}, white, Material::Plain);
        // Handwriting: a few dark lines on the open face.
        for (int l = 0; l < 4; ++l) {
            const float y = 0.02f + float(l) * 0.014f, z = d * (1.0f - y / h);
            mb.quad({-w * 0.7f, y, -z - 0.001f}, {w * (0.2f + 0.12f * float(l % 3)), y, -z - 0.001f},
                    {w * (0.2f + 0.12f * float(l % 3)), y + 0.003f, -z - 0.001f + 0.003f * d / h}, {-w * 0.7f, y + 0.003f, -z - 0.001f + 0.003f * d / h},
                    {0.1f, 0.12f, 0.3f}, Material::Plain);
        }
        m_card = upload(mb.data());
    }
    {
        // A teddy bear sitting up (brown plush, a red ribbon).
        MeshBuilder mb;
        const glm::vec3 fur{0.5f, 0.33f, 0.2f}, light{0.75f, 0.6f, 0.45f};
        mb.ellipsoid({0, 0.09f, 0}, {0.075f, 0.09f, 0.065f}, fur, Material::Plain, 12, 8);
        mb.ellipsoid({0, 0.09f, 0.045f}, {0.045f, 0.055f, 0.025f}, light, Material::Plain, 10, 6);
        mb.ellipsoid({0, 0.22f, 0.005f}, {0.06f, 0.055f, 0.055f}, fur, Material::Plain, 12, 8);
        mb.ellipsoid({0, 0.205f, 0.05f}, {0.025f, 0.02f, 0.02f}, light, Material::Plain, 8, 5);
        mb.ellipsoid({0, 0.212f, 0.068f}, {0.008f, 0.006f, 0.005f}, {0.03f, 0.02f, 0.02f}, Material::Plain, 6, 4);
        for (float s : {-1.0f, 1.0f}) {
            mb.ellipsoid({s * 0.045f, 0.268f, 0.0f}, {0.02f, 0.02f, 0.012f}, fur, Material::Plain, 8, 5);
            mb.ellipsoid({s * 0.02f, 0.232f, 0.05f}, {0.006f, 0.006f, 0.004f}, {0.02f, 0.02f, 0.02f}, Material::Plain, 6, 4);
            mb.ellipsoid({s * 0.07f, 0.12f, 0.02f}, {0.025f, 0.05f, 0.025f}, fur, Material::Plain, 8, 5);
            mb.ellipsoid({s * 0.045f, 0.025f, 0.06f}, {0.03f, 0.025f, 0.05f}, fur, Material::Plain, 8, 5);
        }
        mb.cylinder({0, 0.155f, 0}, 0.05f, 0.015f, {0.75f, 0.06f, 0.08f}, Material::Plain, 12);
        m_teddy = upload(mb.data());
    }
    {
        // Foil balloons: two hearts (red, silver) and a round gold one, centred on the origin.
        const glm::vec3 col[3] = {{0.8f, 0.05f, 0.08f}, {0.8f, 0.82f, 0.85f}, {0.9f, 0.7f, 0.25f}};
        for (int k = 0; k < 3; ++k) {
            MeshBuilder mb;
            if (k < 2) {
                mb.ellipsoid({-0.09f, 0.05f, 0}, {0.13f, 0.12f, 0.04f}, col[k], Material::Metal, 14, 8);
                mb.ellipsoid({0.09f, 0.05f, 0}, {0.13f, 0.12f, 0.04f}, col[k], Material::Metal, 14, 8);
                mb.loft({{{0, 0.05f, 0}, 0.2f, 0.04f, col[k]}, {{0, -0.1f, 0}, 0.12f, 0.035f, col[k]}, {{0, -0.21f, 0}, 0.01f, 0.01f, col[k]}},
                        {1, 0, 0}, {0, 0, 1}, 14, Material::Metal);
            } else {
                mb.ellipsoid({0, 0, 0}, {0.2f, 0.2f, 0.05f}, col[k], Material::Metal, 16, 10);
            }
            m_balloon[k] = upload(mb.data());
        }
        MeshBuilder st;
        st.box({-0.0015f, 0, -0.0004f}, {0.0015f, 1.0f, 0.0004f}, {0.9f, 0.88f, 0.85f}, Material::Plain, false);
        m_string = upload(st.data());
    }
}

void SceneView::drawMemorials(const Simulation& sim, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out,
                              std::vector<redline::LocalLight>* lights)
{
    const auto yawRot = [](float yaw) { return glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0))); };
    for (const memory::Memorial& m : sim.memorials().all()) {
        const float dist = glm::length(m.at - viewPos);
        if (dist > drawDistance * 0.6f)
            continue;
        // Laid out in a crescent facing `yaw` (towards the street): the photo and the bear at
        // the back, flowers fanned in front, candles all through.
        const glm::mat3 R = yawRot(m.yaw);
        const glm::vec3 fwd = R * glm::vec3(0, 0, 1), side = R * glm::vec3(1, 0, 0);
        const auto at = [&](float x, float z) { return m.at + side * x + fwd * z; };
        const uint32_t id = m.who;
        out.push_back({m_photo.get(), R * glm::mat3_cast(glm::angleAxis(-0.18f, glm::vec3(1, 0, 0))), at(0.0f, -0.25f)}); // (leaning back on its stand)
        out.push_back({m_teddy.get(), yawRot(m.yaw + 0.3f), at(0.32f, -0.2f)});
        for (int b = 0; b < m.flowers && b < 12; ++b) {
            const float u = (float(b) + 0.5f) / float(std::max(1, std::min(m.flowers, 12)));
            const float x = (u - 0.5f) * 1.2f + (hash01(id, b) - 0.5f) * 0.12f;
            const float z = -0.3f + 0.08f * float(b % 2) + hash01(id, b + 50) * 0.05f;
            // (stems towards the back, blooms out to the street)
            out.push_back({m_bouquet[(id + b) % 4].get(), yawRot(m.yaw + (u - 0.5f) * 0.9f + (hash01(id, b + 99) - 0.5f) * 0.3f), at(x, z)});
        }
        for (int c = 0; c < 4; ++c)
            out.push_back({m_card.get(), yawRot(m.yaw + (hash01(id, c + 300) - 0.5f) * 0.6f), at(-0.55f + 0.3f * float(c) + hash01(id, c) * 0.1f, -0.12f + 0.15f * hash01(id, c + 7))});
        const bool lit = dist < 60.0f;
        glm::vec3 glowAt{0.0f};
        int nlit = 0;
        for (int c = 0; c < m.candles && c < 18; ++c) {
            // Rows of candles in front, a few tucked between the flowers.
            const float row = float(c / 7), col = float(c % 7);
            const glm::vec3 p = at((col - 3.0f) * 0.11f + (hash01(id, c + 120) - 0.5f) * 0.04f + (c / 7) * 0.05f,
                                   0.05f + row * 0.12f + (hash01(id, c + 160) - 0.5f) * 0.04f);
            out.push_back({m_candle[(id + c * 7u) % 4].get(), glm::mat3(1.0f), p});
            // Some have gone out (wind, burnt down); the rest flicker.
            if (!lit || hash01(id, c + 200) < 0.18f)
                continue;
            const float f = 0.85f + 0.12f * std::sin(time * 11.0f + float(c) * 2.3f) + 0.08f * std::sin(time * 23.0f + float(c) * 5.1f);
            const float lean = 0.15f * std::sin(time * 3.0f + float(c));
            out.push_back({m_flame.get(), glm::mat3_cast(glm::angleAxis(lean, side)) * glm::mat3(1.0f, 0, 0, 0, f, 0, 0, 0, 1.0f),
                           p + glm::vec3(0, 0.168f, 0)});
            glowAt += p;
            ++nlit;
        }
        // Balloons tied to the photo's stand, bobbing on their ribbons.
        for (int k = 0; k < 3; ++k) {
            const glm::vec3 tie = at(-0.08f + 0.08f * float(k), -0.3f);
            const float sway = std::sin(time * (0.7f + 0.13f * float(k)) + float(k) * 2.0f);
            const glm::vec3 top = tie + glm::vec3(0, 1.25f + 0.15f * float(k), 0) + side * (0.18f * float(k - 1) + 0.12f * sway) +
                                  fwd * (0.06f * std::cos(time * 0.9f + float(k)));
            const glm::vec3 d = top - tie;
            const float len = glm::length(d);
            const glm::vec3 up = d / len, s = glm::normalize(glm::cross(up, fwd) + glm::vec3(1e-4f)), f2 = glm::cross(s, up);
            out.push_back({m_string.get(), glm::mat3(s, up * len, f2), tie});
            out.push_back({m_balloon[(id + k) % 3].get(), yawRot(m.yaw + 0.4f * sway + float(k)), top + glm::vec3(0, 0.2f, 0)});
        }
        if (lights && nlit > 0 && dist < 80.0f) {
            redline::LocalLight glow;
            glow.position = glowAt / float(nlit) + glm::vec3(0, 0.3f, 0);
            glow.radius = 2.5f + 0.1f * float(nlit);
            const float f = 0.9f + 0.1f * std::sin(time * 9.0f) * std::sin(time * 13.7f);
            glow.color = glm::vec3(1.0f, 0.55f, 0.22f) * (0.25f + 0.05f * float(nlit)) * f;
            lights->push_back(glow);
        }
    }
}

void SceneView::draw(const Simulation& sim, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out)
{
    for (const CrimeScene& sc : sim.crimeScenes()) {
        if (glm::length(sc.centre - viewPos) > drawDistance || sc.posts.size() < 2)
            continue;
        const glm::vec3 tie{0.0f, 1.0f, 0.0f};
        for (const glm::vec3& p : sc.posts)
            out.push_back({m_post.get(), glm::mat3(1.0f), p});
        // Tape between each post and the next, in a loop: it sags in the middle and ripples.
        for (size_t i = 0; i < sc.posts.size(); ++i) {
            const glm::vec3 a = sc.posts[i] + tie, b = sc.posts[(i + 1) % sc.posts.size()] + tie;
            const float span = glm::length(b - a);
            if (span < 0.3f || span > 30.0f)
                continue;
            const int pieces = std::clamp(int(span / 0.6f), 3, 24);
            const float sag = 0.012f * span * span / 4.0f + 0.03f; // (light tape pulled fairly tight)
            const glm::vec3 across = glm::normalize(glm::cross(b - a, glm::vec3(0, 1, 0)) + glm::vec3(1e-4f));
            glm::vec3 prev = a;
            for (int k = 1; k <= pieces; ++k) {
                const float u = float(k) / float(pieces);
                const float mid = 4.0f * u * (1.0f - u);
                const float flutter = std::sin(time * 6.3f + u * 9.0f + float(i) * 1.7f) * 0.025f * mid +
                                      std::sin(time * 2.1f + float(i)) * 0.04f * mid;
                const glm::vec3 p = glm::mix(a, b, u) - glm::vec3(0.0f, sag * mid, 0.0f) + across * flutter;
                const glm::vec3 seg = p - prev;
                const float len = glm::length(seg);
                if (len > 1e-3f) {
                    const glm::vec3 f = seg / len;
                    // Twisting a little as it flutters (the strip's face turns with the wind).
                    const float twist = flutter * 8.0f;
                    glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), f) + glm::vec3(1e-4f));
                    glm::vec3 up = glm::cross(f, side);
                    const glm::vec3 side2 = side * std::cos(twist) + up * std::sin(twist);
                    up = glm::cross(f, side2);
                    out.push_back({m_tape.get(), glm::mat3(side2, up, f * len), prev});
                }
                prev = p;
            }
        }
        for (size_t k = 0; k < sc.markers.size() && k < 9; ++k) {
            const float yaw = float((sc.caseId * 31u + uint32_t(k) * 17u) % 628u) / 100.0f;
            out.push_back({m_tents[k].get(), glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0))), sc.markers[k]});
        }
    }
}

} // namespace sandbox::investigation
