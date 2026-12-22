#include "WorksPlan.h"

namespace deck::tokyo::plan {

std::vector<Board> decks()
{
    const float x0 = kFrame.x - 0.15f, x1 = kFrame.x + 2 * kBayX + 0.15f, z0 = kFrame.z - 0.1f, z1 = kFrame.z + 2 * kBayZ + 0.15f;
    auto on = [&](int floor, float ax, float az, float bx, float bz) {
        const float y = float(floor) * kStorey;
        return Board{{ax, y, az}, {bx, y + kPlank, bz}};
    };
    std::vector<Board> d{
        on(1, x0, z0, x1, z1),
        on(2, x0, z0, x1, 3.2f), on(2, x0, 3.2f, 16.2f, z1),
        on(3, x0, z0, x1, 2.6f), on(3, 23.4f, 2.6f, x1, 9.4f), on(3, x0, 9.4f, x1, z1),
        on(4, x0, z0, x1, 2.2f), on(4, 23.6f, 9.4f, x1, z1), // between these two, only the beam
    };
    for (int f = 1; f <= kFloors; ++f) { // the landings the ramps turn on
        d.push_back(on(f, kRampFrom - 1.3f, -1.40f, kRampFrom, z0));
        d.push_back(on(f, kRampTo, -1.40f, kRampTo + 1.3f, z0));
    }
    return d;
}

std::vector<Ramp> ramps()
{
    std::vector<Ramp> r;
    for (int k = 0; k < kFloors; ++k) {
        const bool up = k % 2 == 0;
        const float z = up ? kLaneA : kLaneB, y0 = k ? float(k) * kStorey + kPlank : 0.0f, y1 = float(k + 1) * kStorey + kPlank;
        r.push_back({{up ? kRampFrom : kRampTo, y0, z}, {up ? kRampTo : kRampFrom, y1, z}});
    }
    return r;
}

glm::mat3 slope(const Ramp& r)
{
    const glm::vec3 x = glm::normalize(r.to - r.from), z = glm::normalize(glm::cross(x, glm::vec3(0, 1, 0)));
    return {x, glm::cross(z, x), z};
}

std::vector<Solid> shibaSolids()
{
    std::vector<Solid> s;
    auto box = [&](glm::vec3 lo, glm::vec3 hi) { s.push_back({(lo + hi) * 0.5f, (hi - lo) * 0.5f}); };
    for (const Board& b : decks())
        box(b.lo - glm::vec3(0, 0.02f, 0), b.hi);
    for (const Ramp& r : ramps()) {
        const glm::mat3 t = slope(r);
        s.push_back({(r.from + r.to) * 0.5f - t[1] * 0.04f, {glm::distance(r.from, r.to) * 0.5f + 0.05f, 0.04f, kLane * 0.5f}, t});
        // The rail along its outer side.
        const float out = r.from.z > 0.0f ? 1.0f : -1.0f;
        if (out < 0.0f)
            s.push_back({(r.from + r.to) * 0.5f + glm::vec3(0, 0.55f, out * kLane * 0.5f), {glm::distance(r.from, r.to) * 0.5f, 0.5f, 0.03f}, t});
    }
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k) {
            const glm::vec3 c = kFrame + glm::vec3(kBayX * float(i), 0, kBayZ * float(k));
            box(c + glm::vec3(-0.13f, 0, -0.13f), c + glm::vec3(0.13f, kStorey * kFloors + 1.2f, 0.13f));
        }
    for (int f = 1; f <= kFloors; ++f)
        for (int i = 0; i < 3; ++i) {
            const float y = float(f) * kStorey, x = kFrame.x + kBayX * float(i), z = kFrame.z + kBayZ * float(i);
            box({x - 0.12f, y - 0.35f, kFrame.z}, {x + 0.12f, y, kFrame.z + 2 * kBayZ});
            box({kFrame.x, y - 0.35f, z - 0.12f}, {kFrame.x + 2 * kBayX, y, z + 0.12f});
        }
    box({-0.05f, 0, kShibaLo.y}, {0.05f, 2.4f, -3.5f}); // the hoarding
    box({-0.05f, 0, 3.5f}, {0.05f, 2.4f, kShibaHi.y});
    box({3.0f, 0, 9.0f}, {6.6f, 2.5f, 11.8f});          // the hut
    box({9.0f, 0, 9.6f}, {12.4f, 0.75f, 11.0f});        // steel, stacked
    box({9.0f, 0, -3.2f}, {12.0f, 0.95f, -1.9f});       // the compressor
    box(kForge + glm::vec3(-0.4f, 0, -0.35f), kForge + glm::vec3(0.4f, 0.8f, 0.35f));
    return s;
}

std::vector<Solid> yardSolids()
{
    std::vector<Solid> s;
    auto box = [&](glm::vec3 lo, glm::vec3 hi) { s.push_back({(lo + hi) * 0.5f, (hi - lo) * 0.5f}); };
    box(kHeap + glm::vec3(-1.7f, 0, -1.5f), kHeap + glm::vec3(1.7f, 0.7f, 1.5f));
    box(kHeap + glm::vec3(-0.9f, 0.7f, -0.8f), kHeap + glm::vec3(0.9f, 1.25f, 0.8f));
    box({8.6f, 0, -2.2f}, {10.4f, 1.3f, -1.0f}); // the tar boiler
    for (float z : {2.6f, 6.6f})                 // barriers along the kerb
        box({-0.15f, 0, z - 0.9f}, {0.15f, 1.0f, z + 0.9f});
    return s;
}

} // namespace deck::tokyo::plan
