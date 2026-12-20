// Character packs (tools/characters/build_character.py): Teo's Blender-built
// pack loads, carries its own shape and skin maps, and binds to the same
// skeleton as the runtime body.

#include "CharacterMeshes.h"
#include "ClothSim.h"
#include "FaceSim.h"
#include "HairSim.h"
#include "HumanBody.h"
#include "HumanDetail.h"

#include <redline/Mesh.h>
#include <redline/Textures.h>
#include <redline/physics/Humanoid.h>

#include <glm/gtc/matrix_transform.hpp>
#include <redline/anim/Skeleton.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

namespace {

int g_failed = 0;

void check(bool ok, const char* what, double value)
{
    std::printf("[%s] %s (%.4g)\n", ok ? " ok " : "FAIL", what, value);
    if (!ok)
        ++g_failed;
}

} // namespace

int main()
{
    using namespace sandbox;
    redline::TextureLibrary lib;
    registerHumanTextures(lib);
    const CharacterPack* teo = characterPack("teo");
    check(teo != nullptr, "Teo's character pack is found and registered", teo ? 1.0 : 0.0);
    if (!teo) {
        std::printf("assets/characters/teo missing: nothing else to check\n");
        return 1;
    }
    check(teo->valid() && teo->faceLayer >= 0 && !teo->headLayers.empty(), "body, head and face layers", double(teo->headLayers.size()));
    check(teo->faceUV.size() > 1500, "the face has its own UV layout (faces)", double(teo->faceUV.size()));
    check(teo->margin >= 0.0f && teo->margin < 0.25f, "head tiles overlap a little at most", teo->margin);

    redline::physics::HumanoidRig rig;
    CharacterLook runtimeLook;
    CharacterLook packLook;
    packLook.pack = "teo";
    redline::SkinnedMeshData runtimeBody, packBody;
    std::string error;
    const bool okRuntime = loadHumanBody(rig, runtimeLook, runtimeBody, &error);
    const bool okPack = loadHumanBody(rig, packLook, packBody, &error);
    check(okRuntime && okPack, "both bodies load", okPack ? 1.0 : 0.0);
    if (!okRuntime || !okPack) {
        std::printf("%s\n", error.c_str());
        return 1;
    }

    const auto& pv = packBody.bindPose.vertices;
    const float height = packBody.bindPose.bounds.max.y - packBody.bindPose.bounds.min.y;
    // (The bind pose is in the base mesh's decimetres; inverse binds scale it to the rig.)
    check(height > 15.0f && height < 22.0f, "Teo's bind pose is a whole standing body (dm)", height);
    check(packBody.weights.size() == pv.size(), "every vertex is skinned", double(packBody.weights.size()));

    // Skin faces use the pack's layers: the head tiles and the body layer.
    std::set<int> headLayers(teo->headLayers.begin(), teo->headLayers.end());
    headLayers.insert(teo->faceLayer);
    int onHead = 0, onBody = 0, outside = 0;
    float headTop = -1e9f, headBottom = 1e9f;
    for (const redline::Vertex& v : pv) {
        const int layer = int(v.layer + 0.5f);
        if (headLayers.count(layer)) {
            ++onHead;
            headTop = std::max(headTop, v.position.y);
            headBottom = std::min(headBottom, v.position.y);
            if (v.uv.x < -0.001f || v.uv.x > 1.001f || v.uv.y < -0.001f || v.uv.y > 1.001f)
                ++outside;
        } else if (layer == teo->bodyLayer) {
            ++onBody;
        }
    }
    check(onHead > 2000, "the face and head use the face and head layers (vertices)", onHead);
    check(onBody > 200, "hands and neck use the body layer (vertices)", onBody);
    check(outside == 0, "every head vertex lands inside its tile", outside);
    const float headFrom = (headBottom - packBody.bindPose.bounds.min.y) / height;
    check(headFrom > 0.75f, "the head tiles stay on the head and neck (fraction of height)", headFrom);

    // Teo's own shape: broader and differently proportioned than the runtime default man.
    // (The bodies' own extent: hair cards left out, they differ by groom.)
    auto skinBox = [](const redline::SkinnedMeshData& m) {
        redline::Bounds b;
        for (const redline::Vertex& v : m.bindPose.vertices)
            if (int(v.material + 0.5f) != int(redline::Material::Strands))
                b.include(v.position);
        return b.max - b.min;
    };
    const glm::vec3 rs = skinBox(runtimeBody);
    const glm::vec3 ps = skinBox(packBody);
    const float moved = glm::length(rs / rs.y - ps / ps.y);
    check(moved > 0.002f, "his shape is his own (proportions differ)", moved);
    check(packBody.bindPose.indices.size() > runtimeBody.bindPose.indices.size() * 9 / 10,
          "as many triangles as the runtime body", double(packBody.bindPose.indices.size() / 3));

    // --- C2: the wardrobe (tools/characters/build_wardrobe.py) ---
    check(teo->garments.size() == 4, "Teo's wardrobe: jeans, tee, bomber, trainers", double(teo->garments.size()));
    for (const Garment& g : teo->garments) {
        bool ok = g.layer >= 0 && g.vertices.size() > 1000 && g.triangles.size() > 1000 && !g.hides.empty();
        for (const GarmentVertex& v : g.vertices)
            ok = ok && std::abs(v.weight.x + v.weight.y + v.weight.z - 1.0f) < 0.02f;
        std::string what = "garment " + g.name + " has a mesh, an atlas layer, body anchors and skin it hides";
        check(ok, what.c_str(), double(g.triangles.size()));
    }
    CharacterLook dressed = packLook;
    dressed.outfit = {"jeans", "tee", "bomber", "trainers"};
    redline::SkinnedMeshData dressedBody, teeOnly, bomberOnly, teeAndBomber;
    ClothRig cloth;
    const bool okDressed = loadHumanBody(rig, dressed, dressedBody, &error, nullptr, nullptr, &cloth);
    check(okDressed, "Teo loads dressed", okDressed ? 1.0 : 0.0);
    if (okDressed) {
        // Garments stay on the body: nothing far outside the bare body's box.
        redline::Bounds bare = packBody.bindPose.bounds;
        const float slack = 0.6f; // 6 cm, in the bind pose's decimetres
        int away = 0;
        for (const redline::Vertex& v : dressedBody.bindPose.vertices)
            if (v.position.x < bare.min.x - slack || v.position.x > bare.max.x + slack || v.position.z < bare.min.z - slack ||
                v.position.z > bare.max.z + slack || v.position.y < bare.min.y - slack || v.position.y > bare.max.y + slack)
                ++away;
        check(away == 0, "every garment vertex sits on the body (within 6 cm of it)", away);
        int badBones = 0;
        for (const redline::SkinWeights& w : dressedBody.weights)
            for (int k = 0; k < 4; ++k)
                if (w.weight[size_t(k)] > 0.0f && w.bone[size_t(k)] >= dressedBody.inverseBind.size())
                    ++badBones;
        check(badBones == 0, "garments are skinned to the body's own bones", badBones);
        check(cloth.valid() && cloth.guides >= 4, "the loose cloth gets guides (jacket fronts, hems...)", cloth.guides);

        // A tee under the bomber loses what the bomber covers.
        CharacterLook a = packLook, b = packLook, c = packLook;
        a.outfit = {"tee"};
        b.outfit = {"bomber"};
        c.outfit = {"tee", "bomber"};
        loadHumanBody(rig, a, teeOnly, &error);
        loadHumanBody(rig, b, bomberOnly, &error);
        loadHumanBody(rig, c, teeAndBomber, &error);
        const size_t sum = teeOnly.bindPose.indices.size() + bomberOnly.bindPose.indices.size() - packBody.bindPose.indices.size();
        check(teeAndBomber.bindPose.indices.size() + 3000 < sum, "the tee's hidden parts under the jacket are not drawn (triangles saved)",
              double(sum - teeAndBomber.bindPose.indices.size()) / 3.0);
        check(dressedBody.bindPose.indices.size() / 3 < 160000, "the dressed hero stays within budget (triangles)",
              double(dressedBody.bindPose.indices.size() / 3));

        // Cloth motion: in the rest pose, a side wind blows the loose cloth
        // out, and it settles back when the wind drops.
        std::vector<glm::mat4> bones(dressedBody.inverseBind.size(), glm::mat4(1.0f));
        for (int k = 0; k < redline::physics::BoneCount; ++k)
            bones[size_t(k)] = glm::translate(glm::mat4(1.0f), rig.restJoint(k));
        std::vector<redline::Vertex> skinned(dressedBody.bindPose.vertices.size());
        auto skin = [&]() {
            for (size_t i = 0; i < skinned.size(); ++i) {
                redline::Vertex v = dressedBody.bindPose.vertices[i];
                const int core = redline::anim::coreBoneOf(dressedBody.weights[i].bone[0]);
                v.position = glm::vec3(bones[size_t(core)] * dressedBody.inverseBind[size_t(core)] * glm::vec4(v.position, 1.0f));
                skinned[i] = v;
            }
        };
        ClothState state;
        auto run = [&](float seconds, glm::vec3 wind) {
            for (int f = 0; f < int(seconds * 60.0f); ++f) {
                skin();
                updateCloth(state, cloth, dressedBody, bones, glm::vec3(0.0f), 1.0f / 60.0f, {wind, 0.0f}, skinned);
            }
        };
        run(4.0f, glm::vec3(0.0f));
        const std::vector<redline::Vertex> calm = skinned;
        auto moved = [&]() {
            float sum = 0.0f, most = 0.0f;
            for (const ClothRig::Loose& l : cloth.vertices) {
                const float d = glm::length(skinned[l.vertex].position - calm[l.vertex].position);
                sum += d;
                most = std::max(most, d);
            }
            return std::make_pair(sum / float(std::max<size_t>(1, cloth.vertices.size())), most);
        };
        run(3.0f, glm::vec3(12.0f, 0.0f, 0.0f));
        const auto windy = moved();
        check(windy.first > 0.005f && windy.second < 0.35f, "a 12 m/s side wind blows the loose cloth out, within reason (mean m)",
              windy.first);
        run(8.0f, glm::vec3(0.0f));
        const auto settled = moved();
        check(settled.second < 0.01f, "and it settles back when the wind drops (most m)", settled.second);
    }

    // --- C3: the face's expression units (tools/characters/build_face.py) ---
    check(teo->expressions.size() >= 30, "Teo's face has MakeHuman's expression units", double(teo->expressions.size()));
    {
        redline::SkinnedMeshData faceBody;
        FaceRig face;
        const bool okFace = loadHumanBody(rig, packLook, faceBody, &error, nullptr, nullptr, nullptr, &face);
        check(okFace && face.valid() && face.units.size() == teo->expressions.size(), "the face rig loads with the body",
              double(face.units.size()));
        const int lid = face.find("eye-left-closure");
        check(lid >= 0 && face.find("mouth-open") >= 0 && face.find("eyebrows-left-down") >= 0,
              "blink, jaw and brow units are there", double(lid));
        if (okFace && lid >= 0) {
            std::vector<glm::mat4> bones(faceBody.inverseBind.size(), glm::mat4(1.0f));
            for (int k = 0; k < redline::physics::BoneCount; ++k)
                bones[size_t(k)] = glm::translate(glm::mat4(1.0f), rig.restJoint(k));
            restHair(faceBody, bones, nullptr);
            auto shown = [&](const FaceState& st) {
                std::vector<redline::Vertex> v(faceBody.bindPose.vertices.size());
                redline::Bounds bb;
                redline::skinVertices(faceBody, bones, v, bb);
                applyFace(face, st, faceBody, bones, v);
                return v;
            };
            FaceState rest, shut;
            const auto open = shown(rest);
            FaceInputs out;
            out.out = true;
            for (int f = 0; f < 30; ++f)
                updateFace(shut, face, out, 1.0f / 60.0f);
            check(shut.weight[size_t(lid)] > 0.95f, "knocked out: the eyes close", shut.weight[size_t(lid)]);
            const auto closed = shown(shut);
            float most = 0.0f;
            for (const auto& [vi, d] : face.units[size_t(lid)].offsets)
                most = std::max(most, glm::length(closed[vi].position - open[vi].position));
            check(most > 0.003f && most < 0.03f, "the upper lid comes down a few mm to a couple of cm (m)", most);
            // Blinks happen on their own every few seconds.
            FaceState idle;
            int blinks = 0;
            bool down = false;
            for (int f = 0; f < 60 * 20; ++f) {
                updateFace(idle, face, FaceInputs{}, 1.0f / 60.0f);
                const bool now = idle.weight[size_t(lid)] > 0.5f;
                blinks += (now && !down) ? 1 : 0;
                down = now;
            }
            check(blinks >= 3 && blinks <= 14, "he blinks on his own, 3-14 times in 20 s", blinks);
        }
    }

    // --- C4: skin and eyes shade as themselves ---
    {
        int skin = 0, eyes = 0;
        float far = 0.0f, lo = 1.0f, hi = -1.0f;
        for (const redline::Vertex& v : packBody.bindPose.vertices) {
            const int m = int(v.material + 0.5f);
            skin += m == int(redline::Material::Skin);
            if (m == int(redline::Material::Eye)) {
                ++eyes;
                far = std::max(far, glm::length(v.uv));
                lo = std::min(lo, v.uv.y);
                hi = std::max(hi, v.uv.y);
            }
        }
        check(skin > 1000 && eyes > 100, "skin and eyeballs get their own materials", double(eyes));
        check(far <= 1.001f && lo < -0.8f && hi > 0.8f, "each eye knows where its iris and lids are (uv in eyeball radii)", far);
    }

    // --- C5: the groom (tools/characters/build_groom.py) ---
    {
        check(teo->hairLayer >= 0 && teo->hairTriangles.size() > 20000 && teo->hairTriangles.size() < 60000,
              "Teo's groom loads: hair cards and their strand atlas (triangles)", double(teo->hairTriangles.size()));
        int brows = 0;
        for (const HairCardVertex& h : teo->hair)
            brows += h.kind == 4 && h.anchor >= 0;
        check(brows > 1000, "his brows are hair cards too, each riding on the skin", brows);
        redline::SkinnedMeshData groomed, grown;
        FaceRig face;
        loadHumanBody(rig, packLook, groomed, &error, nullptr, nullptr, nullptr, &face);
        CharacterLook barber = packLook;
        barber.groom = false;
        loadHumanBody(rig, barber, grown, &error);
        int cards = 0;
        for (const redline::Vertex& v : groomed.bindPose.vertices)
            cards += int(v.layer + 0.5f) == teo->hairLayer && int(v.material + 0.5f) == int(redline::Material::Strands);
        check(cards > 20000, "the groom is on him (card corners)", cards);
        int grownCards = 0;
        for (const redline::Vertex& v : grown.bindPose.vertices)
            grownCards += int(v.layer + 0.5f) == teo->hairLayer;
        check(grownCards == 0, "a new cut at the barber (groom off) grows the runtime hair instead", grownCards);
        // The brows move with the face: a brow unit carries brow hairs.
        const int up = face.find("eyebrows-left-up");
        int browMoves = 0;
        if (up >= 0)
            for (const auto& [id, d] : face.units[size_t(up)].offsets)
                browMoves += id < groomed.bindPose.vertices.size() &&
                             int(groomed.bindPose.vertices[id].material + 0.5f) == int(redline::Material::Strands);
        check(browMoves > 20, "raising a brow lifts its hairs too", browMoves);
    }

    std::printf("%s\n", g_failed ? "SOME CHECKS FAILED" : "all character checks passed");
    return g_failed ? 1 : 0;
}
