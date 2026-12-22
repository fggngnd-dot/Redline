#include "Brolly.h"

#include "../Geo.h"

#include <algorithm>
#include <array>

namespace deck::tokyo {

redline::MeshData blownUmbrella(int kind, int shape)
{
    static const glm::vec3 dyes[] = {{0.36f, 0.07f, 0.05f}, {0.10f, 0.12f, 0.26f}, {0.035f, 0.035f, 0.04f}, {0.42f, 0.10f, 0.16f}};
    kind = std::clamp(kind, 0, 3);
    const bool paper = kind < 2, broken = shape == 2;
    const glm::vec3 dye = dyes[kind];
    const int ribs = paper ? 40 : 8;
    const float wide = paper ? 0.62f : 0.55f, top = 0.98f;
    auto plain = [](glm::vec3 c) { return Skin{c, redline::Material::Plain, -1}; };
    const Skin steel = finish::gunmetal(), bamboo = plain({0.42f, 0.31f, 0.16f}), rib = paper ? bamboo : finish::chrome();
    Geo g;
    Rng rng(uint64_t(kind) * 31u + uint64_t(shape));
    g.bar({{0, -0.02f, 0}, {0, top * 0.6f, 0}, {broken ? 0.03f : 0.0f, top + 0.04f, broken ? 0.02f : 0.0f}}, paper ? 0.011f : 0.006f, paper ? bamboo : steel, 8);
    if (paper)
        g.turned({0, top - 0.03f, 0}, {{0.045f, 0}, {0.05f, 0.03f}, {0.02f, 0.06f}, {0, 0.07f}}, plain({0.03f, 0.03f, 0.03f}), 12);
    else
        g.bar({{0, 0, 0}, {0, -0.10f, 0}, {0, -0.13f, 0.02f}, {0, -0.13f, 0.06f}, {0, -0.10f, 0.08f}}, 0.011f, plain({0.10f, 0.05f, 0.025f}), 8);
    g.turned({0, top * 0.60f, 0}, {{0.016f, 0}, {0.016f, 0.05f}}, steel, 10); // the runner
    // Each rib: up past level like a goblet, or snapped at its joint and hanging.
    constexpr int kSteps = 4;
    std::vector<std::array<glm::vec3, kSteps + 1>> line(static_cast<size_t>(ribs));
    std::vector<bool> torn(size_t(ribs), false);
    for (int i = 0; i < ribs; ++i) {
        const float a = kTau * float(i) / float(ribs), side = std::sin(a * 2.0f + 0.6f);
        const float snap = broken && rng.unit() < 0.45f ? rng.range(-1.9f, -0.9f) : 0.0f, twist = broken ? rng.range(-0.18f, 0.18f) : rng.range(-0.03f, 0.03f);
        glm::vec2 p{0.02f, top}; // out, up
        float slope = broken ? rng.range(-0.35f, 0.55f) : 0.35f + 0.10f * side;
        for (int k = 0; k <= kSteps; ++k) {
            const float turn = a + twist * float(k) / kSteps;
            line[size_t(i)][size_t(k)] = {std::sin(turn) * p.x, p.y, std::cos(turn) * p.x};
            p += glm::vec2(std::cos(slope), std::sin(slope)) * (wide * 1.05f / kSteps);
            slope += broken ? (k == 1 ? snap : 0.05f) : k < 2 ? 0.28f : -0.05f;
        }
        torn[size_t(i)] = broken && rng.unit() < (paper ? 0.6f : 0.4f);
        const auto& l = line[size_t(i)];
        g.bar({l.begin(), l.end()}, paper ? 0.0028f : 0.0017f, rib, 5);
        if (!paper || i % 4 == 0) // the stretcher up from the runner
            g.bar({{0, top * 0.62f, 0}, l[2]}, 0.0015f, rib, 4);
    }
    for (int i = 0; i < ribs; ++i) {
        const auto &l = line[size_t(i)], &m = line[size_t((i + 1) % ribs)];
        const int from = torn[size_t(i)] ? int(rng.below(3)) : kSteps; // how far out the cloth is still on
        const glm::vec3 c = dye * (i % 2 ? 0.92f : 1.0f);
        for (int k = 0; k < kSteps; ++k) {
            glm::vec3 p0 = l[size_t(k)], p1 = l[size_t(k + 1)], p2 = m[size_t(k + 1)], p3 = m[size_t(k)];
            if (k >= from) { // a rag of it, let go of the next rib
                if (k > from + 1)
                    break;
                p2 = glm::mix(p1, p2, 0.45f) - glm::vec3(0, 0.05f, 0);
                p3 = glm::mix(p0, p3, k == from ? 0.8f : 0.45f);
            }
            // Slack between the ribs: a dip along the middle of each panel.
            const glm::vec3 a = (p0 + p3) * 0.5f, b = (p1 + p2) * 0.5f, dip{0, -0.10f * glm::distance(p1, p2), 0};
            const glm::vec3 q0 = a + dip * (float(k) / kSteps), q1 = b + dip;
            const Skin out = plain(c), in = plain(c * 0.6f);
            g.face(p0, p1, q1, q0, out), g.face(q0, q1, p2, p3, out);
            g.face(q0, q1, p1, p0, in), g.face(p3, p2, q1, q0, in);
        }
    }
    return std::move(g.data());
}

} // namespace deck::tokyo
