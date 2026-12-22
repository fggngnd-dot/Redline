// Piercings and jewelry on Teo (LB4, looks/JewelryRig): every piece finds its
// place on his body, chains hang round the neck at their length without
// stretching, rest on the chest (or the shirt) without going through it,
// swing when he moves and settle again, hoops hang under the lobes, a loose
// bracelet slides to the low side of the wrist.

#include "HumanBody.h"
#include "HumanDetail.h"
#include "body/Body.h"
#include "body/Jewels.h"
#include "looks/JewelryRig.h"

#include <redline/Skinning.h>
#include <redline/Textures.h>
#include <redline/physics/Humanoid.h>

#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

int g_failed = 0;

void check(bool ok, const char* what, double value)
{
    std::printf("[%s] %s (%.4g)\n", ok ? " ok " : "FAIL", what, value);
    if (!ok)
        ++g_failed;
}

using namespace sandbox;
using body::JewelMetal;
using body::JewelPiece;

// The body at rest, turned by `turn` (about the pelvis), in metres relative to the anchor.
struct Posed {
    std::vector<glm::mat4> bones;
    std::vector<redline::Vertex> skinned;
};
Posed pose(const redline::SkinnedMeshData& sk, const glm::mat4& turn)
{
    Posed p;
    const float u = glm::length(glm::vec3(sk.inverseBind[0][0]));
    p.bones.resize(sk.inverseBind.size());
    for (size_t b = 0; b < p.bones.size(); ++b)
        p.bones[b] = turn * glm::scale(glm::mat4(1.0f), glm::vec3(u)) * glm::inverse(sk.inverseBind[b]);
    redline::Bounds bb;
    redline::skinVertices(sk, p.bones, p.skinned, bb);
    return p;
}

// How far the chain's worst particle is under the surface it's nearest (metres; negative = inside).
float worstDepth(const JewelChain& ch, const std::vector<redline::Vertex>& skinned, glm::vec3 anchor)
{
    float worst = 1.0f;
    for (const glm::vec3& p : ch.at) {
        float best = 1e9f, depth = 0.0f;
        for (const redline::Vertex& v : skinned) {
            const int m = int(v.material + 0.5f);
            if (m == int(redline::Material::Strands) || m == int(redline::Material::Eye))
                continue;
            const float d = glm::length(p - (v.position + anchor));
            if (d < best)
                best = d, depth = glm::dot(p - (v.position + anchor), v.normal);
        }
        worst = std::min(worst, depth);
    }
    return worst;
}

// How far the chain is buried behind the body or the clothes, seen from in front (metres): for each
// link on his front, the most of him that lies further forward within a centimetre to either side.
// A double-sided garment can't fool this, unlike the nearest-vertex depth.
float buriedFromFront(const JewelChain& ch, const std::vector<redline::Vertex>& skinned, glm::vec3 anchor, glm::vec3 fwd)
{
    float worst = 0.0f;
    for (const glm::vec3& p : ch.at) {
        for (const redline::Vertex& v : skinned) {
            const int m = int(v.material + 0.5f);
            if (m == int(redline::Material::Strands) || m == int(redline::Material::Eye))
                continue;
            const glm::vec3 d = (v.position + anchor) - p;
            const float along = glm::dot(d, fwd);
            if (along > worst && along < 0.12f && glm::dot(d, d) - along * along < 0.008f * 0.008f)
                worst = along;
        }
    }
    return worst;
}

// How much longer the chain is than its links (a Verlet chain gives a little under its own weight).
float maxStretch(const JewelChain& ch)
{
    float sum = 0.0f;
    for (size_t i = 0; i < ch.at.size(); ++i)
        sum += glm::length(ch.at[(i + 1) % ch.at.size()] - ch.at[i]);
    return sum / (ch.link * float(ch.at.size())) - 1.0f;
}

glm::vec3 lowest(const JewelChain& ch)
{
    glm::vec3 lo = ch.at[0];
    for (const glm::vec3& p : ch.at)
        if (p.y < lo.y)
            lo = p;
    return lo;
}

} // namespace

int main()
{
    redline::TextureLibrary lib;
    registerHumanTextures(lib);
    if (!characterPack("teo")) {
        std::printf("assets/characters/teo missing: nothing to check\n");
        return 1;
    }
    redline::physics::HumanoidRig rig;
    std::string error;
    CharacterLook dressed;
    dressed.pack = "teo";
    dressed.outfit = {"jeans", "tee", "trainers"}; // a chain over his T-shirt
    CharacterLook bare = dressed;
    bare.outfit = {"jeans", "trainers"};
    redline::SkinnedMeshData bareBody, dressedBody;
    check(loadHumanBody(rig, bare, bareBody, &error) && loadHumanBody(rig, dressed, dressedBody, &error),
          "Teo's pack loads bare-chested and dressed", double(bareBody.bindPose.vertices.size()));

    {
        // Putting a chain on happens mid-game: fitting it (settling it on him) must not hitch for long.
        const auto t0 = std::chrono::steady_clock::now();
        const JewelryRig one = buildJewelry(dressedBody, {{JewelPiece::CubanChain, JewelMetal::Gold, 1e6f}});
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        check(one.placed == 1 && ms < 600.0, "fitting a chain to him takes a moment, not a stall (ms)", ms);
    }

    // Everything at once (one of each piece).
    std::vector<body::Jewel> all;
    for (int p = 0; p < body::kJewelPieces; ++p)
        all.push_back({JewelPiece(p), JewelMetal(p % 3), 1e6f});
    JewelryRig everything = buildJewelry(bareBody, all);
    check(everything.placed == body::kJewelPieces, "every piece finds its place on him", everything.placed);

    const Posed rest = pose(bareBody, glm::mat4(1.0f));
    const glm::vec3 anchor(0.0f);
    redline::Bounds b = poseJewelry(everything, bareBody, rest.bones, rest.skinned, anchor, 1.0f / 60.0f, {});
    const size_t verts = everything.mesh.vertices.size();
    check(b.valid() && verts > 2000 && !everything.mesh.indices.empty(), "the pieces are built as meshes", double(verts));
    for (int k = 0; k < 120; ++k)
        poseJewelry(everything, bareBody, rest.bones, rest.skinned, anchor, 1.0f / 60.0f, {});
    check(everything.mesh.vertices.size() == verts, "the mesh keeps its size frame to frame (updated in place)",
          double(everything.mesh.vertices.size()));
    {
        const auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < 120; ++k)
            poseJewelry(everything, bareBody, rest.bones, rest.skinned, anchor, 1.0f / 60.0f, {});
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 120.0;
        check(ms < 4.0, "all 17 pieces simulated and built in a few milliseconds a frame (ms)", ms);
    }
    bool metal = true;
    for (const redline::Vertex& v : everything.mesh.vertices)
        metal = metal && (int(v.material + 0.5f) == int(redline::Material::Metal) || int(v.material + 0.5f) == int(redline::Material::Plain));
    check(metal, "jewelry is bare metal (the watch dial plain)", 1.0);

    // Where the face pieces landed, against his eyes.
    glm::vec3 eyeL(0.0f), eyeR(0.0f);
    int nL = 0, nR = 0;
    for (const redline::Vertex& v : rest.skinned)
        if (int(v.material + 0.5f) == int(redline::Material::Eye))
            (v.position.x < 0.0f ? (eyeL += v.position, nL) : (eyeR += v.position, nR))++;
    eyeL /= float(std::max(nL, 1));
    eyeR /= float(std::max(nR, 1));
    const glm::vec3 eyes = (eyeL + eyeR) * 0.5f;
    const auto joint = [&](int b) { return glm::vec3(glm::inverse(bareBody.inverseBind[size_t(b)])[3]) * glm::length(glm::vec3(bareBody.inverseBind[0][0])); };
    glm::vec3 side = joint(redline::physics::UpperArmR) - joint(redline::physics::UpperArmL); // his right
    side = glm::normalize(glm::vec3(side.x, 0.0f, side.z));
    glm::vec3 hoopL, hoopR, septum, lip;
    jewelAt(everything, JewelPiece::LobeHoopL, hoopL);
    jewelAt(everything, JewelPiece::LobeHoopR, hoopR);
    jewelAt(everything, JewelPiece::Septum, septum);
    jewelAt(everything, JewelPiece::LipRing, lip);
    glm::vec3 fwd = glm::cross(glm::vec3(0, 1, 0), side);
    if (glm::dot(eyes - joint(redline::physics::Head), fwd) < 0.0f)
        fwd = -fwd;
    std::printf("  left hoop  %+.3f side %+.3f up %+.3f fwd (from the eyes)\n", glm::dot(hoopL - eyes, side), hoopL.y - eyes.y,
                glm::dot(hoopL - eyes, fwd));
    std::printf("  right hoop %+.3f side %+.3f up %+.3f fwd\n", glm::dot(hoopR - eyes, side), hoopR.y - eyes.y, glm::dot(hoopR - eyes, fwd));
    std::printf("  septum     %+.3f side %+.3f up %+.3f fwd\n", glm::dot(septum - eyes, side), septum.y - eyes.y, glm::dot(septum - eyes, fwd));
    std::printf("  lip ring   %+.3f side %+.3f up %+.3f fwd\n", glm::dot(lip - eyes, side), lip.y - eyes.y, glm::dot(lip - eyes, fwd));
    check(glm::dot(hoopL - eyes, side) < -0.055f && glm::dot(hoopR - eyes, side) > 0.055f,
          "the lobe hoops hang at the sides of his head", glm::dot(hoopR - hoopL, side));
    check(hoopL.y < eyes.y - 0.03f && hoopL.y > eyes.y - 0.11f && glm::dot(hoopL - eyes, fwd) < -0.02f,
          "...below eye level and behind the eyes, where ear lobes are", hoopL.y - eyes.y);
    check(std::fabs(glm::dot(septum - eyes, side)) < 0.006f && septum.y < eyes.y - 0.03f && glm::dot(septum - eyes, fwd) > 0.015f,
          "the septum ring hangs under the nose, on the middle line", septum.y - eyes.y);
    check(lip.y < septum.y - 0.004f && glm::dot(lip - eyes, side) < -0.003f && glm::dot(lip - eyes, fwd) > 0.01f,
          "the lip ring is on the lower lip, left of the middle", lip.y - septum.y);

    // A chain on its own: hangs, holds its length, doesn't go through him.
    for (int dressedCase = 0; dressedCase < 2; ++dressedCase) {
        const redline::SkinnedMeshData& sk = dressedCase ? dressedBody : bareBody;
        const Posed r = pose(sk, glm::mat4(1.0f));
        JewelryRig chain = buildJewelry(sk, {{JewelPiece::CubanChain, JewelMetal::Gold, 1e6f}});
        for (int k = 0; k < 180; ++k)
            poseJewelry(chain, sk, r.bones, r.skinned, anchor, 1.0f / 60.0f, {});
        const JewelChain& ch = chain.chains.at(0);
        if (const char* dump = std::getenv("JEWEL_DUMP")) {
            FILE* f = std::fopen((std::string(dump) + (dressedCase ? "_dressed.txt" : "_bare.txt")).c_str(), "w");
            for (const redline::Vertex& v : r.skinned)
                std::fprintf(f, "v %f %f %f %d %f %f %f\n", v.position.x, v.position.y, v.position.z, int(v.material + 0.5f), v.normal.x, v.normal.y, v.normal.z);
            for (const glm::vec3& p : ch.at)
                std::fprintf(f, "c %f %f %f\n", p.x, p.y, p.z);
            for (const glm::vec3& p : ch.rest)
                std::fprintf(f, "r %f %f %f\n", p.x, p.y, p.z);
            std::fclose(f);
        }
        const glm::vec3 lo = lowest(ch);
        float top = -1e9f;
        for (const glm::vec3& p : ch.at)
            top = std::max(top, p.y);
        const float depth = worstDepth(ch, r.skinned, anchor);
        std::printf("  %s: chain from %.3f down to %.3f (eyes %.3f), worst depth %.4f, stretch %.4f\n", dressedCase ? "dressed" : "bare",
                    top, lo.y, eyes.y, depth, maxStretch(ch));
        check(maxStretch(ch) < 0.025f, dressedCase ? "over the shirt: the links don't stretch" : "the links don't stretch",
              maxStretch(ch));
        check(top - lo.y > 0.07f && top - lo.y < 0.32f, dressedCase ? "over the shirt: it hangs down his chest" : "it hangs down his chest",
              top - lo.y);
        check(depth > -0.004f, dressedCase ? "over the shirt: it rests on the shirt, not inside it" : "it rests on the skin, not in it",
              depth);
        // Only the links that hang on his front: round the back of the neck the collar may cover it.
        JewelChain front = ch;
        front.at.clear();
        for (const glm::vec3& p : ch.at)
            if (glm::dot(p - anchor - eyes, fwd) > -0.12f && p.y < top - 0.04f)
                front.at.push_back(p);
        const float buried = buriedFromFront(front, r.skinned, anchor, fwd);
        std::printf("  %s: %zu front links, buried %.4f m at worst\n", dressedCase ? "dressed" : "bare", front.at.size(), buried);
        check(buried < 0.006f, dressedCase ? "over the shirt: nothing of the shirt hides the chain from in front"
                                           : "nothing of him hides the chain from in front",
              buried);
    }

    {
        // He runs and stops dead: the chain swings out ahead, then settles.
        JewelryRig chain = buildJewelry(bareBody, {{JewelPiece::CubanChain, JewelMetal::Gold, 1e6f}});
        for (int k = 0; k < 120; ++k)
            poseJewelry(chain, bareBody, rest.bones, rest.skinned, anchor, 1.0f / 60.0f, {});
        const glm::vec3 settled = lowest(chain.chains[0]);
        glm::vec3 at = anchor;
        for (int k = 0; k < 75; ++k) {
            // Sprinting at 6 m/s, then pulling up hard over a quarter second.
            const float speed = k < 60 ? 6.0f : 6.0f * float(75 - k) / 15.0f;
            at += fwd * (speed / 60.0f);
            poseJewelry(chain, bareBody, rest.bones, rest.skinned, at, 1.0f / 60.0f, {});
        }
        float swing = 0.0f;
        for (int k = 0; k < 30; ++k) {
            poseJewelry(chain, bareBody, rest.bones, rest.skinned, at, 1.0f / 60.0f, {});
            swing = std::max(swing, glm::dot(lowest(chain.chains[0]) - at - settled, fwd));
        }
        check(swing > 0.01f, "stopping dead from a run swings the chain out ahead", swing);
        for (int k = 0; k < 240; ++k)
            poseJewelry(chain, bareBody, rest.bones, rest.skinned, at, 1.0f / 60.0f, {});
        const float back = glm::length(lowest(chain.chains[0]) - at - settled);
        check(back < 0.02f, "...and it settles back on his chest", back);

        // Bent over 50 degrees: it hangs away from his chest, straight down.
        const glm::mat4 bend = glm::rotate(glm::mat4(1.0f), glm::radians(50.0f), glm::cross(glm::vec3(0, 1, 0), fwd)); // leaning forward
        const Posed bent = pose(bareBody, bend);
        for (int k = 0; k < 240; ++k)
            poseJewelry(chain, bareBody, bent.bones, bent.skinned, at, 1.0f / 60.0f, {});
        const JewelChain& ch = chain.chains[0];
        const glm::vec3 lo = lowest(ch);
        // Where it would be if it were glued to him (no physics).
        JewelChain glued = ch;
        for (size_t i = 0; i < glued.at.size(); ++i)
            glued.at[i] = glm::vec3(bend * glm::vec4(ch.rest[i], 1.0f)) + at;
        const glm::vec3 loGlued = lowest(glued);
        auto skinGap = [&](glm::vec3 p) {
            float nearest = 1e9f;
            for (const redline::Vertex& v : bent.skinned)
                if (int(v.material + 0.5f) == int(redline::Material::Skin))
                    nearest = std::min(nearest, glm::length(p - (v.position + at)));
            return nearest;
        };
        std::printf("  bent over: lowest link %.3f m off his skin (glued on: %.3f)\n", skinGap(lo), skinGap(loGlued));
        check(skinGap(lo) > skinGap(loGlued) + 0.01f && worstDepth(ch, bent.skinned, at) > -0.005f,
              "bent over, it falls away from his chest", skinGap(lo));

        // Wind blows it about.
        for (int k = 0; k < 120; ++k)
            poseJewelry(chain, bareBody, rest.bones, rest.skinned, at, 1.0f / 60.0f, {});
        const glm::vec3 calm = lowest(chain.chains[0]);
        JewelryWeather gale;
        gale.wind = side * 25.0f;
        for (int k = 0; k < 120; ++k)
            poseJewelry(chain, bareBody, rest.bones, rest.skinned, at, 1.0f / 60.0f, gale);
        check(glm::dot(lowest(chain.chains[0]) - calm, side) > 0.003f, "a gale pushes it sideways", glm::dot(lowest(chain.chains[0]) - calm, side));
    }

    {
        // Every chain, over his T-shirt, through a hard landing (falling at 8 m/s, stopped dead): it stays on him.
        const Posed dr = pose(dressedBody, glm::mat4(1.0f));
        for (JewelPiece piece : {JewelPiece::CubanChain, JewelPiece::RopeChain, JewelPiece::TagChain}) {
            JewelryRig c = buildJewelry(dressedBody, {{piece, JewelMetal::Silver, 1e6f}});
            glm::vec3 at(0.0f, 30.0f, 0.0f);
            for (int k = 0; k < 60; ++k) {
                at.y -= 8.0f / 60.0f;
                poseJewelry(c, dressedBody, dr.bones, dr.skinned, at, 1.0f / 60.0f, {});
            }
            for (int k = 0; k < 600; ++k)
                poseJewelry(c, dressedBody, dr.bones, dr.skinned, at, 1.0f / 60.0f, {});
            float off = 0.0f;
            for (size_t i = 0; i < c.chains[0].at.size(); ++i)
                off = std::max(off, glm::length(c.chains[0].at[i] - at - c.chains[0].rest[i]));
            const float depth = worstDepth(c.chains[0], dr.skinned, at);
            if (piece == JewelPiece::TagChain) {
                // The tags lie on the shirt, in front of it (not sunk in, not standing off it).
                const JewelChain& ch = c.chains[0];
                const glm::vec3 pin = ch.at[size_t(ch.tagFrom)];
                for (float t : {1.0f, 1.75f}) {
                    const glm::vec3 q = pin + (ch.tagAt - pin) * t;
                    float best = 1e9f, dep = 0.0f;
                    for (uint32_t v : ch.surface) {
                        const float d = glm::length(q - (dr.skinned[v].position + at));
                        if (d < best)
                            best = d, dep = glm::dot(q - (dr.skinned[v].position + at), dr.skinned[v].normal);
                    }
                    std::printf("  dog tag %s: %.4f m off the shirt (pin %.3f, tag %.3f below)\n", t > 1.5f ? "bottom" : "middle", dep,
                                pin.y - at.y, pin.y - ch.tagAt.y);
                    check(dep > -0.003f && dep < 0.015f, t > 1.5f ? "the dog tags' bottom edge rests on the shirt" : "the dog tags rest on the shirt",
                          dep);
                }
            }
            std::printf("  landing: %s ends %.3f m from where it rests, worst depth %.4f\n", body::jewelDef(piece).name, off, depth);
            check(off < 0.06f && depth > -0.006f, "a hard landing doesn't throw the chain off or into him (it may tuck under the collar a little)", off);
        }
    }

    {
        // Hoops: hang straight down at rest, swing when his head jerks, and settle.
        JewelryRig hoops = buildJewelry(bareBody, {{JewelPiece::LobeHoopL, JewelMetal::Gold, 1e6f}});
        for (int k = 0; k < 120; ++k)
            poseJewelry(hoops, bareBody, rest.bones, rest.skinned, anchor, 1.0f / 60.0f, {});
        const glm::vec3 pivot = rest.skinned[hoops.hoops[0].vertex].position;
        const glm::vec3 hang = glm::normalize(hoops.hoops[0].centre - pivot);
        check(hang.y < -0.8f, "a lobe hoop hangs below the hole", hang.y);
        glm::vec3 at = anchor;
        float swung = 0.0f;
        for (int k = 0; k < 40; ++k) {
            // His head jerks forward 10 cm in a sixth of a second, and stops.
            if (k < 10)
                at += fwd * 0.01f;
            poseJewelry(hoops, bareBody, rest.bones, rest.skinned, at, 1.0f / 60.0f, {});
            swung = std::max(swung, std::acos(std::clamp(glm::dot(glm::normalize(hoops.hoops[0].centre - at - pivot), hang), -1.0f, 1.0f)));
        }
        check(swung > 0.15f, "a sharp move swings it", swung);
        for (int k = 0; k < 300; ++k)
            poseJewelry(hoops, bareBody, rest.bones, rest.skinned, at, 1.0f / 60.0f, {});
        const float after = std::acos(std::clamp(glm::dot(glm::normalize(hoops.hoops[0].centre - at - pivot), hang), -1.0f, 1.0f));
        check(after < 0.05f, "...and it settles", after);
    }

    {
        // The bracelet slides to the low side of the wrist.
        JewelryRig br = buildJewelry(bareBody, {{JewelPiece::ChainBracelet, JewelMetal::Silver, 1e6f}});
        for (int k = 0; k < 120; ++k)
            poseJewelry(br, bareBody, rest.bones, rest.skinned, anchor, 1.0f / 60.0f, {});
        check(!br.rigids.empty() && br.rigids[0].slide.y < -0.003f, "a loose bracelet sags to the low side of the wrist",
              br.rigids.empty() ? 0.0 : br.rigids[0].slide.y);
        JewelryRig w = buildJewelry(bareBody, {{JewelPiece::Watch, JewelMetal::Black, 1e6f}});
        check(!w.rigids.empty() && w.rigids[0].radius > 0.02f && w.rigids[0].radius < 0.05f, "the watch fits round his wrist",
              w.rigids.empty() ? 0.0 : w.rigids[0].radius);
        JewelryRig rg = buildJewelry(bareBody, {{JewelPiece::SignetRing, JewelMetal::Gold, 1e6f}});
        check(!rg.rigids.empty() && rg.rigids[0].radius > 0.005f && rg.rigids[0].radius < 0.014f, "the signet ring fits his finger",
              rg.rigids.empty() ? 0.0 : rg.rigids[0].radius);
    }

    // The runtime body (no pack) still wears them.
    {
        CharacterLook plain = dressed;
        plain.pack.clear();
        redline::SkinnedMeshData plainBody;
        loadHumanBody(rig, plain, plainBody, &error);
        const JewelryRig j = buildJewelry(plainBody, {{JewelPiece::CubanChain, JewelMetal::Gold, 1e6f}, {JewelPiece::Watch, JewelMetal::Gold, 1e6f}});
        check(j.placed >= 1, "the plain runtime body wears a chain too", j.placed);
    }

    std::printf(g_failed ? "%d jewelry checks FAILED\n" : "All jewelry checks passed (%d failed)\n", g_failed);
    return g_failed ? 1 : 0;
}
