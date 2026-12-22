#include "looks/GroomCut.h"

#include <algorithm>
#include <cmath>

namespace sandbox {

float scalpCover(float m)
{
    if (m <= 0.0002f)
        return 0.0f;
    return 0.35f + 0.65f * std::min(1.0f, m / 0.006f);
}

bool cutGroom(redline::SkinnedMeshData& body, const GroomCut& gc, const GroomRegions& built, const GroomRegions& now,
              GroomCutState& state, const GroomColour& colour, const BeardLengths& beard)
{
    if (!gc.valid() && gc.scalp.empty())
        return false;
    bool same = state.any;
    for (int r = 0; r < kGroomRegions && same; ++r)
        same = std::fabs(state.applied[size_t(r)] - now[size_t(r)]) < 1e-4f;
    for (int r = 0; r < 4 && same; ++r)
        same = std::fabs(state.beard[size_t(r)] - beard[size_t(r)]) < 1e-4f;
    same = same && state.colour == colour;
    if (same)
        return false;
    state.colour = colour;
    state.applied = now;
    state.beard = beard;
    state.any = true;
    auto& vs = body.bindPose.vertices;
    GroomRegions ratio{}, length{};
    for (int r = 0; r < kGroomRegions; ++r) {
        ratio[size_t(r)] = built[size_t(r)] > 1e-4f ? std::clamp(now[size_t(r)] / built[size_t(r)], 0.0f, 1.0f) : 1.0f;
        length[size_t(r)] = std::max(0.0f, now[size_t(r)]);
    }
    for (const GroomCut::Card& c : gc.cards) {
        if (size_t(c.first) + c.count > vs.size())
            continue;
        float k = 0.0f, len = 0.0f;
        if (c.beard >= 0 && c.beard < 4) {
            // A beard card: its region's length now against what the beard groom was built as.
            const float b = gc.beardBuilt[size_t(c.beard)];
            len = std::max(0.0f, beard[size_t(c.beard)]);
            k = b > 1e-4f ? std::clamp(len / b, 0.0f, 1.0f) : 0.0f;
        } else {
            for (int r = 0; r < kGroomRegions; ++r) {
                k += c.region[size_t(r)] * ratio[size_t(r)];
                len += c.region[size_t(r)] * length[size_t(r)];
            }
        }
        // Clippers take the cards right off; the scalp shading (below) is the stubble.
        // (Only a cut shorter than the groom was built: his own taper keeps its short side cards.)
        // A beard under 3 mm is the face bake's stubble, no cards.
        const float target = c.beard >= 0 ? (len < 0.003f ? 0.0f : c.length * k)
                                          : (len < 0.007f && k < 0.999f ? 0.0f : c.length * k);
        const uint32_t across = uint32_t(std::max(c.across, 1));
        for (uint32_t side = 0; side < across; ++side) {
            // Walk this side of the card root to tip; past the cut, every vertex sits at the cut point.
            glm::vec3 cutAt(0.0f);
            bool cut = false;
            for (uint32_t i = side; i < c.count; i += across) {
                const glm::vec3 p = gc.full[size_t(c.full + i)];
                const float a = gc.fullArc[size_t(c.full + i)];
                if (!cut && a > target + 1e-6f) {
                    cut = true;
                    if (i < across) {
                        cutAt = p;
                    } else {
                        const glm::vec3 q = gc.full[size_t(c.full + i - across)];
                        const float qa = gc.fullArc[size_t(c.full + i - across)];
                        cutAt = glm::mix(q, p, std::clamp((target - qa) / std::max(a - qa, 1e-6f), 0.0f, 1.0f));
                    }
                }
                vs[size_t(c.first + i)].position = cut ? cutAt : p;
                // Dyed past the roots (a soft half-centimetre where the colours meet).
                if (gc.fullColour.size() == gc.full.size()) {
                    const glm::vec3 own = gc.fullColour[size_t(c.full + i)];
                    const float dyed = std::clamp((a - colour.grown) / 0.005f, 0.0f, 1.0f);
                    glm::vec3 tint = own;
                    if (dyed > 0.0f && colour.dye != colour.natural && c.beard < 0)
                        tint = glm::mix(own, glm::min(own * colour.dye / glm::max(colour.natural, glm::vec3(0.01f)), glm::vec3(1.0f)), dyed);
                    vs[size_t(c.first + i)].color = tint;
                }
            }
        }
        if (target <= 0.0f) {
            // Gone: the whole card folds onto its root (every side), so nothing shows.
            glm::vec3 root(0.0f);
            for (uint32_t i = 0; i < across && i < c.count; ++i)
                root += gc.full[size_t(c.full + i)];
            root /= float(std::min(across, std::max(c.count, 1u)));
            for (uint32_t i = 0; i < c.count; ++i)
                vs[size_t(c.first + i)].position = root;
        }
    }
    for (const GroomCut::Scalp& s : gc.scalp) {
        if (size_t(s.vertex) >= vs.size())
            continue;
        float len = 0.0f;
        for (int r = 0; r < kGroomRegions; ++r)
            len += s.region[size_t(r)] * length[size_t(r)];
        vs[size_t(s.vertex)].color = glm::mix(s.bare, gc.scalpHair, std::clamp(s.field * 1.6f, 0.0f, 1.0f) * scalpCover(len));
    }
    return true;
}

} // namespace sandbox
