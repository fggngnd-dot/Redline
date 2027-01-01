// Character packs (tools/characters/build_character.py): Teo's Blender-built
// pack loads, carries its own shape and skin maps, and binds to the same
// skeleton as the runtime body.

#include "CharacterMeshes.h"
#include "Pedestrians.h"
#include <map>
#include <tuple>
#include "ClothSim.h"
#include "FaceSim.h"
#include "VoiceFace.h"
#include "HairSim.h"
#include "HumanBody.h"
#include "HairStrands.h"
#include "HumanDetail.h"
#include "SkinDetail.h"
#include <glm/gtc/packing.hpp>
#include "Tattoos.h"
#include "CharacterGrime.h"
#include "BodyLod.h"
#include <glm/gtc/matrix_inverse.hpp>
#include <cstdlib>
#include <algorithm>

#include <redline/Mesh.h>
#include <redline/Textures.h>
#include <redline/physics/Humanoid.h>

#include <glm/gtc/matrix_transform.hpp>
#include <redline/anim/Skeleton.h>
#include <redline/anim/MotionClip.h>

#include <algorithm>
#include <functional>
#include <chrono>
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

// The jacket's folds rise where the cloth is bunched up and nowhere else, and cost little.
void foldChecks()
{
    using namespace sandbox;
    std::vector<redline::Vertex> cloth; // half a metre of jacket, a vertex every 6 mm, one texture to 1.15 m
    for (int y = 0; y < 84; ++y)
        for (int x = 0; x < 84; ++x) {
            redline::Vertex v;
            v.position = {0.006f * float(x), 0.006f * float(y), 0.0f};
            v.normal = {0.0f, 0.0f, 1.0f};
            v.uv = {v.position.x / 1.15f, v.position.y / 1.15f};
            v.material = float(redline::Material::Plain);
            cloth.push_back(v);
        }
    ClothRig rig;
    findFolds(cloth, 0, uint32_t(cloth.size()), rig);
    check(rig.creased.size() == cloth.size(), "every part of a jacket can crease (vertices)", double(rig.creased.size()));
    auto most = [&](const std::vector<redline::Vertex>& at) {
        float top = -1.0f;
        for (const redline::Vertex& v : at) top = std::max(top, redline::skindetail::decode(v.material).strain);
        return top;
    };
    std::vector<redline::Vertex> flat = cloth, bent = cloth;
    updateFolds(rig, flat);
    for (redline::Vertex& v : bent) v.position.y *= 0.85f;
    updateFolds(rig, bent);
    check(std::abs(most(flat)) < 0.03f, "a jacket hanging straight has no folds", most(flat));
    check(most(bent) > 0.7f, "squashed by 15% it folds deeply", most(bent));
    const auto t0 = std::chrono::steady_clock::now();
    for (int k = 0; k < 200; ++k) updateFolds(rig, bent);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 200.0 * 45529.0 / double(cloth.size());
    check(ms < 1.0, "folds for a whole jacket of Teo's size (ms a frame)", ms);
}

// The light body for the play camera (BodyLod.h): its vertices come first, and every rig still points at the
// same places on him after the reorder.
void lightBodyChecks()
{
    using namespace sandbox;
    redline::TextureLibrary lib;
    registerHumanTextures(lib);
    CharacterLook look;
    look.pack = "teo2";
    look.strands = 40000;
    const redline::physics::HumanoidRig rig;
    redline::SkinnedMeshData body, strands;
    HairRig hair;
    ClothRig cloth;
    FaceRig face;
    std::string error;
    if (!loadHumanBody(rig, look, body, &error, nullptr, &hair, &cloth, &face, &strands)) {
        check(false, "Teo's sculpted body loads for the light body", 0.0);
        std::printf("%s\n", error.c_str());
        return;
    }
    const std::vector<redline::Vertex> before = body.bindPose.vertices;
    const ClothRig clothBefore = cloth;
    const FaceRig faceBefore = face;
    const BodyLod lod = makeBodyLod(body, &cloth, &face, rig.height(), 0.25f, 0.002f);
    check(lod.valid(), "a light body is made", double(lod.vertices));
    const size_t tris = body.bindPose.indices.size() / 3, light = lod.skin.bindPose.indices.size() / 3;
    check(light * 2 < tris, "it has under half the triangles (light / full)", double(light) / double(std::max<size_t>(tris, 1)));
    bool inside = true;
    for (const uint32_t i : lod.skin.bindPose.indices)
        inside = inside && i < lod.vertices;
    check(inside, "its triangles use only the first vertices", double(lod.vertices));
    bool same = body.bindPose.vertices.size() == before.size();
    for (size_t k = 0; same && k < lod.vertices; ++k)
        same = lod.skin.bindPose.vertices[k].position == body.bindPose.vertices[k].position;
    check(same, "they are the full body's own vertices", double(lod.vertices));
    size_t eyesOut = 0;
    for (size_t k = lod.vertices; k < body.bindPose.vertices.size(); ++k)
        eyesOut += int(body.bindPose.vertices[k].material + 0.5f) == int(redline::Material::Eye);
    check(eyesOut == 0, "every vertex of his eyes is in it (left out)", double(eyesOut));
    // The rigs follow the reorder: each entry points at a vertex where the old one was.
    size_t moved = 0;
    for (size_t u = 0; u < face.units.size(); ++u)
        for (size_t i = 0; i < face.units[u].offsets.size(); ++i)
            moved += body.bindPose.vertices[face.units[u].offsets[i].first].position !=
                     before[faceBefore.units[u].offsets[i].first].position;
    for (size_t i = 0; i < cloth.vertices.size(); ++i)
        moved += body.bindPose.vertices[cloth.vertices[i].vertex].position != before[clothBefore.vertices[i].vertex].position;
    for (size_t i = 0; i < cloth.patches.size(); ++i)
        moved += body.bindPose.vertices[cloth.patches[i].a].position != before[clothBefore.patches[i].a].position;
    check(moved == 0, "the face and cloth rigs point at the same places after the reorder (wrong)", double(moved));
    size_t patchesOut = 0;
    for (const ClothRig::Patch& p : cloth.patches)
        patchesOut += p.a >= lod.vertices || p.b >= lod.vertices;
    check(patchesOut == 0, "every fold patch is in the light body (left out)", double(patchesOut));
    bool near = lod.nearest.size() == body.bindPose.vertices.size();
    for (size_t k = 0; near && k < lod.nearest.size(); ++k)
        near = lod.nearest[k] < lod.vertices && (k >= lod.vertices || lod.nearest[k] == k);
    check(near, "each vertex left out has a nearest one kept", double(lod.nearest.size()));
    // The grime carries over: a vertex left out takes its nearest kept one's.
    CharacterGrime grime;
    grime.bind(body);
    grime.force(1.0f, 0.0f, 0.0f);
    std::vector<redline::Vertex> lightPosed(lod.skin.bindPose.vertices);
    grime.step(GrimeInputs{1.0f, 0.0f, glm::vec3(0.0f), 30.0f, 0.0f, -1e9f, 0.0f}, lightPosed, glm::vec3(0.0f));
    grime.inherit(lod.nearest, lod.vertices);
    std::vector<redline::Vertex> painted = body.bindPose.vertices;
    grime.paint(painted);
    size_t differs = 0;
    for (size_t k = lod.vertices; k < painted.size(); ++k)
        differs += std::abs(redline::ownWetness(painted[k].material) - redline::ownWetness(painted[lod.nearest[k]].material)) > 1e-4f &&
                   int(painted[k].material + 0.5f) == int(painted[lod.nearest[k]].material + 0.5f) &&
                   painted[k].layer == painted[lod.nearest[k]].layer; // (the same cloth soaks the same)
    // (A few may soak differently from their neighbour: a seam between two kinds of cloth.)
    check(differs * 1000 < painted.size() - lod.vertices, "the full body comes back as wet as the light one was (differ)", double(differs));
    // Light hair: a tenth of the strands, each ten times as wide.
    const redline::SkinnedMeshData few = lightStrands(strands, 10);
    const double share = double(few.bindPose.indices.size()) / double(std::max<size_t>(strands.bindPose.indices.size(), 1));
    check(share > 0.08 && share < 0.12, "light hair keeps a tenth of the strand triangles", share);
    float widest = 0.0f, widestFew = 0.0f;
    for (const redline::Vertex& v : strands.bindPose.vertices)
        widest = std::max(widest, std::abs(v.uv.x));
    for (const redline::Vertex& v : few.bindPose.vertices)
        widestFew = std::max(widestFew, std::abs(v.uv.x));
    check(std::abs(widestFew - 10.0f * widest) < 1e-3f * widest * 10.0f, "and each is ten times as wide", double(widestFew / std::max(widest, 1e-6f)));
}

// Teo's hair in motion (vvslov's 12-26 playtest: it "needs to flow", it stood still whatever he did):
// how far the hair's tips swing off where the head carries them, jogging, turning, in the wind, at rest.
struct HairSwing {
    float mean = 0.0f, peak = 0.0f; // mm: over the guides, the largest swing each had (mean of them, and the most)
    float lift = 0.0f;               // mm: how far the strands stand off the head past where they lie at rest (the 99th percentile, worst moment)
    float spread = 0.0f;             // mm: how far neighbouring strands' tips part from each other past rest (99th percentile): a fringe split into teeth
};
HairSwing swingOf(const sandbox::HairRig& rig, const redline::SkinnedMeshData& skin, float seconds,
                  const std::function<void(float, glm::vec3&, float&, glm::vec3&)>& motion, const glm::vec3& air = glm::vec3(0.0f),
                  bool measureLift = true)
{
    using namespace sandbox;
    HairState st;
    std::vector<glm::mat4> bones(skin.inverseBind.size(), glm::mat4(1.0f));
    const int first = firstHairBone(skin);
    std::vector<float> most(size_t(rig.guides), 0.0f);
    float liftMost = 0.0f, spreadMost = 0.0f;
    const float dt = 1.0f / 60.0f;
    for (int i = 0; i < int(seconds / dt); ++i) {
        const float t = float(i) * dt;
        glm::vec3 head(0.0f, 1.6f, 0.0f), wind(0.0f);
        float yaw = 0.0f;
        motion(t, head, yaw, wind);
        const glm::quat q = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
        std::fill(bones.begin(), bones.end(), glm::mat4(1.0f));
        for (int b = 0; b < redline::physics::BoneCount; ++b)
            bones[size_t(b)] = glm::translate(glm::mat4(1.0f), head + glm::vec3(0.0f, -0.6f, 0.0f)) * glm::mat4_cast(q);
        bones[size_t(redline::physics::Head)] = glm::translate(glm::mat4(1.0f), head) * glm::mat4_cast(q);
        HairWeather w;
        w.wind = wind;
        w.airMoving = air;
        updateHair(st, rig, skin, bones, glm::vec3(0.0f), dt, w, 7, nullptr);
        if (t < 1.0f)
            continue; // (settling in)
        if (measureLift && i % 6 == 0) {
            // The strands themselves, skinned as the game does, against the same head with the guides at rest.
            std::vector<glm::mat4> rest = bones;
            for (int g = 0; g < rig.guides; ++g)
                rest[size_t(first + g)] = bones[size_t(redline::physics::Head)];
            std::vector<redline::Vertex> now, still;
            redline::Bounds bb;
            redline::skinVertices(skin, bones, now, bb);
            redline::skinVertices(skin, rest, still, bb);
            const glm::mat4 toModel = glm::inverse(bones[size_t(redline::physics::Head)] * skin.inverseBind[size_t(redline::physics::Head)]);
            const float mmPer = glm::length(glm::vec3(skin.inverseBind[size_t(redline::physics::Head)][0])) * 1000.0f;
            std::vector<float> lifts, parts;
            lifts.reserve(now.size() / 4);
            glm::vec3 lastNow(0.0f), lastStill(0.0f);
            for (size_t v = 0; v < now.size(); v += 2) {
                if (skin.bindPose.vertices[v].uv.y < 0.5f)
                    continue; // (the outer half of each strand)
                const glm::vec3 a = glm::vec3(toModel * glm::vec4(now[v].position, 1.0f)), b = glm::vec3(toModel * glm::vec4(still[v].position, 1.0f));
                lifts.push_back((glm::length(a - rig.headCentre) - glm::length(b - rig.headCentre)) * mmPer);
                if (skin.bindPose.vertices[v].uv.y > 0.97f) { // a tip: against the strand before it (its neighbour on the scalp)
                    parts.push_back(std::max(0.0f, glm::length(a - lastNow) - glm::length(b - lastStill)) * mmPer);
                    lastNow = a;
                    lastStill = b;
                }
            }
            auto p99 = [](std::vector<float>& x) {
                if (x.empty())
                    return 0.0f;
                std::nth_element(x.begin(), x.begin() + std::ptrdiff_t(x.size() * 99 / 100), x.end());
                return x[x.size() * 99 / 100];
            };
            liftMost = std::max(liftMost, p99(lifts));
            spreadMost = std::max(spreadMost, p99(parts));
        }
        const glm::mat3 h(bones[size_t(redline::physics::Head)]);
        for (int g = 0; g < rig.guides; ++g) {
            glm::mat3 m(bones[size_t(first + g)]);
            const glm::quat rel = glm::quat_cast(glm::transpose(h) * m);
            const float angle = 2.0f * std::acos(std::clamp(std::abs(rel.w), 0.0f, 1.0f));
            most[size_t(g)] = std::max(most[size_t(g)], angle * rig.length * 1000.0f);
        }
    }
    HairSwing r;
    r.lift = liftMost;
    r.spread = spreadMost;
    for (float m : most) {
        r.mean += m / float(std::max(rig.guides, 1));
        r.peak = std::max(r.peak, m);
    }
    return r;
}

void hairMotionChecks()
{
    using namespace sandbox;
    redline::TextureLibrary lib;
    registerHumanTextures(lib);
    CharacterLook look;
    look.pack = "teo2";
    look.strands = 40000;
    const redline::physics::HumanoidRig rig;
    redline::SkinnedMeshData body, strands;
    HairRig hair;
    ClothRig cloth;
    FaceRig face;
    std::string error;
    if (!loadHumanBody(rig, look, body, &error, nullptr, &hair, &cloth, &face, &strands) || !hair.valid()) {
        check(false, "Teo's sculpted body loads with moving hair", 0.0);
        return;
    }
    std::printf("  (hair: %d guides, %.0f mm long, loose %.2f)\n", hair.guides, hair.length * 1000.0f, hair.loose);
    const HairSwing still = swingOf(hair, strands, 3.0f, [](float, glm::vec3&, float&, glm::vec3&) {});
    const HairSwing jog = swingOf(hair, strands, 4.0f, [](float t, glm::vec3& p, float&, glm::vec3&) {
        p.z = -3.0f * t;
        p.y += 0.035f * std::sin(6.2831853f * 2.8f * t);
    });
    const HairSwing turn = swingOf(hair, strands, 3.0f, [](float t, glm::vec3&, float& yaw, glm::vec3&) {
        yaw = 1.5707963f * std::clamp((t - 1.5f) / 0.35f, 0.0f, 1.0f);
    });
    const HairSwing breeze = swingOf(hair, strands, 4.0f, [](float, glm::vec3&, float&, glm::vec3& w) { w = {6.0f, 0.0f, 0.0f}; });
    const HairSwing window = swingOf(hair, strands, 4.0f, [](float, glm::vec3&, float&, glm::vec3& w) { w = {0.0f, 0.0f, 12.0f}; });
    // At the wheel at 20 m/s, windows up: the cabin's air rides along with him, so the hair lies as it does
    // standing still.
    const HairSwing cabin = swingOf(
        hair, strands, 4.0f, [](float t, glm::vec3& p, float&, glm::vec3&) { p.z = -20.0f * t; }, glm::vec3(0.0f, 0.0f, -20.0f));
    std::printf("  (at the wheel at 20 m/s, still cabin air: %.1f/%.1f mm)\n", cabin.mean, cabin.peak);
    check(cabin.peak < 1.5f, "at the wheel, windows up, the car's speed doesn't blow it back (mm)", cabin.peak);
    std::printf("  (hair swing mm, mean/peak: still %.1f/%.1f jog %.1f/%.1f turn %.1f/%.1f wind 6 m/s %.1f/%.1f 12 m/s %.1f/%.1f)\n", still.mean,
                still.peak, jog.mean, jog.peak, turn.mean, turn.peak, breeze.mean, breeze.peak, window.mean, window.peak);
    std::printf("  (strands standing off the head / tips parting, mm p99: still %.1f/%.1f jog %.1f/%.1f turn %.1f/%.1f wind 6 %.1f/%.1f 12 %.1f/%.1f)\n",
                still.lift, still.spread, jog.lift, jog.spread, turn.lift, turn.spread, breeze.lift, breeze.spread, window.lift, window.spread);
    check(still.peak < 1.5f, "Teo's hair: at rest it lies still (mm of swing)", still.peak);
    check(jog.mean > 3.0f && jog.peak < 14.0f, "jogging, it bounces with his steps (mm, mean)", jog.mean);
    check(jog.lift < 8.0f, "jogging, the ends slide over his head, they don't stand up off it (mm, p99; it was 15)", jog.lift);
    check(breeze.lift < 6.0f && window.lift < 0.5f * hair.length * 1000.0f, "in the wind it lifts some, not on end (mm, p99 at 12 m/s)", window.lift);
    check(turn.mean > 0.11f * hair.length * 1000.0f && turn.peak < 30.0f, "turning his head fast, it swings after him (mm, mean; over a ninth of its length)", turn.mean);
    check(breeze.mean > 2.5f, "in a 6 m/s breeze it stirs (mm, mean)", breeze.mean);
    check(window.mean > breeze.mean * 1.5f && window.peak < 30.0f, "in a 12 m/s wind (a car window down) it blows about, more (mm, mean)",
          window.mean);
}

int main()
{
    foldChecks();
    lightBodyChecks();
    hairMotionChecks();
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

    // --- A recorded line on the face: the mouth each sound needs, when it is made ---
    {
        SpeechTrack line; // "my foot, too", as tools/voice/mouths.py would write it
        check(line.parse("# my foot, too\n0.000 0.100 pau 0.00\n0.100 0.200 m 0.40\n0.200 0.400 ay 1.00\n0.400 0.500 f 0.20\n0.500 0.600 uh 0.60\n"
                         "0.600 0.660 t 0.20\n0.660 0.900 uw 0.90\n0.900 1.200 pau 0.00\n") && line.sounds.size() == 8, "a .mouth file reads back", double(line.sounds.size()));
        const MouthShape m = line.at(0.15f), ay = line.at(0.30f), f = line.at(0.45f), t = line.at(0.63f), uw = line.at(0.78f), after = line.at(1.15f);
        check(m.open < 0.01f && m.part < 0.01f && m.press > 0.2f, "m: the lips are shut", m.open);
        check(ay.open > 0.45f, "ay: the jaw is well open", ay.open);
        check(f.tuck > 0.95f && f.open < 0.2f, "f: the lower lip is under the teeth", f.tuck);
        check(uw.purse > 0.6f && uw.open < ay.open * 0.6f, "oo: small and round", uw.purse);
        check(t.purse > 0.3f, "the t before an oo is round already", t.purse);
        check(after.open < 0.05f && after.purse < 0.05f, "and it closes when he's done", after.open + after.purse);
        float jump = 0.0f;
        for (float s = 0.0f; s < 1.2f; s += 1.0f / 60.0f)
            jump = std::max(jump, std::abs(line.at(s + 1.0f / 60.0f).open - line.at(s).open));
        check(jump < 0.30f, "the jaw never snaps in one frame", jump);
        check(TeoVoice::slotOf("I can't argue, and you know that.") == "i_cant_argue_and_you_know_that", "a line finds its take by its words", 1.0);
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
        check(teo->hairLayer >= 0 && teo->hairTriangles.size() > 20000 && teo->hairTriangles.size() < 90000,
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
    // ---- The emergency services in their own packs (characters/responders.txt) ----
    {
        std::printf("-- responders --\n");
        const auto& looks = pedLooks();
        const auto& crew = responderPeople();
        int named = 0, sculpted = 0, winters = 0, missing = 0;
        std::set<int> rigs;
        bool inCrowd = false, winterRight = true;
        const std::vector<PedLook> cold = dressedLooks(DressTier::Cold), warm = dressedLooks(DressTier::Warm);
        for (const ResponderPerson& r : crew) {
            const int at = responderLookNamed(r.look);
            named += at >= kCivilianLooks && at < int(looks.size()) ? 1 : 0;
            for (int i = 0; i < kCivilianLooks && size_t(i) < looks.size(); ++i)
                inCrowd = inCrowd || looks[size_t(i)].look.pack == r.pack || looks[size_t(i)].winterPack == r.pack;
            const CharacterPack* pack = characterPack(r.pack);
            if (!pack || pack->bodyFile.empty() || at < 0) {
                ++missing;
                continue;
            }
            const PedLook& l = looks[size_t(at)];
            if (r.winter) {
                winters += l.winterPack == r.pack ? 1 : 0;
                winterRight = winterRight && cold[size_t(at)].look.pack == r.pack && warm[size_t(at)].look.pack != r.pack;
            } else {
                sculpted += l.look.pack == r.pack && l.female == r.female ? 1 : 0;
                rigs.insert(l.rig);
            }
        }
        std::printf("   %d outfits listed, %d of them here (%d packs missing: those looks keep their painted uniforms)\n",
                    int(crew.size()), int(crew.size()) - missing, missing);
        check(named == int(crew.size()), "every outfit in responders.txt names one of the uniforms", named);
        check(!inCrowd, "none of them walks the streets as a passer-by", inCrowd ? 1.0 : 0.0);
        if (missing == 0 && !crew.empty()) {
            int firsts = 0;
            for (const ResponderPerson& r : crew)
                firsts += r.winter ? 0 : 1;
            check(sculpted == firsts, "each uniform is worn by its sculpted person (their own body, face and kit)", sculpted);
            check(int(rigs.size()) == firsts, "each on a skeleton of their own build", double(rigs.size()));
            check(winters == int(crew.size()) - firsts && winterRight, "winter jackets in the cold, the summer uniform when it's warm", winters);
        }
    }
    std::printf("%s\n", g_failed ? "SOME CHECKS FAILED" : "all character checks passed");
    // The sculpted street people (crowd.txt) take over some of the looks below; the painted-and-refitted crowd
    // still dresses them in the past (time travel) and stands in where a pack is missing, so the garment and
    // cloth checks look at each one's look from before the sculpt.
    auto procedural = [](const PedLook& pl) {
        PedLook p = pl;
        if (!pl.look.pack.empty() && pl.beforeRig >= 0) {
            p.look = pl.before;
            p.rig = pl.beforeRig;
        }
        return p;
    };
    // ---- C7: Shy Town's people (tools/characters/build_people.py) ----
    {
        std::printf("-- C7 people --\n");
        const auto& looks = pedLooks();
        std::set<std::string> bodies;
        int dressed = 0, women = 0, older = 0;
        for (int i = 0; i < kCivilianLooks && size_t(i) < looks.size(); ++i) {
            const CharacterLook& l = looks[size_t(i)].look;
            women += looks[size_t(i)].female ? 1 : 0;
            older += looks[size_t(i)].older ? 1 : 0;
            if (!l.pack.empty()) {
                // A sculpted street person (crowd.txt): their own body, face and clothes, as they were made.
                const CharacterPack* own = characterPack(l.pack);
                bodies.insert("pack:" + l.pack);
                dressed += own && !own->bodyFile.empty() ? 1 : 0;
                continue;
            }
            if (!l.body.empty()) bodies.insert(l.body[0].first);
            dressed += (l.wardrobe == "teo" || l.wardrobe == "street") && (l.outfit.size() >= 3 || l.shorts) ? 1 : 0;
            if (l.shorts) std::printf("   in shorts (painted until C8): look %d\n", i);
        }
        check(kCivilianLooks >= 40 && bodies.size() >= 40, "40 people, each their own body and face", double(bodies.size()));
        check(women >= 15 && women <= 25 && older >= 4, "women and men, young and older", women * 100.0 + older);
        check(dressed == kCivilianLooks, "everyone wears real garments (shorts: painted until C8)", dressed);

        std::set<int> garmentLayers;
        for (const Garment& g : teo->garments) garmentLayers.insert(g.layer);
        if (const CharacterPack* street = characterPack("street"))
            for (const Garment& g : street->garments) garmentLayers.insert(g.layer);
        // 98th percentile distance (dm) from a garment vertex to the nearest bare-body
        // vertex (loose hems and an open jacket's fronts hang off; grid of 0.5 dm cells).
        auto fitOf = [&](const redline::SkinnedMeshData& bareBody, const redline::SkinnedMeshData& dressedBody) {
            std::map<std::tuple<int, int, int>, std::vector<glm::vec3>> grid;
            auto cell = [](const glm::vec3& p) { return std::make_tuple(int(std::floor(p.x * 2)), int(std::floor(p.y * 2)), int(std::floor(p.z * 2))); };
            for (const redline::Vertex& v : bareBody.bindPose.vertices) grid[cell(v.position)].push_back(v.position);
            std::vector<float> d;
            for (const redline::Vertex& v : dressedBody.bindPose.vertices) {
                if (!garmentLayers.count(int(std::lround(v.layer)))) continue;
                float best = 1e9f;
                auto [cx, cy, cz] = cell(v.position);
                for (int dx = -1; dx <= 1; ++dx) for (int dy = -1; dy <= 1; ++dy) for (int dz = -1; dz <= 1; ++dz) {
                    auto it = grid.find({cx + dx, cy + dy, cz + dz});
                    if (it == grid.end()) continue;
                    for (const glm::vec3& q : it->second) best = std::min(best, glm::length(q - v.position));
                }
                d.push_back(std::min(best, 1.5f));
            }
            if (d.empty()) return -1.0f;
            std::sort(d.begin(), d.end());
            return d[d.size() * 98 / 100];
        };
        const float teoFitDm = okDressed ? fitOf(packBody, dressedBody) : 0.5f;
        std::printf("   Teo in his own clothes: %.1f cm\n", teoFitDm * 10.0f);
        // The heaviest and the slightest-looking: refit garments hug each one's own body.
        float worst = 0.0f;
        int checkedPeople = 0;
        for (int i = 0; i < kCivilianLooks && checkedPeople < 6; ++i) {
            const PedLook pl = procedural(looks[size_t(i)]);
            if (i % 7 != 0 || pl.look.outfit.empty()) continue; // (shorts: painted until C8)
            ++checkedPeople;
            redline::physics::HumanoidRig prig(1.60f + 0.07f * float(pl.rig), 72.0f);
            CharacterLook bare = pl.look;
            bare.outfit.clear();
            // Cloth only: a shoe's sole and lining stand off the bare foot by design, and with
            // the street wardrobe's lighter tops they'd be more than 2% of the vertices.
            CharacterLook cloth = pl.look;
            cloth.outfit.erase(std::remove(cloth.outfit.begin(), cloth.outfit.end(), std::string("trainers")), cloth.outfit.end());
            redline::SkinnedMeshData bareBody, dressedBody;
            const bool ok = loadHumanBody(prig, bare, bareBody, &error) && loadHumanBody(prig, cloth, dressedBody, &error);
            if (!ok) { check(false, "a person loads bare and dressed", 0.0); continue; }
            const float fit = fitOf(bareBody, dressedBody);
            if (fit < 0.0f) { check(false, "a dressed person has garment vertices", 0.0); continue; }
            std::string worn;
            for (const std::string& o : pl.look.outfit) worn += " " + o;
            std::printf("   %s: %.1f cm (%s)\n", pl.look.body[0].first.c_str(), fit * 10.0f, worn.c_str());
            worst = std::max(worst, fit);
        }
        check(checkedPeople >= 5, "people checked dressed", checkedPeople);
        check(worst < teoFitDm + 0.2f, "refitted garments sit on each body as Teo's sit on his (98% of vertices, cm)", worst * 10.0);
    }

    // ---- C10: everyone's clothes move (ClothSim.h guides as GPU skin bones) ----
    {
        std::printf("-- C10 crowd cloth --\n");
        const auto& looks = pedLooks();
        int baked = 0, tried = 0;
        float worstRest = 0.0f, worstStand = 0.0f, bestSwing = 0.0f, worstSwing = 0.0f;
        for (int i = 0; i < kCivilianLooks && tried < 4; ++i) {
            const PedLook pl = procedural(looks[size_t(i)]);
            if (i % 5 != 0 || pl.look.outfit.empty()) continue;
            ++tried;
            redline::physics::HumanoidRig prig(1.60f + 0.07f * float(pl.rig), 72.0f);
            redline::SkinnedMeshData body;
            redline::SkinnedMeshData lightHair;
            HairRig hair;
            ClothRig cloth;
            if (!loadHumanBody(prig, pl.look, body, &error, &lightHair, &hair, &cloth)) { check(false, "a dressed person loads", 0.0); continue; }
            const redline::SkinnedMeshData plain = body;
            ClothBones bones;
            if (!bakeClothBones(cloth, body, bones)) continue;
            ++baked;
            // At rest the cloth bones sit on their body bones: nothing moves.
            const glm::vec3 anchor = prig.restJoint(redline::physics::Pelvis);
            std::vector<glm::mat4> m(redline::physics::BoneCount);
            for (int b = 0; b < redline::physics::BoneCount; ++b)
                m[size_t(b)] = glm::translate(glm::mat4(1.0f), prig.restJoint(b) - anchor);
            restHair(body, m, nullptr);
            std::vector<glm::mat4> plainM(m.begin(), m.begin() + std::ptrdiff_t(plain.inverseBind.size()));
            ClothState st;
            poseClothBones(st, cloth, bones, body, m, anchor, 0.0f, {}, false);
            std::vector<redline::Vertex> a, b, c;
            redline::Bounds bb;
            redline::skinVertices(plain, plainM, a, bb);
            redline::skinVertices(body, m, b, bb);
            // Standing: loose vertices keep only their two strongest body bones (the
            // other two slots go to the cloth bones), so they may sit a little off.
            for (size_t v = 0; v < a.size() && v < b.size(); ++v)
                worstStand = std::max(worstStand, glm::length(a[v].position - b[v].position));
            {
                // In the bind pose every bone's skin matrix is the same: nothing may move at all.
                std::vector<glm::mat4> bind(body.inverseBind.size());
                for (size_t k = 0; k < bind.size(); ++k) bind[k] = glm::inverse(body.inverseBind[k]);
                std::vector<glm::mat4> plainBind(bind.begin(), bind.begin() + std::ptrdiff_t(plain.inverseBind.size()));
                ClothState still;
                poseClothBones(still, cloth, bones, body, bind, glm::vec3(0.0f), 0.0f, {}, false);
                std::vector<redline::Vertex> pa, pb;
                redline::skinVertices(plain, plainBind, pa, bb);
                redline::skinVertices(body, bind, pb, bb);
                for (size_t v = 0; v < pa.size() && v < pb.size(); ++v)
                    worstRest = std::max(worstRest, glm::length(pa[v].position - pb[v].position));
            }
            // A strong wind (12 m/s) for two seconds: the loose parts blow about, within reason.
            for (int k = 0; k < 120; ++k)
                poseClothBones(st, cloth, bones, body, m, anchor, 1.0f / 60.0f, {glm::vec3(12.0f, 0.0f, 0.0f), 0.0f}, true);
            redline::skinVertices(body, m, c, bb);
            float swing = 0.0f;
            for (size_t v = 0; v < b.size() && v < c.size(); ++v)
                swing = std::max(swing, glm::length(c[v].position - b[v].position));
            std::printf("   %s: %d cloth bones, swings %.1f cm in the wind\n", pl.look.body[0].first.c_str(), int(bones.bones.size()), swing * 100.0f);
            bestSwing = std::max(bestSwing, swing);
            worstSwing = std::max(worstSwing, swing);
        }
        check(baked >= 3, "dressed people get cloth bones", baked);
        check(worstRest < 0.001f, "in the bind pose the cloth bones move nothing (model units)", worstRest);
        check(worstStand < 0.03f, "standing still, the loose parts sit where the CPU skinning puts them (m)", worstStand);
        check(bestSwing > 0.02f && worstSwing < 0.35f, "in a strong wind their clothes blow about, within reason (m)", worstSwing);
    }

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
        check(glm::degrees(worstTilt) <= 9.5f, "no clip tilts the head ear-to-shoulder past 9 degrees", glm::degrees(worstTilt));
        check(glm::degrees(worstJump) < 40.0f, "no clip flips the head (over 40 degrees in a frame)", glm::degrees(worstJump));
    }

    // vvslov's Heroine (from the GemProject): her own body, hair mesh and clothes.
    std::printf("-- Heroine pack\n");
    {
        const CharacterPack* her = characterPack("heroine");
        check(her != nullptr && her->valid(), "the Heroine's pack is found and registered", her ? 1.0 : 0.0);
        if (her) {
            check(her->garments.size() == 4, "her four garments (jeans, crop top, hoodie, boots)", double(her->garments.size()));
            check(her->hairShell && her->hairTriangles.size() > 4000, "her hair is her own mesh (triangles)", double(her->hairTriangles.size()));
            check(her->hairColour.has_value(), "her groom carries its colour", her->hairColour ? 1.0 : 0.0);
            CharacterLook look;
            look.pack = "heroine";
            for (const Garment& g : her->garments)
                look.outfit.push_back(g.name);
            redline::SkinnedMeshData body, light;
            std::string err;
            const bool ok = loadHumanBody(rig, look, body, &err, &light);
            check(ok, "she loads, dressed", ok ? 1.0 : 0.0);
            if (ok) {
                int hair = 0, hairLight = 0;
                for (const redline::Vertex& v : body.bindPose.vertices)
                    hair += int(v.material + 0.5f) == int(redline::Material::Strands);
                for (const redline::Vertex& v : light.bindPose.vertices)
                    hairLight += int(v.material + 0.5f) == int(redline::Material::Strands);
                const float h = body.bindPose.bounds.max.y - body.bindPose.bounds.min.y;
                check(h > 16.0f && h < 20.0f, "a whole standing woman (dm, hair included)", h);
                check(hair > 1500, "her hair mesh is drawn up close (vertices)", hair);
                check(hairLight > 1500, "and whole on the distant copy (a shell isn't thinned)", hairLight);
            } else {
                std::printf("%s\n", err.c_str());
            }
        }
    }

    // ---- HF1: wrinkle maps, blood flow, thin skin ------------------------------
    {
        std::printf("-- skin detail (wrinkles, blood flow, thin skin)\n");
        // Strain, flush and own wetness all ride in the material's (negative) fraction.
        int bad = 0;
        for (float mat : {float(redline::Material::Skin), float(redline::Material::Plain), 29.0f})
            for (float wet : {-1.0f, 0.0f, 0.35f, 1.0f})
                for (float strain : {-1.0f, -0.4f, 0.0f, 0.5f, 1.0f})
                    for (float flush : {0.0f, 0.6f, 1.0f}) {
                        float m = redline::withSkinDetail(mat, strain, flush);
                        if (wet >= 0.0f)
                            m = redline::withOwnWetness(m, wet);
                        const redline::skindetail::Fields f = redline::skindetail::decode(m);
                        bad += int(m + 0.5f) != int(mat) || !redline::skindetail::has(m) ||
                               std::abs(f.strain - strain) > 0.02f || std::abs(f.flush - flush) > 0.04f ||
                               (wet < 0.0f ? redline::ownWetness(m) >= 0.0f : std::abs(redline::ownWetness(m) - wet) > 0.01f);
                    }
        check(bad == 0, "skin detail packs strain, flush and own wetness into the material (misses)", bad);
        // The GPU vertex's colour.w, decoded the way both vertex shaders do it.
        redline::Vertex sv;
        sv.material = redline::withSkinDetail(float(redline::Material::Skin), -0.5f, 0.4f);
        redline::GpuVertex g;
        redline::packVertices(&sv, 1, &g);
        const float w = glm::unpackHalf1x16(g.color[3]);
        const float q = std::round((w - 2.0f) * 512.0f);
        const float shaderStrain = (std::floor(q / 16.0f) - 31.0f) / 31.0f, shaderFlush = std::fmod(q, 16.0f) / 15.0f;
        redline::Vertex plain;
        plain.material = float(redline::Material::Skin);
        redline::packVertices(&plain, 1, &g);
        check(std::abs(shaderStrain + 0.5f) < 0.02f && std::abs(shaderFlush - 0.4f) < 0.04f && glm::unpackHalf1x16(g.color[3]) == 1.0f,
              "the shaders read the same strain and flush back (and plain skin reads none)", shaderStrain);

        // Every skin layer of the pack got its detail twin, baked at start-up.
        check(hasSkinDetail(teo->faceLayer) && hasSkinDetail(teo->bodyLayer), "Teo's face and body have a detail layer",
              hasSkinDetail(teo->faceLayer) ? 1.0 : 0.0);
        redline::SkinnedMeshData body;
        FaceRig face;
        std::string err;
        loadHumanBody(rig, packLook, body, &err, nullptr, nullptr, nullptr, &face);
        check(face.detailVertices.size() > 3000, "his skin reads the detail layer (vertices)", double(face.detailVertices.size()));
        // Frowning squeezes the skin between the brows; raising them squeezes the forehead.
        auto squeezed = [&](const char* unit) {
            const int u = face.find(unit);
            int n = 0;
            if (u >= 0)
                for (const auto& [v, st] : face.units[size_t(u)].strain)
                    n += st > 0.45f;
            return n;
        };
        check(squeezed("eyebrows-left-down") > 10, "a frown creases the brow (vertices)", squeezed("eyebrows-left-down"));
        check(squeezed("eyebrows-left-up") > 10, "raised brows crease the forehead (vertices)", squeezed("eyebrows-left-up"));
        check(squeezed("mouth-corner-puller") > 10, "a smile folds the cheek (vertices)", squeezed("mouth-corner-puller"));
        // Expressions only touch the strain: the material stays skin.
        FaceState held;
        held.weight.assign(face.units.size(), 0.0f);
        held.weight[size_t(std::max(face.find("eyebrows-left-down"), 0))] = 1.0f;
        std::vector<redline::Vertex> skinned = body.bindPose.vertices;
        applySkinDetail(face, held, 0.5f, skinned);
        int creased = 0, notSkin = 0;
        for (uint32_t v : face.detailVertices) {
            creased += redline::skindetail::decode(skinned[v].material).strain > 0.3f;
            notSkin += int(skinned[v].material + 0.5f) != int(redline::Material::Skin);
        }
        check(creased > 10 && notSkin == 0, "a held frown reaches the vertices, which stay skin (creased)", creased);
    }
    // The street wardrobe (people rebuild P1): garments for Shy Town's people, no skin of its own.
    std::printf("-- Street wardrobe\n");
    {
        const CharacterPack* street = characterPack("street");
        check(street != nullptr && !street->valid(), "the street wardrobe is registered, wardrobe only", street ? 1.0 : 0.0);
        if (street) {
            std::set<std::string> names;
            for (const Garment& g : street->garments)
                names.insert(g.name);
            const char* want[] = {"tee", "longsleeve", "shirt", "sweatshirt", "bomber", "jeans", "chinos", "shorts", "trainers"};
            int found = 0;
            for (const char* w : want)
                found += int(names.count(w));
            check(found == 9, "it has every garment the people pick from", found);
            CharacterLook look;
            look.body = {{"caucasian-female-young", 1.0f}};
            look.female = true;
            look.wardrobe = "street";
            look.outfit = {"shirt", "shorts", "trainers"};
            redline::SkinnedMeshData body;
            std::string err;
            const bool ok = loadHumanBody(rig, look, body, &err);
            check(ok, "a woman's body wears its shirt and shorts", ok ? 1.0 : 0.0);
            look.pack = "street"; // as a body it isn't one: the runtime body
            redline::SkinnedMeshData plain;
            check(loadHumanBody(rig, look, plain, &err), "a wardrobe-only pack named as the body falls back safely", 1.0);
        }
    }

    // ---- HF6: strand hair ---------------------------------------------------
    std::printf("-- strand hair\n");
    {
        CharacterLook look;
        look.pack = "heroine";
        look.groom = true;
        if (const CharacterPack* her = characterPack("heroine"); her && her->hairColour)
            look.hair = *her->hairColour;
        look.strands = 20000;
        redline::SkinnedMeshData body, strands;
        std::string err;
        const bool ok = loadHumanBody(rig, look, body, &err, nullptr, nullptr, nullptr, nullptr, &strands);
        check(ok, "the Heroine loads with strand hair", ok ? 1.0 : 0.0);
        if (ok) {
            const size_t verts = strands.bindPose.vertices.size();
            check(verts > 200000, "thousands of strands are grown through her groom (vertices)", double(verts));
            check(strands.weights.size() == verts && strands.inverseBind.size() == body.inverseBind.size(),
                  "they share her skeleton and hair guides (GPU skinned)", double(strands.inverseBind.size()));
            // Each strand: a ribbon, two vertices a point, uv.x the side (x its width), uv.y root (0) to tip (1).
            int badSide = 0, badLayer = 0, roots = 0, tips = 0;
            for (const redline::Vertex& v : strands.bindPose.vertices) {
                badSide += std::abs(std::abs(v.uv.x) - 1.0f) > 1e-4f;
                badLayer += v.layer != kStrandLayer || int(v.material + 0.5f) != int(redline::Material::Strands);
                roots += v.uv.y == 0.0f;
                tips += v.uv.y == 1.0f;
            }
            check(badSide == 0 && badLayer == 0, "every vertex is a strand ribbon's (misses)", badSide + badLayer);
            check(roots == tips && roots > 20000, "each strand runs root to tip (roots)", roots);
            // The strands stay on her head: within her hair's reach of the crown.
            const redline::Bounds& b = strands.bindPose.bounds;
            const float span = b.max.y - b.min.y;
            check(span > 2.0f && span < 6.0f, "the strands hang a bob's length (dm)", span);
            // Lashes and brows grow as hairs in her body mesh (they blink with the lids).
            int faceHairs = 0;
            for (const redline::Vertex& v : body.bindPose.vertices)
                faceHairs += v.layer == kStrandLayer;
            check(faceHairs > 3000, "her lashes and brows are strands too (vertices)", faceHairs);
        } else {
            std::printf("%s\n", err.c_str());
        }
        // A look without strands keeps its groom alone (people on the street).
        look.strands = 0;
        redline::SkinnedMeshData plain, none;
        loadHumanBody(rig, look, plain, &err, nullptr, nullptr, nullptr, nullptr, &none);
        check(none.bindPose.vertices.empty(), "no strands unless asked for (vertices)", double(none.bindPose.vertices.size()));
    }

    return g_failed ? 1 : 0;
}
