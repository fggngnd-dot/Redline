// Does anybody standing still stay where they're put? Every captured stance is
// followed for two minutes, by how far the hips travel over the ground.
#include "Animation.h"
#include "People.h"

#include <algorithm>
#include <cstdio>

int main()
{
    int failures = 0;
    for (uint32_t way = 0; way < 7; ++way) {
        auto roam = [&](uint32_t seed) {
            glm::vec2 lo(1e9f), hi(-1e9f);
            for (float t = 0.0f; t < 120.0f; t += 0.1f) {
                sandbox::LocomotionState l;
                l.time = t;
                l.seed = seed;
                const glm::vec3 at = sandbox::locomotionPose(l).pelvisOffset;
                lo = glm::min(lo, glm::vec2(at.x, at.z));
                hi = glm::max(hi, glm::vec2(at.x, at.z));
            }
            return glm::length(hi - lo);
        };
        const uint32_t seed = 14 + way * 2;
        const float was = roam(seed), now = roam(deck::steady(seed));
        const bool ok = now < 0.4f; // shifting their weight, not walking
        failures += !ok;
        std::printf("  %s stance %u roams %.2f m, %.2f m as used\n", ok ? "ok  " : "FAIL", way, was, now);
    }
    std::printf(failures ? "%d FAILED\n" : "All good\n", failures);
    return failures != 0;
}
