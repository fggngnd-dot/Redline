// Renderer::pickSmokeVolumes: which smoke volumes are drawn this frame (see Renderer.h).
#include "redline/Renderer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <string>

#include "redline/Log.h"

namespace redline {

void Renderer::pickSmokeVolumes(const glm::vec3& cameraPos)
{
    std::vector<SmokeVolume>& vols = smokeVolumes;
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const float dt = m_keptSmokeTime < 0.0 ? 0.0f : float(std::clamp(now - m_keptSmokeTime, 0.0, 0.25));
    m_keptSmokeTime = now;
    // REDLINE_SMOKE_PICK=plain: the old cut (re-sorted every frame, no fades), for comparing; REDLINE_SMOKE_PICK_LOG=1
    // logs, once a second, how many of the drawn volumes changed from one frame to the next.
    static const bool plain = [] { const char* e = std::getenv("REDLINE_SMOKE_PICK"); return e && std::string(e) == "plain"; }();
    static const bool logSwaps = [] { const char* e = std::getenv("REDLINE_SMOKE_PICK_LOG"); return e && e[0] == '1'; }();
    const size_t wanted = vols.size();
    pickSmokeVolumesInner(cameraPos, dt, plain);
    if (logSwaps) {
        static std::vector<float> lastSeeds;
        static int swaps = 0, frames = 0, over = 0;
        static double since = now;
        int changed = 0;
        for (const SmokeVolume& v : vols)
            if (std::find(lastSeeds.begin(), lastSeeds.end(), v.seed) == lastSeeds.end())
                ++changed;
        swaps += lastSeeds.empty() ? 0 : changed;
        ++frames;
        over += wanted > kMaxSmokeVolumes ? 1 : 0;
        lastSeeds.clear();
        for (const SmokeVolume& v : vols)
            lastSeeds.push_back(v.seed);
        if (now - since > 1.0) {
            log::info("Smoke volumes: " + std::to_string(wanted) + " wanted, " + std::to_string(swaps) + " swapped in over " +
                      std::to_string(frames) + " frames (" + std::to_string(over) + " over the limit)");
            swaps = frames = over = 0;
            since = now;
        }
    }
}

void Renderer::pickSmokeVolumesInner(const glm::vec3& cameraPos, float dt, bool plain)
{
    std::vector<SmokeVolume>& vols = smokeVolumes;
    auto keptOf = [&](const SmokeVolume& v) {
        int best = -1;
        float bestD = 3.0f + 0.3f * v.radius;
        for (size_t k = 0; k < m_keptSmoke.size(); ++k) {
            if (std::abs(m_keptSmoke[k].seed - v.seed) > 1e-3f)
                continue;
            const float d = glm::length(m_keptSmoke[k].centre - v.centre);
            if (d < bestD)
                best = int(k), bestD = d;
        }
        return best;
    };
    if (plain) {
        if (vols.size() > kMaxSmokeVolumes) {
            auto look = [&](const SmokeVolume& v) {
                const float r = std::max(v.radius * std::max(v.stretch, 1.0f), 0.05f);
                return (glm::length(v.centre - cameraPos) - r) / r;
            };
            std::partial_sort(vols.begin(), vols.begin() + kMaxSmokeVolumes, vols.end(),
                              [&](const SmokeVolume& a, const SmokeVolume& b) { return look(a) < look(b); });
            vols.resize(kMaxSmokeVolumes);
        }
        return;
    }
    std::vector<KeptSmoke> next;
    if (vols.size() <= kMaxSmokeVolumes) {
        // All fit: drawn whole (a volume that had been cut off comes back over half a second, though).
        for (SmokeVolume& v : vols) {
            const int k = keptOf(v);
            const float w = k >= 0 && m_keptSmoke[size_t(k)].weight < 1.0f ? std::min(1.0f, m_keptSmoke[size_t(k)].weight + dt * 2.0f) : 1.0f;
            v.density *= w * w * (3.0f - 2.0f * w);
            next.push_back({v.centre, v.seed, w});
        }
        m_keptSmoke.swap(next);
        return;
    }
    // By how big each looks (its distance in its own radii, from its edge): by plain distance a few small dust
    // puffs at the camera's feet pushed a blast's whole cloud down the street off the list. One drawn last frame
    // counts as looking 1.6 times as near (nearer than that, a newcomer takes its place).
    struct Rank {
        float look;
        int kept;
        size_t index;
    };
    std::vector<Rank> ranks;
    ranks.reserve(vols.size());
    for (size_t i = 0; i < vols.size(); ++i) {
        const SmokeVolume& v = vols[i];
        const float r = std::max(v.radius * std::max(v.stretch, 1.0f), 0.05f);
        float look = (glm::length(v.centre - cameraPos) - r) / r;
        const int k = keptOf(v);
        if (k >= 0)
            look = look > 0.0f ? look / 1.6f : look - 0.5f;
        ranks.push_back({look, k, i});
    }
    std::partial_sort(ranks.begin(), ranks.begin() + kMaxSmokeVolumes, ranks.end(),
                      [](const Rank& a, const Rank& b) { return a.look < b.look; });
    std::vector<SmokeVolume> out;
    out.reserve(kMaxSmokeVolumes);
    for (size_t j = 0; j < kMaxSmokeVolumes; ++j) {
        SmokeVolume v = vols[ranks[j].index];
        // A newcomer (over budget: one the cut used to leave out) fades in; one already there carries on.
        const float w0 = ranks[j].kept >= 0 ? m_keptSmoke[size_t(ranks[j].kept)].weight : 0.0f;
        const float w = std::min(1.0f, w0 + dt * 2.0f);
        v.density *= w * w * (3.0f - 2.0f * w);
        next.push_back({v.centre, v.seed, w});
        out.push_back(v);
    }
    // The ones cut off are remembered as not drawn, so that when there is room again they fade back in.
    for (size_t j = kMaxSmokeVolumes; j < ranks.size() && next.size() < 64; ++j)
        next.push_back({vols[ranks[j].index].centre, vols[ranks[j].index].seed, 0.0f});
    vols.swap(out);
    m_keptSmoke.swap(next);
}

} // namespace redline
