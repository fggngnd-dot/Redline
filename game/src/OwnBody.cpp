#include "OwnBody.h"

#include "ClothSim.h"
#include "HairStrands.h"
#include "HumanDetail.h"
#include "SkinDetail.h"

#include <redline/Log.h>
#include <redline/Textures.h>
#include <redline/anim/Skeleton.h>

#include <algorithm>
#include <cstdlib>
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

// Hair that lies down (vvslov's 12-26 playtest: "hair needs to flow, not stick out like a washboard").
// The grooms come with their locks stacked off the head, each a little higher than the next, and the
// tips held up: from a step away it read as stiff ridges. Every scalp is settled once as it loads,
// Teo's and the street people's: each point comes part of the way down toward the shell its root
// grows from (never under it), and longer hair hangs a little with its weight, the tips most.
// The length of every strand is kept. REDLINE_HAIR_SETTLE=0 leaves the grooms as built (compare), 0..1 sets how much.
void settleScalp(HairSet& h)
{
    float squash = 0.45f; // how much of the height off the head goes (0 none .. 1 flat)
    if (const char* e = std::getenv("REDLINE_HAIR_SETTLE"))
        squash = std::clamp(std::strtof(e, nullptr), 0.0f, 1.0f); // (any number 0..1: how much)
    if (h.hairs == 0 || h.points < 3 || squash <= 0.0f)
        return;
    // The head, as an ellipsoid round the roots (they cover the top of the skull).
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (uint32_t i = 0; i < h.hairs; ++i) {
        lo = glm::min(lo, h.position[size_t(i) * h.points]);
        hi = glm::max(hi, h.position[size_t(i) * h.points]);
    }
    const glm::vec3 centre{0.5f * (lo.x + hi.x), glm::mix(lo.y, hi.y, 0.35f), 0.5f * (lo.z + hi.z)};
    const glm::vec3 radii = glm::max(glm::vec3(0.5f * (hi.x - lo.x), hi.y - centre.y, 0.5f * (hi.z - lo.z)), glm::vec3(20.0f));
    auto shell = [&](const glm::vec3& p) { return glm::length((p - centre) / radii); };
    std::vector<glm::vec3> was(h.points), now(h.points);
    for (uint32_t i = 0; i < h.hairs; ++i) {
        glm::vec3* p = &h.position[size_t(i) * h.points];
        std::copy(p, p + h.points, was.begin());
        float length = 0.0f;
        for (uint32_t j = 1; j < h.points; ++j)
            length += glm::length(was[j] - was[j - 1]);
        if (length < 4.0f)
            continue; // (fuzz at the hairline)
        const float root = shell(was[0]);
        const float hang = std::clamp((length - 25.0f) / 90.0f, 0.0f, 1.0f); // a crop barely, shoulder length most
        // Down toward the root's shell, more along the strand (the root itself stays put).
        for (uint32_t j = 0; j < h.points; ++j) {
            const float t = float(j) / float(h.points - 1);
            const glm::vec3 v = was[j] - centre;
            const float k = shell(was[j]);
            const float off = std::max(k - root, 0.0f);
            const float want = root + off * (1.0f - squash * (0.35f + 0.65f * t));
            now[j] = k > 1e-4f ? centre + v * (want / k) : was[j];
        }
        // Re-walk it at its own segment lengths, the tips turned a little toward the ground.
        for (uint32_t j = 1; j < h.points; ++j) {
            const float t = float(j) / float(h.points - 1);
            const float seg = glm::length(was[j] - was[j - 1]);
            glm::vec3 d = now[j] - p[j - 1];
            const float dl = glm::length(d);
            d = dl > 1e-5f ? d / dl : glm::vec3(0.0f, -1.0f, 0.0f);
            d = glm::normalize(d + glm::vec3(0.0f, -0.45f * hang * t * t, 0.0f));
            glm::vec3 q = p[j - 1] + d * seg;
            // Never into the head: stay on or over the root's shell.
            const float k = shell(q);
            if (k < root * 0.995f && k > 1e-4f)
                q = centre + (q - centre) * (root * 0.995f / k);
            p[j] = q;
        }
    }
}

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
    for (HairSet& h : body->hair)
        if (h.name == "scalp")
            settleScalp(h);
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
    for (const Part& part : file->parts) {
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
        const uint32_t base = uint32_t(out.bindPose.vertices.size());
        // The zip is sewn to the jacket: it swings on the jacket's own guides, so its teeth never leave the edge.
        const bool zip = part.name == "metal/zip";
        const std::string garment = zip ? "cloth:bomber/bomber" : part.name;
        const float stiffness = garment.find("bomber") != std::string::npos ? 0.45f : garment.find("jeans") != std::string::npos ? 0.75f : 0.3f;
        for (uint32_t i = 0; i < part.vertices; ++i) {
            const FileVertex& s = file->vertices[part.firstVertex + i];
            redline::Vertex v;
            v.position = {s.p[0], s.p[1], s.p[2]};
            v.normal = {s.n[0], s.n[1], s.n[2]};
            v.uv = {s.uv[0], s.uv[1]};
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
                const bool torso = core == Pelvis || core == Spine || core == Chest || (thigh && garment.find("bomber") != std::string::npos); // (a jacket's hem rides on his thighs, but it is still the jacket)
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
        if (clothRig && layerName == "cloth:bomber")
            findFolds(out.bindPose.vertices, base, part.vertices, *clothRig);
        for (uint32_t t = 0; t < part.triangles * 3; ++t)
            out.bindPose.indices.push_back(file->indices[size_t(part.firstTriangle) * 3 + t] - part.firstVertex + base);
    }
    if (faceRig)
        for (size_t u = 0; u < file->expressions.size(); ++u)
            for (const auto& [i, by] : file->expressions[u].skin)
                faceRig->units[u].offsets.emplace_back(placed[i], by);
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
    const int firstGuide = int(out.inverseBind.size());
    const bool moving = scalp && scalp->hairs > 0 && (hairRig || lightHair);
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
    auto grow = [&](const HairSet& h, redline::SkinnedMeshData& to, uint32_t want, bool swings) {
        const uint32_t n = std::min(want, h.hairs);
        if (n == 0)
            return;
        const float width = h.radius / kStrandHalfWidth * std::sqrt(float(h.hairs) / float(n)); // fewer hairs: each a little wider
        for (uint32_t i = 0; i < n; ++i) {
            const uint32_t k = uint32_t(uint64_t(i) * h.hairs / n);
            const glm::vec3* p = &h.position[size_t(k) * h.points];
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
            addRibbon(to.bindPose, p, int(h.points), h.colour[k], width);
            for (size_t v = first; v < to.bindPose.vertices.size(); ++v) {
                redline::SkinWeights w = h.weights[k];
                if (swings && moving) {
                    const float t = to.bindPose.vertices[v].uv.y;
                    const float follow = std::min(1.0f, mobility * (0.75f + 0.35f * own + 0.15f * strand)) * t * t * (3.0f - 2.0f * t) * std::clamp(glm::length(p[h.points - 1] - p[0]) / 30.0f, 0.0f, 1.0f);
                    int a, b;
                    float f;
                    sectorOf(p[0], a, b, f);
                    w.bone = {uint8_t(Head), uint8_t(firstGuide + a), uint8_t(firstGuide + b), 0};
                    f = std::clamp(f + 0.25f * (own - 0.5f), 0.0f, 1.0f); // (locks part a little, never into teeth)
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
            if (lightHair)
                grow(h, *lightHair, 1500, true);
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
