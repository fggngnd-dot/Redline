// Character packs (tools/characters/build_character.py): Teo's Blender-built
// pack loads, carries its own shape and skin maps, and binds to the same
// skeleton as the runtime body.

#include "CharacterMeshes.h"
#include "ClothSim.h"
#include "FaceSim.h"
#include "HairSim.h"
#include "HumanBody.h"
#include "HumanDetail.h"
#include "Tattoos.h"
#include "Pedestrians.h"
#include "Animation.h"
#include "motion/BodyFit.h"
#include "motion/Motion.h"
#include "CharacterGrime.h"
#include <glm/gtc/matrix_inverse.hpp>
#include <cstdlib>

#include <redline/Mesh.h>
#include <redline/Textures.h>
#include <redline/physics/Humanoid.h>

#include <glm/gtc/matrix_transform.hpp>
#include <redline/anim/Skeleton.h>
#include <redline/anim/MotionClip.h>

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

    // ---- C6: rain, sweat, dirt, blood and tattoos ----------------------------
    {
        // The wetness channel: a character's own wetness rides in the material's fraction.
        const float m = redline::withOwnWetness(float(redline::Material::Plain), 0.7f);
        redline::Vertex pv1;
        pv1.material = m;
        redline::GpuVertex g;
        redline::packVertices(&pv1, 1, &g);
        check(int(m + 0.5f) == 0 && std::abs(redline::ownWetness(m) - 0.7f) < 0.01f && g.normal[3] > 22000 &&
                  redline::ownWetness(float(redline::Material::Skin)) < 0.0f,
              "own wetness packs into the vertex (material stays whole, normal.w carries it)", double(g.normal[3]));

        CharacterLook bare = packLook;
        bare.outfit = {"jeans", "trainers"};
        CharacterLook dressed = packLook;
        redline::SkinnedMeshData bareBody, dressedBody;
        loadHumanBody(rig, bare, bareBody, &error);
        loadHumanBody(rig, dressed, dressedBody, &error);
        // The bind pose in metres, standing at the origin (what the game's skinning gives).
        auto restPose = [](const redline::SkinnedMeshData& sk) {
            const float u = glm::length(glm::vec3(sk.inverseBind[0][0]));
            std::vector<glm::mat4> bonesM(sk.inverseBind.size());
            for (size_t b = 0; b < bonesM.size(); ++b)
                bonesM[b] = glm::scale(glm::mat4(1.0f), glm::vec3(u)) * glm::inverse(sk.inverseBind[b]);
            std::vector<redline::Vertex> out;
            redline::Bounds bb;
            redline::skinVertices(sk, bonesM, out, bb);
            return out;
        };
        const std::vector<redline::Vertex> posed = restPose(dressedBody);
        float floorY = 1e9f;
        for (const auto& v : posed)
            floorY = std::min(floorY, v.position.y);
        const glm::vec3 anchor(0.0f);

        CharacterGrime grime;
        grime.bind(dressedBody);
        GrimeInputs rainIn;
        rainIn.dt = 0.5f;
        rainIn.rainRate = 10.0f;
        rainIn.temperature = 12.0f;
        rainIn.groundY = floorY;
        rainIn.groundWet = 1.0f;
        for (int k = 0; k < 40; ++k) // 20 s in heavy rain
            grime.step(rainIn, posed, anchor);
        const float skin20 = grime.meanWet(CharacterGrime::Skin), cloth20 = grime.meanWet(CharacterGrime::Cloth);
        check(skin20 > cloth20 && skin20 > 0.15f, "heavy rain wets his skin before his clothes soak (20 s: skin)", skin20);
        for (int k = 0; k < 280; ++k) // two more minutes
            grime.step(rainIn, posed, anchor);
        const float cloth140 = grime.meanWet(CharacterGrime::Cloth), hair140 = grime.meanWet(CharacterGrime::Hair);
        check(cloth140 > 0.3f && cloth140 > cloth20 * 2.0f, "two minutes of it soak his clothes", cloth140);
        check(hair140 > 0.4f, "and his hair", hair140);
        GrimeInputs dryIn = rainIn;
        dryIn.rainRate = 0.0f;
        dryIn.temperature = 24.0f;
        dryIn.groundWet = 0.0f;
        for (int k = 0; k < 600; ++k) // five minutes out of the rain on a warm day
            grime.step(dryIn, posed, anchor);
        const float skinDry = grime.meanWet(CharacterGrime::Skin), clothDry = grime.meanWet(CharacterGrime::Cloth);
        check(skinDry < 0.1f && clothDry > skinDry, "out of the rain his skin dries first, the clothes stay damp", clothDry);

        CharacterGrime sheltered;
        sheltered.bind(dressedBody);
        GrimeInputs underRoof = rainIn;
        underRoof.rainRate = 0.0f; // the game passes no rain under cover
        underRoof.groundWet = 0.0f;
        for (int k = 0; k < 120; ++k)
            sheltered.step(underRoof, posed, anchor);
        check(sheltered.meanWet(CharacterGrime::Cloth) < 0.01f, "under cover he stays dry", sheltered.meanWet(CharacterGrime::Cloth));

        CharacterGrime swim;
        swim.bind(dressedBody);
        swim.force(0.0f, 0.0f, 0.6f);
        GrimeInputs inWater = dryIn;
        inWater.waterLevel = 10.0f;
        for (int k = 0; k < 20; ++k)
            swim.step(inWater, posed, anchor);
        check(swim.meanWet(CharacterGrime::Cloth) > 0.75f && swim.meanDirt(CharacterGrime::Skin) < 0.15f,
              "a swim soaks everything and rinses the dirt off", swim.meanWet(CharacterGrime::Cloth));

        CharacterGrime sweat;
        sweat.bind(dressedBody);
        GrimeInputs run = dryIn;
        run.effort = 1.0f;
        for (int k = 0; k < 360; ++k) // three minutes' hard running
            sweat.step(run, posed, anchor);
        const float sweaty = sweat.sweat(), sweatSkin = sweat.meanWet(CharacterGrime::Skin);
        run.effort = 0.0f;
        run.temperature = 18.0f;
        for (int k = 0; k < 2400; ++k) // twenty minutes' rest
            sweat.step(run, posed, anchor);
        check(sweaty > 0.6f && sweatSkin > 0.2f && sweat.sweat() < 0.25f, "running hard works up a sweat that dries off at rest", sweaty);

        CharacterGrime down;
        down.bind(dressedBody);
        GrimeInputs knocked = dryIn;
        knocked.lying = true;
        knocked.groundY = floorY + 0.3f; // as if lying: everything up to 30 cm touches
        knocked.groundDirt = 0.6f;
        knocked.groundWet = 0.8f;
        for (int k = 0; k < 6; ++k)
            down.step(knocked, posed, anchor);
        check(down.meanDirt(CharacterGrime::Cloth) > 0.03f, "knocked down in the mud, it gets on him", down.meanDirt(CharacterGrime::Cloth));

        CharacterGrime shot;
        shot.bind(dressedBody);
        glm::vec3 chestFront(0.0f, -1e9f, 0.0f);
        // The front of his chest: the furthest-forward vertex at about 72% of his height.
        float topY = -1e9f;
        for (const auto& v : posed)
            topY = std::max(topY, v.position.y);
        const float chestY = floorY + (topY - floorY) * 0.72f;
        float bestZ = -1e9f;
        for (const auto& v : posed)
            if (std::abs(v.position.y - chestY) < 0.02f && std::abs(v.position.x) < 0.08f && v.position.z > bestZ)
                bestZ = v.position.z, chestFront = v.position;
        shot.hit(chestFront, 0.8f, true, posed, anchor);
        GrimeInputs bleeding = dryIn;
        bleeding.bleeding = true;
        for (int k = 0; k < 120; ++k)
            shot.step(bleeding, posed, anchor);
        std::vector<redline::Vertex> painted = posed;
        shot.paint(painted);
        float above = 0.0f, below = 0.0f;
        for (size_t i = 0; i < posed.size(); ++i) {
            const glm::vec3 d = posed[i].position - chestFront;
            if (std::abs(d.x) > 0.1f || d.z < -0.08f)
                continue;
            const float red = painted[i].color.r - painted[i].color.g - (posed[i].color.r - posed[i].color.g);
            if (red < 0.1f)
                continue;
            if (d.y > 0.06f)
                above += 1.0f;
            if (d.y < -0.06f)
                below += 1.0f;
        }
        check(shot.meanBlood(CharacterGrime::Cloth) > 0.002f && below > above * 1.5f,
              "a bullet wound soaks his shirt and the blood runs down more than up", double(below));

        // Tattoos: each spot finds skin (bare-chested), and clothes cover them.
        int placed = 0;
        for (int sp = 0; sp < int(body::BodySpot::Count); ++sp) {
            const bool leg = sp == int(body::BodySpot::LeftLeg) || sp == int(body::BodySpot::RightLeg);
            const TattooMesh t = buildTattoos(bareBody, {{body::BodySpot(sp), 3}}, 7);
            if (!leg && t.tattoos == 1 && t.mesh.indices.size() >= 12)
                ++placed;
        }
        check(placed == 8, "tattoos find their spots on bare skin (face, neck, chest, back, arms, hands)", placed);
        const TattooMesh chestPiece = buildTattoos(bareBody, {{body::BodySpot::Chest, 0}}, 7);
        const TattooMesh underShirt = buildTattoos(dressedBody, {{body::BodySpot::Chest, 0}}, 7);
        check(underShirt.mesh.indices.size() < chestPiece.mesh.indices.size() / 4, "a shirt covers his chest piece",
              double(underShirt.mesh.indices.size()));
        bool inCell = !chestPiece.empty();
        for (const auto& v : chestPiece.mesh.vertices)
            inCell = inCell && v.uv.x > -0.011f && v.uv.x < 0.261f && v.uv.y > -0.013f && v.uv.y < 0.326f; // 4% past it at most
        check(inCell, "the skyline maps into its own cell of the atlas", double(chestPiece.mesh.vertices.size()));
        const TattooMesh band = buildTattoos(bareBody, {{body::BodySpot::RightArm, 6}}, 7);
        float uLo = 1e9f, uHi = -1e9f;
        for (const auto& v : band.mesh.vertices)
            uLo = std::min(uLo, v.uv.x), uHi = std::max(uHi, v.uv.x);
        check(!band.empty() && uHi - uLo > 0.9f, "the barbed wire band goes right round the arm", uHi - uLo);
        std::vector<redline::Vertex> bareRest = restPose(bareBody);
        TattooMesh posedPiece = chestPiece;
        poseTattoos(posedPiece, bareRest);
        float off = 0.0f;
        for (size_t i = 0; i < posedPiece.mesh.vertices.size(); ++i)
            off = std::max(off, glm::length(posedPiece.mesh.vertices[i].position - bareRest[posedPiece.source[i]].position));
        check(off > 0.0f && off < 0.002f, "the ink rides a hair above the skin", off);
    }
    std::printf("%s\n", g_failed ? "SOME CHECKS FAILED" : "all character checks passed");
    // ---- The neck: no clip lays the head on a shoulder ----
    {
        std::printf("-- head on the neck --\n");
        redline::anim::MotionLibrary lib;
        const int loaded = lib.load(redline::assetPath("motion"));
        float worstTilt = 0.0f, worstJump = 0.0f;
        std::string tiltClip, jumpClip;
        for (const auto& c : lib.clips()) {
            for (size_t i = 0; i < c->frames.size(); ++i) {
                glm::quat q = c->frames[i].local[redline::physics::Head];
                if (q.w < 0.0f) q = -q;
                const float s = std::sqrt(std::max(1.0f - q.w * q.w, 0.0f));
                const glm::vec3 rv = s > 1e-5f ? glm::vec3(q.x, q.y, q.z) / s * 2.0f * std::acos(std::min(1.0f, q.w)) : glm::vec3(0.0f);
                if (std::abs(rv.z) > worstTilt) { worstTilt = std::abs(rv.z); tiltClip = c->name; }
                if (i > 0) {
                    const float d = 2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(q, c->frames[i - 1].local[redline::physics::Head]))));
                    if (d > worstJump) { worstJump = d; jumpClip = c->name; }
                }
            }
        }
        std::printf("   worst tilt in %s, worst jump in %s\n", tiltClip.c_str(), jumpClip.c_str());
        check(loaded > 20, "motion clips load", loaded);
        check(glm::degrees(worstTilt) <= 18.5f, "no clip tilts the head ear-to-shoulder past 18 degrees", glm::degrees(worstTilt));
        check(glm::degrees(worstJump) < 40.0f, "no clip flips the head (over 40 degrees in a frame)", glm::degrees(worstJump));
    }


    // --- Runtime retargeting: every body its own skeleton, measured off its skin ---
    {
        std::printf("Runtime retargeting\n");
        using namespace redline::physics;
        // Where a loaded body's skin has each joint (metres, from the inverse binds).
        auto skinJoints = [](const redline::SkinnedMeshData& m) {
            std::array<glm::vec3, BoneCount> j{};
            for (int b = 0; b < BoneCount; ++b) {
                const glm::mat4& ib = m.inverseBind[size_t(b)];
                const float unit = glm::length(glm::vec3(ib[0]));
                j[size_t(b)] = glm::vec3(glm::inverse(ib) * glm::vec4(0, 0, 0, 1)) * unit;
            }
            return j;
        };
        // Worst mismatch between a bone's length on the skin and on the rig (cm).
        auto worstStretch = [&](const HumanoidRig& r, const redline::SkinnedMeshData& m) {
            const auto j = skinJoints(m);
            float worst = 0.0f;
            for (int b = 1; b < BoneCount; ++b) {
                const int p = humanoidBone(b).parent;
                const float skin = glm::length(j[size_t(b)] - j[size_t(p)]);
                const float bone = glm::length(r.restOffset(b));
                if (b == ThighL || b == ThighR || b == Spine) continue; // the pelvis stands on straightened legs
                worst = std::max(worst, std::abs(skin - bone) * 100.0f);
            }
            return worst;
        };
        std::vector<CharacterLook> bodies;
        std::vector<std::string> names;
        bodies.push_back(packLook); names.push_back("Teo");
        // (RETARGET_PEOPLE=1: also the people library's bodies, if they're there.)
        if (std::getenv("RETARGET_PEOPLE"))
            for (int i = 0; i < 40; ++i) {
                char id[32];
                std::snprintf(id, sizeof id, "characters/people/p%02d", i);
                CharacterLook l;
                l.body = {{id, 1.0f}};
                bodies.push_back(l);
                names.push_back(id + 18);
            }
        const auto& looks = pedLooks();
        for (int i = 0; i < kCivilianLooks && i < int(looks.size()); ++i) {
            bodies.push_back(looks[size_t(i)].look);
            names.push_back("look " + std::to_string(i));
        }
        float worstBefore = 0.0f, worstAfter = 0.0f, heaviest = 0.0f, longest = 0.0f, shortest = 9.0f, widest = 0.0f;
        int measured = 0;
        for (size_t k = 0; k < bodies.size(); ++k) {
            const float h = 1.78f;
            BodyProportions bp;
            if (!measureHumanBody(bodies[k], h, bp))
                continue;
            ++measured;
            HumanoidRig own(h, 75.0f, &bp);
            redline::SkinnedMeshData before, after;
            std::string err;
            if (!loadHumanBody(rig, bodies[k], before, &err) || !loadHumanBody(own, bodies[k], after, &err))
                continue;
            const float b0 = worstStretch(rig, before), b1 = worstStretch(own, after);
            worstBefore = std::max(worstBefore, b0);
            worstAfter = std::max(worstAfter, b1);
            heaviest = std::max(heaviest, bp.girth[Spine]);
            longest = std::max(longest, own.legScale());
            shortest = std::min(shortest, own.legScale());
            widest = std::max(widest, bp.torso[2].halfWidth);
            if (std::getenv("RETARGET_DEBUG"))
                std::printf("    %-8s leg %.3f arm %.3f/%.3f girth hip %.2f belly %.2f chest %.2f arm %.2f thigh %.2f spread %.1f deg "
                            "| hips %.3f/%.3f/%.3f waist %.3f/%.3f/%.3f belly %.3f/%.3f/%.3f chest %.3f/%.3f/%.3f | stretch %.1f -> %.1f cm\n",
                            names[k].c_str(), own.legScale(), own.boneLength(UpperArmL), own.boneLength(ForeArmL), bp.girth[Pelvis],
                            bp.girth[Spine], bp.girth[Chest], bp.girth[UpperArmL], bp.girth[ThighL], bp.thighSpread * 57.3f,
                            bp.torso[0].halfWidth, bp.torso[0].front, bp.torso[0].back, bp.torso[1].halfWidth, bp.torso[1].front,
                            bp.torso[1].back, bp.torso[2].halfWidth, bp.torso[2].front, bp.torso[2].back, bp.torso[3].halfWidth,
                            bp.torso[3].front, bp.torso[3].back, b0, b1);
        }
        CharacterLook avgLook;
        avgLook.body.clear();
        BodyProportions avg;
        if (measureHumanBody(avgLook, 1.78f, avg) && std::getenv("RETARGET_DEBUG")) {
            for (int b = 0; b < BoneCount; ++b)
                std::printf("    avg %-10s offset %.3f %.3f %.3f (table %.3f %.3f %.3f) length %.3f (table %.3f)\n", humanoidBone(b).name,
                            avg.offset[size_t(b)].x, avg.offset[size_t(b)].y, avg.offset[size_t(b)].z, humanoidBone(b).offset.x,
                            humanoidBone(b).offset.y, humanoidBone(b).offset.z, avg.length[size_t(b)], humanoidBone(b).length);
            for (const TorsoSection& t : avg.torso)
                std::printf("    avg slice bone %d at %.3f: half %.3f front %.3f back %.3f\n", t.bone, t.height, t.halfWidth, t.front, t.back);
        }
        check(measured == int(bodies.size()), "every body is measured (bodies)", measured);
        check(worstAfter < 0.6f, "on its own skeleton no bone is stretched off its skin (worst cm)", worstAfter);
        std::printf("    (on the shared skeleton the worst was %.1f cm; legs %.2f-%.2f of average, belly up to %.2fx)\n", worstBefore,
                    shortest, longest, heaviest);

        // The pose half: arms through the torso over the everyday walk and idle, before and after the fit.
        if (motion::available()) {
            auto sweep = [&](const HumanoidRig& r, bool fit, float& worst, float& mean) {
                worst = 0.0f;
                mean = 0.0f;
                int n = 0;
                for (int g = 0; g < 3; ++g)
                    for (int k = 0; k < 24; ++k) {
                        HumanoidPose pose;
                        const float speed = g == 0 ? 0.0f : g == 1 ? 1.4f : 3.5f;
                        const bool ok = g == 0 ? motion::idle(k * 0.7f, 3u, pose) : motion::locomotion(motion::Gait::Normal, speed, k / 24.0f, 0.0f, 3u, pose);
                        if (!ok) continue;
                        if (fit) motion::fitPoseToBody(pose, r);
                        for (int sd = 0; sd < 2; ++sd) {
                            const float d = motion::armInTorso(pose, r, sd);
                            worst = std::max(worst, d);
                            mean += d;
                            ++n;
                        }
                    }
                mean /= float(std::max(n, 1));
            };
            HumanoidPose rest;
            const float restIn = std::max(motion::armInTorso(rest, rig, 0), motion::armInTorso(rest, rig, 1));
            check(restIn < 0.004f, "standing at rest, the average body's arms already clear its torso (m)", restIn);
            float worstRaw = 0.0f, worstFit = 0.0f;
            for (size_t k = 0; k < bodies.size(); ++k) {
                BodyProportions bp;
                if (!measureHumanBody(bodies[k], 1.70f, bp)) continue;
                HumanoidRig own(1.70f, 75.0f, &bp);
                float w0, m0, w1, m1;
                sweep(own, false, w0, m0);
                sweep(own, true, w1, m1);
                worstRaw = std::max(worstRaw, w0);
                worstFit = std::max(worstFit, w1);
                if (std::getenv("RETARGET_DEBUG"))
                    std::printf("    %-8s arms in torso: worst %.1f cm mean %.2f cm -> worst %.1f cm mean %.2f cm\n", names[k].c_str(), w0 * 100.0f,
                                m0 * 100.0f, w1 * 100.0f, m1 * 100.0f);
            }
            check(worstFit < 0.01f, "walking, running and standing, no arm goes into its body's torso (worst cm)", worstFit * 100.0f);
            std::printf("    (before the fit the worst was %.1f cm)\n", worstRaw * 100.0f);
        }

        // Heavy thighs stand apart, the feet still flat and on the ground.
        {
            BodyProportions bp;
            bp.valid = false;
            float bestSpread = 0.0f;
            for (const CharacterLook& l : bodies) {
                BodyProportions t;
                if (measureHumanBody(l, 1.70f, t) && t.thighSpread > bestSpread) {
                    bestSpread = t.thighSpread;
                    bp = t;
                }
            }
            if (bestSpread > 0.0f) {
                HumanoidRig own(1.70f, 80.0f, &bp);
                HumanoidPose pose;
                std::array<BoneTransform, BoneCount> w0, w1;
                own.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), w0);
                motion::fitPoseToBody(pose, own);
                own.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), w1);
                const float apart = (w1[FootL].position.x - w1[FootR].position.x) - (w0[FootL].position.x - w0[FootR].position.x);
                const float tilt = glm::angle(glm::inverse(w0[FootL].rotation) * w1[FootL].rotation);
                const float lift = std::abs(w1[FootL].position.y - w0[FootL].position.y);
                check(apart > 0.005f, "the thighs of the heaviest-legged body stand apart (cm wider)", apart * 100.0f);
                check(tilt < 0.01f && lift < 0.003f, "with the feet flat and on the ground (mm off)", lift * 1000.0f);
            }
        }

        // Short people's feet don't skate: the stride goes with their legs. A 1.60 m
        // body walks a cycle; how far does the planted foot slide over the ground?
        if (motion::available()) {
            HumanoidRig small(1.60f, 58.0f);
            auto slide = [&](float legs) {
                LocomotionState st;
                st.legs = legs;
                st.speed = 1.3f;
                const int n = 96;
                const float perStep = 2.0f * 3.14159265f / float(n);
                // metres per step from the same rule the game uses
                const float metres = perStep / strideAdvance(1.0f, st.speed, st);
                std::vector<std::array<BoneTransform, BoneCount>> frames(size_t(n + 1));
                float root = 0.0f, lowest = 1e9f;
                for (int k = 0; k <= n; ++k) {
                    st.phase = perStep * float(k);
                    small.poseToWorld(locomotionPose(st), glm::vec3(0.0f, 0.0f, root), glm::quat(1, 0, 0, 0), frames[size_t(k)]);
                    for (int f : {FootL, FootR})
                        lowest = std::min(lowest, frames[size_t(k)][size_t(f)].position.y);
                    root += metres;
                }
                // Planted: within 1.5 cm of the lowest the ankle gets, at both ends of a step.
                float slid = 0.0f, stance = 0.0f;
                for (int k = 1; k <= n; ++k)
                    for (int f : {FootL, FootR}) {
                        const glm::vec3 a = frames[size_t(k - 1)][size_t(f)].position, b = frames[size_t(k)][size_t(f)].position;
                        if (a.y < lowest + 0.015f && b.y < lowest + 0.015f) {
                            slid += std::abs(b.z - a.z);
                            stance += metres;
                        }
                    }
                root = stance + metres;
                return slid / (root - metres); // metres slid per metre walked
            };
            const float before = slide(1.0f), after = slide(small.legLength() / HumanoidRig::kReferenceLeg);
            check(after < before * 0.8f, "a short body's planted foot slides less than on average-body strides (m per m)", after);
            std::printf("    (was %.3f m per m walked)\n", before);
        }

        // In the game: every look its own skeleton.
        {
            redline::physics::PhysicsWorld world;
            PedestrianSystem people(world);
            int own = 0;
            float lo = 9.0f, hi = 0.0f;
            for (int i = 0; i < int(pedLooks().size()); ++i) {
                const HumanoidRig& r = people.rigOfLook(i);
                own += r.measured() ? 1 : 0;
                lo = std::min(lo, r.legScale());
                hi = std::max(hi, r.legScale());
            }
            check(own == int(pedLooks().size()), "every look on the street stands on its own measured skeleton (looks)", own);
            std::printf("    (legs %.2f-%.2f of the average body at their own heights)\n", lo, hi);
        }
    }

    return g_failed ? 1 : 0;
}
