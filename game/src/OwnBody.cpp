#include "OwnBody.h"

#include "ClothSim.h"
#include "HairStrands.h"
#include "HumanDetail.h"
#include "SkinDetail.h"

#include <redline/Log.h>
#include <redline/Textures.h>
#include <redline/anim/Skeleton.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <map>
#include <memory>
#include <utility>

namespace sandbox {

using namespace redline::physics;

namespace {

struct FileVertex {
    float p[3], n[3], uv[2], c[3], loose;
    uint8_t bone[4];
    float weight[4];
};
static_assert(sizeof(FileVertex) == 68, "pack.py writes 68 bytes a vertex");

struct Part {
    std::string name;
    uint32_t firstVertex = 0, vertices = 0, firstTriangle = 0, triangles = 0;
};

struct HairSet {
    std::string name;
    uint32_t hairs = 0, points = 0;
    float radius = 0.04f; // mm
    std::vector<glm::vec3> position;                 // hairs x points, sculpt mm
    std::vector<glm::vec3> colour;                   // per hair, sRGB
    std::vector<redline::SkinWeights> weights;       // per hair (the skin under its root)
};

// What one expression does: offsets (sculpt mm, full strength) of the body's
// vertices, and of the points of the hair sets that ride on the face.
struct Expression {
    using Offsets = std::vector<std::pair<uint32_t, glm::vec3>>;
    std::string name;
    Offsets skin;
    std::vector<Offsets> hair; // per hair set (none for the scalp)
};

struct BodyFile {
    std::vector<glm::mat4> inverseBind; // sculpt mm -> bone space, metres, for a 1.78 m person
    std::vector<Part> parts;
    std::vector<FileVertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<HairSet> hair;
    std::vector<Expression> expressions;
};

std::shared_ptr<const BodyFile> readBody(const std::string& path)
{
    static std::map<std::string, std::shared_ptr<const BodyFile>> cache;
    if (auto it = cache.find(path); it != cache.end())
        return it->second;
    std::ifstream f(redline::assetPath(path), std::ios::binary);
    auto body = std::make_shared<BodyFile>();
    char magic[4] = {};
    uint32_t n[5] = {};
    auto get = [&](void* to, size_t bytes) { f.read(static_cast<char*>(to), std::streamsize(bytes)); return bool(f); };
    auto text = [&](std::string& s) {
        char b[33] = {};
        const bool ok = get(b, 32);
        s = b;
        return ok;
    };
    // Sizes are checked before anything is allocated: a cut-off or foreign file is refused, not trusted.
    if (!f || !get(magic, 4) || std::memcmp(magic, "RLB2", 4) != 0 || !get(n, sizeof n) ||
        n[0] != uint32_t(redline::anim::kSkeletonBones) || n[1] > 4000000 || n[2] > 8000000 || n[3] > 256 || n[4] > 64)
        return nullptr;
    for (uint32_t b = 0; b < n[0]; ++b) {
        float r[12];
        if (!get(r, sizeof r))
            return nullptr;
        glm::mat4 m(1.0f);
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 4; ++col)
                m[col][row] = r[row * 4 + col];
        body->inverseBind.push_back(m);
    }
    for (uint32_t k = 0; k < n[3]; ++k) {
        Part p;
        uint32_t v[4];
        if (!text(p.name) || !get(v, sizeof v) || uint64_t(v[0]) + v[1] > n[1] || uint64_t(v[2]) + v[3] > n[2])
            return nullptr;
        p.firstVertex = v[0];
        p.vertices = v[1];
        p.firstTriangle = v[2];
        p.triangles = v[3];
        body->parts.push_back(p);
    }
    body->vertices.resize(n[1]);
    body->indices.resize(size_t(n[2]) * 3);
    if (!get(body->vertices.data(), body->vertices.size() * sizeof(FileVertex)) ||
        !get(body->indices.data(), body->indices.size() * sizeof(uint32_t)))
        return nullptr;
    for (const FileVertex& v : body->vertices)
        for (uint8_t b : v.bone)
            if (b >= n[0])
                return nullptr;
    for (const Part& p : body->parts)
        for (size_t i = size_t(p.firstTriangle) * 3; i < (size_t(p.firstTriangle) + p.triangles) * 3; ++i)
            if (body->indices[i] < p.firstVertex || body->indices[i] >= p.firstVertex + p.vertices)
                return nullptr;
    for (uint32_t k = 0; k < n[4]; ++k) {
        HairSet h;
        uint32_t c[2];
        float box[6];
        if (!text(h.name) || !get(c, sizeof c) || !get(&h.radius, 4) || !get(box, sizeof box) || c[0] > 400000 || c[1] < 2 || c[1] > 64)
            return nullptr;
        h.hairs = c[0];
        h.points = c[1];
        std::vector<uint16_t> q(size_t(c[0]) * c[1] * 3);
        std::vector<uint8_t> col(size_t(c[0]) * 3), bone(size_t(c[0]) * 4);
        std::vector<float> weight(size_t(c[0]) * 4);
        if (!get(q.data(), q.size() * 2) || !get(col.data(), col.size()) || !get(bone.data(), bone.size()) || !get(weight.data(), weight.size() * 4))
            return nullptr;
        const glm::vec3 lo(box[0], box[1], box[2]), hi(box[3], box[4], box[5]);
        h.position.resize(q.size() / 3);
        for (size_t i = 0; i < h.position.size(); ++i)
            h.position[i] = lo + (hi - lo) * glm::vec3(q[i * 3], q[i * 3 + 1], q[i * 3 + 2]) / 65535.0f;
        for (uint32_t i = 0; i < h.hairs; ++i) {
            h.colour.push_back(glm::vec3(col[i * 3], col[i * 3 + 1], col[i * 3 + 2]) / 255.0f);
            redline::SkinWeights w;
            for (size_t j = 0; j < 4; ++j) {
                w.bone[j] = std::min<uint8_t>(bone[i * 4 + j], uint8_t(n[0] - 1));
                w.weight[j] = weight[i * 4 + j];
            }
            h.weights.push_back(w);
        }
        body->hair.push_back(std::move(h));
    }
    uint32_t units = 0;
    if (!get(&units, 4) || units > 256)
        return nullptr;
    auto offsets = [&](Expression::Offsets& to, size_t limit) {
        uint32_t n = 0;
        if (!get(&n, 4) || n > limit)
            return false;
        std::vector<uint32_t> index(n);
        std::vector<glm::vec3> by(n);
        if (n > 0 && (!get(index.data(), size_t(n) * 4) || !get(by.data(), size_t(n) * sizeof(glm::vec3))))
            return false;
        to.reserve(n);
        for (uint32_t i = 0; i < n; ++i) {
            if (index[i] >= limit)
                return false;
            to.emplace_back(index[i], by[i]);
        }
        return true;
    };
    for (uint32_t k = 0; k < units; ++k) {
        Expression e;
        if (!text(e.name) || !offsets(e.skin, body->vertices.size()))
            return nullptr;
        e.hair.resize(body->hair.size());
        for (size_t h = 0; h < body->hair.size(); ++h)
            if (body->hair[h].name != "scalp" && !offsets(e.hair[h], body->hair[h].position.size()))
                return nullptr;
        body->expressions.push_back(std::move(e));
    }
    cache[path] = body;
    return body;
}

// One hair as a ribbon the vertex shader turns to the camera (HairStrands.h).
void addRibbon(redline::MeshData& m, const glm::vec3* p, int points, const glm::vec3& colour, float width)
{
    const uint32_t first = uint32_t(m.vertices.size());
    for (int i = 0; i < points; ++i) {
        const glm::vec3 d = p[std::min(i + 1, points - 1)] - p[std::max(i - 1, 0)];
        const float len = glm::length(d);
        for (int side = -1; side <= 1; side += 2) {
            redline::Vertex v;
            v.position = p[i];
            v.normal = len > 1e-6f ? d / len : glm::vec3(0.0f, 1.0f, 0.0f);
            v.color = colour;
            v.material = float(redline::Material::Strands);
            v.uv = {float(side) * width, float(i) / float(points - 1)};
            v.layer = kCroppedLayer;
            m.vertices.push_back(v);
            m.bounds.include(v.position);
        }
    }
    for (int i = 0; i + 1 < points; ++i) {
        const uint32_t a = first + uint32_t(i) * 2;
        m.indices.insert(m.indices.end(), {a, a + 1, a + 2, a + 1, a + 3, a + 2});
    }
}

constexpr float kStrandHalfWidth = 0.11f; // mm: what |uv.x| = 1 draws (D3D12Shaders.inl)

} // namespace

namespace {
std::map<std::string, redline::MeshData>& lensStore()
{
    static std::map<std::string, redline::MeshData> store;
    return store;
}
} // namespace

const redline::MeshData* ownLenses(const std::string& pack)
{
    const auto it = lensStore().find(pack);
    return it == lensStore().end() || it->second.indices.empty() ? nullptr : &it->second;
}

redline::MeshInstance lensInstance(const redline::Mesh& lens, const glm::mat4& head, const glm::vec3& anchor)
{
    redline::MeshInstance inst{&lens, glm::mat3(head), anchor + glm::vec3(head[3])};
    inst.params = {0.0f, 0.0f, 0.0f, 32.0f}; // see-through glass
    return inst;
}

bool ownBodyFitsAtlas(const std::string& bodyFile, const std::string& layerName)
{
    const std::shared_ptr<const BodyFile> file = readBody(bodyFile);
    if (!file)
        return false;
    bool worn = false;
    for (const Part& part : file->parts) {
        if (part.name.substr(0, part.name.find('/')) != layerName)
            continue;
        worn = true;
        for (uint32_t i = 0; i < part.vertices; ++i) {
            const float* uv = file->vertices[part.firstVertex + i].uv;
            if (uv[0] < -0.01f || uv[0] > 1.01f || uv[1] < -0.01f || uv[1] > 1.01f)
                return false;
        }
    }
    return worn;
}

bool loadOwnBody(const HumanoidRig& rig, const CharacterLook& look, const CharacterPack& pack, redline::SkinnedMeshData& out,
                 std::string* error, redline::SkinnedMeshData* lightHair, HairRig* hairRig, ClothRig* clothRig, FaceRig* faceRig,
                 redline::SkinnedMeshData* strands)
{
    const std::shared_ptr<const BodyFile> file = readBody(pack.bodyFile);
    if (!file) {
        if (error)
            *error = "assets/" + pack.bodyFile + " is missing or damaged (rebuild it with tools/characters/sculpt/pack.py)";
        return false;
    }
    out.bindPose = {};
    out.weights.clear();
    out.inverseBind.clear();
    const glm::mat4 size = glm::scale(glm::mat4(1.0f), glm::vec3(rig.scale()));
    for (const glm::mat4& m : file->inverseBind)
        out.inverseBind.push_back(size * m);
    // Detail bones hang off their parents by an offset: scaling both sides keeps
    // translate(-offset) * parent, with the offset scaled.
    out.firstDetailBone = BoneCount;
    out.detailRig = std::make_shared<const redline::anim::DetailRig>(
        redline::anim::DetailRig::fromInverseBind(out.inverseBind, BoneCount, rig.scale()));

    struct Guide {
        std::string part;
        int bone, sector;
        glm::vec3 tip{0.0f}, pivot{0.0f};
        float tipW = 0.0f, pivotW = 0.0f, stiff = 0.0f;
        std::vector<std::pair<uint32_t, float>> verts;
    };
    std::vector<Guide> guides;
    std::vector<uint32_t> placed(file->vertices.size(), 0); // where each of the file's vertices ended up
    if (faceRig) {
        faceRig->units.clear();
        for (const Expression& e : file->expressions)
            faceRig->units.push_back({e.name, {}, {}});
    }
    std::vector<std::pair<uint32_t, uint32_t>> jacket, zips, inner, trousers, shoes; // vertex ranges, to keep the jacket outside
    redline::MeshData lenses;
    for (const Part& part : file->parts) {
        if (part.name.rfind("lens/", 0) == 0) { // glasses' clear lenses: drawn by themselves, after everything solid
            const uint32_t base = uint32_t(lenses.vertices.size());
            for (uint32_t i = 0; i < part.vertices; ++i) {
                const FileVertex& s = file->vertices[part.firstVertex + i];
                redline::Vertex v;
                v.position = {s.p[0], s.p[1], s.p[2]};
                v.normal = {s.n[0], s.n[1], s.n[2]};
                v.uv = {s.uv[0], s.uv[1]};
                v.color = glm::vec3(0.02f);
                v.material = float(redline::Material::Glass);
                v.layer = -1.0f;
                lenses.vertices.push_back(v);
            }
            for (uint32_t t = 0; t < part.triangles * 3; ++t)
                lenses.indices.push_back(file->indices[size_t(part.firstTriangle) * 3 + t] - part.firstVertex + base);
            continue;
        }
        redline::Material material = redline::Material::Skin;
        const bool cloth = part.name.rfind("cloth:", 0) == 0;
        const std::string layerName = part.name.substr(0, part.name.find('/')); // "cloth:shoes/shoes.L" wears the shoes' texture
        if (layerName == "metal") {
            material = redline::Material::Metal;
        } else if (cloth || layerName == "plain" || layerName == "mouth") {
            material = redline::Material::Plain;
        } else if (part.name == "eye") {
            material = redline::Material::Eye;
        }
        const auto it = pack.ownLayers.find(layerName);
        const int layer = it != pack.ownLayers.end() ? it->second : -1;
        const auto atlased = pack.ownAtlas.find(layerName); // its maps in a quarter of a shared layer
        const redline::AtlasPlace* quarter = atlased != pack.ownAtlas.end() ? &atlased->second : nullptr;
        const uint32_t base = uint32_t(out.bindPose.vertices.size());
        // The zip is sewn to the jacket: it swings on the jacket's own guides, so its teeth never leave the edge.
        const bool zip = part.name == "metal/zip";
        const std::string garment = zip ? "cloth:bomber/bomber" : part.name;
        // A long coat (its skirt well past the hips) that came with no loose cloth marked: its skirt is
        // skinned straight to the thighs and hips, so sitting folds it into the legs. From a little above
        // the hip joints down it is made loose instead, riding the hips and swinging on the torso's guides
        // (whose fronts follow the thighs: ClothSim.cpp, lapTurn), so it hangs, swings and, sat on a
        // bench, a chair or a car seat, lies over the lap.
        const bool coat = garment.find("coat") != std::string::npos && garment.find("collar") == std::string::npos;
        const float hipY = glm::inverse(file->inverseBind[size_t(ThighL)])[3].y; // sculpt units
        const float unit = glm::length(glm::vec3(file->inverseBind[size_t(Pelvis)][0])); // metres per sculpt unit
        bool longCoat = false;
        if (clothRig && coat && part.vertices > 0 && unit > 0.0f) {
            float lowest = 1e30f, marked = 0.0f;
            for (uint32_t i = 0; i < part.vertices; ++i) {
                lowest = std::min(lowest, file->vertices[part.firstVertex + i].p[1]);
                marked = std::max(marked, file->vertices[part.firstVertex + i].loose);
            }
            longCoat = marked <= 0.02f && (hipY - lowest) * unit > 0.2f;
        }
        const float stiffness = garment.find("bomber") != std::string::npos ? 0.45f
                                : garment.find("jeans") != std::string::npos ? 0.75f
                                : coat                                         ? 0.5f
                                                                               : 0.3f;
        for (uint32_t i = 0; i < part.vertices; ++i) {
            FileVertex s = file->vertices[part.firstVertex + i];
            if (longCoat) {
                const float below = (hipY - s.p[1]) * unit + 0.04f; // metres under the line it starts from
                s.loose = std::clamp(below / 0.42f, 0.0f, 1.0f);
                if (s.loose > 0.0f) {
                    // Onto the hips by as much as it is loose (the guides move it from there).
                    float w[4] = {};
                    int slot = -1;
                    for (int k = 0; k < 4; ++k) {
                        w[k] = s.weight[k] * (1.0f - s.loose);
                        if (s.bone[k] == uint8_t(Pelvis))
                            slot = k;
                    }
                    if (slot < 0) { // the weakest goes
                        slot = 0;
                        for (int k = 1; k < 4; ++k)
                            if (s.weight[k] < s.weight[slot])
                                slot = k;
                        w[slot] = 0.0f;
                        s.bone[slot] = uint8_t(Pelvis);
                    }
                    w[slot] += s.loose;
                    float sum = w[0] + w[1] + w[2] + w[3];
                    for (int k = 0; k < 4; ++k)
                        s.weight[k] = w[k] / std::max(sum, 1e-6f);
                    for (int a = 0; a < 3; ++a) // strongest first (bone[0] says what it rides on)
                        for (int b = a + 1; b < 4; ++b)
                            if (s.weight[b] > s.weight[a]) {
                                std::swap(s.weight[a], s.weight[b]);
                                std::swap(s.bone[a], s.bone[b]);
                            }
                }
            }
            redline::Vertex v;
            v.position = {s.p[0], s.p[1], s.p[2]};
            v.normal = {s.n[0], s.n[1], s.n[2]};
            v.uv = {s.uv[0], s.uv[1]};
            if (quarter)
                v.uv = glm::vec2(quarter->offsetX, quarter->offsetY) + v.uv * quarter->scale;
            v.color = {s.c[0], s.c[1], s.c[2]};
            v.material = float(material);
            v.layer = float(layer);
            if (material == redline::Material::Eye) {
                if (layer >= 0)
                    v.uv = {0.5f + 0.5f * s.uv[0], 0.5f - 0.5f * s.uv[1]}; // his own painted iris
                else
                    v.color = look.iris;
            }
            placed[part.firstVertex + i] = uint32_t(out.bindPose.vertices.size());
            out.bindPose.vertices.push_back(v);
            out.bindPose.bounds.include(v.position);
            redline::SkinWeights w;
            for (size_t k = 0; k < 4; ++k) {
                w.bone[k] = s.bone[k];
                w.weight[k] = s.weight[k];
            }
            out.weights.push_back(w);
            if (clothRig && (cloth || zip) && s.loose > 0.02f) {
                const int core = redline::anim::coreBoneOf(w.bone[0]);
                const bool thigh = core == ThighL || core == ThighR;
                const bool torso = core == Pelvis || core == Spine || core == Chest || (thigh && (garment.find("bomber") != std::string::npos || coat)); // (a jacket's hem rides on his thighs, but it is still the jacket)
                const int sector = torso ? (v.position.z < 0.0f ? 2 : v.position.x > 0.0f ? 0 : 1) : 0;
                const int bone = torso ? int(Spine) : core;
                auto g = std::find_if(guides.begin(), guides.end(),
                                      [&](const Guide& a) { return a.part == garment && a.bone == bone && a.sector == sector; });
                if (g == guides.end()) {
                    guides.push_back({garment, bone, sector});
                    g = guides.end() - 1;
                }
                const float l = std::min(s.loose, 1.0f), held = std::pow(1.0f - l, 4.0f);
                if (!zip) {
                    g->tip += v.position * (l * l);
                    g->tipW += l * l;
                    g->pivot += v.position * held;
                    g->pivotW += held;
                }
                g->stiff = stiffness;
                g->verts.emplace_back(base + i, l);
            }
        }
        if (zip)
            zips.emplace_back(base, part.vertices);
        else if (layerName == "cloth:bomber")
            jacket.emplace_back(base, part.vertices);
        else if (layerName == "cloth:jeans" || layerName == "cloth:tee")
            inner.emplace_back(base, part.vertices);
        if (layerName == "cloth:jeans")
            trousers.emplace_back(base, part.vertices);
        else if (layerName == "cloth:shoes")
            shoes.emplace_back(base, part.vertices);
        if (clothRig && layerName == "cloth:bomber")
            findFolds(out.bindPose.vertices, base, part.vertices, *clothRig);
        for (uint32_t t = 0; t < part.triangles * 3; ++t)
            out.bindPose.indices.push_back(file->indices[size_t(part.firstTriangle) * 3 + t] - part.firstVertex + base);
    }
    for (redline::Vertex& v : lenses.vertices) { // into the head bone's space
        v.position = glm::vec3(out.inverseBind[Head] * glm::vec4(v.position, 1.0f));
        v.normal = glm::normalize(glm::mat3(out.inverseBind[Head]) * v.normal);
        lenses.bounds.include(v.position);
    }
    lensStore()[pack.name] = std::move(lenses);
    if (faceRig)
        for (size_t u = 0; u < file->expressions.size(); ++u)
            for (const auto& [i, by] : file->expressions[u].skin)
                faceRig->units[u].offsets.emplace_back(placed[i], by);
    if (clothRig && !jacket.empty() && !inner.empty() && characterBuild(pack.name).clearHem)
        findHem(out, jacket, zips, inner, *clothRig);
    if (clothRig && characterBuild(pack.name).clearHem)
        findLegHems(out, trousers, shoes, *clothRig);
    if (clothRig) {
        std::sort(guides.begin(), guides.end(), [](const Guide& a, const Guide& b) { return a.tipW > b.tipW; });
        for (const Guide& a : guides) {
            if (clothRig->guides >= kClothGuides || a.tipW < 2.0f || a.pivotW <= 0.0f)
                continue;
            const int gi = clothRig->guides++;
            clothRig->parent[size_t(gi)] = a.bone;
            clothRig->tip[size_t(gi)] = a.tip / a.tipW;
            clothRig->pivot[size_t(gi)] = a.pivot / a.pivotW;
            clothRig->stiffness[size_t(gi)] = a.stiff;
            for (const auto& [v, l] : a.verts)
                clothRig->vertices.push_back({v, uint16_t(gi), l});
        }
    }

    // Hair. The scalp's bends on the graphics card with the guides (HairSim.h);
    // brows, lashes and stubble stay with the skin, which the face moves.
    const HairSet* scalp = nullptr;
    for (const HairSet& h : file->hair)
        if (h.name == "scalp")
            scalp = &h;
    const float mm = glm::length(glm::vec3(out.inverseBind[Head][0])); // metres per sculpt unit
    std::array<glm::vec3, kHairGuides> pivots{}, tips{};
    glm::vec3 centre(0.0f), radii(80.0f);
    float mobility = 0.0f, length = 0.0f;
    const float sector = 6.2831853f / float(kHairGuides);
    auto sectorOf = [&](const glm::vec3& p, int& a, int& b, float& f) {
        const float ang = std::atan2(p.x - centre.x, p.z - centre.z); // 0 = front
        float s = (ang < 0.0f ? ang + 6.2831853f : ang) / sector - 0.5f;
        if (s < 0.0f)
            s += float(kHairGuides);
        a = int(std::floor(s)) % kHairGuides;
        b = (a + 1) % kHairGuides;
        f = s - std::floor(s);
    };
    const bool onSkull = scalp && scalp->radius / kStrandHalfWidth < 0.35f && characterBuild(pack.name).heldHair;
    const int firstGuide = int(out.inverseBind.size());
    const bool moving = scalp && scalp->hairs > 0 && (hairRig || lightHair) && !characterBuild(pack.name).heldHair;
    if (scalp && scalp->hairs > 0) {
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (uint32_t i = 0; i < scalp->hairs; ++i) {
            const glm::vec3* p = &scalp->position[size_t(i) * scalp->points];
            lo = glm::min(lo, p[0]);
            hi = glm::max(hi, p[0]);
            length += glm::length(p[scalp->points - 1] - p[0]);
        }
        length = length / float(scalp->hairs) * mm;
        centre = {0.0f, glm::mix(lo.y, hi.y, 0.4f), 0.5f * (lo.z + hi.z)};
        radii = {0.5f * (hi.x - lo.x), hi.y - centre.y, 0.5f * (hi.z - lo.z)};
        std::array<float, kHairGuides> w{};
        for (uint32_t i = 0; i < scalp->hairs; ++i) {
            // A guide is the average of the hairs it carries, the long ones above all: from where they grow to where they end.
            const glm::vec3 root = scalp->position[size_t(i) * scalp->points];
            const glm::vec3 tip = scalp->position[size_t(i) * scalp->points + scalp->points - 1];
            const float much = glm::dot(tip - root, tip - root);
            int a, b;
            float f;
            sectorOf(root, a, b, f);
            for (const auto& [g, by] : {std::pair{a, (1.0f - f) * much}, std::pair{b, f * much}}) {
                pivots[size_t(g)] += root * by;
                tips[size_t(g)] += tip * by;
                w[size_t(g)] += by;
            }
        }
        for (int g = 0; g < kHairGuides; ++g) {
            const float ang = (float(g) + 0.5f) * sector;
            const bool any = w[size_t(g)] > 0.0f;
            pivots[size_t(g)] = any ? pivots[size_t(g)] / w[size_t(g)]
                                    : centre + glm::vec3(std::sin(ang) * radii.x * 0.75f, radii.y * 0.55f, std::cos(ang) * radii.z * 0.75f);
            tips[size_t(g)] = any ? tips[size_t(g)] / w[size_t(g)] : pivots[size_t(g)] - glm::vec3(0.0f, 40.0f, 0.0f);
        }
        mobility = std::clamp((length - 0.01f) / 0.10f, 0.68f, 1.0f);
    }
    if (moving)
        for (int g = 0; g < kHairGuides; ++g)
            out.inverseBind.push_back(out.inverseBind[size_t(Head)]);
    std::vector<glm::vec3> fewer; // a hair drawn with fewer points than it was grown with (the crowd)
    auto grow = [&](const HairSet& h, redline::SkinnedMeshData& to, uint32_t want, bool swings, uint32_t most = 64) {
        const uint32_t n = std::min(want, h.hairs);
        if (n == 0)
            return;
        float width = h.radius / kStrandHalfWidth * std::sqrt(float(h.hairs) / float(n)); // fewer hairs: each a little wider
        if (onSkull)
            width = std::min(width, 0.345f); // cropped hair stays fine: the scalp is painted under it, and wider it would shine like long hair (D3D12Shaders.inl)
        for (uint32_t i = 0; i < n; ++i) {
            const uint32_t k = uint32_t(uint64_t(i) * h.hairs / n);
            const glm::vec3* p = &h.position[size_t(k) * h.points];
            uint32_t points = h.points;
            if (most < points) {
                fewer.resize(most);
                for (uint32_t j = 0; j < most; ++j) {
                    const float at = float(j) * float(h.points - 1) / float(most - 1);
                    const uint32_t a = std::min(uint32_t(at), h.points - 2);
                    fewer[j] = glm::mix(p[a], p[a + 1], at - float(a));
                }
                p = fewer.data();
                points = most;
            }
            // Each part of the head follows the guides a little its own way, changing smoothly from one place to the next:
            // in steps, neighbouring locks swung apart and a combed fringe split into teeth.
            const glm::vec3 at = p[0] / 24.0f, cell = glm::floor(at), in = at - cell, ease = in * in * (3.0f - 2.0f * in);
            float own = 0.0f;
            for (int c = 0; c < 8; ++c) {
                const glm::vec3 corner(float(c & 1), float((c >> 1) & 1), float(c >> 2));
                const glm::vec3 by = glm::mix(1.0f - ease, ease, corner);
                own += by.x * by.y * by.z * glm::fract(std::sin(glm::dot(cell + corner, glm::vec3(12.9898f, 78.233f, 37.719f))) * 43758.55f);
            }
            const float strand = glm::fract(float(k) * 0.61803f);
            const size_t first = to.bindPose.vertices.size();
            addRibbon(to.bindPose, p, int(points), h.colour[k], width);
            for (size_t v = first; v < to.bindPose.vertices.size(); ++v) {
                redline::SkinWeights w = h.weights[k];
                if (swings && moving) {
                    const float t = to.bindPose.vertices[v].uv.y;
                    const float follow = mobility * (0.60f + 0.60f * own + 0.25f * strand) * t * t * (3.0f - 2.0f * t) * std::clamp(glm::length(p[points - 1] - p[0]) / 30.0f, 0.0f, 1.0f);
                    int a, b;
                    float f;
                    sectorOf(p[0], a, b, f);
                    w.bone = {uint8_t(Head), uint8_t(firstGuide + a), uint8_t(firstGuide + b), 0};
                    f = std::clamp(f + 0.4f * (own - 0.5f), 0.0f, 1.0f);
                    w.weight = {1.0f - follow, follow * (1.0f - f), follow * f, 0.0f};
                }
                to.weights.push_back(w);
            }
        }
    };
    auto sameBones = [&](redline::SkinnedMeshData& s) {
        s.bindPose = {};
        s.weights.clear();
        s.inverseBind = out.inverseBind;
        s.firstDetailBone = out.firstDetailBone;
        s.detailRig = out.detailRig;
    };
    if (strands)
        sameBones(*strands);
    if (lightHair)
        sameBones(*lightHair);
    if (look.groom)
        for (size_t s = 0; s < file->hair.size(); ++s) {
            const HairSet& h = file->hair[s];
            const bool onHead = h.name == "scalp";
            if (!onHead) { // on the face, which moves it: brows, lashes, stubble
                const uint32_t first = uint32_t(out.bindPose.vertices.size());
                if (lightHair && isStreetPack(pack.name)) { // in a crowd: nobody counts the hairs of a beard (and no face rig to keep in step with)
                    grow(h, out, h.name == "stubble" ? 13000 : h.hairs, false, h.name == "stubble" ? 3 : 4);
                    continue;
                }
                grow(h, out, h.hairs, false);
                if (faceRig)
                    for (size_t u = 0; u < file->expressions.size(); ++u)
                        for (const auto& [i, by] : file->expressions[u].hair[s])
                            for (uint32_t side = 0; side < 2; ++side) // two vertices a point (addRibbon)
                                faceRig->units[u].offsets.emplace_back(first + i * 2 + side, by);
                continue;
            }
            if (strands && look.strands > 0)
                grow(h, *strands, uint32_t(look.strands), true);
            else if (!lightHair)
                grow(h, out, 4000, true); // no strand mesh to put them in: a few, wide
            else
                grow(h, out, onSkull ? (length < 0.008f ? 18000 : 13000) : h.points > 20 ? 7000 : 9000, true, onSkull ? (length < 0.008f ? 3 : 5) : h.points > 20 ? 13 : 8); // one of the street's people seen close
            if (lightHair)
                grow(h, *lightHair, 1500, true, onSkull ? 3 : h.points > 20 ? 8 : 6);
        }
    if (hairRig && moving) {
        hairRig->guides = kHairGuides;
        hairRig->pivot = pivots;
        hairRig->tip = tips;
        hairRig->headCentre = centre;
        hairRig->headRadius = (radii.x + radii.y + radii.z) / 3.0f;
        hairRig->length = length;
        hairRig->loose = 1.0f;
    }
    prepareSkinDetail(faceRig, out);
    return true;
}

} // namespace sandbox
