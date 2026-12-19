// Character packs (tools/characters/build_character.py): Teo's Blender-built
// pack loads, carries its own shape and skin maps, and binds to the same
// skeleton as the runtime body.

#include "CharacterMeshes.h"
#include "HumanBody.h"
#include "HumanDetail.h"

#include <redline/Mesh.h>
#include <redline/Textures.h>
#include <redline/physics/Humanoid.h>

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
    const glm::vec3 rs = runtimeBody.bindPose.bounds.max - runtimeBody.bindPose.bounds.min;
    const glm::vec3 ps = packBody.bindPose.bounds.max - packBody.bindPose.bounds.min;
    const float moved = glm::length(rs / rs.y - ps / ps.y);
    check(moved > 0.002f, "his shape is his own (proportions differ)", moved);
    check(packBody.bindPose.indices.size() > runtimeBody.bindPose.indices.size() * 9 / 10,
          "as many triangles as the runtime body", double(packBody.bindPose.indices.size() / 3));

    std::printf("%s\n", g_failed ? "SOME CHECKS FAILED" : "all character checks passed");
    return g_failed ? 1 : 0;
}
