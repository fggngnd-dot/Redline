#include "HumanDetail.h"
#include "OwnBody.h"
#include "timetravel/PeriodClothes.h"
#include "SkinDetail.h"
#include "Tattoos.h"
#include "CharacterMeshes.h"
#include "Random.h"

#include <redline/Log.h>
#include <redline/Textures.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <glm/glm.hpp>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace sandbox {

using redline::Material;
using redline::Vertex;

namespace {

constexpr float kPi = 3.14159265f;

// ---- Noise ------------------------------------------------------------------------

float hash3(int x, int y, int z)
{
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(z) * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return float(h & 0xFFFFFF) * (1.0f / 16777215.0f);
}

float smooth01(float t) { return t * t * (3.0f - 2.0f * t); }

// Value noise in 3D, 0..1.
float noise3(glm::vec3 p)
{
    const glm::vec3 f = glm::floor(p);
    const glm::vec3 t = p - f;
    const int x = int(f.x), y = int(f.y), z = int(f.z);
    const float u = smooth01(t.x), v = smooth01(t.y), w = smooth01(t.z);
    auto lerp = [](float a, float b, float k) { return a + (b - a) * k; };
    const float a = lerp(hash3(x, y, z), hash3(x + 1, y, z), u);
    const float b = lerp(hash3(x, y + 1, z), hash3(x + 1, y + 1, z), u);
    const float c = lerp(hash3(x, y, z + 1), hash3(x + 1, y, z + 1), u);
    const float d = lerp(hash3(x, y + 1, z + 1), hash3(x + 1, y + 1, z + 1), u);
    return lerp(lerp(a, b, v), lerp(c, d, v), w);
}

float fbm3(glm::vec3 p, int octaves)
{
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += noise3(p) * amp;
        norm += amp;
        amp *= 0.5f;
        p = p * 2.03f + glm::vec3(17.1f, 3.7f, 9.2f);
    }
    return sum / norm;
}

float sstep(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float gauss(float d, float sigma) { return std::exp(-(d * d) / (2.0f * sigma * sigma)); }

uint8_t toSrgb8(float linear)
{
    linear = std::clamp(linear, 0.0f, 1.0f);
    const float s = linear <= 0.0031308f ? linear * 12.92f : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;
    return uint8_t(std::lround(s * 255.0f));
}

uint8_t unorm8(float v) { return uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); }

// ---- The base mesh, for baking ---------------------------------------------------

enum Group : uint8_t { GBody, GEyeL, GEyeR, GLashL, GLashR, GOther };

struct BaseMesh {
    std::vector<glm::vec3> pos; // metres, feet at y = 0
    std::vector<glm::vec2> uv;
    struct Face {
        Group group;
        int count;
        std::array<int, 4> v, t;
    };
    std::vector<Face> faces;
};

bool readText(const std::string& relative, std::string& out)
{
    std::ifstream f(redline::assetPath(relative), std::ios::binary);
    if (!f)
        return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

bool loadBase(BaseMesh& m, std::string& skel)
{
    std::string obj;
    if (!readText("human/base.obj", obj) || !readText("human/default.mhskel", skel))
        return false;
    std::istringstream in(obj);
    std::string line;
    Group group = GOther;
    while (std::getline(in, line)) {
        if (line.size() < 2)
            continue;
        if (line[0] == 'v' && line[1] == ' ') {
            glm::vec3 p;
            std::sscanf(line.c_str() + 2, "%f %f %f", &p.x, &p.y, &p.z);
            m.pos.push_back(p);
        } else if (line[0] == 'v' && line[1] == 't') {
            glm::vec2 t;
            std::sscanf(line.c_str() + 3, "%f %f", &t.x, &t.y);
            m.uv.push_back(t);
        } else if (line[0] == 'g' && line[1] == ' ') {
            const std::string g = line.substr(2, line.find_last_not_of(" \r") - 1);
            group = g == "body"                         ? GBody
                  : g == "helper-l-eye"                 ? GEyeL
                  : g == "helper-r-eye"                 ? GEyeR
                  : g.rfind("helper-l-eyelashes", 0) == 0 ? GLashL
                  : g.rfind("helper-r-eyelashes", 0) == 0 ? GLashR
                                                        : GOther;
        } else if (line[0] == 'f' && line[1] == ' ' && group != GOther) {
            BaseMesh::Face f{group, 0, {}, {}};
            std::istringstream fs(line.substr(2));
            std::string tok;
            while (fs >> tok && f.count < 4) {
                int v = 0, t = 0;
                std::sscanf(tok.c_str(), "%d/%d", &v, &t);
                f.v[size_t(f.count)] = v - 1;
                f.t[size_t(f.count)] = t - 1;
                ++f.count;
            }
            if (f.count >= 3)
                m.faces.push_back(f);
        }
    }
    if (m.faces.empty())
        return false;
    // To metres, feet at the origin, 1.75 m tall.
    float minY = 1e9f, maxY = -1e9f;
    for (const auto& f : m.faces)
        if (f.group == GBody)
            for (int k = 0; k < f.count; ++k) {
                minY = std::min(minY, m.pos[size_t(f.v[size_t(k)])].y);
                maxY = std::max(maxY, m.pos[size_t(f.v[size_t(k)])].y);
            }
    const float s = 1.75f / (maxY - minY);
    for (glm::vec3& p : m.pos)
        p = (p - glm::vec3(0.0f, minY, 0.0f)) * s;
    return true;
}

// The average position of the vertices MakeHuman lists for a joint.
bool jointAt(const std::string& skel, const BaseMesh& m, const std::string& name, glm::vec3& out)
{
    // Only in the "joints" section, where each name is followed by its list.
    const size_t section = skel.find("\"joints\"");
    const std::string key = "\"" + name + "\"";
    size_t at = section == std::string::npos ? std::string::npos : skel.find(key, section);
    size_t i = std::string::npos;
    while (at != std::string::npos) {
        size_t k = at + key.size();
        while (k < skel.size() && (skel[k] == ' ' || skel[k] == ':' || skel[k] == '\n' || skel[k] == '\r' || skel[k] == '\t'))
            ++k;
        if (k < skel.size() && skel[k] == '[') {
            i = k;
            break;
        }
        at = skel.find(key, at + 1);
    }
    if (i == std::string::npos)
        return false;
    const size_t end = skel.find(']', i);
    if (end == std::string::npos)
        return false;
    glm::vec3 sum(0.0f);
    int n = 0;
    ++i;
    while (i < end) {
        char* e = nullptr;
        const long v = std::strtol(skel.c_str() + i, &e, 10);
        if (e == skel.c_str() + i) {
            ++i;
            continue;
        }
        i = size_t(e - skel.c_str());
        if (v >= 0 && size_t(v) < m.pos.size()) {
            sum += m.pos[size_t(v)];
            ++n;
        }
    }
    if (n == 0)
        return false;
    out = sum / float(n);
    return true;
}

// ---- What the skin looks like at a point -------------------------------------------

struct Landmarks {
    glm::vec3 eye[2]; // eyeball centres (left +x, right -x)
    float eyeRadius = 0.012f;
    glm::vec3 mouth;  // between the lips
    glm::vec3 noseTip;
    float chinY = 1.5f;
};

struct SkinSample {
    glm::vec3 male{1.0f}, stubble{1.0f}, female{1.0f}; // colour multipliers (linear)
    float roughness = 0.55f;
    float armRed = 1.0f;  // ambient occlusion, or for lashes the cut-out outline
    float height = 0.0f;  // metres, for the normal map
};

// p, n: the point and its normal on the base mesh (metres). cavity > 0 in creases.
SkinSample skinAt(const Landmarks& L, Group group, glm::vec3 p, glm::vec3 n, float cavity)
{
    SkinSample s;
    if (group == GEyeL || group == GEyeR) {
        const glm::vec3 c = L.eye[group == GEyeL ? 0 : 1];
        const glm::vec3 d = glm::normalize(p - c);
        const float a = std::acos(std::clamp(d.z, -1.0f, 1.0f)); // from straight ahead
        const float phi = std::atan2(d.y, d.x);
        const float irisA = std::asin(std::clamp(0.0058f / L.eyeRadius, 0.1f, 0.95f));
        const float pupilA = irisA * 0.36f;
        glm::vec3 col;
        if (a < irisA) {
            const float r = a / irisA; // 0 centre .. 1 edge
            const float fibre = noise3(glm::vec3(phi * 9.0f, r * 3.0f, 0.5f)) * 0.6f + noise3(glm::vec3(phi * 25.0f, r * 7.0f, 3.5f)) * 0.4f;
            const glm::vec3 outer(0.20f, 0.11f, 0.05f), inner(0.42f, 0.27f, 0.10f);
            col = glm::mix(inner, outer, sstep(0.25f, 0.85f, r)) * (0.65f + 0.7f * fibre);
            col *= 1.0f - 0.75f * sstep(0.82f, 1.0f, r); // the dark limbal ring
            col = glm::mix(glm::vec3(0.012f), col, sstep(pupilA / irisA - 0.04f, pupilA / irisA + 0.04f, r));
        } else {
            const float edge = sstep(irisA, irisA + 1.0f, a);
            col = glm::vec3(0.80f, 0.76f, 0.72f) * (1.0f - 0.25f * sstep(irisA, irisA + 0.08f, a) + 0.25f);
            col = glm::min(col, glm::vec3(0.85f));
            const float vein = sstep(0.62f, 0.7f, noise3(glm::vec3(phi * 14.0f, a * 6.0f, 1.0f))) * edge;
            col *= glm::mix(glm::vec3(1.0f), glm::vec3(0.95f, 0.62f, 0.6f), vein * 0.6f + edge * 0.25f);
        }
        s.male = s.stubble = s.female = col;
        s.roughness = 0.04f;
        s.armRed = 1.0f;
        return s;
    }
    if (group == GLashL || group == GLashR) {
        const glm::vec3 c = L.eye[group == GLashL ? 0 : 1];
        const float dist = glm::length(p - c);
        const float t = std::clamp((dist - L.eyeRadius - 0.001f) / 0.009f, 0.0f, 1.0f); // root .. tip
        const float around = std::atan2(p.y - c.y, p.x - c.x);
        const float stripe = std::fmod(around * 70.0f / (2.0f * kPi) + 100.0f + noise3(glm::vec3(around * 30.0f, t * 4.0f, 0.0f)) * 0.8f, 1.0f);
        const float width = 0.55f * (1.0f - 0.8f * t);
        s.armRed = (stripe < width && t < 0.95f) || t < 0.12f ? 1.0f : 0.0f;
        s.male = s.stubble = s.female = glm::vec3(0.9f);
        s.roughness = 0.5f;
        return s;
    }

    const float ax = std::abs(p.x);
    const int side = p.x >= 0.0f ? 0 : 1;
    const glm::vec3 eye = L.eye[side];
    const bool front = n.z > 0.05f;
    glm::vec3 mul(1.0f);

    // Blotches and tone: big soft patches, finer mottling.
    mul *= 1.0f + 0.07f * (fbm3(p * 28.0f, 3) - 0.5f);
    mul *= 1.0f + 0.04f * (noise3(p * 260.0f) - 0.5f);
    float red = 0.0f;
    float rough = 0.55f;

    // Creases and folds (eyelids, nostrils, ears, knuckles): darker, redder, less light gets in.
    const float crease = std::clamp(cavity * 3.0f, 0.0f, 1.0f);
    const float ridge = std::clamp(-cavity * 2.0f, 0.0f, 1.0f);
    mul *= glm::mix(glm::vec3(1.0f), glm::vec3(0.74f, 0.6f, 0.58f), crease * 0.8f);
    mul *= 1.0f + 0.05f * ridge;
    s.armRed = std::clamp(1.0f - 1.6f * std::max(cavity, 0.0f), 0.35f, 1.0f);

    // The face.
    const bool head = p.y > L.chinY - 0.04f;
    if (head) {
        // Rosy cheeks, nose and ears.
        for (int k = 0; k < 2; ++k) {
            const glm::vec3 cheek(k == 0 ? 0.045f : -0.045f, eye.y - 0.04f, eye.z + 0.0f);
            red += 0.55f * gauss(glm::length(glm::vec2(p.x - cheek.x, p.y - cheek.y)), 0.02f) * (front ? 1.0f : 0.0f);
        }
        red += 0.5f * gauss(glm::length(p - L.noseTip), 0.012f);
        if (ax > 0.06f && p.z < eye.z - 0.04f && p.y > L.mouth.y && p.y < eye.y + 0.04f)
            red += 0.45f * sstep(0.06f, 0.07f, ax);

        // Lips.
        const glm::vec2 lp((p.x - L.mouth.x) / 0.025f, (p.y - L.mouth.y) / (p.y > L.mouth.y ? 0.0105f : 0.0125f));
        const float lipE = glm::dot(lp, lp);
        const float lips = (1.0f - sstep(0.7f, 1.05f, lipE)) * sstep(L.mouth.z - 0.02f, L.mouth.z - 0.008f, p.z);
        const float lipsWide = 1.0f - sstep(1.0f, 1.8f, lipE);

        // Eyebrows: an arch above each eye, thicker toward the nose, drawn in short hairs.
        const float t = (ax - 0.011f) / 0.054f;
        float brow = 0.0f;
        if (t > -0.1f && t < 1.1f && front && p.z > eye.z - 0.02f) {
            const float browY = eye.y + 0.0235f + 0.005f * std::sin(std::clamp(t, 0.0f, 1.0f) * kPi * 0.85f) - 0.006f * t * t;
            const float thick = 0.0058f - 0.0028f * std::clamp(t, 0.0f, 1.0f);
            brow = (1.0f - sstep(thick * 0.45f, thick, std::abs(p.y - browY))) * sstep(-0.1f, 0.05f, t) * (1.0f - sstep(0.9f, 1.1f, t));
            const float hairs = noise3(glm::vec3(p.x * 1400.0f, (p.y - p.x * 0.6f) * 260.0f, p.z * 200.0f));
            brow *= 0.45f + 0.75f * hairs;
        }

        // Around the eyes: the lash line, the lid crease, a little shadow underneath.
        const float de = glm::length(p - eye) - L.eyeRadius;
        float lashLine = 0.0f, lid = 0.0f, under = 0.0f;
        if (p.z > eye.z - 0.004f && de < 0.025f) {
            lashLine = (1.0f - sstep(0.0012f, 0.0032f, de)) * (p.y > eye.y - 0.002f ? 1.0f : 0.55f);
            lid = gauss(de - 0.0085f, 0.0022f) * sstep(eye.y + 0.001f, eye.y + 0.005f, p.y);
            under = gauss(de - 0.008f, 0.005f) * sstep(eye.y - 0.003f, eye.y - 0.008f, p.y);
        }

        // Stubble: jaw, chin, upper lip and cheeks, up to the sideburns; not on the lips.
        float beard = 0.0f;
        if (p.z > 0.02f && ax < 0.08f) {
            const float yTop = std::min(1.572f + 0.45f * std::max(0.0f, 0.12f - p.z), L.eye[0].y - 0.01f);
            const float yBottom = 1.488f + 0.3f * std::max(0.0f, 0.07f - p.z);
            beard = sstep(yBottom - 0.004f, yBottom + 0.006f, p.y) * (1.0f - sstep(yTop - 0.006f, yTop + 0.002f, p.y));
            beard *= 1.0f - lipsWide;
            // Not on the nose.
            beard *= 1.0f - (1.0f - sstep(0.012f, 0.02f, ax)) * sstep(L.mouth.y + 0.017f, L.mouth.y + 0.021f, p.y);
            beard *= sstep(0.02f, 0.035f, p.z);
        }
        const float dots = sstep(0.35f, 0.75f, noise3(p * 1300.0f));

        const glm::vec3 lipMale(0.84f, 0.62f, 0.6f), lipFemale(0.8f, 0.47f, 0.5f);
        const glm::vec3 browCol(0.28f, 0.23f, 0.2f);
        const glm::vec3 lashCol(0.3f, 0.26f, 0.25f);
        glm::vec3 m = mul * glm::mix(glm::vec3(1.0f), glm::vec3(1.0f, 0.84f, 0.82f), std::clamp(red, 0.0f, 1.0f));
        auto common = [&](glm::vec3 c, glm::vec3 lipCol, float browK, float lashK, float lidDark, float underK) {
            c *= glm::mix(glm::vec3(1.0f), lipCol, lips);
            c *= glm::mix(glm::vec3(1.0f), browCol, std::clamp(brow * browK, 0.0f, 1.0f));
            c *= glm::mix(glm::vec3(1.0f), lashCol, std::clamp(lashLine * lashK, 0.0f, 1.0f));
            c *= glm::mix(glm::vec3(1.0f), glm::vec3(0.86f, 0.78f, 0.8f), std::clamp(lid * lidDark, 0.0f, 1.0f));
            c *= glm::mix(glm::vec3(1.0f), glm::vec3(0.9f, 0.85f, 0.9f), std::clamp(under * underK, 0.0f, 1.0f));
            return c;
        };
        s.male = common(m, lipMale, 1.0f, 0.7f, 0.6f, 0.6f);
        s.male *= glm::mix(glm::vec3(1.0f), glm::vec3(0.88f, 0.86f, 0.87f), beard * (0.35f + 0.3f * dots));
        s.stubble = common(m, lipMale, 1.0f, 0.7f, 0.6f, 0.6f);
        s.stubble *= glm::mix(glm::vec3(1.0f), glm::vec3(0.66f, 0.62f, 0.62f), beard * (0.4f + 0.6f * dots));
        s.female = common(m, lipFemale, 0.8f, 1.0f, 1.0f, 0.35f);

        // Shine: the T-zone and lips; stubble is matte.
        const bool tZone = front && ((p.y > eye.y + 0.02f && ax < 0.05f) || (ax < 0.018f && p.y > L.mouth.y + 0.018f && p.y < eye.y + 0.02f));
        rough = tZone ? 0.42f : 0.52f;
        rough = glm::mix(rough, 0.33f, lips);
        s.roughness = rough;
    } else {
        const glm::vec3 m = mul * glm::mix(glm::vec3(1.0f), glm::vec3(1.0f, 0.86f, 0.84f), std::clamp(red, 0.0f, 1.0f));
        s.male = s.stubble = s.female = m;
        s.roughness = 0.58f;
    }
    // Skin grain and pores (bumps for the normal map).
    s.height = 0.00006f * (noise3(p * 1500.0f) - 0.5f) + 0.00012f * (fbm3(p * 420.0f, 2) - 0.5f) +
               0.00025f * (noise3(p * 90.0f) - 0.5f);
    s.height -= 0.0004f * std::clamp(cavity, 0.0f, 1.0f);
    return s;
}

// ---- The bake -------------------------------------------------------------------

constexpr int kSkinSize = 2048;

struct SkinBake {
    std::shared_ptr<std::vector<uint8_t>> male, stubble, female, normal, arm;
};

bool bakeSkin(SkinBake& out)
{
    BaseMesh m;
    std::string skel;
    if (!loadBase(m, skel))
        return false;

    Landmarks L;
    glm::vec3 a, b;
    if (!jointAt(skel, m, "eye.L____head", L.eye[0]) || !jointAt(skel, m, "eye.R____head", L.eye[1]))
        return false;
    // The eyeball's radius: its vertices' distance from its centre.
    {
        float sum = 0.0f;
        int n = 0;
        for (const auto& f : m.faces)
            if (f.group == GEyeL)
                for (int k = 0; k < f.count; ++k) {
                    sum += glm::length(m.pos[size_t(f.v[size_t(k)])] - L.eye[0]);
                    ++n;
                }
        if (n > 0)
            L.eyeRadius = sum / float(n);
    }
    L.mouth = glm::vec3(0.0f, 1.553f, 0.163f);
    if (jointAt(skel, m, "oris01____tail", a) && jointAt(skel, m, "oris05____tail", b))
        L.mouth = glm::vec3(0.0f, (a.y + b.y) * 0.5f, std::max(a.z, b.z));
    if (jointAt(skel, m, "special04____head", a))
        L.chinY = a.y;
    L.noseTip = glm::vec3(0.0f, L.eye[0].y - 0.04f, 0.17f);
    float bestZ = -1e9f;
    for (const auto& f : m.faces)
        if (f.group == GBody)
            for (int k = 0; k < f.count; ++k) {
                const glm::vec3 p = m.pos[size_t(f.v[size_t(k)])];
                if (std::abs(p.x) < 0.01f && p.y > L.mouth.y && p.y < L.eye[0].y && p.z > bestZ) {
                    bestZ = p.z;
                    L.noseTip = p;
                }
            }

    // Smooth normals and curvature, per vertex, over the body.
    const size_t nv = m.pos.size();
    std::vector<glm::vec3> normal(nv, glm::vec3(0.0f)), nbSum(nv, glm::vec3(0.0f));
    std::vector<int> nbCount(nv, 0);
    std::vector<float> edgeSum(nv, 0.0f);
    for (const auto& f : m.faces) {
        for (int k = 1; k + 1 < f.count; ++k) {
            const glm::vec3 p0 = m.pos[size_t(f.v[0])], p1 = m.pos[size_t(f.v[size_t(k)])], p2 = m.pos[size_t(f.v[size_t(k + 1)])];
            const glm::vec3 fn = glm::cross(p1 - p0, p2 - p0);
            for (int i : {0, k, k + 1})
                normal[size_t(f.v[size_t(i)])] += fn;
        }
        for (int k = 0; k < f.count; ++k) {
            const int va = f.v[size_t(k)], vb = f.v[size_t((k + 1) % f.count)];
            nbSum[size_t(va)] += m.pos[size_t(vb)];
            nbSum[size_t(vb)] += m.pos[size_t(va)];
            ++nbCount[size_t(va)];
            ++nbCount[size_t(vb)];
            const float e = glm::length(m.pos[size_t(va)] - m.pos[size_t(vb)]);
            edgeSum[size_t(va)] += e;
            edgeSum[size_t(vb)] += e;
        }
    }
    std::vector<float> cavity(nv, 0.0f);
    for (size_t i = 0; i < nv; ++i) {
        const float l = glm::length(normal[i]);
        normal[i] = l > 0.0f ? normal[i] / l : glm::vec3(0, 1, 0);
        if (nbCount[i] == 0)
            continue;
        const glm::vec3 avg = nbSum[i] / float(nbCount[i]);
        const float edge = edgeSum[i] / float(nbCount[i]);
        cavity[i] = edge > 1e-6f ? glm::dot(normal[i], avg - m.pos[i]) / edge : 0.0f;
    }
    // A broader version too (blurred over the neighbours twice), for the big folds.
    std::vector<float> broad = cavity;
    for (int pass = 0; pass < 3; ++pass) {
        std::vector<float> next(nv, 0.0f);
        std::vector<int> cnt(nv, 0);
        for (const auto& f : m.faces)
            for (int k = 0; k < f.count; ++k) {
                const int va = f.v[size_t(k)], vb = f.v[size_t((k + 1) % f.count)];
                next[size_t(va)] += broad[size_t(vb)];
                next[size_t(vb)] += broad[size_t(va)];
                ++cnt[size_t(va)];
                ++cnt[size_t(vb)];
            }
        for (size_t i = 0; i < nv; ++i)
            broad[i] = cnt[i] ? 0.5f * broad[i] + 0.5f * next[i] / float(cnt[i]) : broad[i];
    }
    for (size_t i = 0; i < nv; ++i)
        cavity[i] = 0.5f * cavity[i] + 1.5f * broad[i];

    // Rasterise every face into the UV square, colouring each texel.
    const int N = kSkinSize;
    const size_t texels = size_t(N) * size_t(N);
    std::vector<glm::vec3> colM(texels), colS(texels), colF(texels);
    std::vector<float> rough(texels, 0.55f), armR(texels, 1.0f), height(texels, 0.0f), metresPerTexel(texels, 0.001f);
    std::vector<uint8_t> filled(texels, 0);

    auto rasterTri = [&](const BaseMesh::Face& f, int i0, int i1, int i2) {
        const int ids[3] = {i0, i1, i2};
        glm::vec2 t[3];
        glm::vec3 P[3], Nn[3];
        float C[3];
        for (int k = 0; k < 3; ++k) {
            const int ti = f.t[size_t(ids[k])];
            if (ti < 0 || size_t(ti) >= m.uv.size())
                return;
            t[k] = m.uv[size_t(ti)] * float(N);
            P[k] = m.pos[size_t(f.v[size_t(ids[k])])];
            Nn[k] = normal[size_t(f.v[size_t(ids[k])])];
            C[k] = cavity[size_t(f.v[size_t(ids[k])])];
        }
        const float area = (t[1].x - t[0].x) * (t[2].y - t[0].y) - (t[2].x - t[0].x) * (t[1].y - t[0].y);
        if (std::abs(area) < 1e-8f)
            return;
        // How many metres one texel covers here.
        const float worldArea = 0.5f * glm::length(glm::cross(P[1] - P[0], P[2] - P[0]));
        const float mpt = std::sqrt(worldArea / (0.5f * std::abs(area)));
        const int x0 = std::max(0, int(std::floor(std::min({t[0].x, t[1].x, t[2].x}))));
        const int x1 = std::min(N - 1, int(std::ceil(std::max({t[0].x, t[1].x, t[2].x}))));
        const int y0 = std::max(0, int(std::floor(std::min({t[0].y, t[1].y, t[2].y}))));
        const int y1 = std::min(N - 1, int(std::ceil(std::max({t[0].y, t[1].y, t[2].y}))));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const glm::vec2 q(float(x) + 0.5f, float(y) + 0.5f);
                float w0 = ((t[1].x - q.x) * (t[2].y - q.y) - (t[2].x - q.x) * (t[1].y - q.y)) / area;
                float w1 = ((t[2].x - q.x) * (t[0].y - q.y) - (t[0].x - q.x) * (t[2].y - q.y)) / area;
                float w2 = 1.0f - w0 - w1;
                const float eps = -0.02f;
                if (w0 < eps || w1 < eps || w2 < eps)
                    continue;
                const size_t idx = size_t(y) * size_t(N) + size_t(x);
                if (filled[idx] == 2)
                    continue;
                const bool inside = w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f;
                if (!inside && filled[idx])
                    continue;
                w0 = std::max(w0, 0.0f);
                w1 = std::max(w1, 0.0f);
                w2 = std::max(w2, 0.0f);
                const float ws = w0 + w1 + w2;
                const glm::vec3 p = (P[0] * w0 + P[1] * w1 + P[2] * w2) / ws;
                const glm::vec3 nn = glm::normalize(Nn[0] * w0 + Nn[1] * w1 + Nn[2] * w2);
                const float cv = (C[0] * w0 + C[1] * w1 + C[2] * w2) / ws;
                const SkinSample s = skinAt(L, f.group, p, nn, f.group == GBody ? cv : 0.0f);
                colM[idx] = s.male;
                colS[idx] = s.stubble;
                colF[idx] = s.female;
                rough[idx] = s.roughness;
                armR[idx] = s.armRed;
                height[idx] = s.height;
                metresPerTexel[idx] = mpt;
                filled[idx] = inside ? 2 : 1;
            }
    };
    for (const auto& f : m.faces)
        for (int k = 1; k + 1 < f.count; ++k)
            rasterTri(f, 0, k, k + 1);

    // The normal map, from the bumps.
    std::vector<glm::vec3> nmap(texels, glm::vec3(0.0f, 0.0f, 1.0f));
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const size_t i = size_t(y) * size_t(N) + size_t(x);
            if (!filled[i])
                continue;
            auto h = [&](int xx, int yy) {
                xx = std::clamp(xx, 0, N - 1);
                yy = std::clamp(yy, 0, N - 1);
                const size_t j = size_t(yy) * size_t(N) + size_t(xx);
                return filled[j] ? height[j] : height[i];
            };
            const float dx = (h(x + 1, y) - h(x - 1, y)) / (2.0f * metresPerTexel[i]);
            const float dy = (h(x, y + 1) - h(x, y - 1)) / (2.0f * metresPerTexel[i]);
            nmap[i] = glm::normalize(glm::vec3(-dx, -dy, 1.0f));
        }

    // Spread the edges outward a few texels, so mipmaps don't pull in black.
    for (int pass = 0; pass < 6; ++pass) {
        std::vector<uint8_t> next = filled;
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                const size_t i = size_t(y) * size_t(N) + size_t(x);
                if (filled[i])
                    continue;
                glm::vec3 sm(0.0f), ss(0.0f), sf(0.0f), sn(0.0f);
                float sr = 0.0f, sa = 0.0f;
                int n = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int xx = x + dx, yy = y + dy;
                        if (xx < 0 || yy < 0 || xx >= N || yy >= N)
                            continue;
                        const size_t j = size_t(yy) * size_t(N) + size_t(xx);
                        if (!filled[j])
                            continue;
                        sm += colM[j];
                        ss += colS[j];
                        sf += colF[j];
                        sn += nmap[j];
                        sr += rough[j];
                        sa += armR[j];
                        ++n;
                    }
                if (n == 0)
                    continue;
                colM[i] = sm / float(n);
                colS[i] = ss / float(n);
                colF[i] = sf / float(n);
                nmap[i] = glm::normalize(sn);
                rough[i] = sr / float(n);
                armR[i] = sa / float(n);
                next[i] = 1;
            }
        filled.swap(next);
    }

    auto rgba = [&](auto fn) {
        auto px = std::make_shared<std::vector<uint8_t>>(texels * 4);
        for (size_t i = 0; i < texels; ++i) {
            const std::array<uint8_t, 4> c = fn(i);
            std::memcpy(px->data() + i * 4, c.data(), 4);
        }
        return px;
    };
    const glm::vec3 gap(0.9f);
    auto colour = [&](const std::vector<glm::vec3>& col) {
        return rgba([&](size_t i) {
            const glm::vec3 c = filled[i] ? col[i] : gap;
            return std::array<uint8_t, 4>{toSrgb8(c.r), toSrgb8(c.g), toSrgb8(c.b), 255};
        });
    };
    out.male = colour(colM);
    if (const char* dump = std::getenv("REDLINE_DUMP_SKIN")) {
        // Debug: the baked maps as PPM images (colour, normal, ARM), half size.
        auto write = [&](const std::string& file, const std::vector<uint8_t>& px) {
            std::ofstream f(file, std::ios::binary);
            f << "P6\n" << N / 2 << " " << N / 2 << "\n255\n";
            for (int y = N - 2; y >= 0; y -= 2)
                for (int x = 0; x < N; x += 2)
                    f.write(reinterpret_cast<const char*>(px.data() + (size_t(y) * N + size_t(x)) * 4), 3);
        };
        write(std::string(dump) + "_albedo.ppm", *out.male);
        write(std::string(dump) + "_normal.ppm", *rgba([&](size_t i) {
            const glm::vec3 n = nmap[i] * 0.5f + 0.5f;
            return std::array<uint8_t, 4>{unorm8(n.x), unorm8(n.y), unorm8(n.z), 255};
        }));
        write(std::string(dump) + "_arm.ppm", *rgba([&](size_t i) {
            return std::array<uint8_t, 4>{unorm8(armR[i]), unorm8(rough[i]), 0, 255};
        }));
    }
    out.stubble = colour(colS);
    out.female = colour(colF);
    out.normal = rgba([&](size_t i) {
        const glm::vec3 n = nmap[i] * 0.5f + 0.5f;
        return std::array<uint8_t, 4>{unorm8(n.x), unorm8(n.y), unorm8(n.z), 255};
    });
    out.arm = rgba([&](size_t i) {
        return std::array<uint8_t, 4>{unorm8(filled[i] ? armR[i] : 1.0f), unorm8(rough[i]), 0, 255};
    });
    return true;
}

// ---- The hair atlas -------------------------------------------------------------
//
// 1024 x 1024: four tall cells side by side, each a clump of strands growing
// from the top row (v = 0, the root) down to the tips (v = 1):
//   0 long, straight, fine     1 long, wavy
//   2 short and dense (crops)  3 short, tightly curled
// Colour is a grey multiplier (the hair colour comes from the vertices);
// ARM red = the outline (Material::Strands cuts out below 0.5).

constexpr int kHairAtlas = 1024;
constexpr int kHairCell = kHairAtlas / 4;

redline::TextureLayerDesc hairAtlas()
{
    const int W = kHairAtlas;
    std::vector<float> cover(size_t(W) * W, 0.0f), lum(cover.size(), 0.0f), nx(cover.size(), 0.0f);
    Random rng(4242);
    auto put = [&](int x, int y, float a, float l, float n) {
        if (x < 0 || y < 0 || x >= W || y >= W || a <= 0.0f)
            return;
        const size_t i = size_t(y) * W + size_t(x);
        lum[i] = lum[i] * (1.0f - a) + l * a;
        nx[i] = nx[i] * (1.0f - a) + n * a;
        cover[i] = std::max(cover[i], a);
    };
    for (int cell = 0; cell < 4; ++cell) {
        const int cx0 = cell * kHairCell;
        const bool shortCell = cell >= 2;
        const int strands = shortCell ? 520 : 420;
        for (int s = 0; s < strands; ++s) {
            // Most strands near the middle of the clump; a few stray ones at the sides.
            float g = (rng.unit() + rng.unit() + rng.unit()) / 3.0f - 0.5f; // -0.5 .. 0.5, peaked
            const float x0 = float(cx0) + float(kHairCell) * (0.5f + g * 1.6f);
            const float yStart = rng.range(0.0f, 30.0f);
            const float yEnd = float(W) * (shortCell ? rng.range(0.55f, 1.0f) : rng.range(0.6f, 1.0f));
            const float drift = rng.range(-1.0f, 1.0f) * float(kHairCell) * 0.18f;
            const float waveAmp = cell == 1 ? rng.range(6.0f, 12.0f) : cell == 3 ? rng.range(4.0f, 7.0f) : rng.range(0.0f, 2.0f);
            const float waveFreq = cell == 1 ? rng.range(0.012f, 0.018f) : cell == 3 ? rng.range(0.07f, 0.11f) : 0.01f;
            const float phase = rng.range(0.0f, 6.28f);
            const float thick0 = rng.range(1.4f, 2.4f);
            const float shade = rng.range(0.62f, 1.0f);
            for (int y = int(yStart); y < int(yEnd); ++y) {
                const float v = (float(y) - yStart) / std::max(1.0f, yEnd - yStart);
                // The clump pulls together toward the tip.
                const float x = float(cx0) + (x0 - float(cx0) - kHairCell * 0.5f) * (1.0f - 0.45f * v) + kHairCell * 0.5f +
                                drift * v + waveAmp * std::sin(float(y) * waveFreq + phase);
                const float thick = thick0 * (1.0f - 0.6f * v * v);
                const float l = shade * (0.8f + 0.25f * v); // lighter toward the tips
                for (int xi = int(x - thick - 1.0f); xi <= int(x + thick + 1.0f); ++xi) {
                    if (xi < cx0 + 1 || xi >= cx0 + kHairCell - 1)
                        continue;
                    const float d = std::abs(float(xi) + 0.5f - x);
                    const float a = std::clamp(thick * 0.5f + 0.5f - d, 0.0f, 1.0f);
                    put(xi, y, a, l, std::clamp((float(xi) + 0.5f - x) / std::max(thick * 0.5f, 0.5f), -1.0f, 1.0f) * 0.6f);
                }
            }
        }
        // A solid core near the root, so the card stays whole in the distance
        // (where the strands blur away in the smaller mipmaps).
        for (int y = 0; y < W; ++y) {
            const float v = float(y) / float(W);
            const float half = kHairCell * (shortCell ? 0.32f : 0.3f) * (1.0f - 0.7f * v);
            for (int xi = cx0; xi < cx0 + kHairCell; ++xi) {
                const float d = std::abs(float(xi) + 0.5f - float(cx0) - kHairCell * 0.5f);
                const size_t i = size_t(y) * W + size_t(xi);
                if (d < half && cover[i] < 0.6f) {
                    lum[i] = cover[i] > 0.0f ? lum[i] : 0.7f;
                    cover[i] = std::max(cover[i], 0.6f);
                }
            }
        }
    }
    auto albedo = std::make_shared<std::vector<uint8_t>>(size_t(W) * W * 4);
    auto normal = std::make_shared<std::vector<uint8_t>>(size_t(W) * W * 4);
    auto arm = std::make_shared<std::vector<uint8_t>>(size_t(W) * W * 4);
    for (size_t i = 0; i < size_t(W) * W; ++i) {
        const float l = cover[i] > 0.0f ? lum[i] : 0.75f; // gaps: the average, so the edges don't darken in mipmaps
        const uint8_t c = toSrgb8(l);
        (*albedo)[i * 4 + 0] = c;
        (*albedo)[i * 4 + 1] = c;
        (*albedo)[i * 4 + 2] = c;
        (*albedo)[i * 4 + 3] = 255;
        const glm::vec3 n = glm::normalize(glm::vec3(nx[i], 0.0f, 1.0f)) * 0.5f + 0.5f;
        (*normal)[i * 4 + 0] = unorm8(n.x);
        (*normal)[i * 4 + 1] = unorm8(n.y);
        (*normal)[i * 4 + 2] = unorm8(n.z);
        (*normal)[i * 4 + 3] = 255;
        (*arm)[i * 4 + 0] = unorm8(cover[i] > 0.35f ? 1.0f : cover[i]);
        (*arm)[i * 4 + 1] = unorm8(0.42f);
        (*arm)[i * 4 + 2] = 0;
        (*arm)[i * 4 + 3] = 255;
    }
    redline::TextureLayerDesc d;
    d.name = "hair_atlas";
    d.pixelsWidth = d.pixelsHeight = W;
    d.albedoPixels = albedo;
    d.normalPixels = normal;
    d.armPixels = arm;
    d.tileMetres = 1.0f;
    d.normalStrength = 1.0f;
    d.flatColor = glm::vec3(0.3f);
    d.flatRoughness = 0.45f;
    return d;
}

HumanTextures g_textures;
std::vector<CharacterPack> g_packs;

// A garment as tools/characters/period/build_period_clothes.py writes it: "RLG1", the counts of vertices,
// triangles and hidden faces and its bit, then those as packed little-endian records.
bool readBinaryGarment(const std::string& data, Garment& g)
{
    uint32_t n[3] = {};
    int32_t bit = 0;
    constexpr size_t kHeader = 20, kVertex = 22, kTriangle = 10;
    if (data.size() < kHeader)
        return false;
    std::memcpy(n, data.data() + 4, 12);
    std::memcpy(&bit, data.data() + 16, 4);
    if (bit < 0 || bit > 31 || n[0] > 65535 || n[1] > 1000000 || n[2] > 100000 ||
        data.size() != kHeader + n[0] * kVertex + n[1] * kTriangle + n[2] * 2)
        return false;
    g.bit = bit;
    const char* p = data.data() + kHeader;
    g.vertices.resize(n[0]);
    for (GarmentVertex& v : g.vertices) {
        int16_t pos[3];
        int8_t nrm[3];
        uint8_t loose, w[2];
        uint16_t uv[2], body[3];
        std::memcpy(pos, p, 6);
        std::memcpy(nrm, p + 6, 3);
        std::memcpy(&loose, p + 9, 1);
        std::memcpy(uv, p + 10, 4);
        std::memcpy(body, p + 14, 6);
        std::memcpy(w, p + 20, 2);
        p += kVertex;
        v.position = glm::vec3(pos[0], pos[1], pos[2]) / 1500.0f;
        v.normal = glm::vec3(nrm[0], nrm[1], nrm[2]) / 127.0f;
        v.loose = float(loose) / 255.0f;
        v.uv = glm::vec2(uv[0], uv[1]) / 65535.0f;
        v.body = {body[0], body[1], body[2]};
        v.weight = {float(w[0]) / 255.0f, float(w[1]) / 255.0f, 0.0f};
        v.weight.z = std::max(0.0f, 1.0f - v.weight.x - v.weight.y);
    }
    g.triangles.resize(n[1]);
    g.coveredBy.resize(n[1]);
    for (uint32_t i = 0; i < n[1]; ++i, p += kTriangle) {
        uint16_t t[3];
        std::memcpy(t, p, 6);
        std::memcpy(&g.coveredBy[i], p + 6, 4);
        if (t[0] >= n[0] || t[1] >= n[0] || t[2] >= n[0])
            return false;
        g.triangles[i] = {t[0], t[1], t[2]};
    }
    g.hides.resize(n[2]);
    for (int& f : g.hides) {
        uint16_t h;
        std::memcpy(&h, p, 2);
        p += 2;
        f = h;
    }
    return !g.vertices.empty();
}

int g_streetTexturePixels = 2048;

int streetAtlasGrid()
{
    if (const char* e = std::getenv("REDLINE_PEOPLE_ATLAS_GRID"))
        return std::clamp(std::atoi(e), 2, 4);
    return g_streetTexturePixels >= 2048 ? 3 : 2;
}

// Reads assets/characters/<name>/<name>.char and registers its maps.
void registerPack(redline::TextureLibrary& lib, const std::string& name)
{
    const std::string dir = "characters/" + name + "/";
    std::string text;
    if (!readText(dir + name + ".char", text))
        return; // not built: the runtime body is used instead
    CharacterPack pack;
    pack.name = name;
    std::vector<std::pair<std::string, int>> layerNames;
    std::vector<std::pair<std::string, int>> wardrobeLayers; // atlas name -> texture layer
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string key;
        ls >> key;
        if (key == "target") {
            std::string file;
            ls >> file;
            pack.target = dir + file;
        } else if (key == "body") {
            std::string file;
            ls >> file;
            pack.bodyFile = dir + file;
        } else if (key == "skin" || key == "cloth" || key == "eye") {
            // A part of his own mesh (OwnBody.h) and its maps.
            std::string part, albedo, normal, arm;
            if (key != "eye")
                ls >> part;
            ls >> albedo >> normal >> arm;
            redline::TextureLayerDesc d;
            // Maps in another folder ("../kit-men/shirt_albedo.jpg") are shared by everyone who wears them: one set in memory.
            const bool sharedMaps = albedo.rfind("../", 0) == 0;
            d.name = sharedMaps ? "character_" + albedo.substr(3, albedo.rfind('_') - 3) : "character_" + name + "_" + key + part;
            d.albedo = redline::assetPath(dir + albedo);
            d.normal = redline::assetPath(dir + normal);
            d.arm = redline::assetPath(dir + arm);
            d.tileMetres = 1.0f;
            d.normalStrength = 1.0f;
            d.flatColor = glm::vec3(0.5f);
            d.flatRoughness = 0.5f;
            const std::string layerName = key == "eye" ? key : key + ":" + part;
            // A street person's face, scalp, skin and clothes that each cover their map once share layers
            // (a fraction of the video memory; they're seldom seen close). Eyes (the iris shader reads its own
            // coordinates) and tiling weaves keep a whole layer.
            const bool atlas = key != "eye" && isStreetPack(name) && !pack.bodyFile.empty() && !std::getenv("REDLINE_NO_PEOPLE_ATLAS") &&
                               ownBodyFitsAtlas(pack.bodyFile, layerName);
            int layer = -1;
            if (atlas) {
                const redline::AtlasPlace place = lib.addToAtlas(d, "street people", streetAtlasGrid());
                layer = place.layer;
                if (layer >= 0)
                    pack.ownAtlas[layerName] = place;
            } else {
                layer = lib.add(d); // (shared maps already in an atlas for someone else get a whole layer of their own here)
            }
            if (key == "skin" && !isStreetPack(name))
                registerSkinDetailLayer(lib, name, part, layer, d.albedo, d.arm);
            pack.ownLayers[layerName] = layer;
        } else if (key == "faceuv") {
            std::string file, uvText;
            ls >> file;
            if (readText(dir + file, uvText)) {
                std::istringstream us(uvText);
                std::string row;
                while (std::getline(us, row)) {
                    if (row.empty() || row[0] == '#')
                        continue;
                    std::istringstream rs(row);
                    int face = -1;
                    std::array<glm::vec2, 4> c{};
                    rs >> face;
                    for (glm::vec2& p : c)
                        rs >> p.x >> p.y;
                    if (face >= 0)
                        pack.faceUV[face] = c;
                }
            }
        } else if (key == "garment") {
            std::string gname, file, gtext;
            ls >> gname >> file;
            if (!readText(dir + file, gtext)) {
                redline::log::warn("Character pack " + name + ": " + file + " missing");
                continue;
            }
            Garment g;
            g.name = gname;
            if (gtext.compare(0, 4, "RLG1") == 0) { // tools/characters/period: its kind and atlas are in the .char
                ls >> g.kind >> g.atlas;
                if (!readBinaryGarment(gtext, g))
                    redline::log::warn("Character pack " + name + ": " + file + " is damaged");
                else
                    pack.garments.push_back(std::move(g));
                continue;
            }
            std::istringstream gs(gtext);
            std::string row;
            while (std::getline(gs, row)) {
                if (row.size() < 2 || row[0] == '#')
                    continue;
                std::istringstream rs(row);
                std::string k;
                rs >> k;
                if (k == "v") {
                    GarmentVertex v;
                    rs >> v.position.x >> v.position.y >> v.position.z >> v.normal.x >> v.normal.y >> v.normal.z >> v.uv.x >> v.uv.y >>
                        v.body[0] >> v.body[1] >> v.body[2] >> v.weight.x >> v.weight.y >> v.weight.z;
                    float loose = 0.0f;
                    if (rs >> loose)
                        v.loose = loose;
                    g.vertices.push_back(v);
                } else if (k == "t") {
                    std::array<uint32_t, 3> t{};
                    uint32_t mask = 0;
                    rs >> t[0] >> t[1] >> t[2] >> mask;
                    if (t[0] < g.vertices.size() && t[1] < g.vertices.size() && t[2] < g.vertices.size()) {
                        g.triangles.push_back(t);
                        g.coveredBy.push_back(mask);
                    }
                } else if (k == "hide") {
                    int f;
                    while (rs >> f)
                        g.hides.push_back(f);
                } else if (k == "garment") {
                    rs >> g.name >> g.kind >> g.atlas >> g.bit;
                }
            }
            if (!g.vertices.empty() && !g.triangles.empty())
                pack.garments.push_back(std::move(g));
        } else if (key == "expressions") {
            std::string file, etext;
            ls >> file;
            if (!readText(dir + file, etext))
                continue;
            std::istringstream es(etext);
            std::string row;
            while (std::getline(es, row)) {
                if (row.empty() || row[0] == '#')
                    continue;
                if (row.rfind("unit ", 0) == 0) {
                    std::istringstream rs(row.substr(5));
                    ExpressionUnit u;
                    rs >> u.name;
                    pack.expressions.push_back(std::move(u));
                    continue;
                }
                if (pack.expressions.empty())
                    continue;
                std::istringstream rs(row);
                int v = -1;
                glm::vec3 d(0.0f);
                if (rs >> v >> d.x >> d.y >> d.z)
                    pack.expressions.back().offsets.emplace_back(v, d);
            }
        } else if (key == "hair") {
            std::string file, text;
            ls >> file;
            if (!readText(dir + file, text)) {
                redline::log::warn("Character pack " + name + ": " + file + " missing");
                continue;
            }
            std::istringstream hs(text);
            std::string row;
            while (std::getline(hs, row)) {
                std::istringstream rs(row);
                std::string k;
                rs >> k;
                if (k == "shell") {
                    pack.hairShell = true;
                } else if (k == "v") {
                    HairCardVertex v;
                    rs >> v.position.x >> v.position.y >> v.position.z >> v.normal.x >> v.normal.y >> v.normal.z >> v.uv.x >> v.uv.y >>
                        v.kind >> v.anchor;
                    pack.hair.push_back(v);
                } else if (k == "t") {
                    std::array<uint32_t, 3> t{};
                    if (rs >> t[0] >> t[1] >> t[2])
                        pack.hairTriangles.push_back(t);
                }
            }
        } else if (key == "age") {
            float years = 0.0f;
            if (ls >> years && years > 0.0f)
                pack.age = years;
        } else if (key == "haircolour") {
            glm::vec3 c;
            if (ls >> c.r >> c.g >> c.b)
                pack.hairColour = c;
        } else if (key == "hairtex") {
            std::string albedo, normal, arm;
            ls >> albedo >> normal >> arm;
            redline::TextureLayerDesc d;
            d.name = "character_" + name + "_hair";
            d.albedo = redline::assetPath(dir + albedo);
            d.normal = redline::assetPath(dir + normal);
            d.arm = redline::assetPath(dir + arm);
            d.tileMetres = 1.0f;
            d.normalStrength = 1.0f;
            d.flatColor = glm::vec3(0.6f);
            d.flatRoughness = 0.45f;
            pack.hairLayer = lib.add(d);
        } else if (key == "wardrobe") {
            std::string atlas, albedo, normal, arm;
            ls >> atlas >> albedo >> normal >> arm;
            redline::TextureLayerDesc d;
            d.name = "character_" + name + "_wardrobe_" + atlas;
            d.albedo = redline::assetPath(dir + albedo);
            d.normal = redline::assetPath(dir + normal);
            d.arm = redline::assetPath(dir + arm);
            d.tileMetres = 1.0f;
            d.normalStrength = 1.0f;
            d.flatColor = glm::vec3(0.5f);
            d.flatRoughness = 0.7f;
            wardrobeLayers.emplace_back(atlas, lib.add(d));
        } else if (key == "headisland") {
            ls >> pack.headMinY >> pack.headUV.x >> pack.headUV.y >> pack.headUV.z >> pack.headUV.w >> pack.tiles >> pack.margin;
        } else if (key == "layer") {
            std::string tile, albedo, normal, arm;
            ls >> tile >> albedo >> normal >> arm;
            redline::TextureLayerDesc d;
            d.name = "character_" + name + "_" + tile;
            d.albedo = redline::assetPath(dir + albedo);
            d.normal = redline::assetPath(dir + normal);
            d.arm = redline::assetPath(dir + arm);
            d.tileMetres = 1.0f;
            d.normalStrength = 1.0f;
            d.flatColor = glm::vec3(0.62f, 0.45f, 0.36f);
            d.flatRoughness = 0.5f;
            const int layer = lib.add(d);
            registerSkinDetailLayer(lib, name, tile, layer, d.albedo, d.arm); // its twin, layer + 1 (SkinDetail.h)
            if (tile == "body")
                pack.bodyLayer = layer;
            else if (tile == "face")
                pack.faceLayer = layer;
            else if (tile.rfind("head", 0) == 0)
                layerNames.emplace_back(tile, layer);
        }
    }
    std::sort(layerNames.begin(), layerNames.end());
    for (const auto& [tile, layer] : layerNames)
        pack.headLayers.push_back(layer);
    // Each garment draws from its atlas's layer; one without is dropped.
    for (Garment& g : pack.garments)
        for (const auto& [atlas, layer] : wardrobeLayers)
            if (atlas == g.atlas)
                g.layer = layer;
    pack.garments.erase(std::remove_if(pack.garments.begin(), pack.garments.end(), [](const Garment& g) { return g.layer < 0; }),
                        pack.garments.end());
    // A groom with a bad index or no atlas is left out (the runtime hair grows instead).
    bool hairOk = pack.hairLayer >= 0 && !pack.hair.empty();
    for (const auto& t : pack.hairTriangles)
        hairOk = hairOk && t[0] < pack.hair.size() && t[1] < pack.hair.size() && t[2] < pack.hair.size();
    if (!hairOk) {
        pack.hair.clear();
        pack.hairTriangles.clear();
    }
    std::string probe;
    if (!pack.bodyFile.empty()) {
        redline::log::info("Character pack " + name + ": a body of its own, " + std::to_string(pack.ownLayers.size()) + " texture sets");
        g_packs.push_back(std::move(pack));
        return;
    }
    // A wardrobe alone (no skin or face of its own) is worn by other bodies.
    const bool wardrobeOnly = pack.bodyLayer < 0 && pack.headLayers.empty() && !pack.garments.empty();
    if ((!pack.valid() && !wardrobeOnly) || pack.target.empty() || !readText(pack.target, probe)) {
        redline::log::warn("Character pack " + name + " is incomplete: using the runtime body");
        return;
    }
    redline::log::info("Character pack " + name + ": " + std::to_string(1 + pack.headLayers.size() + (pack.faceLayer >= 0)) +
                       " skin layers, " + std::to_string(pack.faceUV.size()) + " faces on the face layer, " +
                       std::to_string(pack.garments.size()) + " garments, " + std::to_string(pack.expressions.size()) +
                       " expression units, " + std::to_string(pack.hairTriangles.size()) + " hair card triangles");
    g_packs.push_back(std::move(pack));
}

} // namespace

const HumanTextures& humanTextures() { return g_textures; }

const std::vector<StreetPerson>& streetPeople()
{
    static const std::vector<StreetPerson> people = [] {
        std::vector<StreetPerson> out;
        std::string text;
        if (!readText("characters/crowd.txt", text))
            return out;
        std::istringstream in(text);
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream ls(line);
            StreetPerson p;
            int female = 0, older = 0;
            if (line.empty() || line[0] == '#' || !(ls >> p.look >> p.pack >> female >> older))
                continue;
            p.female = female != 0;
            p.older = older != 0;
            if (!(ls >> p.style))
                p.style = 'c';
            out.push_back(p);
        }
        // What each looks like (pack | hair r g b | length | top r g b | over r g b | legs r g b; "-" for none).
        std::string words;
        if (readText("characters/crowd-looks.txt", words)) {
            std::istringstream win(words);
            while (std::getline(win, line)) {
                if (line.empty() || line[0] == '#')
                    continue;
                for (char& c : line)
                    c = c == '|' ? ' ' : c;
                std::istringstream ls(line);
                std::string pack;
                StreetPerson d;
                auto colour = [&](glm::vec3& c) { return bool(ls >> c.r >> c.g >> c.b); };
                auto garment = [&](std::string& name, glm::vec3& c) {
                    const bool ok = bool(ls >> name) && colour(c);
                    if (name == "-")
                        name.clear();
                    return ok;
                };
                if (!(ls >> pack) || !colour(d.hair) || !(ls >> d.hairLength) || !garment(d.top, d.topColour) ||
                    !garment(d.over, d.overColour) || !garment(d.legs, d.legsColour))
                    continue;
                for (StreetPerson& p : out)
                    if (p.pack == pack) {
                        p.described = true;
                        p.hair = d.hair;
                        p.hairLength = d.hairLength;
                        p.top = d.top, p.over = d.over, p.legs = d.legs;
                        p.topColour = d.topColour, p.overColour = d.overColour, p.legsColour = d.legsColour;
                    }
            }
        }
        return out;
    }();
    return people;
}

const std::vector<ResponderPerson>& responderPeople()
{
    static const std::vector<ResponderPerson> people = [] {
        std::vector<ResponderPerson> out;
        std::string text;
        if (!readText("characters/responders.txt", text))
            return out;
        std::istringstream in(text);
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream ls(line);
            ResponderPerson p;
            int female = 0, older = 0;
            if (line.empty() || line[0] == '#' || !(ls >> p.pack >> female >> older >> p.look))
                continue;
            std::string extra;
            p.winter = bool(ls >> extra) && extra == "winter";
            p.female = female != 0;
            p.older = older != 0;
            out.push_back(p);
        }
        return out;
    }();
    return people;
}

bool isStreetPack(const std::string& name)
{
    for (const StreetPerson& p : streetPeople())
        if (p.pack == name)
            return true;
    for (const ResponderPerson& p : responderPeople())
        if (p.pack == name)
            return true;
    return false;
}

const std::vector<const char*>& characterPackNames()
{
    static const std::vector<const char*> names = [] {
        std::vector<const char*> n{"teo", "teo2", "heroine", "street", "mara"};
        for (const StreetPerson& p : streetPeople())
            n.push_back(p.pack.c_str());
        for (const ResponderPerson& p : responderPeople())
            n.push_back(p.pack.c_str());
        return n;
    }();
    return names;
}

CharacterBuild characterBuild(const std::string& name)
{
    CharacterBuild b;
    std::string text;
    if (name.empty() || !readText("characters/" + name + "/" + name + ".char", text))
        return b;
    std::istringstream in(text);
    std::string line, key;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        CharacterBuild r = b;
        std::string style;
        if (!(ls >> key))
            continue;
        if (key == "walk" && ls >> style)
            b.ladyWalk = style == "lady";
        else if (key == "contact_shadow" && ls >> style)
            b.skinContact = style != "off";
        else if (key == "lids" && ls >> r.lids && r.lids >= 0.0f && r.lids < 0.6f)
            b.lids = r.lids;
        else if (key == "content" && ls >> r.content && r.content >= 0.0f && r.content < 0.5f)
            b.content = r.content;
        else if (key == "skin_lines" && ls >> r.skinLines && r.skinLines >= 0.0f && r.skinLines <= 1.0f)
            b.skinLines = r.skinLines;
        else if (key == "loose_hands" && ls >> r.looseHands && r.looseHands >= 0.0f && r.looseHands <= 1.0f)
            b.looseHands = r.looseHands;
        else if (key == "hair" && ls >> style)
            b.heldHair = style == "held";
        else if (key == "clear_hem" && ls >> style)
            b.clearHem = style == "on";
        else if (key == "build" && ls >> r.height >> r.mass >> r.shoulders && r.height > 1.0f && r.height < 2.4f && r.mass > 20.0f && r.shoulders > 0.5f)
            b = r;
    }
    return b;
}

const CharacterPack* characterPack(const std::string& name)
{
    for (const CharacterPack& p : g_packs)
        if (p.name == name)
            return &p;
    return nullptr;
}

void setStreetTextureSize(int pixels)
{
    g_streetTexturePixels = pixels;
}

void registerHumanTextures(redline::TextureLibrary& lib)
{
    const auto t0 = std::chrono::steady_clock::now();
    g_textures.hair = lib.add(hairAtlas());
    g_textures.tattoos = tattooLayer(lib);
    SkinBake bake;
    if (!bakeSkin(bake)) {
        redline::log::warn("Skin textures not baked: assets/human/ files missing (re-run CMake configure)");
        return;
    }
    auto layer = [&](const char* name, const std::shared_ptr<std::vector<uint8_t>>& albedo) {
        redline::TextureLayerDesc d;
        d.name = name;
        d.pixelsWidth = d.pixelsHeight = kSkinSize;
        d.albedoPixels = albedo;
        d.normalPixels = bake.normal;
        d.armPixels = bake.arm;
        d.tileMetres = 1.0f;
        d.normalStrength = 1.0f;
        d.flatColor = glm::vec3(0.9f);
        d.flatRoughness = 0.55f;
        return lib.add(d);
    };
    g_textures.skinMale = layer("human_skin_male", bake.male);
    g_textures.skinMaleStubble = layer("human_skin_male_stubble", bake.stubble);
    g_textures.skinFemale = layer("human_skin_female", bake.female);
    g_packs.clear();
    for (const char* name : characterPackNames())
        registerPack(lib, name);
    if (periodWardrobes())
        for (const char* name : {"fifties_men", "fifties_women"})
            registerPack(lib, name);
    bakeSkinDetail();
    char msg[128];
    std::snprintf(msg, sizeof msg, "Skin and hair textures baked in %.1f s",
                  std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    redline::log::info(msg);
}

// ---- Hair -----------------------------------------------------------------------

redline::MeshData growHair(const Scalp& scalp, const CharacterLook& look, float detail, uint64_t seed)
{
    redline::MeshData out;
    const int layer = g_textures.hair;
    if (layer < 0 || scalp.corners.size() < 3)
        return out;
    Random rng(seed);
    const float bs = scalp.bodyScale;
    const float h = look.hairLength;
    enum class Cut { Crop, Medium, Long } cut = h < 0.1f ? Cut::Crop : h < 0.55f ? Cut::Medium : Cut::Long;
    float length, width, gravity, lift, offMin, offMax;
    int cards, cell;
    switch (cut) {
    case Cut::Crop:
        length = rng.range(0.035f, 0.055f);
        width = 0.012f;
        gravity = 0.05f;
        lift = 0.05f;
        offMin = 0.0015f;
        offMax = 0.008f;
        cards = 1100;
        cell = look.hair.r < 0.08f && rng.chance(0.35f) ? 3 : 2;
        break;
    case Cut::Medium:
        length = 0.07f + 0.16f * h;
        width = 0.017f;
        gravity = 0.35f;
        lift = 0.12f;
        offMin = 0.002f;
        offMax = 0.013f;
        cards = 1300;
        cell = rng.chance(0.4f) ? 1 : 0;
        break;
    default:
        length = 0.16f + 0.3f * h;
        width = 0.028f;
        gravity = 0.55f;
        lift = 0.1f;
        offMin = 0.002f;
        offMax = 0.014f;
        cards = 1400;
        cell = rng.chance(0.4f) ? 1 : 0;
        break;
    }
    length *= bs;
    cards = std::max(40, int(float(cards) * detail));
    width *= 1.0f / std::sqrt(std::max(detail, 0.05f));
    const int segs = cut == Cut::Crop ? 3 : cut == Cut::Medium ? 6 : 9;

    const glm::vec3 c = scalp.headCentre, R = scalp.headRadii;
    const float partX = (rng.chance(0.5f) ? 1.0f : -1.0f) * rng.range(0.012f, 0.03f) * bs;
    const glm::vec3 whorl = c + glm::vec3(0.008f, R.y * 0.85f, -R.z * 0.45f);

    // The scalp's triangles, by area, for picking roots evenly.
    std::vector<float> cumulative;
    float total = 0.0f;
    for (size_t t = 0; t + 2 < scalp.corners.size(); t += 3) {
        total += 0.5f * glm::length(glm::cross(scalp.corners[t + 1] - scalp.corners[t], scalp.corners[t + 2] - scalp.corners[t]));
        cumulative.push_back(total);
    }
    if (total <= 0.0f)
        return out;

    auto ellipsoidNormal = [&](glm::vec3 p) { return glm::normalize((p - c) / (R * R)); };
    auto collide = [&](glm::vec3 p, float off) {
        // The skull.
        const glm::vec3 r = R + glm::vec3(off);
        glm::vec3 q = (p - c) / r;
        const float lq = glm::length(q);
        if (lq < 1.0f && lq > 1e-5f)
            p = c + q / lq * r;
        // Keep hair beside the face, not over it.
        if (p.y < c.y + 0.02f * bs && p.z > c.z + R.z * 0.25f && std::abs(p.x) < R.x * 1.02f + off)
            p.x = (p.x >= 0.0f ? 1.0f : -1.0f) * (R.x * 1.02f + off);
        // The neck, then the shoulders and back.
        const float neckZ = c.z - 0.02f * bs;
        if (p.y < scalp.neckY && p.y > scalp.shoulderY) {
            glm::vec2 d(p.x, p.z - neckZ);
            const float rad = 0.062f * bs + off;
            const float l = glm::length(d);
            if (l < rad)
                d = l > 1e-5f ? d / l * rad : glm::vec2(0.0f, -rad);
            p.x = d.x;
            p.z = neckZ + d.y;
        } else if (p.y <= scalp.shoulderY) {
            const glm::vec2 rr(0.2f * bs + off, 0.125f * bs + off);
            glm::vec2 d(p.x / rr.x, (p.z - neckZ) / rr.y);
            const float l = glm::length(d);
            if (l < 1.0f)
                d = l > 1e-5f ? d / l : glm::vec2(0.0f, -1.0f);
            p.x = d.x * rr.x;
            p.z = neckZ + d.y * rr.y;
        }
        return p;
    };

    const glm::vec3 tint = look.hair;
    std::vector<glm::vec3> pts(size_t(segs) + 1), dirs(size_t(segs) + 1);
    for (int card = 0; card < cards; ++card) {
        // A root, somewhere on the scalp.
        const float pick = rng.unit() * total;
        const size_t tri = size_t(std::lower_bound(cumulative.begin(), cumulative.end(), pick) - cumulative.begin()) * 3;
        float u = rng.unit(), v = rng.unit();
        if (u + v > 1.0f) {
            u = 1.0f - u;
            v = 1.0f - v;
        }
        const glm::vec3 a = scalp.corners[tri], b = scalp.corners[tri + 1], cc = scalp.corners[tri + 2];
        glm::vec3 root = a + (b - a) * u + (cc - a) * v;
        glm::vec3 n = glm::cross(b - a, cc - a);
        n = glm::length(n) > 1e-9f ? glm::normalize(n) : ellipsoidNormal(root);
        if (glm::dot(n, root - c) < 0.0f)
            n = -n;
        const float layerT = rng.unit();
        const float off = (offMin + (offMax - offMin) * layerT) * bs;

        // Which way it's combed.
        glm::vec3 comb;
        if (cut == Cut::Crop) {
            comb = root - whorl;
            if (root.z > c.z + R.z * 0.4f)
                comb = glm::vec3(0.0f, 0.4f, 1.0f) + (root - whorl) * 3.0f; // the front: forward, a little up
        } else {
            const float sideSign = root.x >= partX ? 1.0f : -1.0f;
            comb = glm::vec3(sideSign * 0.6f, -1.0f, -0.2f);
            if (root.z > c.z + R.z * 0.3f)
                comb = glm::vec3(sideSign * 0.8f, 0.1f, -1.0f); // the hairline: swept back and aside
            if (root.z < c.z - R.z * 0.3f)
                comb = glm::vec3(root.x * 4.0f, -1.0f, -0.4f); // the back: straight down
        }
        comb += glm::vec3(rng.range(-0.25f, 0.25f), rng.range(-0.15f, 0.15f), rng.range(-0.25f, 0.25f));
        comb -= n * glm::dot(comb, n);
        if (glm::length(comb) < 1e-4f)
            comb = glm::vec3(0.0f, -1.0f, 0.0f) - n * glm::dot(glm::vec3(0.0f, -1.0f, 0.0f), n);
        glm::vec3 d = glm::normalize(glm::normalize(comb) + n * lift);
        const float len = length * rng.range(0.7f, 1.15f);
        const float seg = len / float(segs);
        // Start a little back from the root, so the cards overhang the edge of
        // the painted scalp (which follows the mesh's faces, in steps).
        glm::vec3 p = collide(root + n * off - d * (cut == Cut::Crop ? 0.012f * bs : 0.0f), off);
        {
            const glm::vec3 r = R + glm::vec3(off);
            const glm::vec3 q = (p - c) / r;
            if (p.y > c.y + 0.03f * bs)
                p = c + q / std::max(glm::length(q), 1e-5f) * r;
        }
        pts[0] = p;
        for (int i = 1; i <= segs; ++i) {
            d = glm::normalize(d + glm::vec3(0.0f, -gravity * (0.4f + float(i) / float(segs)), 0.0f) +
                               glm::vec3(rng.range(-0.12f, 0.12f), 0.0f, rng.range(-0.12f, 0.12f)));
            glm::vec3 next = collide(p + d * seg, off);
            if (cut == Cut::Crop || next.y > c.y + 0.03f * bs) {
                // Hair lies on the head: on the skull, keep it on its shell.
                const glm::vec3 r = R + glm::vec3(off);
                const glm::vec3 q = (next - c) / r;
                next = c + q / std::max(glm::length(q), 1e-5f) * r;
            }
            if (glm::length(next - p) > 1e-5f)
                d = glm::normalize(next - p);
            p = next;
            pts[size_t(i)] = p;
        }
        for (int i = 0; i <= segs; ++i) {
            const glm::vec3 a0 = pts[size_t(std::max(i - 1, 0))], a1 = pts[size_t(std::min(i + 1, segs))];
            dirs[size_t(i)] = glm::length(a1 - a0) > 1e-6f ? glm::normalize(a1 - a0) : glm::vec3(0, -1, 0);
        }

        // The card: a ribbon along the strand, lying flat (facing out from the head or body).
        const float w = width * bs * rng.range(0.8f, 1.2f);
        const float shade = rng.range(0.82f, 1.12f);
        const float ao = 0.55f + 0.45f * layerT;
        const float u0 = float(cell) * 0.25f + 0.004f, u1 = float(cell + 1) * 0.25f - 0.004f;
        const uint32_t base = uint32_t(out.vertices.size());
        for (int i = 0; i <= segs; ++i) {
            const float t = float(i) / float(segs);
            const glm::vec3 pt = pts[size_t(i)];
            glm::vec3 outward = pt.y > scalp.neckY ? ellipsoidNormal(pt) : glm::normalize(glm::vec3(pt.x, 0.0f, pt.z - c.z) + glm::vec3(0.0f, 0.0001f, 0.0f));
            glm::vec3 sideV = glm::cross(dirs[size_t(i)], outward);
            if (glm::length(sideV) < 1e-4f)
                sideV = glm::cross(dirs[size_t(i)], glm::vec3(0, 0, 1));
            sideV = glm::normalize(sideV);
            const glm::vec3 nn = glm::normalize(glm::cross(sideV, dirs[size_t(i)]) * (glm::dot(glm::cross(sideV, dirs[size_t(i)]), outward) < 0.0f ? -1.0f : 1.0f) + outward);
            const float half = 0.5f * w * (1.0f - 0.4f * t);
            const glm::vec3 col = tint * shade * (ao * (0.75f + 0.25f * t));
            for (int sgn = -1; sgn <= 1; sgn += 2) {
                Vertex vx;
                vx.position = pt + sideV * (half * float(sgn));
                vx.normal = nn;
                vx.color = glm::min(col, glm::vec3(1.0f));
                vx.material = float(Material::Strands);
                vx.uv = glm::vec2(sgn < 0 ? u0 : u1, t * 0.995f + 0.002f);
                vx.layer = float(layer);
                out.vertices.push_back(vx);
                out.bounds.include(vx.position);
            }
        }
        for (int i = 0; i < segs; ++i) {
            const uint32_t a0 = base + uint32_t(i) * 2, a1 = a0 + 1, b0 = a0 + 2, b1 = a0 + 3;
            // Both windings: seen from either side.
            out.indices.insert(out.indices.end(), {a0, b0, a1, a1, b0, b1, a0, a1, b0, a1, b1, b0});
        }
    }
    return out;
}

} // namespace sandbox
