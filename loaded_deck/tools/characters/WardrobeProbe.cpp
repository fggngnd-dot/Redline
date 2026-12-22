// Shows the wardrobe tools how the game really moves people, and what it makes
// of the finished garments. No window, no graphics card.
//
//   WardrobeProbe bones <out.txt>            every body's bones in every test pose
//   WardrobeProbe worn <outfits.txt> <dir>   people dressed by the game's own loader, skinned
//                                            into each pose, one .bin per body, outfit and pose
//
// An outfits line: name body height[,pose,pose...] garment,garment,...
// (loaded_deck/tools/characters/deck64_outfits.txt).

#include "Animation.h"
#include "CharacterMeshes.h"
#include "HairSim.h"
#include "HumanBody.h"
#include "HumanDetail.h"

#include <redline/Skinning.h>
#include <redline/Textures.h>
#include <redline/physics/Humanoid.h>

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace redline::physics;
using sandbox::CharacterLook;

namespace {
constexpr glm::vec3 X{1, 0, 0}, Z{0, 0, 1};
glm::quat about(float a, const glm::vec3& axis) { return glm::angleAxis(a, axis); }

struct TestPose { std::string name; std::function<HumanoidPose(const HumanoidRig&)> make; };

HumanoidPose moving(float speed, float phase, float time)
{
    sandbox::LocomotionState l;
    l.speed = speed;
    l.phase = phase;
    l.time = time;
    l.seed = 3;
    return sandbox::locomotionPose(l);
}

// The poses of loaded_deck/src/People.cpp, and a few that ask more of the cloth.
std::vector<TestPose> testPoses()
{
    std::vector<TestPose> p;
    // What the clothes are draped in: easy, the arms a little out from the sides.
    p.push_back({"drape", [](const HumanoidRig&) {
        HumanoidPose q;
        q.local[UpperArmL] = about(-0.04f, X) * about(0.20f, Z);
        q.local[UpperArmR] = about(-0.04f, X) * about(-0.20f, Z);
        q.local[ForeArmL] = q.local[ForeArmR] = about(-0.16f, X);
        return q;
    }});
    p.push_back({"rest", [](const HumanoidRig&) { return HumanoidPose{}; }});
    p.push_back({"stand", [](const HumanoidRig&) { return moving(0.0f, 0.0f, 1.0f); }});
    for (int k = 0; k < 6; ++k)
        p.push_back({"walk" + std::to_string(k), [k](const HumanoidRig&) { return moving(1.35f, float(k) * 1.0472f, 1.0f); }});
    for (int k = 0; k < 3; ++k)
        p.push_back({"run" + std::to_string(k), [k](const HumanoidRig&) { return moving(3.6f, float(k) * 1.0472f, 1.0f); }});
    p.push_back({"talk", [](const HumanoidRig&) {
        HumanoidPose q = moving(0.0f, 0.0f, 2.3f);
        sandbox::talkGesture(q, 2.3f);
        return q;
    }});
    p.push_back({"deal", [](const HumanoidRig&) {
        HumanoidPose q = moving(0.0f, 0.0f, 1.0f);
        q.local[Spine] = about(0.20f, X) * q.local[Spine];
        q.local[Head] = about(0.22f, X);
        q.local[UpperArmL] = about(-0.60f, X) * about(0.10f, Z);
        q.local[UpperArmR] = about(-0.36f, X) * about(-0.10f, Z);
        q.local[ForeArmL] = about(-0.85f, X) * about(-0.30f, Z);
        q.local[ForeArmR] = about(-1.10f, X) * about(0.30f, Z);
        return q;
    }});
    p.push_back({"sit", [](const HumanoidRig& rig) {
        HumanoidPose q;
        q.pelvisOffset.y = 0.76f + 0.09f * rig.scale() - rig.restJoint(Pelvis).y;
        q.local[Spine] = about(0.10f, X);
        q.local[Chest] = about(0.06f, X);
        q.local[Head] = about(0.10f, X);
        q.local[ThighL] = about(-1.18f, X) * about(-0.14f, Z);
        q.local[ThighR] = about(-1.18f, X) * about(0.14f, Z);
        q.local[ShinL] = q.local[ShinR] = about(1.05f, X);
        q.local[UpperArmL] = about(-0.62f, X) * about(0.16f, Z);
        q.local[UpperArmR] = about(-0.62f, X) * about(-0.16f, Z);
        q.local[ForeArmL] = about(-0.95f, X) * about(-0.35f, Z);
        q.local[ForeArmR] = about(-0.95f, X) * about(0.35f, Z);
        return q;
    }});
    p.push_back({"umbrella", [](const HumanoidRig&) {
        HumanoidPose q = moving(1.35f, 1.0f, 1.0f);
        sandbox::holdUmbrella(q, 1.0f);
        return q;
    }});
    p.push_back({"handsup", [](const HumanoidRig&) { return sandbox::handsUpPose(1.0f); }});
    return p;
}

std::vector<glm::mat4> bonesOf(const HumanoidRig& rig, const redline::SkinnedMeshData& skin, const HumanoidPose& pose)
{
    std::array<BoneTransform, BoneCount> world;
    rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), world);
    std::vector<glm::mat4> m(BoneCount);
    for (size_t k = 0; k < size_t(BoneCount); ++k)
        m[k] = glm::translate(glm::mat4(1.0f), world[k].position) * glm::mat4_cast(world[k].rotation);
    sandbox::restHair(skin, m);
    return m;
}

// "asian-male-young", or a mix: "asian-male-young*0.45+caucasian-male-old*0.55".
std::vector<std::pair<std::string, float>> bodyOf(const std::string& text)
{
    std::vector<std::pair<std::string, float>> out;
    std::istringstream in(text);
    std::string part;
    while (std::getline(in, part, '+')) {
        const size_t star = part.find('*');
        out.emplace_back(part.substr(0, star), star == std::string::npos ? 1.0f : std::stof(part.substr(star + 1)));
    }
    return out;
}

int bones(const char* path)
{
    std::ofstream out(path);
    const char* bodies[][2] = {
        {"asian-male-young*0.5+caucasian-male-young*0.5", "1.72"}, {"asian-female-young*0.5+caucasian-female-young*0.5", "1.61"},
        {"asian-male-young", "1.66"}, {"caucasian-male-young", "1.77"}, {"asian-male-young*0.45+caucasian-male-old*0.55", "1.60"},
        {"asian-female-young", "1.57"}, {"caucasian-female-young", "1.65"},
    };
    for (const auto& b : bodies) {
        CharacterLook look;
        look.body = bodyOf(b[0]);
        const float height = std::stof(b[1]);
        const HumanoidRig rig(height, 22.0f * height * height);
        redline::SkinnedMeshData skin;
        std::string error;
        if (!sandbox::loadHumanBody(rig, look, skin, &error)) {
            std::printf("%s\n", error.c_str());
            return 1;
        }
        const size_t n = size_t(redline::anim::kSkeletonBones);
        out << "body " << b[0] << ' ' << height << ' ' << n << '\n';
        for (const TestPose& p : testPoses()) {
            const std::vector<glm::mat4> m = bonesOf(rig, skin, p.make(rig));
            out << "pose " << p.name << '\n';
            for (size_t k = 0; k < n; ++k) {
                const glm::mat4 a = m[k] * skin.inverseBind[k];
                for (int r = 0; r < 3; ++r)
                    out << a[0][r] << ' ' << a[1][r] << ' ' << a[2][r] << ' ' << a[3][r] << (r < 2 ? ' ' : '\n');
            }
        }
    }
    return out ? 0 : 1;
}

int worn(const char* list, const std::string& dir)
{
    redline::TextureLibrary lib;
    sandbox::addCharacterPack("deck64", "deck/characters/deck64");
    sandbox::registerHumanTextures(lib);
    const sandbox::CharacterPack* pack = sandbox::characterPack("deck64");
    if (!pack) {
        std::printf("the deck64 pack was not found: has the loader change been applied?\n");
        return 1;
    }
    std::map<std::string, TestPose> poses;
    for (const TestPose& p : testPoses())
        poses[p.name] = p;
    std::ifstream in(list);
    std::string line;
    int failed = 0;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        std::istringstream ls(line);
        std::string name, body, where, garments, item;
        ls >> name >> body >> where >> garments;
        CharacterLook look;
        look.body = bodyOf(body);
        look.female = body.find("female") != std::string::npos;
        look.stubble = false;
        look.hairLength = look.female ? 0.45f : 0.0f;
        look.wardrobe = "deck64";
        std::istringstream gs(garments);
        while (std::getline(gs, item, ',')) {
            const size_t star = item.find('*'); // jacket*0.2:0.2:0.3 = dyed
            glm::vec3 tint(1.0f);
            if (star != std::string::npos)
                std::sscanf(item.c_str() + star + 1, "%f:%f:%f", &tint.x, &tint.y, &tint.z);
            item = item.substr(0, star);
            if (!pack->garment(item)) {
                std::printf("%s: no garment called %s\n", name.c_str(), item.c_str());
                ++failed;
            }
            look.outfit.push_back(item);
            look.outfitTint.push_back(tint);
        }
        std::istringstream ws(where);
        std::getline(ws, item, ',');
        const float height = std::stof(item);
        const HumanoidRig rig(height, 22.0f * height * height);
        redline::SkinnedMeshData skin;
        std::string error;
        if (!sandbox::loadHumanBody(rig, look, skin, &error)) {
            std::printf("%s: %s\n", name.c_str(), error.c_str());
            ++failed;
            continue;
        }
        std::vector<std::string> wanted;
        while (std::getline(ws, item, ','))
            wanted.push_back(item);
        if (wanted.empty())
            for (const auto& [pn, p] : poses)
                wanted.push_back(pn);
        for (const std::string& pn : wanted) {
            std::vector<redline::Vertex> v;
            redline::Bounds bounds;
            redline::skinVertices(skin, bonesOf(rig, skin, poses.at(pn).make(rig)), v, bounds);
            std::ofstream f(dir + "/" + name + "." + pn + ".bin", std::ios::binary);
            const uint32_t counts[2] = {uint32_t(v.size()), uint32_t(skin.bindPose.indices.size())};
            f.write(reinterpret_cast<const char*>(counts), 8);
            for (const redline::Vertex& a : v) {
                const float row[13] = {a.position.x, a.position.y, a.position.z, a.normal.x, a.normal.y, a.normal.z,
                                       a.uv.x, a.uv.y, a.color.x, a.color.y, a.color.z, a.layer, a.material};
                f.write(reinterpret_cast<const char*>(row), sizeof row);
            }
            f.write(reinterpret_cast<const char*>(skin.bindPose.indices.data()), std::streamsize(counts[1]) * 4);
        }
        std::printf("%s: %zu vertices, %zu triangles\n", name.c_str(), skin.bindPose.vertices.size(), skin.bindPose.indices.size() / 3);
    }
    for (const sandbox::Garment& g : pack->garments)
        std::printf("garment %s layer %d bit %d: %zu vertices, %zu triangles\n", g.name.c_str(), g.layer, g.bit, g.vertices.size(), g.triangles.size());
    return failed;
}
} // namespace

int main(int argc, char** argv)
{
    const std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "bones" && argc == 3)
        return bones(argv[2]);
    if (mode == "worn" && argc == 4)
        return worn(argv[2], argv[3]);
    std::printf("WardrobeProbe bones <out.txt> | worn <outfits.txt> <dir>\n");
    return 2;
}
