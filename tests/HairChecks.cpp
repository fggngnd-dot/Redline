// Headless checks for moving hair (game/src/HairSim.h): hair at rest stays
// put, swings behind a head that moves and bounces back, blows downwind,
// hangs heavier when wet, gets messy after a beating and never stretches,
// goes through the skull or turns into NaNs.
// Prints a line per check; exits non-zero if any fail.

#include "HairSim.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <redline/physics/Humanoid.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace sandbox;

namespace {

int g_failed = 0;

void check(bool ok, const char* what, const std::string& detail = {})
{
    std::printf("[%s] %s%s%s\n", ok ? " ok " : "FAIL", what, detail.empty() ? "" : ": ", detail.c_str());
    if (!ok)
        ++g_failed;
}

std::string fmt(const char* f, double a, double b = 0.0, double c = 0.0)
{
    char buf[256];
    std::snprintf(buf, sizeof buf, f, a, b, c);
    return buf;
}

constexpr int kBones = redline::physics::BoneCount;
constexpr int kHead = redline::physics::Head;

// A head at the origin of its own space (model = metres), long hair hanging
// 0.35 m from six pivots round the skull.
struct Setup {
    HairRig rig;
    redline::SkinnedMeshData skin;
    Setup(float length)
    {
        rig.guides = kHairGuides;
        rig.headCentre = {0.0f, 0.0f, 0.0f};
        rig.headRadius = 0.1f;
        rig.length = length;
        for (int g = 0; g < kHairGuides; ++g) {
            const float a = (float(g) + 0.5f) * 6.2831853f / float(kHairGuides);
            const glm::vec3 d(std::sin(a), 0.0f, std::cos(a));
            rig.pivot[size_t(g)] = d * 0.075f + glm::vec3(0.0f, 0.055f, 0.0f);
            rig.tip[size_t(g)] = d * 0.12f + glm::vec3(0.0f, -length, 0.0f);
        }
        skin.inverseBind.assign(size_t(kBones + kHairGuides), glm::mat4(1.0f));
    }
};

glm::vec3 tipOf(const std::vector<glm::mat4>& bones, const Setup& s, int g, const glm::vec3& anchor)
{
    return anchor + glm::vec3(bones[size_t(kBones + g)] * glm::vec4(s.rig.tip[size_t(g)], 1.0f));
}

// Runs `seconds` with the head at head(t), returns the largest tip offset from rest seen, and the last one.
struct Run {
    float maxOffset = 0.0f, lastOffset = 0.0f, maxStretch = 0.0f, minSkull = 1e9f;
    bool finite = true;
    glm::vec3 lastShift{0.0f};
};

template <typename HeadAt>
Run simulate(const Setup& s, HairState& st, float seconds, HeadAt headAt, const HairWeather& w, float t0 = 0.0f)
{
    Run r;
    std::vector<glm::mat4> bones(size_t(kBones), glm::mat4(1.0f));
    const float dt = 1.0f / 60.0f;
    for (int i = 0, n = int(seconds / dt); i < n; ++i) {
        const glm::vec3 head = headAt(t0 + float(i) * dt);
        const glm::vec3 anchor = head - glm::vec3(0.0f, 0.7f, 0.0f); // the pelvis, below
        bones[size_t(kHead)] = glm::translate(glm::mat4(1.0f), head - anchor);
        updateHair(st, s.rig, s.skin, bones, anchor, dt, w, 99);
        for (int g = 0; g < kHairGuides; ++g) {
            const glm::vec3 tip = tipOf(bones, s, g, anchor);
            const glm::vec3 rest = head + s.rig.tip[size_t(g)];
            const glm::vec3 pivot = head + s.rig.pivot[size_t(g)];
            const float off = glm::length(tip - rest);
            r.finite = r.finite && std::isfinite(tip.x) && std::isfinite(tip.y) && std::isfinite(tip.z);
            r.maxOffset = std::max(r.maxOffset, off);
            r.maxStretch = std::max(r.maxStretch, std::abs(glm::length(tip - pivot) - glm::length(rest - pivot)));
            if (g == 0) {
                r.lastOffset = off;
                r.lastShift = tip - rest;
            }
        }
        r.minSkull = std::min(r.minSkull, glm::length(st.tip[0] - (head + s.rig.headCentre)));
    }
    return r;
}

} // namespace

int main()
{
    const Setup longHair(0.35f), shortHair(0.05f);
    const HairWeather calm{};

    {
        HairState st;
        const Run r = simulate(longHair, st, 3.0f, [](float) { return glm::vec3(5.0f, 1.6f, 5.0f); }, calm);
        check(r.finite && r.maxOffset < 0.002f, "Still head, no wind: the hair stays where it hangs", fmt("moved %.4f m", r.maxOffset));
    }
    {
        // Walk along +X at 1.4 m/s, then stop: the hair trails, swings past and settles.
        HairState st;
        auto walk = [](float t) { return glm::vec3(std::min(t, 1.0f) * 1.4f, 1.6f, 0.0f); };
        const Run moving = simulate(longHair, st, 1.0f, walk, calm);
        const Run stopped = simulate(longHair, st, 4.0f, walk, calm, 1.0f);
        check(moving.lastShift.x < -0.005f, "Walking: long hair trails behind the head", fmt("tip %.3f m along the walk", moving.lastShift.x));
        check(stopped.maxOffset > 0.01f && stopped.lastOffset < 0.01f, "Stopping: it swings forward and settles",
              fmt("swing %.3f m, at rest %.4f m", stopped.maxOffset, stopped.lastOffset));
    }
    {
        // A sharp shake of the head: long hair swings much more than a crop.
        HairState a, b;
        auto shake = [](float t) { return glm::vec3(0.06f * std::sin(t * 25.0f), 1.6f, 0.0f); };
        const Run rl = simulate(longHair, a, 1.5f, shake, calm);
        const Run rs = simulate(shortHair, b, 1.5f, shake, calm);
        check(rl.maxOffset > rs.maxOffset * 3.0f, "A shake: long hair swings, a crop barely moves", fmt("long %.3f m, short %.3f m", rl.maxOffset, rs.maxOffset));
        check(rl.maxStretch < 0.002f && rl.finite, "Strands never stretch (or go NaN)", fmt("stretch %.4f m", rl.maxStretch));
        check(rl.minSkull > longHair.rig.headRadius, "Tips stay outside the skull", fmt("closest %.3f m", rl.minSkull));
    }
    {
        // Wind from the west (+X) at 8 m/s: the hair blows east; wet hair much less.
        HairState dry, wet;
        auto still = [](float) { return glm::vec3(0.0f, 1.6f, 0.0f); };
        const Run rd = simulate(longHair, dry, 3.0f, still, {glm::vec3(8.0f, 0.0f, 0.0f), 0.0f});
        const Run rw = simulate(longHair, wet, 3.0f, still, {glm::vec3(8.0f, 0.0f, 0.0f), 1.0f});
        check(rd.lastShift.x > 0.03f, "Wind: hair blows downwind", fmt("tip %.3f m downwind", rd.lastShift.x));
        check(rw.lastShift.x < rd.lastShift.x * 0.6f, "Wet hair: heavy, hardly lifts in the wind",
              fmt("wet %.3f m vs dry %.3f m", rw.lastShift.x, rd.lastShift.x));
        check(wet.wet > 0.9f, "Rain soaks it", fmt("wet %.2f", wet.wet));
    }
    {
        // A beating (the head thrown about hard): the hair is left messy, and it settles over minutes.
        HairState st;
        auto thrown = [](float t) { return glm::vec3(0.25f * std::sin(t * 18.0f), 1.6f + 0.15f * std::sin(t * 23.0f), 0.0f); };
        simulate(longHair, st, 3.0f, thrown, calm);
        const float messy = st.mess;
        simulate(longHair, st, 120.0f, [](float) { return glm::vec3(0.0f, 1.6f, 0.0f); }, calm, 3.0f);
        check(messy > 0.3f, "A fight leaves the hair messy", fmt("mess %.2f", messy));
        check(st.mess < messy * 0.75f, "...and it settles over time", fmt("mess %.2f after two minutes", st.mess));
    }
    {
        // A teleport doesn't fling the hair across the map.
        HairState st;
        simulate(longHair, st, 1.0f, [](float) { return glm::vec3(0.0f, 1.6f, 0.0f); }, calm);
        const Run r = simulate(longHair, st, 0.05f, [](float) { return glm::vec3(900.0f, 1.6f, -300.0f); }, calm);
        check(r.maxOffset < 0.05f, "A teleport starts the hair at rest", fmt("moved %.3f m", r.maxOffset));
    }
    {
        // Skins without moving hair (or far-away people): the extra bones just follow the head.
        redline::SkinnedMeshData skin;
        skin.inverseBind.assign(size_t(kBones + kHairGuides), glm::mat4(1.0f));
        std::vector<glm::mat4> bones(size_t(kBones), glm::mat4(1.0f));
        bones[size_t(kHead)] = glm::translate(glm::mat4(1.0f), glm::vec3(1, 2, 3));
        restHair(skin, bones);
        bool same = bones.size() == size_t(kBones + kHairGuides);
        for (size_t b = size_t(kBones); b < bones.size() && same; ++b)
            same = bones[b] == bones[size_t(kHead)];
        check(same, "Resting hair bones follow the head");
    }

    std::printf("%s\n", g_failed ? "Some hair checks FAILED" : "All hair checks passed");
    return g_failed ? 1 : 0;
}
