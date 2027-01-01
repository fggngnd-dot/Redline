#include "HumanBody.h"
#include "OwnBody.h"
#include "SkinDetail.h"
#include "HumanDetail.h"
#include "HairStrands.h"
#include "Random.h"
#include "Surfaces.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <functional>
#include <cmath>
#include <fstream>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <map>
#include <mutex>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <redline/Log.h>
#include <redline/Textures.h>
#include <redline/anim/Skeleton.h>

namespace sandbox {

using namespace redline::physics;

namespace {

bool readFile(const std::string& path, std::string& out)
{
    // Every person is built from the same few files: read each once.
    // (Guarded: the crowd redresses on a worker thread, CrowdMeshes::load.)
    static std::map<std::string, std::string> cache;
    static std::mutex guard;
    {
        std::lock_guard<std::mutex> g(guard);
        auto it = cache.find(path);
        if (it != cache.end()) {
            out = it->second;
            return true;
        }
    }
    std::ifstream f(redline::assetPath(path), std::ios::binary);
    if (!f)
        return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    {
        std::lock_guard<std::mutex> g(guard);
        cache[path] = out;
    }
    return true;
}

// MakeHuman's skeleton and weight files are JSON shaped like
//   "name": [numbers or [numbers]...]
// Pulls out every such named array of numbers, flattened (nested objects are
// walked through, so "joints" and "weights" entries both turn up).
std::map<std::string, std::vector<double>> namedNumberArrays(const std::string& text)
{
    std::map<std::string, std::vector<double>> out;
    std::string lastKey;
    size_t i = 0;
    const size_t n = text.size();
    while (i < n) {
        const char c = text[i];
        if (c == '"') {
            const size_t end = text.find('"', i + 1);
            if (end == std::string::npos)
                break;
            std::string s = text.substr(i + 1, end - i - 1);
            i = end + 1;
            while (i < n && std::isspace(static_cast<unsigned char>(text[i]))) ++i;
            if (i < n && text[i] == ':')
                lastKey = s;
            continue;
        }
        if (c == '[' && !lastKey.empty()) {
            // An array right after a key: read numbers until its closing bracket.
            int depth = 0;
            std::vector<double> nums;
            bool numeric = true;
            while (i < n) {
                const char d = text[i];
                if (d == '[') { ++depth; ++i; continue; }
                if (d == ']') { --depth; ++i; if (depth == 0) break; continue; }
                if (d == '-' || d == '.' || std::isdigit(static_cast<unsigned char>(d))) {
                    char* endp = nullptr;
                    nums.push_back(std::strtod(text.c_str() + i, &endp));
                    i = size_t(endp - text.c_str());
                    continue;
                }
                if (d == '"' || d == '{') { numeric = false; break; }
                ++i;
            }
            if (numeric)
                out[lastKey] = std::move(nums);
            lastKey.clear();
            continue;
        }
        if (c == '{' || c == ',')
            lastKey.clear();
        ++i;
    }
    return out;
}

// Which of the 14 physics bones a MakeHuman bone moves with.
int physicsBoneFor(const std::string& name)
{
    const bool left = name.size() > 2 && name.compare(name.size() - 2, 2, ".L") == 0;
    auto starts = [&](const char* p) { return name.rfind(p, 0) == 0; };
    auto side = [&](int l, int r) { return left ? l : r; };
    if (starts("root") || starts("spine05") || starts("pelvis")) return Pelvis;
    if (starts("spine04") || starts("spine03") || starts("spine02")) return Spine;
    if (starts("spine01") || starts("breast") || starts("clavicle") || starts("shoulder")) return Chest;
    if (starts("upperarm")) return side(UpperArmL, UpperArmR);
    if (starts("lowerarm") || starts("wrist") || starts("metacarpal") || starts("finger")) return side(ForeArmL, ForeArmR);
    if (starts("upperleg")) return side(ThighL, ThighR);
    if (starts("lowerleg")) return side(ShinL, ShinR);
    if (starts("foot") || starts("toe")) return side(FootL, FootR);
    return Head; // neck, head, face, eyes, tongue...
}

// Which bone of the full 52-bone skeleton (anim/Skeleton.h) a MakeHuman bone
// moves with: the physics bone, or a hand, finger, toe or helper bone.
int skeletonBoneFor(const std::string& name)
{
    namespace A = redline::anim;
    const bool left = name.size() > 2 && name.compare(name.size() - 2, 2, ".L") == 0;
    const A::Side s = left ? A::Side::Left : A::Side::Right;
    auto starts = [&](const char* p) { return name.rfind(p, 0) == 0; };
    auto detail = [](int d) { return BoneCount + d; };
    if (starts("spine03") || starts("spine02")) return detail(A::Spine1);
    if (starts("neck")) return detail(A::Neck);
    if (starts("clavicle") || starts("shoulder")) return detail(left ? A::ClavicleL : A::ClavicleR);
    if (starts("wrist") || starts("metacarpal")) return detail(A::handBone(s));
    if (starts("finger") && name.size() > 8) {
        // finger1-1 .. finger5-3: 1 = thumb .. 5 = little; joint 1 = knuckle .. 3 = tip.
        const int f = name[6] - '1', j = name[8] - '1';
        if (f >= 0 && f < A::kFingers && j >= 0 && j < A::kFingerJoints)
            return detail(A::fingerBone(s, f, j));
    }
    if (starts("toe")) return detail(left ? A::ToeL : A::ToeR);
    return physicsBoneFor(name);
}

struct Corner { int v, vt; };
struct Face { int group; std::array<Corner, 4> c; int count; int index; }; // index: among every face of base.obj
enum Group { Body, Hair, EyeL, EyeR, Lash, GroupCount };

enum class Cloth { Skin, Tee, Jacket, Jeans, Shoes, Soles, Hair, Eye, Lash, Coat, Hat, Scarf, Gloves, Hood, Count };

// How far each cloth stands off the skin, in metres.
float thicknessOf(Cloth c)
{
    switch (c) {
    case Cloth::Tee: return 0.0025f;
    case Cloth::Jacket: return 0.011f;
    case Cloth::Jeans: return 0.0035f;
    case Cloth::Shoes: return 0.006f;
    case Cloth::Soles: return 0.006f;
    case Cloth::Coat: return 0.024f;   // a padded winter coat
    case Cloth::Hat: return 0.016f;    // a knit beanie over flattened hair
    case Cloth::Scarf: return 0.03f;   // a scarf wound round the neck
    case Cloth::Gloves: return 0.005f;
    case Cloth::Hood: return 0.04f;    // a hood stands well off the head
    default: return 0.0f;
    }
}

glm::quat rotationBetween(glm::vec3 from, glm::vec3 to)
{
    from = glm::normalize(from);
    to = glm::normalize(to);
    const float d = glm::dot(from, to);
    if (d > 0.9999f)
        return glm::quat(1, 0, 0, 0);
    const glm::vec3 axis = glm::normalize(glm::cross(from, to));
    return glm::angleAxis(std::acos(std::clamp(d, -1.0f, 1.0f)), axis);
}

} // namespace

bool loadHumanBody(const HumanoidRig& rig, const CharacterLook& look, redline::SkinnedMeshData& out, std::string* error,
                   redline::SkinnedMeshData* lightHair, HairRig* hairRig, ClothRig* clothRig, FaceRig* faceRig,
                   redline::SkinnedMeshData* strands)
{
    if (strands)
        *strands = {};
    if (clothRig)
        *clothRig = {};
    if (faceRig)
        *faceRig = {};
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    if (const CharacterPack* own = look.pack.empty() ? nullptr : characterPack(look.pack); own && !own->bodyFile.empty())
        return loadOwnBody(rig, look, *own, out, error, lightHair, hairRig, clothRig, faceRig, strands);
    std::string objText, skelText, weightText;
    if (!readFile("human/base.obj", objText) || !readFile("human/default.mhskel", skelText) ||
        !readFile("human/default_weights.mhw", weightText))
        return fail("assets/human/ files missing (re-run CMake configure to download them)");
    // A character built offline (tools/characters): its own shape and skin maps.
    const CharacterPack* pack = look.pack.empty() ? nullptr : characterPack(look.pack);
    if (pack && !pack->valid())
        pack = nullptr; // a wardrobe-only pack (e.g. street) has no skin to wear
    std::vector<std::pair<std::string, float>> targets;
    if (pack) {
        std::string text;
        if (!readFile(pack->target, text))
            return fail("assets/" + pack->target + " missing");
        targets.emplace_back(std::move(text), 1.0f);
    }
    for (const auto& [name, weight] : pack ? decltype(look.body){} : look.body) {
        // A plain name is one of MakeHuman's downloaded targets (assets/human/); a path
        // is under assets/ (the people library: "characters/people/p07").
        const std::string file = name.find('/') == std::string::npos ? "human/" + name + ".target" : name + ".target";
        std::string text;
        if (!readFile(file, text))
            return fail("assets/" + file + " missing (re-run CMake configure)");
        targets.emplace_back(std::move(text), weight);
    }
    // Garments from another pack's wardrobe (NPCs dressed from Teo's): they were
    // built on that pack's shape, so each vertex moves with the body under it.
    const CharacterPack* wardrobe = pack ? pack : (look.wardrobe.empty() ? nullptr : characterPack(look.wardrobe));
    std::string wardrobeShape;
    if (wardrobe && wardrobe != pack && !readFile(wardrobe->target, wardrobeShape))
        wardrobe = nullptr;

    // --- The mesh ---
    std::vector<glm::vec3> pos;
    std::vector<glm::vec2> uvs;
    std::vector<Face> faces;
    {
        std::istringstream in(objText);
        std::string line;
        int group = -1, faceIndex = 0;
        while (std::getline(in, line)) {
            if (line.size() < 2)
                continue;
            if (line[0] == 'v' && line[1] == ' ') {
                glm::vec3 p;
                std::sscanf(line.c_str() + 2, "%f %f %f", &p.x, &p.y, &p.z);
                pos.push_back(p);
            } else if (line[0] == 'v' && line[1] == 't') {
                glm::vec2 t;
                std::sscanf(line.c_str() + 3, "%f %f", &t.x, &t.y);
                uvs.push_back(t);
            } else if (line[0] == 'g' && line[1] == ' ') {
                const std::string g = line.substr(2, line.find_last_not_of(" \r") - 1);
                group = g == "body" ? Body : g == "helper-l-eye" ? EyeL
                      : g == "helper-r-eye" ? EyeR
                      : (g.rfind("helper-l-eyelashes", 0) == 0 || g.rfind("helper-r-eyelashes", 0) == 0) ? Lash : -1;
            } else if (line[0] == 'f' && line[1] == ' ' && group < 0) {
                ++faceIndex;
            } else if (line[0] == 'f' && line[1] == ' ' && group >= 0) {
                Face f{group, {}, 0, faceIndex++};
                std::istringstream fs(line.substr(2));
                std::string tok;
                while (fs >> tok && f.count < 4) {
                    int v = 0, t = 0;
                    std::sscanf(tok.c_str(), "%d/%d", &v, &t);
                    f.c[size_t(f.count++)] = {v - 1, t - 1};
                }
                if (f.count >= 3)
                    faces.push_back(f);
            }
        }
    }
    if (faces.empty())
        return fail("human/base.obj has no body");

    // A pack's head: the biggest UV island of the body above headMinY (on the
    // unshaped base mesh, as tools/characters/build_character.py finds it),
    // each face on the texture tile under its centre (-1: not the head), or
    // on the face layer (kFaceTile) if the pack gives the face its own UVs.
    constexpr int kFaceTile = 1000;
    std::vector<int> headTile(faces.size(), -1);
    if (pack) {
        std::vector<int> parent(uvs.size());
        for (size_t i = 0; i < parent.size(); ++i) parent[i] = int(i);
        std::function<int(int)> root = [&](int a) {
            while (parent[size_t(a)] != a) {
                parent[size_t(a)] = parent[size_t(parent[size_t(a)])];
                a = parent[size_t(a)];
            }
            return a;
        };
        for (const Face& f : faces)
            if (f.group == Body)
                for (int k = 1; k < f.count; ++k) {
                    const int a = root(f.c[0].vt), b = root(f.c[size_t(k)].vt);
                    if (a != b) parent[size_t(a)] = b;
                }
        std::unordered_map<int, std::pair<int, glm::vec3>> islands; // root -> (faces, sum of corner positions)
        std::unordered_map<int, int> corners;
        for (const Face& f : faces) {
            if (f.group != Body) continue;
            auto& [n, sum] = islands[root(f.c[0].vt)];
            ++n;
            for (int k = 0; k < f.count; ++k) sum += pos[size_t(f.c[size_t(k)].v)];
            corners[root(f.c[0].vt)] += f.count;
        }
        int head = -1, best = 0;
        for (const auto& [r, info] : islands)
            if (info.second.y / float(corners[r]) > pack->headMinY && info.first > best) {
                head = r;
                best = info.first;
            }
        const float v0 = pack->headUV.y, dv = std::max(pack->headUV.w - pack->headUV.y, 1e-6f);
        for (size_t i = 0; i < faces.size(); ++i) {
            const Face& f = faces[i];
            if (f.group == Body && pack->faceUV.count(f.index)) {
                headTile[i] = kFaceTile;
                continue;
            }
            if (f.group != Body || root(f.c[0].vt) != head) continue;
            float t = 0.0f;
            for (int k = 0; k < f.count; ++k) t += (uvs[size_t(f.c[size_t(k)].vt)].y - v0) / dv;
            headTile[i] = std::clamp(int(std::floor(t / float(f.count) * float(pack->tiles))), 0, pack->tiles - 1);
        }
    }

    // The body's shape: "targets" (per-vertex offsets), blended by weight.
    // Text ("index dx dy dz" lines) or the people library's compact binary
    // (tools/characters/build_people.py: "RLT1", vertex count, int16 xyz in 1/1000 dm).
    auto applyTarget = [](const std::string& targetText, float weight, std::vector<glm::vec3>& to) {
        if (targetText.size() >= 8 && targetText.compare(0, 4, "RLT1") == 0) {
            uint32_t n = 0;
            std::memcpy(&n, targetText.data() + 4, 4);
            n = std::min<uint32_t>(n, uint32_t(to.size()));
            if (targetText.size() < 8 + size_t(n) * 6)
                return;
            const char* d = targetText.data() + 8;
            for (uint32_t i = 0; i < n; ++i) {
                int16_t q[3];
                std::memcpy(q, d + size_t(i) * 6, 6);
                to[i] += glm::vec3(float(q[0]), float(q[1]), float(q[2])) * (0.001f * weight);
            }
            return;
        }
        std::istringstream in(targetText);
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty() || line[0] == '#')
                continue;
            int i;
            glm::vec3 d;
            if (std::sscanf(line.c_str(), "%d %f %f %f", &i, &d.x, &d.y, &d.z) == 4 && i >= 0 && size_t(i) < to.size())
                to[size_t(i)] += d * weight;
        }
    };
    std::vector<glm::vec3> wardrobePos;
    if (!wardrobeShape.empty()) {
        wardrobePos = pos;
        applyTarget(wardrobeShape, 1.0f, wardrobePos);
    }
    for (const auto& [targetText, weight] : targets)
        applyTarget(targetText, weight, pos);

    // --- Skeleton: where MakeHuman's joints are, from the vertices around them ---
    const auto joints = namedNumberArrays(skelText.substr(skelText.find("\"joints\"")));
    auto joint = [&](const std::string& name, glm::vec3& p) {
        auto it = joints.find(name);
        if (it == joints.end() || it->second.empty())
            return false;
        p = glm::vec3(0.0f);
        for (double i : it->second)
            p += pos[size_t(i)];
        p /= float(it->second.size());
        return true;
    };
    // The physics bones' joints (and the next joint down each limb) on this mesh.
    struct BoneJoints { const char* joint; const char* end; };
    const BoneJoints boneJoints[BoneCount] = {
        {"spine05____head", nullptr},                     {"spine04____head", nullptr},
        {"spine01____head", nullptr},                     {"neck01____head", nullptr},
        {"upperarm01.L____head", "lowerarm01.L____head"}, {"lowerarm01.L____head", "wrist.L____head"},
        {"upperarm01.R____head", "lowerarm01.R____head"}, {"lowerarm01.R____head", "wrist.R____head"},
        {"upperleg01.L____head", "lowerleg01.L____head"}, {"lowerleg01.L____head", "foot.L____head"},
        {"foot.L____head", nullptr},                      {"upperleg01.R____head", "lowerleg01.R____head"},
        {"lowerleg01.R____head", "foot.R____head"},       {"foot.R____head", nullptr},
    };

    // Size: the mesh is in decimetres; scale it to the rig's height.
    float minY = 1e9f, maxY = -1e9f;
    for (const Face& f : faces)
        if (f.group == Body)
            for (int k = 0; k < f.count; ++k) {
                minY = std::min(minY, pos[size_t(f.c[size_t(k)].v)].y);
                maxY = std::max(maxY, pos[size_t(f.c[size_t(k)].v)].y);
            }
    const float scale = rig.height() / (maxY - minY);

    out.inverseBind.assign(BoneCount, glm::mat4(1.0f));
    for (int b = 0; b < BoneCount; ++b) {
        glm::vec3 j;
        if (!joint(boneJoints[b].joint, j))
            return fail(std::string("human skeleton has no joint ") + boneJoints[b].joint);
        // Limbs: MakeHuman models arms and legs spread a little (an "A" pose);
        // the rig's rest pose has them straight down, so turn them to match.
        glm::quat turn(1, 0, 0, 0);
        glm::vec3 e;
        if (boneJoints[b].end && joint(boneJoints[b].end, e))
            turn = rotationBetween(e - j, humanoidBone(b).boneDirection);
        out.inverseBind[size_t(b)] = glm::mat4_cast(turn) * glm::scale(glm::mat4(1.0f), glm::vec3(scale)) *
                                     glm::translate(glm::mat4(1.0f), -j);
    }

    // --- Detail bones (hands, fingers, toes, helpers), after the 14 physics bones ---
    // Each sits on its parent at the offset between their MakeHuman joints, in
    // the frame of the physics bone it hangs from (the detail bones keep that
    // bone's orientation at rest), so at rest the skin is exactly where it was.
    {
        namespace A = redline::anim;
        auto detailJoint = [&](int d, glm::vec3& p) -> bool {
            const char* side = (d == A::ClavicleL || (d >= A::HandL && d <= A::PinkyL3) || d == A::ToeL) ? ".L" : ".R";
            if (d == A::ClavicleL || d == A::ClavicleR)
                return joint(std::string("clavicle") + side + "____head", p);
            if (d == A::HandL || d == A::HandR)
                return joint(std::string("wrist") + side + "____head", p);
            if (d == A::ToeL || d == A::ToeR) {
                glm::vec3 sum(0.0f), q;
                int n = 0;
                for (int t = 1; t <= 5; ++t)
                    if (joint("toe" + std::to_string(t) + "-1" + side + "____head", q)) {
                        sum += q;
                        ++n;
                    }
                p = n ? sum / float(n) : glm::vec3(0.0f);
                return n > 0;
            }
            const int first = (d <= A::PinkyL3) ? A::ThumbL1 : A::ThumbR1;
            const int f = (d - first) / A::kFingerJoints, j = (d - first) % A::kFingerJoints;
            return joint("finger" + std::to_string(f + 1) + "-" + std::to_string(j + 1) + side + "____head", p);
        };
        // A joint's position in its physics bone's frame (metres, from that bone's joint).
        std::array<glm::vec3, A::DetailCount> local{};
        auto localOf = [&](int skeletonBone) {
            return skeletonBone < BoneCount ? glm::vec3(0.0f) : local[size_t(skeletonBone - BoneCount)];
        };
        out.inverseBind.resize(size_t(A::kSkeletonBones), glm::mat4(1.0f));
        for (int d = 0; d < A::DetailCount; ++d) {
            const int parent = A::detailBone(d).parent;
            const int core = A::coreBoneOf(BoneCount + d);
            glm::vec3 j;
            if (d == A::Spine1 || d == A::Neck || !detailJoint(d, j))
                local[size_t(d)] = localOf(parent); // a helper turning about its parent's joint
            else
                local[size_t(d)] = glm::vec3(out.inverseBind[size_t(core)] * glm::vec4(j, 1.0f));
            const glm::vec3 offset = local[size_t(d)] - localOf(parent);
            out.inverseBind[size_t(BoneCount + d)] =
                glm::translate(glm::mat4(1.0f), -offset) * out.inverseBind[size_t(parent)];
        }
        out.firstDetailBone = BoneCount;
        out.detailRig = std::make_shared<const A::DetailRig>(A::DetailRig::fromInverseBind(out.inverseBind, BoneCount, rig.scale()));
    }
    constexpr int kSkinBones = redline::anim::kSkeletonBones;

    // --- Weights: MakeHuman's 160-odd bones on the 52-bone skeleton (vs), and
    // folded onto the 14 physics bones (vw: what the clothes are decided by) ---
    std::vector<std::array<float, BoneCount>> vw(pos.size());
    std::vector<std::array<float, kSkinBones>> vs(pos.size());
    for (auto& w : vw) w.fill(0.0f);
    for (auto& w : vs) w.fill(0.0f);
    {
        const size_t at = weightText.find("\"weights\"");
        const auto lists = namedNumberArrays(weightText.substr(at == std::string::npos ? 0 : at + 9));
        for (const auto& [name, nums] : lists) {
            const int pb = physicsBoneFor(name);
            const int sb = skeletonBoneFor(name);
            for (size_t k = 0; k + 1 < nums.size(); k += 2) {
                const size_t vi = size_t(nums[k]);
                if (vi < vw.size()) {
                    vw[vi][size_t(pb)] += float(nums[k + 1]);
                    vs[vi][size_t(sb)] += float(nums[k + 1]);
                }
            }
        }
    }

    // --- Smooth normals (per group, so eyes don't share with eyelids) ---
    std::vector<glm::vec3> normals(pos.size(), glm::vec3(0.0f));
    for (const Face& f : faces)
        for (int k = 1; k + 1 < f.count; ++k) {
            const glm::vec3 a = pos[size_t(f.c[0].v)], b = pos[size_t(f.c[size_t(k)].v)], c = pos[size_t(f.c[size_t(k + 1)].v)];
            const glm::vec3 n = glm::cross(b - a, c - a);
            for (int i : {0, k, k + 1})
                normals[size_t(f.c[size_t(i)].v)] += n;
        }

    // --- Clothes: decide each face's cloth from where it is on the body ---
    const glm::vec3 restHead = rig.restJoint(Head);
    const float restKnee = rig.restJoint(ShinL).y;
    auto metres = [&](int v) { return (pos[size_t(v)] - glm::vec3(0.0f, minY, 0.0f)) * scale; }; // feet at y = 0
    auto mainBone = [&](int v) {
        return int(std::max_element(vw[size_t(v)].begin(), vw[size_t(v)].end()) - vw[size_t(v)].begin());
    };
    glm::vec3 eyeCentre[2] = {glm::vec3(0.0f), glm::vec3(0.0f)};
    int eyeCount[2] = {0, 0};
    for (const Face& f : faces)
        if (f.group == EyeL || f.group == EyeR)
            for (int k = 0; k < f.count; ++k) {
                eyeCentre[f.group - EyeL] += pos[size_t(f.c[size_t(k)].v)];
                ++eyeCount[f.group - EyeL];
            }
    for (int e = 0; e < 2; ++e)
        eyeCentre[e] /= float(std::max(1, eyeCount[e]));
    float eyeRadius[2] = {1e-3f, 1e-3f};
    for (const Face& f : faces)
        if (f.group == EyeL || f.group == EyeR)
            for (int k = 0; k < f.count; ++k)
                eyeRadius[f.group - EyeL] = std::max(eyeRadius[f.group - EyeL],
                                                     glm::length(pos[size_t(f.c[size_t(k)].v)] - eyeCentre[f.group - EyeL]));
    // Where a point sits on its eyeball, seen from the front: (-1..1, -1..1)
    // across and up, in eyeball radii. The shader paints the iris, pupil and
    // the lids' shadow from it (Material::Eye).
    auto eyeSpot = [&](const glm::vec3& p) {
        const int e = glm::length(p - eyeCentre[0]) < glm::length(p - eyeCentre[1]) ? 0 : 1;
        const glm::vec3 d = (p - eyeCentre[e]) / eyeRadius[e];
        return glm::vec2(e == 0 ? d.x : -d.x, d.y); // x: toward the nose's other side, mirrored
    };

    // Short hair, painted on the scalp: above the hairline, and down the back of the head.
    float headBackZ = 1e9f, headFrontZ = -1e9f;
    for (const Face& f : faces)
        if (f.group == Body)
            for (int k = 0; k < f.count; ++k) {
                const glm::vec3 p = metres(f.c[size_t(k)].v);
                if (p.y > restHead.y + 0.12f) {
                    headBackZ = std::min(headBackZ, p.z);
                    headFrontZ = std::max(headFrontZ, p.z);
                }
            }
    const float crown = rig.height();
    // How much of the scalp's hair colour a point gets: 1 well inside the
    // hairline, 0 outside, a soft edge between (on the skin's side, so the
    // hairline isn't the mesh's staircase).
    auto band = [](float a, float b, float x) {
        const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    };
    // A pack's groom draws its own hairline: the scalp is painted only where
    // its hairs grow (within ~1 cm of a root), so no painted cap shows past it.
    std::vector<glm::vec3> groomRoots;
    if (pack && look.groom && !pack->hair.empty() && !pack->hairShell)
        for (size_t i = 0; i + 1 < pack->hair.size(); i += 2)
            if (pack->hair[i].kind <= 3 && pack->hair[i].uv.y <= 0.0f)
                groomRoots.push_back((0.5f * (pack->hair[i].position + pack->hair[i + 1].position) - glm::vec3(0.0f, minY, 0.0f)) * scale);
    auto groomNear = [&](const glm::vec3& m) {
        float best = 1e9f;
        for (const glm::vec3& r : groomRoots) {
            const glm::vec3 d = r - m;
            best = std::min(best, glm::dot(d, d));
        }
        const float d = std::sqrt(best);
        return 1.0f - std::clamp((d - 0.005f) / 0.008f, 0.0f, 1.0f);
    };
    // A shell groom (an imported hair mesh, e.g. the Heroine's bob) covers the scalp itself, so
    // its skin gets no painted scalp: the runtime bands below (still used to find where the hair
    // sits) tinted her brows, lids and neck in hard-edged patches.
    const bool shellGroom = pack && look.groom && pack->hairShell;
    auto hairField = [&](const glm::vec3& m) {
        if (!groomRoots.empty())
            return groomNear(m);
        const float depth = (m.z - headBackZ) / std::max(0.05f, headFrontZ - headBackZ); // 0 back .. 1 front
        float f = band(crown - 0.075f, crown - 0.045f, m.y) * (1.0f - band(0.85f, 0.95f, depth)); // top, down to the hairline
        f = std::max(f, band(crown - 0.135f, crown - 0.105f, m.y) * (1.0f - band(0.5f, 0.6f, depth))); // sides, above the ears
        f = std::max(f, band(crown - 0.215f, crown - 0.185f, m.y) * (1.0f - band(0.28f, 0.38f, depth))); // back
        if (look.hairLength > 0.0f) // longer hair: down the back of the head to the neck, and over the sides
            f = std::max(f, band(crown - 0.215f - 0.12f * look.hairLength, crown - 0.185f - 0.12f * look.hairLength, m.y) *
                                (1.0f - band(0.25f + 0.25f * look.hairLength, 0.35f + 0.25f * look.hairLength, depth)));
        return f;
    };
    auto isHair = [&](const glm::vec3& m) { return hairField(m) > 0.5f; };
    // Short sleeves and shorts end at a set distance down the limb (measured
    // along it, so the hem follows the mesh's rings instead of a staircase).
    struct Axis { glm::vec3 from, to; };
    auto axisOf = [&](const char* a, const char* b) {
        glm::vec3 p(0.0f), q(0.0f, -1.0f, 0.0f);
        joint(a, p);
        joint(b, q);
        return Axis{(p - glm::vec3(0.0f, minY, 0.0f)) * scale, (q - glm::vec3(0.0f, minY, 0.0f)) * scale};
    };
    const Axis upperArm[2] = {axisOf("upperarm01.L____head", "lowerarm01.L____head"),
                              axisOf("upperarm01.R____head", "lowerarm01.R____head")};
    const Axis thigh[2] = {axisOf("upperleg01.L____head", "lowerleg01.L____head"),
                           axisOf("upperleg01.R____head", "lowerleg01.R____head")};
    auto along = [](const Axis& ax, const glm::vec3& m) {
        const glm::vec3 d = ax.to - ax.from;
        return glm::dot(m - ax.from, d) / std::max(glm::dot(d, d), 1e-6f); // 0 at the joint .. 1 at the next
    };

    auto clothOf = [&](const Face& f) {
        if (f.group == Hair) return Cloth::Hair;
        glm::vec3 m(0.0f);
        std::array<float, BoneCount> w{};
        for (int k = 0; k < f.count; ++k) {
            const int v = f.c[size_t(k)].v;
            m += metres(v);
            for (int b = 0; b < BoneCount; ++b) w[size_t(b)] += vw[size_t(v)][size_t(b)];
        }
        m /= float(f.count);
        if (f.group == EyeL || f.group == EyeR)
            return Cloth::Eye;
        if (f.group == Lash)
            return Cloth::Lash;
        const int b = int(std::max_element(w.begin(), w.end()) - w.begin());
        if (b == Head) {
            // A hood covers the scalp and frames the face; a beanie sits down to
            // just above the brows and over the tops of the ears.
            const float depth = (m.z - headBackZ) / std::max(0.05f, headFrontZ - headBackZ); // 0 back .. 1 front
            if (look.hat == 2 && m.y > restHead.y + 0.02f && (depth < 0.58f || m.y > crown - 0.055f))
                return Cloth::Hood;
            if (look.hat == 1 && m.y > crown - 0.11f + 0.03f * depth && depth < 0.9f)
                return Cloth::Hat;
            if (look.scarf && m.y < restHead.y + 0.03f && depth < 0.6f)
                return Cloth::Scarf; // round the back and sides of the neck
        }
        if (b == Head && isHair(m))
            return Cloth::Hair;
        const float shoeTop = look.boots ? 0.17f : 0.085f;
        if (b == FootL || b == FootR || m.y < shoeTop)
            return m.y < (look.boots ? 0.03f : 0.025f) ? Cloth::Soles : Cloth::Shoes;
        if (b == ThighL || b == ThighR || b == ShinL || b == ShinR || b == Pelvis) {
            if (look.coatLength > 0.05f && (b == Pelvis || ((b == ThighL || b == ThighR) &&
                                                             along(thigh[b == ThighL ? 0 : 1], m) < look.coatLength * 0.95f - 0.25f) ||
                                            ((b == ShinL || b == ShinR) && look.coatLength > 0.97f && m.y > restKnee - 0.05f)))
                return Cloth::Coat;
            if (look.shorts && b != Pelvis && (b == ShinL || b == ShinR || along(thigh[b == ThighL ? 0 : 1], m) > 0.55f))
                return Cloth::Skin;
            return Cloth::Jeans;
        }
        const bool torso = b == Spine || b == Chest;
        const bool arm = b == UpperArmL || b == UpperArmR || b == ForeArmL || b == ForeArmR;
        if (arm && look.coatLength > 0.05f)
            return Cloth::Coat; // sleeves; gloves or bare hands are sorted out below
        if (arm) {
            if (!look.wearsJacket && look.shortSleeves &&
                (b == ForeArmL || b == ForeArmR || along(upperArm[b == UpperArmL ? 0 : 1], m) > 0.42f))
                return Cloth::Skin;
            return look.wearsJacket ? Cloth::Jacket : Cloth::Tee; // sleeves; bare hands are sorted out below
        }
        if (torso) {
            if (look.scarf && m.y > restHead.y - 0.075f) return Cloth::Scarf; // wound round the neck, tucked in
            if (look.coatLength > 0.05f) {
                if (m.y > restHead.y - (look.coatClosed ? 0.0f : 0.035f)) return look.coatClosed ? Cloth::Coat : Cloth::Skin; // a collar up
                if (!look.coatClosed && std::abs(m.x) < 0.05f && m.z > 0.0f && m.y < restHead.y - 0.09f)
                    return look.wearsJacket ? Cloth::Jacket : Cloth::Tee; // unzipped down the front
                return Cloth::Coat;
            }
            if (m.y > restHead.y - 0.035f) return Cloth::Skin; // neck
            if (!look.wearsJacket) return Cloth::Tee;
            // An open jacket shows the tee down the middle of the chest.
            if (std::abs(m.x) < 0.07f && m.z > 0.0f) return Cloth::Tee;
            return Cloth::Jacket;
        }
        return Cloth::Skin;
    };

    // Wrist positions in metres, for bare hands.
    glm::vec3 wrist[2];
    {
        glm::vec3 w;
        joint("wrist.L____head", w);
        wrist[0] = (w - glm::vec3(0.0f, minY, 0.0f)) * scale;
        joint("wrist.R____head", w);
        wrist[1] = (w - glm::vec3(0.0f, minY, 0.0f)) * scale;
    }

    const Surfaces& sf = surfaces();
    const HumanTextures& ht = humanTextures();
    const int skinLayer = look.female ? ht.skinFemale : look.stubble ? ht.skinMaleStubble : ht.skinMale;
    struct ClothLook { glm::vec3 color; int layer; redline::Material material; float uvScale; };
    const bool groomOn = pack && look.groom && !pack->hair.empty();
    const ClothLook cloths[int(Cloth::Count)] = {
        {look.skin, skinLayer, redline::Material::Skin, 1.0f},
        {look.shirt * 1.8f, sf.cotton, redline::Material::Plain, 1.6f}, // the jersey photo is mid-grey
        {look.jacket * 2.2f, sf.leather, redline::Material::Plain, 1.6f},
        look.denim ? ClothLook{look.denimTint, sf.denim, redline::Material::Plain, 1.6f}
                   : ClothLook{look.pants * 1.8f, sf.cotton, redline::Material::Plain, 1.6f},
        {look.shoes, sf.leather, redline::Material::Plain, 1.0f},
        {look.soles, -1, redline::Material::Plain, 1.0f},
        // The scalp, under the hair cards. Under a pack's groom: matte and
        // dark (shadowed by the hair over it), so it never shines through as a helmet.
        groomOn ? ClothLook{look.hair * 0.55f, -1, redline::Material::Plain, 1.0f}
                : ClothLook{look.hair * (ht.hair >= 0 ? 0.7f : 1.0f), -1, redline::Material::Hair, 1.0f},
        {look.iris, -1, redline::Material::Eye, 1.0f},
        skinLayer >= 0 ? ClothLook{glm::vec3(0.035f, 0.03f, 0.027f), skinLayer, redline::Material::Strands, 1.0f}
                       : ClothLook{glm::vec3(0.03f), -1, redline::Material::Hair, 1.0f},
        // Winter dress (S6): a wool or padded coat, knits for the hat, scarf and gloves.
        {look.coat * 1.9f, sf.cotton, redline::Material::Plain, 1.1f},
        {look.hatColor * 1.8f, sf.cotton, redline::Material::Plain, 3.2f},
        {look.scarfColor * 1.8f, sf.cotton, redline::Material::Plain, 2.6f},
        {look.gloveColor * 2.0f, sf.leather, redline::Material::Plain, 1.4f},
        {look.coat * 1.9f, sf.cotton, redline::Material::Plain, 1.1f},
    };

    // --- Build the mesh: one vertex per (MakeHuman vertex, cloth) ---
    out.bindPose = {};
    out.weights.clear();
    std::unordered_map<uint64_t, uint32_t> index;
    // tile: the pack's skin layer for this face (-1 body, 0.. head tiles,
    // kFaceTile the face layer, whose UVs come per face corner: faceCorner).
    std::vector<std::vector<uint32_t>> outputsOf(faceRig ? pos.size() : 0); // base vertex -> its copies in the mesh
    auto vertexFor = [&](const Corner& c, Cloth cloth, int tile, const glm::vec2* faceCorner = nullptr) {
        const bool packSkin = pack && cloth == Cloth::Skin;
        if (!packSkin) tile = -1;
        const uint64_t key = (uint64_t(uint32_t(c.v)) << 20) ^ (uint64_t(uint32_t(c.vt)) << 4) ^ uint64_t(cloth) ^
                             (uint64_t(uint32_t(tile + 1)) << 40);
        auto it = index.find(key);
        if (it != index.end())
            return it->second;
        const ClothLook& cl = cloths[int(cloth)];
        redline::Vertex v;
        const float nl = glm::length(normals[size_t(c.v)]);
        v.normal = nl > 0.0f ? normals[size_t(c.v)] / nl : glm::vec3(0, 1, 0);
        v.position = pos[size_t(c.v)] + v.normal * (thicknessOf(cloth) / scale);
        v.color = cl.color;
        if (cloth == Cloth::Skin && mainBone(c.v) == Head) // the soft edge of the hairline
            v.color = glm::mix(v.color, cloths[int(Cloth::Hair)].color, std::clamp(hairField(metres(c.v)) * 1.6f, 0.0f, 1.0f));
        v.material = float(cl.material);
        v.uv = (c.vt >= 0 && size_t(c.vt) < uvs.size() ? uvs[size_t(c.vt)] : glm::vec2(0.0f)) * cl.uvScale;
        v.layer = float(cl.layer);
        if (cloth == Cloth::Eye) {
            v.uv = eyeSpot(pos[size_t(c.v)]);
            v.layer = -1.0f;
            v.color = look.iris;
        }
        if (packSkin) {
            // The pack's maps carry the skin tone; image rows run top-down (v flipped).
            const glm::vec2 uv = c.vt >= 0 && size_t(c.vt) < uvs.size() ? uvs[size_t(c.vt)] : glm::vec2(0.0f);
            v.color = glm::vec3(1.0f);
            if (mainBone(c.v) == Head && !shellGroom)
                v.color = glm::mix(v.color, cloths[int(Cloth::Hair)].color, std::clamp(hairField(metres(c.v)) * 1.6f, 0.0f, 1.0f));
            glm::vec2 t = uv;
            if (tile == kFaceTile && faceCorner) {
                t = *faceCorner;
                v.layer = float(pack->faceLayer);
            } else if (tile >= 0 && tile < pack->tiles) {
                const glm::vec4 box = pack->headUV;
                const float s = (uv.x - box.x) / std::max(box.z - box.x, 1e-6f);
                const float tt = (uv.y - box.y) / std::max(box.w - box.y, 1e-6f);
                t = {s, (tt * float(pack->tiles) - float(tile) + pack->margin) / (1.0f + 2.0f * pack->margin)};
                v.layer = float(pack->headLayers[size_t(tile)]);
            } else {
                v.layer = float(pack->bodyLayer);
            }
            v.uv = {t.x, 1.0f - t.y};
        }
        const auto id = uint32_t(out.bindPose.vertices.size());
        if (faceRig)
            outputsOf[size_t(c.v)].push_back(id); // for the face's blendshapes
        out.bindPose.vertices.push_back(v);
        out.bindPose.bounds.include(v.position);
        // Up to four strongest bones.
        std::array<std::pair<float, int>, kSkinBones> order;
        for (int b = 0; b < kSkinBones; ++b) order[size_t(b)] = {vs[size_t(c.v)][size_t(b)], b};
        std::partial_sort(order.begin(), order.begin() + 4, order.end(), std::greater<>());
        redline::SkinWeights sw;
        float total = 0.0f;
        for (int k = 0; k < 4; ++k) total += order[size_t(k)].first;
        for (int k = 0; k < 4; ++k) {
            sw.bone[size_t(k)] = uint8_t(order[size_t(k)].second);
            sw.weight[size_t(k)] = total > 0.0f ? order[size_t(k)].first / total : (k == 0 ? 1.0f : 0.0f);
        }
        if (total <= 0.0f) sw.bone[0] = uint8_t(Head);
        out.weights.push_back(sw);
        index.emplace(key, id);
        return id;
    };
    struct EdgeUse { Corner a, b; Cloth cloth; };
    std::unordered_map<uint64_t, std::vector<EdgeUse>> edges;
    Scalp scalp;
    // Each face's cloth (bare hands: anything on a forearm past the wrist).
    // Real garments from the pack's wardrobe: the skin under them is hidden,
    // and nothing is painted on (see after the body's faces).
    std::vector<const Garment*> worn;
    uint32_t wornBits = 0;
    std::unordered_set<int> hiddenFaces;
    std::vector<glm::vec3> wornTint;
    if (wardrobe)
        for (size_t oi = 0; oi < look.outfit.size(); ++oi)
            if (const Garment* g = wardrobe->garment(look.outfit[oi])) {
                wornTint.push_back(oi < look.outfitTint.size() ? look.outfitTint[oi] : glm::vec3(1.0f));
                worn.push_back(g);
                wornBits |= 1u << unsigned(g->bit);
                hiddenFaces.insert(g->hides.begin(), g->hides.end());
            }
    auto finalCloth = [&](const Face& f) {
        Cloth cloth = clothOf(f);
        if (!worn.empty())
            return cloth == Cloth::Hair || cloth == Cloth::Eye || cloth == Cloth::Lash ? cloth : Cloth::Skin;
        if (cloth == Cloth::Jacket || cloth == Cloth::Tee || cloth == Cloth::Coat) {
            // Bare hands (or gloved ones): anything on a forearm past the wrist.
            const int b = mainBone(f.c[0].v);
            if (b == ForeArmL || b == ForeArmR) {
                const glm::vec3 w = wrist[b == ForeArmL ? 0 : 1];
                glm::vec3 m(0.0f);
                for (int k = 0; k < f.count; ++k) m += metres(f.c[size_t(k)].v);
                m /= float(f.count);
                glm::vec3 el;
                joint(b == ForeArmL ? "lowerarm01.L____head" : "lowerarm01.R____head", el);
                el = (el - glm::vec3(0.0f, minY, 0.0f)) * scale;
                const glm::vec3 dir = glm::normalize(w - el);
                if (glm::dot(m - w, dir) > (look.gloves ? -0.035f : -0.01f)) // gloves come up over the wrist
                    cloth = look.gloves ? Cloth::Gloves : Cloth::Skin;
            }
        }
        return cloth;
    };
    std::vector<Cloth> faceCloth(faces.size());
    for (size_t i = 0; i < faces.size(); ++i)
        faceCloth[i] = finalCloth(faces[i]);

    // Clean hems: the faces split along the mesh's own edges, in steps. Move
    // each vertex on a boundary between two cloths onto the line where the
    // cut really is (a neckline, a cuff, the jacket's front edge...).
    {
        std::vector<uint16_t> clothMask(pos.size(), 0);
        for (size_t i = 0; i < faces.size(); ++i)
            if (faces[i].group == Body)
                for (int k = 0; k < faces[i].count; ++k)
                    clothMask[size_t(faces[i].c[size_t(k)].v)] |= uint16_t(1u << unsigned(faceCloth[i]));
        auto has = [](uint16_t m, Cloth c) { return (m & (1u << unsigned(c))) != 0; };
        glm::vec3 elbow[2];
        joint("lowerarm01.L____head", elbow[0]);
        joint("lowerarm01.R____head", elbow[1]);
        for (int e = 0; e < 2; ++e) elbow[e] = (elbow[e] - glm::vec3(0.0f, minY, 0.0f)) * scale;
        for (size_t v = 0; v < pos.size(); ++v) {
            const uint16_t m = clothMask[v];
            if (m == 0 || (m & (m - 1)) == 0 || ((m & (m - 1)) & ((m & (m - 1)) - 1)) != 0)
                continue; // not on a boundary between exactly two cloths
            glm::vec3 p = metres(int(v));
            const glm::vec3 before = p;
            const int b = mainBone(int(v));
            const bool top = has(m, Cloth::Tee) || has(m, Cloth::Jacket);
            auto alongTo = [&](const Axis& ax, float target) {
                const glm::vec3 d = ax.to - ax.from;
                p += d * (target - along(ax, p));
            };
            if (has(m, Cloth::Skin) && top) {
                if (b == ForeArmL || b == ForeArmR) {
                    const int sd = b == ForeArmL ? 0 : 1;
                    const glm::vec3 dir = glm::normalize(wrist[sd] - elbow[sd]);
                    p += dir * (-0.01f - glm::dot(p - wrist[sd], dir));
                } else if (b == UpperArmL || b == UpperArmR) {
                    alongTo(upperArm[b == UpperArmL ? 0 : 1], 0.42f);
                } else if (b == Spine || b == Chest || b == Head) {
                    p.y = restHead.y - 0.035f;
                }
            } else if (has(m, Cloth::Coat) && (has(m, Cloth::Tee) || has(m, Cloth::Jacket)) && (b == Spine || b == Chest)) {
                // An open coat's front edges, straight down.
                if (p.z > 0.0f && p.y < restHead.y - 0.095f) p.x = (p.x >= 0.0f ? 1.0f : -1.0f) * 0.05f;
            } else if (has(m, Cloth::Coat) && has(m, Cloth::Jeans) && (b == ThighL || b == ThighR)) {
                alongTo(thigh[b == ThighL ? 0 : 1], look.coatLength * 0.95f - 0.25f); // the coat's hem
            } else if (has(m, Cloth::Jacket) && has(m, Cloth::Tee) && (b == Spine || b == Chest)) {
                if (p.z > 0.0f) p.x = (p.x >= 0.0f ? 1.0f : -1.0f) * 0.07f;
            } else if (has(m, Cloth::Jeans) && has(m, Cloth::Skin) && (b == ThighL || b == ThighR)) {
                alongTo(thigh[b == ThighL ? 0 : 1], 0.55f);
            } else if (has(m, Cloth::Shoes) && !has(m, Cloth::Soles)) {
                p.y = 0.085f;
            } else if (has(m, Cloth::Soles)) {
                p.y = 0.025f;
            }
            if (glm::length(p - before) < 0.03f)
                pos[v] = p / scale + glm::vec3(0.0f, minY, 0.0f);
        }
    }

    // Strand hair on: the lash strips are grown into real lashes (below) instead of drawn.
    std::vector<uint32_t> lashTris, browTris;
    for (size_t fi = 0; fi < faces.size(); ++fi) {
        const Face& f = faces[fi];
        const Cloth cloth = faceCloth[fi];
        if (f.group == Body && hiddenFaces.count(f.index))
            continue; // under a garment
        uint32_t ids[4];
        const glm::vec2* faceUV = nullptr;
        if (headTile[fi] == kFaceTile)
            faceUV = pack->faceUV.at(f.index).data();
        for (int k = 0; k < f.count; ++k)
            ids[k] = vertexFor(f.c[size_t(k)], cloth, headTile[fi], faceUV ? faceUV + k : nullptr);
        for (int k = 1; k + 1 < f.count; ++k)
            (cloth == Cloth::Lash && look.strands > 0 ? lashTris : out.bindPose.indices)
                .insert((cloth == Cloth::Lash && look.strands > 0 ? lashTris : out.bindPose.indices).end(), {ids[0], ids[k], ids[k + 1]});
        if (f.group == Body)
            for (int k = 0; k < f.count; ++k) {
                const Corner& ca = f.c[size_t(k)];
                const Corner& cb = f.c[size_t((k + 1) % f.count)];
                const uint64_t key = (uint64_t(uint32_t(std::min(ca.v, cb.v))) << 32) | uint32_t(std::max(ca.v, cb.v));
                edges[key].push_back({ca, cb, cloth});
            }
        if (cloth == Cloth::Hair && f.group == Body)
            for (int k = 1; k + 1 < f.count; ++k)
                for (int i : {0, k, k + 1})
                    scalp.corners.push_back(metres(f.c[size_t(i)].v));
    }

    // The garments: each vertex takes the bone weights of the body triangle
    // it rides on; a triangle covered by another worn garment is left out.
    // Loose vertices are gathered into cloth guides: by garment, the core
    // bone they ride on and (on the torso) front-left, front-right or back.
    struct GuideAcc { int garment, bone, sector; glm::vec3 tipSum{0.0f}, pivotSum{0.0f}; float tipW = 0, pivotW = 0, stiff = 0;
                      std::vector<std::pair<uint32_t, float>> verts; };
    std::vector<GuideAcc> guideAcc;
    for (size_t wi = 0; wi < worn.size(); ++wi) {
        const Garment* g = worn[wi];
        const uint32_t base = uint32_t(out.bindPose.vertices.size());
        const float stiffness = g->kind == "bomber" ? 0.65f : g->kind == "jeans" ? 0.75f : 0.3f;
        for (const GarmentVertex& gv : g->vertices) {
            redline::Vertex v;
            v.position = gv.position;
            if (!wardrobePos.empty()) {
                // Refit onto this body: move with the body triangle it rides on.
                for (int k = 0; k < 3; ++k) {
                    const size_t bv = size_t(gv.body[size_t(k)]);
                    if (bv < pos.size())
                        v.position += (pos[bv] - wardrobePos[bv]) * gv.weight[k];
                }
            }
            const float nl = glm::length(gv.normal);
            v.normal = nl > 0.0f ? gv.normal / nl : glm::vec3(0, 1, 0);
            v.color = wornTint[wi]; // dyed (sRGB, multiplies the fabric photo)
            v.material = float(redline::Material::Plain);
            v.uv = {gv.uv.x, 1.0f - gv.uv.y};
            v.layer = float(g->layer);
            out.bindPose.vertices.push_back(v);
            out.bindPose.bounds.include(v.position);
            std::array<float, kSkinBones> w{};
            for (int k = 0; k < 3; ++k) {
                const size_t bv = size_t(gv.body[size_t(k)]);
                if (bv < vs.size())
                    for (int b = 0; b < kSkinBones; ++b)
                        w[size_t(b)] += vs[bv][size_t(b)] * gv.weight[k];
            }
            std::array<std::pair<float, int>, kSkinBones> order;
            for (int b = 0; b < kSkinBones; ++b) order[size_t(b)] = {w[size_t(b)], b};
            std::partial_sort(order.begin(), order.begin() + 4, order.end(), std::greater<>());
            redline::SkinWeights sw;
            float total = 0.0f;
            for (int k = 0; k < 4; ++k) total += std::max(order[size_t(k)].first, 0.0f);
            for (int k = 0; k < 4; ++k) {
                sw.bone[size_t(k)] = uint8_t(order[size_t(k)].second);
                sw.weight[size_t(k)] = total > 0.0f ? std::max(order[size_t(k)].first, 0.0f) / total : (k == 0 ? 1.0f : 0.0f);
            }
            if (total <= 0.0f) sw.bone[0] = uint8_t(Spine);
            out.weights.push_back(sw);
            if (clothRig && gv.loose > 0.02f) {
                const int core = redline::anim::coreBoneOf(sw.bone[0]);
                const bool torso = core == Pelvis || core == Spine || core == Chest;
                const int sector = torso ? (gv.position.z < 0.0f ? 2 : gv.position.x > 0.0f ? 0 : 1) : 0;
                const int bone = torso ? Spine : core;
                const int gIndex = int(wi);
                auto it = std::find_if(guideAcc.begin(), guideAcc.end(),
                                       [&](const GuideAcc& a) { return a.garment == gIndex && a.bone == bone && a.sector == sector; });
                if (it == guideAcc.end()) {
                    guideAcc.push_back({gIndex, bone, sector});
                    it = guideAcc.end() - 1;
                }
                const float l = std::min(gv.loose, 1.0f);
                it->tipSum += gv.position * (l * l);
                it->tipW += l * l;
                const float pw = std::pow(1.0f - l, 4.0f);
                it->pivotSum += gv.position * pw;
                it->pivotW += pw;
                it->stiff = stiffness;
                it->verts.emplace_back(base + uint32_t(&gv - g->vertices.data()), l);
            }
        }
        for (size_t t = 0; t < g->triangles.size(); ++t) {
            if (g->coveredBy[t] & wornBits)
                continue;
            const auto& tri = g->triangles[t];
            out.bindPose.indices.insert(out.bindPose.indices.end(), {base + tri[0], base + tri[1], base + tri[2]});
        }
    }

    // The groom's brows: short cards lying on the brow, each skinned like the
    // skin it grows from and moving with the face's expressions.
    if (pack && look.groom && !pack->hair.empty()) {
        std::vector<uint32_t> browId(pack->hair.size(), UINT32_MAX);
        // Each card is moved so its root sits on the skin vertex it rides on, just
        // off the skin: the cards are built on the base face, and on a pack whose
        // face differs (the Heroine's) they ended up inside the head, at eye level.
        glm::vec3 shift(0.0f);
        for (size_t i = 0; i < pack->hair.size(); ++i) {
            const HairCardVertex& h = pack->hair[i];
            if (h.kind != 4 || h.anchor < 0 || size_t(h.anchor) >= pos.size())
                continue;
            if (i % 2 == 0 && h.uv.y <= 0.0f && i + 1 < pack->hair.size()) {
                const glm::vec3 root = (h.position + pack->hair[i + 1].position) * 0.5f;
                const glm::vec3 n = normals[size_t(h.anchor)];
                const float nl = glm::length(n);
                shift = pos[size_t(h.anchor)] + (nl > 0.0f ? n / nl : glm::vec3(0.0f)) * (0.0004f / scale) - root;
            }
            redline::Vertex v;
            v.position = h.position + shift;
            v.normal = h.normal;
            v.color = glm::min(look.hair * 1.3f, glm::vec3(1.0f));
            v.material = float(redline::Material::Strands);
            v.uv = h.uv;
            v.layer = float(pack->hairLayer);
            browId[i] = uint32_t(out.bindPose.vertices.size());
            if (faceRig)
                outputsOf[size_t(h.anchor)].push_back(browId[i]);
            out.bindPose.vertices.push_back(v);
            out.bindPose.bounds.include(v.position);
            std::array<std::pair<float, int>, kSkinBones> order;
            for (int b = 0; b < kSkinBones; ++b) order[size_t(b)] = {vs[size_t(h.anchor)][size_t(b)], b};
            std::partial_sort(order.begin(), order.begin() + 4, order.end(), std::greater<>());
            redline::SkinWeights sw;
            float total = 0.0f;
            for (int k = 0; k < 4; ++k) total += order[size_t(k)].first;
            for (int k = 0; k < 4; ++k) {
                sw.bone[size_t(k)] = uint8_t(order[size_t(k)].second);
                sw.weight[size_t(k)] = total > 0.0f ? order[size_t(k)].first / total : (k == 0 ? 1.0f : 0.0f);
            }
            if (total <= 0.0f) sw.bone[0] = uint8_t(Head);
            out.weights.push_back(sw);
        }
        for (const auto& t : pack->hairTriangles)
            if (browId[t[0]] != UINT32_MAX && browId[t[1]] != UINT32_MAX && browId[t[2]] != UINT32_MAX)
                (look.strands > 0 ? browTris : out.bindPose.indices)
                    .insert((look.strands > 0 ? browTris : out.bindPose.indices).end(), {browId[t[0]], browId[t[1]], browId[t[2]]});
    }

    // Strand hair on the face (HF6): lashes and brows as real hairs grown over
    // the lash strips and brow cards, each skinned (and moved by the face's
    // expressions, blinks included) like the strip or card vertex it grows from.
    // If nothing grows, the strips and cards are drawn as before.
    auto growFaceHairs = [&](const std::vector<uint32_t>& tris, const std::function<glm::vec2(uint32_t)>& uvOf,
                             const StrandOptions& options, const char* what) {
        if (tris.empty())
            return;
        redline::MeshData src;
        std::unordered_map<uint32_t, uint32_t> local;
        std::vector<uint32_t> back;
        for (uint32_t id : tris) {
            auto [it, fresh] = local.emplace(id, uint32_t(src.vertices.size()));
            if (fresh) {
                redline::Vertex v = out.bindPose.vertices[id];
                v.position = (v.position - glm::vec3(0.0f, minY, 0.0f)) * scale;
                v.uv = uvOf(id);
                src.vertices.push_back(v);
                src.bounds.include(v.position);
                back.push_back(id);
            }
            src.indices.push_back(it->second);
        }
        Scalp none; // roots on the strips themselves; "out" is away from the middle of the head
        const glm::vec3 eyesMid = ((eyeCentre[0] + eyeCentre[1]) * 0.5f - glm::vec3(0.0f, minY, 0.0f)) * scale;
        none.headCentre = eyesMid - glm::vec3(0.0f, 0.0f, 0.08f);
        none.headRadii = glm::vec3(0.08f, 0.1f, 0.1f);
        StrandStats st;
        const redline::MeshData hairs = growStrands(src, none, options, &st);
        char msg[160];
        std::snprintf(msg, sizeof msg, "Strand %s: %d hairs, %.1f mm long on average (strips %.3f..%.3f m up, hairs %.3f..%.3f)", what,
                      st.strands, st.meanLength * 1000.0f, src.bounds.min.y, src.bounds.max.y, hairs.bounds.min.y, hairs.bounds.max.y);
        redline::log::info(msg);
        if (hairs.indices.empty()) {
            out.bindPose.indices.insert(out.bindPose.indices.end(), tris.begin(), tris.end());
            return;
        }
        // Which base vertex each strip/card vertex copies (its expression offsets).
        std::unordered_map<uint32_t, size_t> baseOf;
        if (faceRig)
            for (size_t k = 0; k < outputsOf.size(); ++k)
                for (uint32_t id : outputsOf[k])
                    if (local.count(id))
                        baseOf.emplace(id, k);
        const uint32_t base = uint32_t(out.bindPose.vertices.size());
        for (redline::Vertex v : hairs.vertices) {
            // The nearest strip/card vertex: its bones, and its share of the face's expressions.
            size_t best = 0;
            float bestD = 1e9f;
            for (size_t k = 0; k < src.vertices.size(); ++k) {
                const float d = glm::dot(src.vertices[k].position - v.position, src.vertices[k].position - v.position);
                if (d < bestD) {
                    bestD = d;
                    best = k;
                }
            }
            const uint32_t from = back[best];
            v.position = v.position / scale + glm::vec3(0.0f, minY, 0.0f);
            const uint32_t id = uint32_t(out.bindPose.vertices.size());
            if (const auto b = baseOf.find(from); b != baseOf.end())
                outputsOf[b->second].push_back(id);
            out.bindPose.vertices.push_back(v);
            out.bindPose.bounds.include(v.position);
            out.weights.push_back(out.weights[from]);
        }
        for (uint32_t i : hairs.indices)
            out.bindPose.indices.push_back(base + i);
    };
    if (!lashTris.empty()) {
        // Lashes: root at the lid's edge (just off the eyeball), tip ~1 cm out,
        // curling with the strip; a hundred-odd a lid, the upper ones longer.
        StrandOptions lo;
        lo.strands = 520;
        lo.perGuide = 3;
        lo.points = 6;
        lo.clump = 0.25f;
        lo.depth = 0.0004f;
        lo.frizz = 0.0002f;
        lo.maxLength = 0.011f;
        lo.width = 0.45f; // ~0.1 mm: a lash is finer than a scalp hair
        lo.colour = glm::vec3(0.035f, 0.03f, 0.028f);
        lo.seed = 91;
        growFaceHairs(lashTris, [&](uint32_t id) {
            const glm::vec3 p = out.bindPose.vertices[id].position;
            const int e = glm::length(p - eyeCentre[0]) < glm::length(p - eyeCentre[1]) ? 0 : 1;
            const glm::vec3 d = p - eyeCentre[e];
            const float t = std::clamp((glm::length(d) * scale - eyeRadius[e] * scale - 0.001f) / 0.009f, 0.0f, 1.0f);
            // Lower lid: short lashes (they end where t runs out sooner).
            return glm::vec2(std::atan2(d.y, d.x) * 3.0f, d.y < 0.0f ? std::min(t * 1.9f, 1.0f) : t); // around the eye, root .. tip
        }, lo, "lashes");
    }
    if (!browTris.empty()) {
        // Brows: short hairs lying along the brow, a few hundred a side.
        StrandOptions bo;
        bo.strands = 1400;
        bo.perGuide = 10;
        bo.points = 5;
        bo.clump = 0.2f;
        bo.depth = 0.0006f;
        bo.frizz = 0.0004f;
        bo.maxLength = 0.014f;
        bo.width = 0.8f;
        bo.colour = glm::min(look.hair * 1.3f, glm::vec3(1.0f));
        bo.seed = 57;
        growFaceHairs(browTris, [&](uint32_t id) { return out.bindPose.vertices[id].uv; }, bo, "brows");
    }

    if (faceRig && pack)
        for (const ExpressionUnit& e : pack->expressions) {
            FaceRig::Unit u;
            u.name = e.name;
            for (const auto& [bv, d] : e.offsets)
                if (bv >= 0 && size_t(bv) < outputsOf.size())
                    for (uint32_t id : outputsOf[size_t(bv)])
                        u.offsets.emplace_back(id, d);
            if (!u.offsets.empty())
                faceRig->units.push_back(std::move(u));
        }
    if (clothRig) {
        // The biggest clusters get guides (a few stray loose vertices don't).
        std::sort(guideAcc.begin(), guideAcc.end(), [](const GuideAcc& a, const GuideAcc& b) { return a.tipW > b.tipW; });
        for (const GuideAcc& a : guideAcc) {
            if (clothRig->guides >= kClothGuides || a.tipW < 2.0f || a.pivotW <= 0.0f)
                continue;
            const int gi = clothRig->guides++;
            clothRig->parent[size_t(gi)] = a.bone;
            clothRig->tip[size_t(gi)] = a.tipSum / a.tipW;
            clothRig->pivot[size_t(gi)] = a.pivotSum / a.pivotW;
            clothRig->stiffness[size_t(gi)] = a.stiff;
            for (const auto& [v, l] : a.verts)
                clothRig->vertices.push_back({v, uint16_t(gi), l});
        }
    }

    // Hems: where a thicker layer ends over a thinner one (a jacket over a
    // tee, a sleeve over skin), close the step with a strip of the thicker cloth.
    for (const auto& [key, list] : edges) {
        if (list.size() != 2 || list[0].cloth == list[1].cloth)
            continue;
        const bool firstOuter = thicknessOf(list[0].cloth) > thicknessOf(list[1].cloth);
        const EdgeUse& outer = firstOuter ? list[0] : list[1];
        const EdgeUse& inner = firstOuter ? list[1] : list[0];
        if (thicknessOf(outer.cloth) - thicknessOf(inner.cloth) < 0.001f)
            continue;
        const uint32_t oa = vertexFor(outer.a, outer.cloth, -1), ob = vertexFor(outer.b, outer.cloth, -1);
        // The strip's inner edge sits at the inner layer's offset.
        const float pull = (thicknessOf(outer.cloth) - thicknessOf(inner.cloth)) / scale;
        auto innerCopy = [&](uint32_t from) {
            redline::Vertex v = out.bindPose.vertices[from];
            v.position -= v.normal * pull;
            v.color *= 0.8f; // the hem's underside, in its own shadow
            out.bindPose.vertices.push_back(v);
            out.bindPose.bounds.include(v.position);
            out.weights.push_back(out.weights[from]);
            return uint32_t(out.bindPose.vertices.size() - 1);
        };
        const uint32_t ia2 = innerCopy(oa), ib2 = innerCopy(ob);
        out.bindPose.indices.insert(out.bindPose.indices.end(), {oa, ob, ib2, oa, ib2, ia2, oa, ib2, ob, oa, ia2, ib2});
    }

    // Hair: strand cards grown over the painted scalp.
    if (!scalp.corners.empty() && humanTextures().hair >= 0) {
        // The skull, as an ellipsoid: from the head above the ears.
        const float eyeY = (eyeCentre[0].y - minY) * scale;
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (size_t i = 0; i < pos.size(); ++i) {
            if (mainBone(int(i)) != Head)
                continue;
            const glm::vec3 m = metres(int(i));
            if (m.y < eyeY + 0.035f * rig.scale())
                continue;
            lo = glm::min(lo, m);
            hi = glm::max(hi, m);
        }
        scalp.crownY = hi.y;
        scalp.headCentre = glm::vec3(0.0f, eyeY, (lo.z + hi.z) * 0.5f);
        scalp.headRadii = glm::vec3((hi.x - lo.x) * 0.5f, hi.y - eyeY, (hi.z - lo.z) * 0.5f) * 0.97f;
        scalp.neckY = restHead.y + 0.02f * rig.scale();
        scalp.shoulderY = rig.restJoint(UpperArmL).y + 0.02f * rig.scale();
        scalp.bodyScale = rig.scale();
        const uint64_t seed = hashOf(77, int(look.hair.r * 1000.0f), int(look.hairLength * 1000.0f), int(look.skin.g * 1000.0f),
                                     int(rig.height() * 1000.0f));
        // The guides: six around the head (front, front-left, back-left, back,
        // back-right, front-right), each swinging about a point on the skull
        // above the ear line. Strands blend from the head bone at the root to
        // the two nearest guides toward the tip.
        const glm::vec3 hc = scalp.headCentre, hr = scalp.headRadii;
        const float kSector = 6.2831853f / float(kHairGuides);
        auto sectorOf = [&](const glm::vec3& m, int& a, int& b, float& f) {
            const float ang = std::atan2(m.x - hc.x, m.z - hc.z); // 0 = front (+Z)
            float s = (ang < 0.0f ? ang + 6.2831853f : ang) / kSector - 0.5f; // guide g sits mid-sector
            if (s < 0.0f)
                s += float(kHairGuides);
            a = int(std::floor(s)) % kHairGuides;
            b = (a + 1) % kHairGuides;
            f = s - std::floor(s);
        };
        const bool moving = hairRig != nullptr || lightHair != nullptr;
        // The pack's groom when it has one: its cards in metres, each layer
        // tinted by the hair colour and shaded by how deep in the hair it is.
        // keep < 1: only that share of the cards, wider (the distant copy).
        const bool groomed = pack && look.groom && !pack->hair.empty();
        auto packHair = [&](float keep) {
            redline::MeshData m;
            if (pack->hairShell)
                keep = 1.0f; // one mesh: no cards to thin out
            const float shadeOf[4] = {0.62f, 0.8f, 1.0f, 1.0f};
            const float widen = 1.0f / std::sqrt(std::max(keep, 0.05f));
            std::vector<uint32_t> remap(pack->hair.size(), UINT32_MAX);
            uint32_t card = 0;
            bool kept = false;
            for (size_t i = 0; i < pack->hair.size(); ++i) {
                const HairCardVertex& h = pack->hair[i];
                if (h.kind > 3)
                    continue; // brows go on the face (below)
                if (pack->hairShell) {
                    kept = true;
                } else if (i % 2 == 0 && h.uv.y <= 0.0f) { // a card starts at a root pair
                    ++card;
                    kept = keep >= 1.0f || float((card * 2654435761u) >> 8 & 0xFFFF) / 65535.0f < keep;
                }
                if (!kept)
                    continue;
                redline::Vertex v;
                v.position = (h.position - glm::vec3(0.0f, minY, 0.0f)) * scale;
                if (widen != 1.0f && i % 2 == 0 && i + 1 < pack->hair.size()) {
                    const glm::vec3 other = (pack->hair[i + 1].position - glm::vec3(0.0f, minY, 0.0f)) * scale;
                    v.position = glm::mix(other, v.position, 0.5f + 0.5f * widen);
                } else if (widen != 1.0f && i % 2 == 1) {
                    const glm::vec3 other = (pack->hair[i - 1].position - glm::vec3(0.0f, minY, 0.0f)) * scale;
                    v.position = glm::mix(other, v.position, 0.5f + 0.5f * widen);
                }
                v.normal = h.normal;
                v.color = glm::min(look.hair * shadeOf[std::clamp(h.kind, 0, 3)] * 1.6f, glm::vec3(1.0f));
                v.material = float(redline::Material::Strands);
                v.uv = h.uv;
                v.layer = float(pack->hairLayer);
                remap[i] = uint32_t(m.vertices.size());
                m.vertices.push_back(v);
                m.bounds.include(v.position);
            }
            for (const auto& t : pack->hairTriangles)
                if (remap[t[0]] != UINT32_MAX && remap[t[1]] != UINT32_MAX && remap[t[2]] != UINT32_MAX)
                    m.indices.insert(m.indices.end(), {remap[t[0]], remap[t[1]], remap[t[2]]});
            return m;
        };
        redline::MeshData hairFull = groomed ? packHair(1.0f) : growHair(scalp, look, 1.0f, seed);
        // Strand hair (HairStrands.h): real hairs grown through the groom; the
        // groom itself stays under them, a little in and darker, as the hair's
        // dense inside (no scalp shows through where strands thin out).
        redline::MeshData strandHair;
        if (strands && look.strands > 0 && !hairFull.indices.empty()) {
            StrandOptions so;
            so.strands = look.strands;
            so.colour = glm::min(look.hair * 1.6f, glm::vec3(1.0f));
            so.seed = uint32_t(seed ^ (seed >> 32)) | 1u;
            StrandStats st;
            strandHair = growStrands(hairFull, scalp, so, &st);
            char msg[160];
            std::snprintf(msg, sizeof msg, "Strand hair: %d strands from %d guides, %.0f mm long on average, %zu triangles",
                          st.strands, st.guides, st.meanLength * 1000.0f, strandHair.indices.size() / 3);
            redline::log::info(msg);
            if (!strandHair.indices.empty())
                for (redline::Vertex& v : hairFull.vertices) {
                    const glm::vec3 in = v.position - hc;
                    const float len = glm::length(in);
                    // In 8 mm (under every strand; where it sat closer to the scalp than that it
                    // goes under the skin, so a parting shows scalp, not the cap's straight edges),
                    // and its ends tucked up inside the strands (no cut edge).
                    const float t = std::clamp(v.uv.y, 0.0f, 1.0f);
                    if (len > 1e-4f)
                        v.position -= in / len * (0.008f + 0.012f * t * t);
                    v.color *= 0.6f;
                }
        }
        // How long the strands are, and where each sector's tips hang.
        std::array<glm::vec3, kHairGuides> tipSum{};
        std::array<float, kHairGuides> tipW{};
        float lenSum = 0.0f;
        int lenN = 0;
        for (size_t i = 0; i < hairFull.vertices.size(); ++i) {
            const redline::Vertex& v = hairFull.vertices[i];
            if (v.uv.y < 0.9f)
                continue;
            int a, b;
            float f;
            sectorOf(v.position, a, b, f);
            tipSum[size_t(a)] += v.position * (1.0f - f);
            tipW[size_t(a)] += 1.0f - f;
            tipSum[size_t(b)] += v.position * f;
            tipW[size_t(b)] += f;
            lenSum += glm::length(v.position - hc) ;
            ++lenN;
        }
        // Strand length: how far the tips hang out from the skull's surface.
        const float meanR = (hr.x + hr.y + hr.z) / 3.0f;
        const float strandLen = lenN ? std::max(0.02f, lenSum / float(lenN) - meanR * 0.9f) : 0.0f;
        const float mobility = std::clamp((strandLen - 0.03f) / 0.22f, 0.12f, 1.0f);
        std::array<glm::vec3, kHairGuides> pivots{}, tips{};
        for (int g = 0; g < kHairGuides; ++g) {
            const float ang = (float(g) + 0.5f) * kSector;
            const glm::vec3 dir(std::sin(ang), 0.0f, std::cos(ang));
            pivots[size_t(g)] = hc + glm::vec3(dir.x * hr.x * 0.75f, hr.y * 0.55f, dir.z * hr.z * 0.75f);
            tips[size_t(g)] = tipW[size_t(g)] > 0.0f ? tipSum[size_t(g)] / tipW[size_t(g)]
                                                      : hc + glm::vec3(dir.x * hr.x * 1.1f, -strandLen, dir.z * hr.z * 1.1f);
        }
        const int firstGuide = int(out.inverseBind.size());
        if (moving)
            for (int g = 0; g < kHairGuides; ++g)
                out.inverseBind.push_back(out.inverseBind[size_t(Head)]); // the guides start where the head is
        auto toModel = [&](const glm::vec3& m) { return m / scale + glm::vec3(0.0f, minY, 0.0f); };
        auto addHair = [&](const redline::MeshData& hair, redline::SkinnedMeshData& dst) {
            const uint32_t base = uint32_t(dst.bindPose.vertices.size());
            for (redline::Vertex v : hair.vertices) {
                redline::SkinWeights sw;
                sw.bone = {uint8_t(Head), 0, 0, 0};
                sw.weight = {1.0f, 0.0f, 0.0f, 0.0f};
                if (moving) {
                    // Sector between the guide centres (guide g sits mid-sector).
                    const float ang = std::atan2(v.position.x - hc.x, v.position.z - hc.z);
                    float s = (ang < 0.0f ? ang + 6.2831853f : ang) / kSector - 0.5f;
                    if (s < 0.0f)
                        s += float(kHairGuides);
                    const int a = int(std::floor(s)) % kHairGuides, b = (a + 1) % kHairGuides;
                    const float f = s - std::floor(s);
                    const float t = std::clamp(v.uv.y, 0.0f, 1.0f);
                    const float follow = mobility * t * t * (3.0f - 2.0f * t);
                    sw.bone = {uint8_t(Head), uint8_t(firstGuide + a), uint8_t(firstGuide + b), 0};
                    sw.weight = {1.0f - follow, follow * (1.0f - f), follow * f, 0.0f};
                }
                v.position = toModel(v.position);
                dst.bindPose.vertices.push_back(v);
                dst.bindPose.bounds.include(v.position);
                dst.weights.push_back(sw);
            }
            for (uint32_t i : hair.indices)
                dst.bindPose.indices.push_back(base + i);
        };
        addHair(hairFull, out);
        if (strands && !strandHair.indices.empty()) {
            addHair(strandHair, *strands);
            strands->inverseBind = out.inverseBind;
            strands->firstDetailBone = out.firstDetailBone;
            strands->detailRig = out.detailRig;
        }
        if (lightHair) {
            lightHair->inverseBind = out.inverseBind;
            lightHair->firstDetailBone = out.firstDetailBone;
            lightHair->detailRig = out.detailRig;
            lightHair->bindPose = {};
            lightHair->weights.clear();
            addHair(groomed ? packHair(0.16f) : growHair(scalp, look, 0.16f, seed), *lightHair);
        }
        if (hairRig && moving) {
            hairRig->guides = kHairGuides;
            for (int g = 0; g < kHairGuides; ++g) {
                hairRig->pivot[size_t(g)] = toModel(pivots[size_t(g)]);
                hairRig->tip[size_t(g)] = toModel(tips[size_t(g)]);
            }
            hairRig->headCentre = toModel(hc);
            hairRig->headRadius = meanR / scale;
            hairRig->length = strandLen;
        }
    }
    // Skin detail (SkinDetail.h): wrinkles, blood flow, thinness and cavity on a pack's skin.
    prepareSkinDetail(faceRig, out);
    return true;
}

void appendSkinned(redline::SkinnedMeshData& body, const redline::SkinnedMeshData& extra)
{
    const uint32_t base = uint32_t(body.bindPose.vertices.size());
    body.bindPose.vertices.insert(body.bindPose.vertices.end(), extra.bindPose.vertices.begin(), extra.bindPose.vertices.end());
    body.weights.insert(body.weights.end(), extra.weights.begin(), extra.weights.end());
    for (uint32_t i : extra.bindPose.indices)
        body.bindPose.indices.push_back(base + i);
    for (const redline::Vertex& v : extra.bindPose.vertices)
        body.bindPose.bounds.include(v.position);
}

redline::SkinnedMeshData simplifyBody(const redline::SkinnedMeshData& body, float heightMetres, float cellMetres)
{
    const redline::MeshData& src = body.bindPose;
    redline::SkinnedMeshData out;
    out.inverseBind = body.inverseBind;
    out.firstDetailBone = body.firstDetailBone;
    out.detailRig = body.detailRig;
    if (src.vertices.empty())
        return out;
    // The bind pose is in the model's own units: work the cell size out from its height.
    const float unitsPerMetre = (src.bounds.max.y - src.bounds.min.y) / std::max(heightMetres, 0.1f);
    const float cell = cellMetres * unitsPerMetre;
    struct Cluster {
        glm::vec3 position{0.0f}, normal{0.0f};
        glm::vec2 uv{0.0f};
        int count = 0;
        uint32_t first = 0;
    };
    std::unordered_map<uint64_t, uint32_t> clusterOf;
    std::vector<Cluster> clusters;
    std::vector<uint32_t> remap(src.vertices.size());
    for (size_t i = 0; i < src.vertices.size(); ++i) {
        const redline::Vertex& v = src.vertices[i];
        const redline::SkinWeights& w = body.weights[i];
        if (int(v.material + 0.5f) == int(redline::Material::Strands)) {
            remap[i] = UINT32_MAX; // hair cards (and lashes): left out, see lightHair
            continue;
        }
        const auto q = glm::ivec3(glm::floor((v.position - src.bounds.min) / cell));
        // Same cell, same cloth, same main bone (so the legs never fuse together).
        uint64_t key = uint64_t(q.x & 0x3FF) | (uint64_t(q.y & 0x3FF) << 10) | (uint64_t(q.z & 0x3FF) << 20);
        key |= uint64_t(int(v.material + 0.5f) & 0x1F) << 30;
        key |= uint64_t(int(v.layer + 1.5f) & 0xFF) << 35;
        key |= uint64_t(redline::anim::coreBoneOf(w.bone[0]) & 0x1F) << 43; // fingers may merge into the hand
        key |= (uint64_t(v.color.r * 255.0f) & 0xFF) << 48;
        key |= (uint64_t(v.color.b * 255.0f) & 0xFF) << 56;
        auto it = clusterOf.find(key);
        uint32_t c;
        if (it == clusterOf.end()) {
            c = uint32_t(clusters.size());
            clusterOf.emplace(key, c);
            Cluster cl;
            cl.first = uint32_t(i);
            clusters.push_back(cl);
        } else {
            c = it->second;
        }
        Cluster& cl = clusters[c];
        cl.position += v.position;
        cl.normal += v.normal;
        cl.uv += v.uv;
        ++cl.count;
        remap[i] = c;
    }
    out.bindPose.vertices.reserve(clusters.size());
    for (const Cluster& cl : clusters) {
        redline::Vertex v = src.vertices[cl.first];
        v.position = cl.position / float(cl.count);
        const float len = glm::length(cl.normal);
        v.normal = len > 1e-6f ? cl.normal / len : v.normal;
        v.uv = cl.uv / float(cl.count);
        out.bindPose.vertices.push_back(v);
        out.bindPose.bounds.include(v.position);
        out.weights.push_back(body.weights[cl.first]);
    }
    std::unordered_map<uint64_t, bool> seen;
    for (size_t t = 0; t + 2 < src.indices.size(); t += 3) {
        uint32_t a = remap[src.indices[t]], b = remap[src.indices[t + 1]], c = remap[src.indices[t + 2]];
        if (a == UINT32_MAX || b == UINT32_MAX || c == UINT32_MAX || a == b || b == c || a == c)
            continue;
        // Skip a triangle already there (two collapsed onto the same three corners).
        uint32_t k[3] = {a, b, c};
        std::sort(k, k + 3);
        const uint64_t key = (uint64_t(k[0]) << 42) ^ (uint64_t(k[1]) << 21) ^ uint64_t(k[2]);
        if (!seen.emplace(key, true).second)
            continue;
        out.bindPose.indices.insert(out.bindPose.indices.end(), {a, b, c});
    }
    return out;
}

ShadowStandIn shadowStandIn(const redline::MeshData& body, float heightMetres, float cellMetres)
{
    ShadowStandIn out;
    if (body.vertices.empty())
        return out;
    const float unitsPerMetre = (body.bounds.max.y - body.bounds.min.y) / std::max(heightMetres, 0.1f);
    const float cell = std::max(cellMetres * unitsPerMetre, 1e-6f);
    std::unordered_map<uint64_t, uint32_t> clusterOf;
    std::vector<uint32_t> remap(body.vertices.size(), UINT32_MAX);
    for (size_t i = 0; i < body.vertices.size(); ++i) {
        const redline::Vertex& v = body.vertices[i];
        if (int(v.material + 0.5f) == int(redline::Material::Strands))
            continue; // hair cards and lashes: ribbons of no width in a shadow map
        const auto q = glm::ivec3(glm::floor((v.position - body.bounds.min) / cell));
        const uint64_t key = uint64_t(q.x & 0xFFFFF) | (uint64_t(q.y & 0xFFFFF) << 20) | (uint64_t(q.z & 0xFFFFF) << 40);
        auto [it, fresh] = clusterOf.emplace(key, uint32_t(out.source.size()));
        if (fresh) {
            out.source.push_back(uint32_t(i));
            out.mesh.vertices.push_back(v);
            out.mesh.bounds.include(v.position);
        }
        remap[i] = it->second;
    }
    std::unordered_set<uint64_t> seen;
    for (size_t t = 0; t + 2 < body.indices.size(); t += 3) {
        const uint32_t a = remap[body.indices[t]], b = remap[body.indices[t + 1]], c = remap[body.indices[t + 2]];
        if (a == UINT32_MAX || b == UINT32_MAX || c == UINT32_MAX || a == b || b == c || a == c)
            continue;
        uint32_t k[3] = {a, b, c};
        std::sort(k, k + 3);
        if (!seen.insert((uint64_t(k[0]) << 42) ^ (uint64_t(k[1]) << 21) ^ uint64_t(k[2])).second)
            continue;
        out.mesh.indices.insert(out.mesh.indices.end(), {a, b, c});
    }
    return out;
}

void poseShadowStandIn(const ShadowStandIn& standIn, const std::vector<redline::Vertex>& skinned, std::vector<redline::Vertex>& out)
{
    out.resize(standIn.source.size());
    for (size_t j = 0; j < standIn.source.size(); ++j)
        out[j] = standIn.source[j] < skinned.size() ? skinned[standIn.source[j]] : standIn.mesh.vertices[j];
}

} // namespace sandbox
