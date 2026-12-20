#include "investigation/SceneView.h"

#include "Simulation.h"
#include "investigation/Cases.h"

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
}

SceneView::~SceneView() = default;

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
