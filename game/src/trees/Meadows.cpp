#include "trees/Meadows.h"

#include "Island.h"
#include "Random.h"
#include "World.h"
#include "trees/CardKit.h"
#include "trees/Coast.h"
#include "trees/PlantKit.h"
#include "wild/WildCountry.h"

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>

namespace sandbox::trees {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;
using redline::Vertex;
using namespace cardkit;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kTau = 6.2831853f;

int g_layer = -1;

// ---- The card atlas ---------------------------------------------------------------
//
// Eight cells of 256 x 512 (trees/CardKit.h), rooted along the bottom:
//   0 big bluestem, summer: blue-green leaves, purple turkey-foot heads
//   1 big bluestem, fall: copper-red and bronze
//   2 big bluestem, winter: tawny, some of it bent over
//   3 switchgrass, summer: upright leaves, airy purple-green panicles
//   4 switchgrass, fall and winter: gold to buff
//   5 tussock sedge, green: a fountain of fine arching blades
//   6 tussock sedge, brown
//   7 young spring grass: short fresh blades
enum Cell { BluestemGreen, BluestemFall, BluestemWinter, SwitchGreen, SwitchGold, SedgeGreen, SedgeBrown, YoungGrass };

float smooth(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float noise2(glm::vec2 p, uint64_t seed)
{
    const glm::vec2 i = glm::floor(p), f = p - i;
    auto corner = [&](float dx, float dz) { return float(hashOf(seed, int64_t(i.x + dx), int64_t(i.y + dz)) >> 40) / float(1 << 24); };
    const glm::vec2 u = f * f * (3.0f - 2.0f * f);
    return glm::mix(glm::mix(corner(0, 0), corner(1, 0), u.x), glm::mix(corner(0, 1), corner(1, 1), u.x), u.y);
}

struct GrassColours {
    glm::vec3 leafFoot, leafTip, stalk, head;
};

// Big bluestem: a mound of long arching leaves, the flower stalks standing
// well over them with three (sometimes two or four) racemes spread at the top
// like a bird's foot.
void paintBluestem(Canvas& cv, int cell, const GrassColours& c, uint64_t seed, float slump)
{
    Random rng(seed);
    const Box box = cellBox(cell);
    const float bottom = float(box.hi.y) + 3.0f;
    for (int i = 0; i < 120; ++i) {
        const float x = rng.range(float(box.lo.x) + 30.0f, float(box.hi.x) - 30.0f);
        const glm::vec3 shade(rng.range(0.7f, 1.15f));
        const float h = rng.range(150.0f, 330.0f) * (1.0f - 0.3f * slump * rng.unit());
        const float side = rng.range(-1.0f, 1.0f);
        const float over = (0.25f + 0.6f * slump) * side;
        stroke(cv, box, {x, bottom}, {x + side * h * 0.3f + over * h * 0.6f, bottom - h * (1.0f - 0.45f * std::abs(over))}, side * h * 0.16f,
               rng.range(3.0f, 4.5f), 0.8f, c.leafFoot * shade, c.leafTip * shade);
    }
    for (int i = 0; i < 8; ++i) {
        const float x = rng.range(float(box.lo.x) + 50.0f, float(box.hi.x) - 50.0f);
        const glm::vec3 shade(rng.range(0.75f, 1.1f));
        const float h = rng.range(390.0f, 490.0f) * (1.0f - 0.25f * slump);
        const float lean = rng.range(-30.0f, 30.0f) + slump * rng.range(-60.0f, 60.0f);
        const glm::vec2 top = stem(cv, box, x, h, lean, 1.8f, c.stalk * 0.7f * shade, c.stalk * shade, rng.range(-8.0f, 8.0f));
        // A leaf or two up the stalk.
        leaf(cv, box, {x + lean * 0.4f, bottom - h * rng.range(0.35f, 0.6f)}, rng.chance(0.5f) ? 1.0f : -1.0f, rng.range(60.0f, 110.0f), 3.0f,
             c.leafFoot * shade, c.leafTip * shade, rng);
        const int racemes = rng.chance(0.7f) ? 3 : (rng.chance(0.5f) ? 2 : 4);
        for (int k = 0; k < racemes; ++k) {
            const float a = -kPi * 0.5f + (float(k) - float(racemes - 1) * 0.5f) * 0.32f + rng.range(-0.08f, 0.08f) + lean * 0.004f;
            const glm::vec2 dir(std::cos(a), std::sin(a));
            const float len = rng.range(44.0f, 64.0f);
            const glm::vec2 end = top + dir * len + glm::vec2(0.0f, len * 0.15f * slump);
            stroke(cv, box, top, end, rng.range(-5.0f, 5.0f), 1.8f, 1.2f, c.head * 0.8f * shade, c.head * shade);
            // Spikelets in pairs along each raceme, the anthers hanging off them in summer.
            for (int s = 1; s < 9; ++s) {
                const glm::vec2 q = top + (end - top) * (float(s) / 9.0f);
                const float sd = s % 2 == 0 ? 1.0f : -1.0f;
                oval(cv, box, q + glm::vec2(-dir.y, dir.x) * (sd * 1.6f), dir, 3.2f, 1.4f, c.head * rng.range(0.85f, 1.2f) * shade);
            }
        }
    }
}

// Switchgrass: a stiff upright clump, the open panicle spraying fine
// branches with tiny spikelets.
void paintSwitch(Canvas& cv, int cell, const GrassColours& c, uint64_t seed)
{
    Random rng(seed);
    const Box box = cellBox(cell);
    const float bottom = float(box.hi.y) + 3.0f;
    for (int i = 0; i < 120; ++i) {
        const float x = rng.range(float(box.lo.x) + 35.0f, float(box.hi.x) - 35.0f);
        const glm::vec3 shade(rng.range(0.7f, 1.15f));
        const float h = rng.range(200.0f, 340.0f);
        const float side = rng.range(-1.0f, 1.0f);
        stroke(cv, box, {x, bottom}, {x + side * h * 0.22f, bottom - h}, side * h * 0.08f, rng.range(3.0f, 4.5f), 0.8f, c.leafFoot * shade,
               c.leafTip * shade);
    }
    for (int i = 0; i < 12; ++i) {
        const float x = rng.range(float(box.lo.x) + 50.0f, float(box.hi.x) - 50.0f);
        const glm::vec3 shade(rng.range(0.75f, 1.1f));
        const float h = rng.range(380.0f, 480.0f);
        const float lean = rng.range(-25.0f, 25.0f);
        const glm::vec2 top = stem(cv, box, x, h, lean, 1.8f, c.stalk * 0.7f * shade, c.stalk * shade);
        const glm::vec2 axis = glm::normalize(glm::vec2(lean, -h));
        const float panicle = rng.range(110.0f, 150.0f);
        for (int b = 0; b < 16; ++b) {
            const float t = rng.range(0.0f, 1.0f);
            const glm::vec2 at = top - axis * (panicle * t);
            const float sd = rng.chance(0.5f) ? 1.0f : -1.0f;
            const float a = std::atan2(axis.y, axis.x) + sd * rng.range(0.35f, 0.75f);
            const float len = rng.range(30.0f, 70.0f) * (1.0f - 0.5f * (1.0f - t));
            const glm::vec2 end = at + glm::vec2(std::cos(a), std::sin(a)) * len;
            stroke(cv, box, at, end, sd * rng.range(2.0f, 6.0f), 1.3f, 0.9f, c.stalk * shade, c.head * shade);
            for (int s = 0; s < 5; ++s) {
                const glm::vec2 q = glm::mix(at, end, rng.range(0.35f, 1.0f)) + glm::vec2(rng.range(-3.0f, 3.0f), rng.range(-3.0f, 3.0f));
                oval(cv, box, q, end - at, 3.2f, 1.6f, c.head * rng.range(0.8f, 1.25f) * shade);
            }
        }
    }
}

// Tussock sedge: a fountain of fine blades spilling out from a tight crown.
void paintSedge(Canvas& cv, int cell, glm::vec3 foot, glm::vec3 tip, uint64_t seed)
{
    Random rng(seed);
    const Box box = cellBox(cell);
    const float bottom = float(box.hi.y) + 3.0f;
    const float mid = float(box.lo.x + box.hi.x) * 0.5f;
    for (int i = 0; i < 150; ++i) {
        const float x = mid + rng.range(-40.0f, 40.0f);
        const glm::vec3 shade(rng.range(0.65f, 1.15f));
        const float h = rng.range(170.0f, 340.0f);
        const float side = (x - mid) / 40.0f + rng.range(-0.4f, 0.4f);
        stroke(cv, box, {x, bottom}, {x + side * h * 0.55f, bottom - h * (0.95f - 0.35f * std::abs(side))}, side * h * 0.22f, rng.range(4.0f, 5.5f),
               0.7f, foot * shade, tip * shade);
    }
}

void paintYoung(Canvas& cv, int cell, uint64_t seed)
{
    Random rng(seed);
    const Box box = cellBox(cell);
    const glm::vec3 green(0.11f, 0.24f, 0.06f), dead(0.3f, 0.24f, 0.14f);
    for (int i = 0; i < 40; ++i) { // last year's thatch at the foot
        const float x = rng.range(float(box.lo.x) + 8.0f, float(box.hi.x) - 8.0f), y = float(box.hi.y) - rng.range(0.0f, 50.0f);
        stroke(cv, box, {x, y}, {x + rng.range(-60.0f, 60.0f), y - rng.range(0.0f, 25.0f)}, rng.range(-5.0f, 5.0f), 3.0f, 2.0f, dead * 0.8f, dead);
    }
    for (int i = 0; i < 150; ++i) {
        const float x = rng.range(float(box.lo.x) + 10.0f, float(box.hi.x) - 10.0f);
        const glm::vec3 shade(rng.range(0.65f, 1.15f));
        const float h = rng.range(110.0f, 330.0f);
        const float side = rng.range(-1.0f, 1.0f);
        stroke(cv, box, {x, float(box.hi.y) + 3.0f}, {x + side * h * 0.3f, float(box.hi.y) - h}, side * h * 0.12f, rng.range(6.0f, 9.0f), 1.0f,
               green * 0.55f * shade, green * 1.2f * shade);
    }
}

void drawMeadowAtlas(Canvas& cv)
{
    // Linear colours, measured off photographs of Midwestern prairie
    // restorations (blue-green in July, copper in October, buff in January).
    paintBluestem(cv, BluestemGreen,
                  {{0.06f, 0.12f, 0.07f}, {0.12f, 0.2f, 0.13f}, {0.11f, 0.14f, 0.07f}, {0.1f, 0.05f, 0.06f}}, 41, 0.0f);
    paintBluestem(cv, BluestemFall,
                  {{0.13f, 0.06f, 0.035f}, {0.33f, 0.15f, 0.08f}, {0.22f, 0.1f, 0.07f}, {0.17f, 0.1f, 0.07f}}, 42, 0.15f);
    paintBluestem(cv, BluestemWinter,
                  {{0.2f, 0.13f, 0.07f}, {0.46f, 0.33f, 0.18f}, {0.36f, 0.24f, 0.13f}, {0.42f, 0.32f, 0.21f}}, 43, 0.7f);
    paintSwitch(cv, SwitchGreen, {{0.07f, 0.14f, 0.05f}, {0.14f, 0.24f, 0.08f}, {0.14f, 0.2f, 0.08f}, {0.14f, 0.11f, 0.09f}}, 44);
    paintSwitch(cv, SwitchGold, {{0.22f, 0.16f, 0.08f}, {0.5f, 0.4f, 0.2f}, {0.42f, 0.32f, 0.16f}, {0.46f, 0.37f, 0.24f}}, 45);
    paintSedge(cv, SedgeGreen, {0.06f, 0.13f, 0.04f}, {0.15f, 0.27f, 0.07f}, 46);
    paintSedge(cv, SedgeBrown, {0.18f, 0.12f, 0.06f}, {0.42f, 0.32f, 0.17f}, 47);
    paintYoung(cv, YoungGrass, 48);
}

// ---- Grasses ------------------------------------------------------------------------

// A patch of clumps (about `radius` across), each three cards crossed at 60 degrees.
void grassPatch(MeshBuilder& mb, Random& rng, int clumps, float radius, float height, int cell, int otherCell, float otherShare, glm::vec3 tint,
                float lean)
{
    for (int k = 0; k < clumps; ++k) {
        const float a = rng.range(0.0f, kTau), r = std::sqrt(rng.unit()) * radius;
        const glm::vec3 foot(std::cos(a) * r, -0.04f, std::sin(a) * r);
        const float h = height * rng.range(0.78f, 1.12f);
        const float yaw0 = rng.range(0.0f, kPi);
        const glm::vec3 tilt(rng.range(-1.0f, 1.0f) * lean * h, 0.0f, rng.range(-1.0f, 1.0f) * lean * h);
        const int c = rng.chance(otherShare) ? otherCell : cell;
        const glm::vec3 t = tint * rng.range(0.85f, 1.12f);
        for (int j = 0; j < 3; ++j) {
            const float yaw = yaw0 + float(j) * (kPi / 3.0f);
            const glm::vec3 right(std::cos(yaw) * h * 0.24f, 0.0f, std::sin(yaw) * h * 0.24f);
            card(mb, g_layer, foot, right, h, c, t, tilt);
        }
    }
}

MeshData bluestem(int variant, Season s)
{
    MeshBuilder mb;
    Random rng(hashOf(0xB1E5ULL, variant, int(s)));
    const int clumps = 6 - (variant % 3);
    const float radius = 0.95f;
    // Variant 3 is the patch where switchgrass and bluestem mix.
    const float mix = variant == 3 ? 0.4f : 0.0f;
    switch (s) {
    case Season::Spring: grassPatch(mb, rng, clumps + 1, radius, 0.5f, YoungGrass, YoungGrass, 0.0f, glm::vec3(1.0f), 0.05f); break;
    case Season::Summer: grassPatch(mb, rng, clumps, radius, 1.6f, BluestemGreen, SwitchGreen, mix, glm::vec3(1.0f), 0.06f); break;
    case Season::EarlyFall:
        grassPatch(mb, rng, clumps, radius, 1.95f, BluestemGreen, SwitchGreen, mix, glm::vec3(1.12f, 1.0f, 0.82f), 0.07f);
        break;
    case Season::PeakFall: grassPatch(mb, rng, clumps, radius, 1.95f, BluestemFall, SwitchGold, mix, glm::vec3(1.0f), 0.08f); break;
    case Season::LateFall: grassPatch(mb, rng, clumps, radius, 1.85f, BluestemFall, SwitchGold, mix, glm::vec3(0.92f, 0.88f, 0.86f), 0.1f); break;
    default: grassPatch(mb, rng, clumps, radius, 1.35f, BluestemWinter, SwitchGold, mix * 0.6f, glm::vec3(0.95f), 0.16f); break;
    }
    return std::move(mb.data());
}

MeshData switchgrass(int variant, Season s)
{
    MeshBuilder mb;
    Random rng(hashOf(0x5C17ULL, variant, int(s)));
    const int clumps = 5 - (variant % 2);
    const float radius = 0.8f;
    switch (s) {
    case Season::Spring: grassPatch(mb, rng, clumps + 1, radius, 0.45f, YoungGrass, YoungGrass, 0.0f, glm::vec3(1.0f), 0.04f); break;
    case Season::Summer: grassPatch(mb, rng, clumps, radius, 1.35f, SwitchGreen, SwitchGreen, 0.0f, glm::vec3(1.0f), 0.04f); break;
    case Season::EarlyFall: grassPatch(mb, rng, clumps, radius, 1.55f, SwitchGreen, SwitchGold, 0.3f, glm::vec3(1.1f, 1.02f, 0.85f), 0.05f); break;
    case Season::PeakFall: grassPatch(mb, rng, clumps, radius, 1.55f, SwitchGold, SwitchGold, 0.0f, glm::vec3(1.0f), 0.05f); break;
    case Season::LateFall: grassPatch(mb, rng, clumps, radius, 1.5f, SwitchGold, SwitchGold, 0.0f, glm::vec3(0.88f, 0.84f, 0.8f), 0.07f); break;
    default: grassPatch(mb, rng, clumps, radius, 1.15f, SwitchGold, BluestemWinter, 0.3f, glm::vec3(0.82f, 0.78f, 0.74f), 0.14f); break;
    }
    return std::move(mb.data());
}

// ---- Forbs ----------------------------------------------------------------------------

// A flower head: `rays` petals round a disc, drooping by `droop` (radians below level).
void daisy(MeshBuilder& mb, glm::vec3 c, glm::vec3 up, float disc, float petal, int rays, float droop, glm::vec3 discC, glm::vec3 rayC, Random& rng)
{
    const glm::vec3 u = glm::normalize(glm::cross(up, std::abs(up.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0)));
    const glm::vec3 v = glm::cross(up, u);
    if (petal > 0.0f)
        for (int k = 0; k < rays; ++k) {
            const float a = kTau * float(k) / float(rays) + rng.range(-0.1f, 0.1f);
            const glm::vec3 out = u * std::cos(a) + v * std::sin(a);
            const float d = droop + rng.range(-0.15f, 0.15f);
            const glm::vec3 base = c + out * (disc * 0.8f);
            strip(mb, base, base + (out * std::cos(d) - up * std::sin(d)) * petal, petal * 0.26f, rayC * 0.9f, rayC * rng.range(0.95f, 1.1f));
        }
    // The disc: a short fat cone (the coneflower's dome, the compass plant's flat eye).
    tube(mb, c - up * (disc * 0.3f), c + up * (disc * 0.9f), disc, disc * 0.35f, 6, discC * 0.8f, discC);
}

// A forb's stalks: `n` from the foot, `height` tall, each with its leaves.
template <typename Top>
void forbStalks(MeshBuilder& mb, Random& rng, int n, float height, float spread, glm::vec3 stalkC, glm::vec3 leafC, int leaves, float leafLen,
                float leafWidth, Top&& top)
{
    for (int i = 0; i < n; ++i) {
        const float a = rng.range(0.0f, kTau);
        const glm::vec3 foot(std::cos(a) * spread * rng.unit(), -0.03f, std::sin(a) * spread * rng.unit());
        const float h = height * rng.range(0.75f, 1.1f);
        const glm::vec3 lean(rng.range(-0.12f, 0.12f), 1.0f, rng.range(-0.12f, 0.12f));
        const glm::vec3 tip = foot + lean * h;
        tube(mb, foot, tip, 0.006f + 0.004f * height, 0.004f, 3, stalkC * 0.85f, stalkC);
        for (int l = 0; l < leaves; ++l) {
            const float t = rng.range(0.08f, 0.7f);
            const float b = rng.range(0.0f, kTau);
            strapLeaf(mb, glm::mix(foot, tip, t), {std::cos(b), 0.0f, std::sin(b)}, rng.range(0.3f, 0.8f), rng.range(0.4f, 0.9f),
                      leafLen * rng.range(0.75f, 1.15f), leafWidth, leafC * 0.85f, leafC * rng.range(0.95f, 1.1f), 2);
        }
        top(tip, glm::normalize(lean));
    }
}

MeshData forb(int variant, Season s)
{
    MeshBuilder mb;
    Random rng(hashOf(0xF0B5ULL, variant, int(s)));
    const bool spring = s == Season::Spring;
    const bool dead = s == Season::LateFall || s == Season::Winter;
    const glm::vec3 green(0.24f, 0.36f, 0.13f), dry(0.42f, 0.33f, 0.22f), darkDry(0.24f, 0.18f, 0.12f);
    const glm::vec3 leafC = dead ? dry * 0.9f : s == Season::PeakFall ? glm::mix(green, dry, 0.7f) : s == Season::EarlyFall ? glm::mix(green, dry, 0.25f) : green;
    const glm::vec3 stalkC = dead || s == Season::PeakFall ? darkDry * 1.3f : glm::vec3(0.28f, 0.36f, 0.16f);
    switch (variant) {
    case 0: { // purple coneflower
        if (spring) {
            for (int l = 0; l < 9; ++l) {
                const float b = rng.range(0.0f, kTau);
                strapLeaf(mb, {0, 0, 0}, {std::cos(b), 0.0f, std::sin(b)}, rng.range(0.4f, 0.9f), 0.5f, rng.range(0.14f, 0.22f), 0.025f, green * 0.8f,
                          green, 2);
            }
            break;
        }
        const glm::vec3 pink(0.78f, 0.42f, 0.66f), cone(0.55f, 0.27f, 0.08f), black(0.08f, 0.06f, 0.05f);
        forbStalks(mb, rng, rng.range(4, 7), 0.78f, 0.16f, stalkC, leafC, dead ? 1 : 3, 0.13f, 0.018f, [&](glm::vec3 tip, glm::vec3 up) {
            if (s == Season::Summer)
                daisy(mb, tip, up, 0.016f, 0.052f, 13, 0.75f, cone, pink, rng);
            else if (s == Season::EarlyFall)
                daisy(mb, tip, up, 0.017f, rng.chance(0.4f) ? 0.035f : 0.0f, 9, 1.2f, cone * 0.6f, pink * 0.65f + dry * 0.3f, rng);
            else
                daisy(mb, tip, up, 0.016f, 0.0f, 0, 0.0f, black, black, rng); // the spiky black seed cone the goldfinches pick at
        });
        break;
    }
    case 1: { // compass plant
        // The big basal leaves, deeply cut, standing on edge (they turn north-south).
        const int basal = dead ? 3 : 6;
        for (int l = 0; l < basal; ++l) {
            const float b = (l % 2 == 0 ? 0.0f : kPi) + rng.range(-0.35f, 0.35f);
            const glm::vec3 out(std::cos(b), 0.0f, std::sin(b));
            const float len = rng.range(0.38f, 0.55f) * (spring ? 0.7f : 1.0f);
            strapLeaf(mb, {0, -0.02f, 0}, out, rng.range(0.9f, 1.25f), 0.6f, len, 0.06f, leafC * 0.8f, leafC, 3, kPi * 0.5f);
            for (int lobe = 1; lobe < 4; ++lobe) { // the lobes off each side
                const float t = float(lobe) / 4.0f;
                const glm::vec3 at = out * (len * t * 0.55f) + glm::vec3(0, len * t * 0.75f, 0);
                for (float sd : {-1.0f, 1.0f})
                    strip(mb, at, at + glm::normalize(out * 0.3f + glm::vec3(-out.z * sd, 0.4f, out.x * sd)) * (len * 0.22f), 0.03f, leafC * 0.9f, leafC);
            }
        }
        if (spring)
            break;
        const glm::vec3 yellow(0.92f, 0.72f, 0.12f), seedDisc(0.3f, 0.24f, 0.12f);
        forbStalks(mb, rng, rng.range(1, 2), 2.05f, 0.1f, stalkC, leafC, 4, 0.2f, 0.03f, [&](glm::vec3 tip, glm::vec3 up) {
            // Heads up the top of the stalk on short stalks of their own.
            for (int k = 0; k < 7; ++k) {
                const float down = rng.range(0.0f, 0.55f);
                const float a = rng.range(0.0f, kTau);
                const glm::vec3 c = tip - up * down + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * rng.range(0.04f, 0.1f);
                const glm::vec3 face = glm::normalize(glm::vec3(std::cos(a), 0.6f, std::sin(a)));
                if (s == Season::Summer)
                    daisy(mb, c, face, 0.018f, 0.05f, 16, 0.1f, glm::vec3(0.6f, 0.45f, 0.1f), yellow * rng.range(0.9f, 1.05f), rng);
                else if (s == Season::EarlyFall)
                    daisy(mb, c, face, 0.018f, rng.chance(0.3f) ? 0.04f : 0.0f, 12, 0.4f, seedDisc, yellow * 0.8f, rng);
                else
                    daisy(mb, c, face, 0.017f, 0.0f, 0, 0.0f, darkDry, darkDry, rng);
            }
        });
        break;
    }
    case 2: { // rough blazing star
        const glm::vec3 purple(0.55f, 0.22f, 0.62f), fluff(0.48f, 0.4f, 0.32f);
        if (spring) {
            for (int l = 0; l < 14; ++l) {
                const float b = rng.range(0.0f, kTau);
                kit::blade(mb, {0, 0, 0}, {std::cos(b), std::sin(b)}, rng.range(0.2f, 0.35f), 0.5f, 0.008f, green * 0.8f, green, 2);
            }
            break;
        }
        forbStalks(mb, rng, rng.range(4, 7), 0.95f, 0.14f, stalkC, leafC, 6, 0.12f, 0.006f, [&](glm::vec3 tip, glm::vec3 up) {
            // The spike of flower heads over the top third, opening from the top down.
            const float len = rng.range(0.25f, 0.38f);
            const glm::vec3 c = s == Season::Summer ? purple : s == Season::EarlyFall ? glm::mix(purple, fluff, 0.5f) : dead ? fluff * 0.8f : fluff;
            tube(mb, tip - up * len, tip + up * 0.02f, 0.018f, 0.012f, 5, c * 0.8f, c);
            kit::dots(mb, rng, tip - up * (len * 0.5f), glm::vec3(0.022f, len * 0.5f, 0.022f), 10, 0.012f, c, 0.15f);
        });
        break;
    }
    default: { // goldenrod
        const glm::vec3 gold(0.9f, 0.74f, 0.14f), bud(0.5f, 0.55f, 0.2f), fluff(0.62f, 0.58f, 0.5f);
        if (spring) {
            forbStalks(mb, rng, 6, 0.35f, 0.16f, glm::vec3(0.28f, 0.36f, 0.16f), green, 6, 0.08f, 0.012f, [](glm::vec3, glm::vec3) {});
            break;
        }
        forbStalks(mb, rng, rng.range(6, 9), 1.05f, 0.2f, stalkC, leafC, 7, 0.1f, 0.012f, [&](glm::vec3 tip, glm::vec3 up) {
            // The plume: arching side branches with their florets along the upper side.
            const glm::vec3 c = s == Season::Summer ? bud : (s == Season::EarlyFall || s == Season::PeakFall) ? gold : fluff * (dead ? 0.85f : 1.0f);
            const float a0 = rng.range(0.0f, kTau);
            for (int b = 0; b < 5; ++b) {
                const float a = a0 + float(b) * 1.3f;
                const glm::vec3 at = tip - up * rng.range(0.0f, 0.2f);
                const glm::vec3 out(std::cos(a), 0.0f, std::sin(a));
                const glm::vec3 mid = at + out * 0.07f + up * 0.04f, end = at + out * 0.14f - up * 0.02f;
                strip(mb, at, mid, 0.008f, stalkC, c * 0.8f);
                strip(mb, mid, end, 0.007f, c * 0.8f, c);
                kit::dots(mb, rng, (mid + end) * 0.5f + up * 0.012f, glm::vec3(0.045f, 0.016f, 0.045f), 5, 0.011f, c, 0.15f);
            }
        });
        break;
    }
    }
    return std::move(mb.data());
}

// ---- Marsh plants -----------------------------------------------------------------------

MeshData cattail(int variant, Season s)
{
    MeshBuilder mb;
    Random rng(hashOf(0xCA77ULL, variant, int(s)));
    glm::vec3 leafFoot(0.17f, 0.27f, 0.1f), leafTip(0.27f, 0.38f, 0.15f), head(0.3f, 0.17f, 0.08f);
    float tall = 2.0f, droop = 0.55f;
    bool spikes = true, fluffy = false;
    switch (s) {
    case Season::Spring: tall = 0.95f; spikes = false; leafTip = {0.3f, 0.43f, 0.16f}; break;
    case Season::Summer: break;
    case Season::EarlyFall: leafTip = {0.46f, 0.42f, 0.2f}; break;
    case Season::PeakFall: leafFoot = {0.36f, 0.32f, 0.16f}; leafTip = {0.56f, 0.46f, 0.26f}; head = {0.24f, 0.13f, 0.07f}; break;
    case Season::LateFall: leafFoot = {0.42f, 0.36f, 0.24f}; leafTip = {0.56f, 0.48f, 0.33f}; head = {0.22f, 0.13f, 0.08f}; droop = 0.8f; break;
    default: leafFoot = {0.45f, 0.38f, 0.27f}; leafTip = {0.6f, 0.53f, 0.4f}; head = {0.42f, 0.33f, 0.25f}; droop = 1.1f; tall = 1.6f; fluffy = true; break;
    }
    const int clumps = 2 + variant % 2;
    for (int c = 0; c < clumps; ++c) {
        const float a = rng.range(0.0f, kTau), r = rng.range(0.0f, 0.55f);
        const glm::vec3 foot(std::cos(a) * r, -0.05f, std::sin(a) * r);
        const float facing = rng.range(0.0f, kTau);
        for (int l = 0; l < 12; ++l) {
            // Leaves in a fan from the sheath, the outer ones arching over.
            const float b = facing + (l % 2 == 0 ? 0.0f : kPi) + rng.range(-0.5f, 0.5f);
            const float outer = float(l) / 12.0f;
            const float len = tall * rng.range(0.75f, 1.15f) * (1.0f - 0.25f * outer);
            const float broken = s == Season::Winter && rng.chance(0.3f) ? 0.55f : 1.0f; // snapped by wind and snow
            strapLeaf(mb, foot, {std::cos(b), 0.0f, std::sin(b)}, 1.45f - 0.35f * outer, droop * (0.4f + outer) * rng.range(0.7f, 1.2f), len * broken,
                      0.015f, leafFoot * rng.range(0.85f, 1.05f), leafTip * rng.range(0.9f, 1.1f), 4, rng.range(-0.8f, 0.8f));
        }
        if (!spikes)
            continue;
        for (int k = rng.range(1, 2); k > 0; --k) {
            const glm::vec3 lean(rng.range(-0.06f, 0.06f), 1.0f, rng.range(-0.06f, 0.06f));
            const float h = tall * rng.range(0.85f, 1.05f);
            const glm::vec3 top = foot + lean * h;
            tube(mb, foot, top, 0.009f, 0.005f, 4, leafFoot, leafFoot * 1.1f);
            // The "cigar" (the female flowers), the thin male spike over it in early summer.
            const float r0 = fluffy ? 0.024f : 0.017f;
            tube(mb, top - lean * 0.34f, top - lean * 0.15f, r0, r0 * (fluffy ? 1.2f : 0.95f), 6, head * 0.85f, head);
            if (s == Season::Summer)
                tube(mb, top - lean * 0.13f, top + lean * 0.04f, 0.006f, 0.004f, 3, glm::vec3(0.5f, 0.44f, 0.26f), glm::vec3(0.55f, 0.48f, 0.3f));
            if (fluffy) // the seed fluff bursting out of the winter heads
                kit::dots(mb, rng, top - lean * 0.24f, glm::vec3(0.04f, 0.09f, 0.04f), 6, 0.022f, glm::vec3(0.78f, 0.74f, 0.66f), 0.08f);
        }
    }
    return std::move(mb.data());
}

MeshData bulrush(int variant, Season s)
{
    MeshBuilder mb;
    Random rng(hashOf(0xB0A5ULL, variant, int(s)));
    const bool dead = s == Season::LateFall || s == Season::Winter;
    if (variant >= 2) {
        // Tussock sedge: a raised crown of fine blades (cards).
        const int cell = dead || s == Season::PeakFall ? SedgeBrown : SedgeGreen;
        const glm::vec3 tint = s == Season::EarlyFall ? glm::vec3(1.08f, 1.0f, 0.85f) : glm::vec3(1.0f);
        const float h = s == Season::Spring ? 0.45f : dead ? 0.55f : 0.75f;
        for (int c = 0; c < 2 + variant % 2; ++c) {
            const float a = rng.range(0.0f, kTau), r = rng.range(0.0f, 0.4f);
            const glm::vec3 foot(std::cos(a) * r, 0.0f, std::sin(a) * r);
            const float yaw0 = rng.range(0.0f, kPi);
            const float hh = h * rng.range(0.8f, 1.15f);
            for (int j = 0; j < 3; ++j) {
                const float yaw = yaw0 + float(j) * (kPi / 3.0f);
                card(mb, g_layer, foot, glm::vec3(std::cos(yaw), 0.0f, std::sin(yaw)) * (hh * 0.45f), hh, cell, tint * rng.range(0.9f, 1.1f));
            }
        }
        return std::move(mb.data());
    }
    // Softstem bulrush: a stand of round leafless stems, the spikelets drooping in a tuft at the top.
    glm::vec3 stemC(0.24f, 0.36f, 0.16f), tuftC(0.36f, 0.24f, 0.12f);
    if (s == Season::EarlyFall)
        stemC = {0.34f, 0.38f, 0.18f};
    else if (s == Season::PeakFall)
        stemC = {0.48f, 0.42f, 0.24f};
    else if (dead)
        stemC = {0.46f, 0.4f, 0.3f}, tuftC = {0.3f, 0.22f, 0.14f};
    const float tall = s == Season::Spring ? 0.8f : 1.7f;
    for (int i = 0; i < 22; ++i) {
        const float a = rng.range(0.0f, kTau), r = std::sqrt(rng.unit()) * 0.45f;
        const glm::vec3 foot(std::cos(a) * r, -0.05f, std::sin(a) * r);
        const float h = tall * rng.range(0.7f, 1.1f);
        float bend = rng.range(0.03f, 0.15f);
        if (s == Season::Winter && rng.chance(0.4f))
            bend = rng.range(0.4f, 0.9f); // knocked over
        const glm::vec3 out(std::cos(a + 0.4f), 0.0f, std::sin(a + 0.4f));
        const glm::vec3 mid = foot + glm::vec3(0, h * 0.55f, 0) + out * (bend * h * 0.2f);
        const glm::vec3 top = foot + glm::vec3(0, h * (1.0f - bend * 0.45f), 0) + out * (bend * h * 0.7f);
        strip(mb, foot, mid, 0.014f, stemC * 0.8f, stemC);
        strip(mb, mid, top, 0.011f, stemC, stemC * 1.08f);
        if (s != Season::Spring)
            for (int k = 0; k < 4; ++k) {
                const float b = rng.range(0.0f, kTau);
                const glm::vec3 d(std::cos(b) * 0.6f, -0.5f, std::sin(b) * 0.6f);
                strip(mb, top, top + d * rng.range(0.05f, 0.09f), 0.014f, tuftC, tuftC * 0.85f);
            }
    }
    return std::move(mb.data());
}

MeshData waterLily(int variant, Season s)
{
    MeshBuilder mb;
    if (s == Season::Winter)
        return std::move(mb.data()); // the pads die back under the ice
    Random rng(hashOf(0x1117ULL, variant, int(s)));
    const int pads = s == Season::Spring ? 5 : s == Season::LateFall ? 4 : 9 + variant * 2;
    const glm::vec3 green = s == Season::LateFall ? glm::vec3(0.36f, 0.28f, 0.14f) : s == Season::PeakFall ? glm::vec3(0.3f, 0.3f, 0.12f)
                                                                                                         : glm::vec3(0.16f, 0.3f, 0.1f);
    const glm::vec3 n(0, 1, 0);
    for (int i = 0; i < pads; ++i) {
        const float a = rng.range(0.0f, kTau), r = std::sqrt(rng.unit()) * 1.1f;
        const glm::vec3 c(std::cos(a) * r, 0.012f + 0.002f * float(i), std::sin(a) * r);
        const float radius = rng.range(0.12f, 0.22f) * (s == Season::Spring ? 0.6f : 1.0f);
        const float notch = rng.range(0.0f, kTau);
        const glm::vec3 col = green * rng.range(0.8f, 1.15f);
        const uint32_t centre = mb.vertex(Vertex{c, n, col * 0.9f, float(Material::Foliage)});
        const int segs = 12;
        uint32_t prev = 0;
        for (int k = 0; k <= segs; ++k) {
            // The slit from the edge to the stalk: the circle stops short of closing.
            const float t = notch + 0.18f + (kTau - 0.36f) * float(k) / float(segs);
            const glm::vec3 p = c + glm::vec3(std::cos(t), 0.0f, std::sin(t)) * radius;
            const uint32_t idx = mb.vertex(Vertex{p, n, col, float(Material::Foliage)});
            if (k > 0)
                mb.addTriangle(centre, idx, prev);
            prev = idx;
        }
    }
    if (s == Season::Summer)
        for (int f = 0; f < 1 + variant % 2; ++f) {
            // A white flower floating among the pads, petals cupped up round a yellow heart.
            const float a = rng.range(0.0f, kTau), r = rng.range(0.1f, 0.6f);
            const glm::vec3 c(std::cos(a) * r, 0.03f, std::sin(a) * r);
            daisy(mb, c, glm::vec3(0, 1, 0), 0.02f, 0.07f, 14, -0.6f, glm::vec3(0.95f, 0.75f, 0.15f), glm::vec3(0.95f, 0.94f, 0.88f), rng);
            daisy(mb, c + glm::vec3(0, 0.01f, 0), glm::vec3(0, 1, 0), 0.016f, 0.05f, 10, -1.0f, glm::vec3(0.95f, 0.75f, 0.15f), glm::vec3(0.98f, 0.97f, 0.92f), rng);
        }
    return std::move(mb.data());
}

} // namespace

redline::TextureLayerDesc meadowAtlas()
{
    Canvas cv;
    drawMeadowAtlas(cv);
    fillGaps(cv);
    redline::TextureLayerDesc d;
    d.name = "meadow_atlas";
    d.pixelsWidth = d.pixelsHeight = kAtlas;
    d.albedoPixels = toBytes(cv, 0);
    d.normalPixels = toBytes(cv, 1);
    d.armPixels = toBytes(cv, 2);
    d.tileMetres = 1.0f;
    d.normalStrength = 0.7f;
    d.flatColor = {0.2f, 0.22f, 0.1f};
    d.flatRoughness = 0.75f;
    return d;
}

void setMeadowAtlasLayer(int layer) { g_layer = layer; }

MeshData buildMeadowPlant(MeadowPlant plant, int variant, Season season)
{
    switch (plant) {
    case MeadowPlant::Bluestem: return bluestem(variant, season);
    case MeadowPlant::Switchgrass: return switchgrass(variant, season);
    case MeadowPlant::Forb: return forb(variant, season);
    case MeadowPlant::Cattail: return cattail(variant, season);
    case MeadowPlant::Bulrush: return bulrush(variant, season);
    case MeadowPlant::WaterLily: return waterLily(variant, season);
    default: return {};
    }
}

float prairieAt(const World& w, glm::vec2 p)
{
    const Island& isl = w.island();
    const float mountain = isl.mountainAmount(p);
    if (mountain > 0.2f)
        return 0.0f;
    const float h = isl.heightAt(p);
    if (h < 1.2f || h > 320.0f)
        return 0.0f;
    // Remnants and restorations in patches: a broad pattern with a finer one over it.
    const float n = 0.62f * noise2(p / 950.0f, 71) + 0.38f * noise2(p / 280.0f, 72);
    const float patch = smooth(0.5f, 0.6f, n);
    if (patch <= 0.0f)
        return 0.0f;
    const float cover = wild::forestCover(w, p);
    if (cover > 0.4f)
        return 0.0f;
    const float slope = glm::length(isl.slopeAt(p));
    return patch * (1.0f - smooth(0.12f, 0.35f, cover)) * (1.0f - smooth(0.05f, 0.2f, mountain)) * (1.0f - smooth(0.3f, 0.55f, slope));
}

WetHere wetAt(const World& w, glm::vec2 p, float ground)
{
    WetHere r;
    const Island& isl = w.island();
    // The mountain tarns and their streams.
    float level = 0.0f;
    if (isl.inlandWater(p, &level)) {
        r.water = true;
        r.level = level;
        r.depth = level - ground;
        for (const Island::Tarn& t : isl.tarns())
            if (glm::distance(p, t.centre) < t.radius) {
                r.still = true;
                break;
            }
        if (r.depth < 0.85f)
            r.marsh = smooth(0.85f, 0.3f, r.depth) * (r.still ? 1.0f : 0.5f);
        return r;
    }
    for (const Island::Tarn& t : isl.tarns()) {
        const float d = glm::distance(p, t.centre) - t.radius;
        if (d >= 0.0f && d < 16.0f) {
            const float above = ground - t.level;
            r.marsh = std::max(r.marsh, smooth(16.0f, 3.0f, d) * smooth(1.4f, 0.3f, above) * (0.5f + 0.5f * noise2(p / 30.0f, 74)));
        }
    }
    // The rivers and the lake: fresh water at sea level. Marsh in patches along
    // the low banks and out into the shallows; the salt coast is the coast's.
    if (ground < kWaterLevel + 2.2f && ground > kWaterLevel - 1.2f) {
        const RiverInfo rv = isl.river(p);
        const bool river = !rv.walled && rv.distance < rv.halfWidth + 45.0f;
        const bool lake = !river && isl.shoreDistance(p) < 45.0f;
        if ((river || lake) && isl.saltMarsh(p) < 0.05f && !nearSaltCoast(w, p)) {
            const float patch = smooth(0.3f, 0.46f, 0.7f * noise2(p / 140.0f, 75) + 0.3f * noise2(p / 35.0f, 76));
            if (ground < kWaterLevel) {
                r.water = true;
                r.level = kWaterLevel;
                r.depth = kWaterLevel - ground;
                // Into the shallows, not out in the channel.
                const float edge = river ? smooth(-7.0f, -2.0f, rv.distance - rv.halfWidth) : 1.0f;
                r.marsh = std::max(r.marsh, patch * smooth(0.8f, 0.25f, r.depth) * edge);
            } else {
                const float rel = ground - kWaterLevel;
                const float near = river ? smooth(45.0f, 10.0f, rv.distance - rv.halfWidth) : smooth(45.0f, 10.0f, isl.shoreDistance(p));
                r.marsh = std::max(r.marsh, patch * smooth(2.2f, 0.6f, rel) * near);
            }
        }
    }
    return r;
}

} // namespace sandbox::trees
