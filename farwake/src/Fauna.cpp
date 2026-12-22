#include "Fauna.h"

#include "Sculpt.h"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace farwake {

using glm::vec3;

// Bones: 0 body, 1 chest, 2 neck, 3 head, 4 jaw, 5..7 tail, then per leg thigh, shin, foot; wings last (2 each side).
namespace {
constexpr int kTail = 5, kLegs = 8;
int wingBone(const Beast& b) { return kLegs + b.legs * 3; }

struct Rig {
    Sculpt s;
    std::vector<redline::SkinVertex> skin;
    void bind(size_t from, int a, int b = -1, float share = 0.0f)
    {
        for (size_t i = from; i < s.size(); ++i)
            set(i, a, b, share);
    }
    void set(size_t i, int a, int b, float share)
    {
        if (skin.size() <= i)
            skin.resize(i + 1);
        const uint8_t w = b < 0 ? 0 : uint8_t(clamp01(share) * 255.0f);
        skin[i].bone[0] = uint8_t(a);
        skin[i].bone[1] = uint8_t(b < 0 ? a : b);
        skin[i].weight[0] = uint8_t(255 - w);
        skin[i].weight[1] = w;
    }
};

std::vector<vec3> jointsOf(const Beast& b)
{
    // Facing -Z, standing on y = 0, sizes in metres.
    const float h = b.size;
    std::vector<vec3> j(size_t(wingBone(b) + 4));
    const float half = b.length * h * 0.5f, back = h * 1.02f;
    const bool upright = b.body == Body::Biped;
    j[0] = {0, back, upright ? 0 : half * 0.35f};
    j[1] = upright ? vec3(0, back + half * 0.9f, -half * 0.35f) : vec3(0, back + h * 0.06f, -half * 0.6f);
    j[2] = j[1] + vec3(0, h * 0.08f, -(upright ? 0.12f : 0.32f) * half);
    j[3] = j[2] + glm::normalize(vec3(0, b.neckUp, -1.0f + b.neckUp * 0.5f)) * b.neck * h;
    j[4] = j[3] + vec3(0, -b.head * h * 0.12f, -b.head * h * 0.15f);
    for (int i = 0; i < 3; ++i)
        j[size_t(kTail + i)] = j[0] + vec3(0, -0.04f * h * float(i), (upright ? 0.15f : 0.62f) * half + b.tail * h * float(i) / 3.0f);
    for (int l = 0; l < b.legs; ++l) {
        const float side = l % 2 ? 1.0f : -1.0f, row = b.legs <= 2 ? 0.5f : float(l / 2) / float(b.legs / 2 - 1);
        const float wide = b.body == Body::Crawler ? 0.55f : 0.72f;
        const vec3 hip(side * b.girth * h * wide, back - b.girth * h * 0.35f, b.legs <= 2 ? j[0].z : lerp(-half * 0.62f, half * 0.62f, row));
        const float splay = b.body == Body::Crawler ? 0.7f : 0.06f;
        const float bend = row > 0.5f || b.legs <= 2 ? 0.16f : -0.08f;
        j[size_t(kLegs + l * 3)] = hip;
        j[size_t(kLegs + l * 3 + 1)] = {hip.x + side * splay * h, b.body == Body::Crawler ? hip.y * 1.15f : hip.y * 0.52f, hip.z - bend * h};
        j[size_t(kLegs + l * 3 + 2)] = {hip.x + side * splay * h * 1.5f, h * 0.05f, hip.z + bend * h * 0.2f};
    }
    for (int s = 0; s < 2; ++s) {
        const float side = s ? 1.0f : -1.0f;
        j[size_t(wingBone(b) + s * 2)] = j[1] + vec3(side * b.girth * h * 0.6f, b.girth * h * 0.4f, 0);
        j[size_t(wingBone(b) + s * 2 + 1)] = j[1] + vec3(side * (b.girth * 0.6f + b.wing * 0.5f) * h, b.girth * h * 0.5f, 0);
    }
    return j;
}

redline::MeshData shape(const Beast& b, const Planet& p)
{
    Rig g;
    Rng r(hashOf(b.seed, 70));
    const std::vector<vec3>& j = b.joints;
    const float h = b.size, girth = b.girth * h;
    const float hue = r.range(-0.08f, 0.08f);
    const vec3 back = glm::clamp(glm::mix(p.hide, p.hide2, r.unit()) + vec3(hue, 0, -hue), vec3(0.06f), vec3(0.95f));
    const vec3 belly = glm::mix(back, vec3(0.9f, 0.86f, 0.78f), 0.55f);
    const int pattern = r.pick(4);
    const float glow = p.glow > 0.4f && r.chance(0.5f) ? p.glow * 0.4f : 0.0f;
    const Paint top{back, glow, pattern, r.range(0.15f, 0.8f)}, low{belly, 0, 0, 0.5f};
    const Paint dark{back * 0.45f, 0, 0, 0.5f}, bright{p.bloom, glow, 0, 0.5f}, eye{{0.02f, 0.02f, 0.03f}, 0, 0, 0.5f};
    auto along = [&](const std::vector<vec3>& path, const std::vector<float>& rad, const Paint& a, const Paint& c, int sides, auto&& weights) {
        const size_t from = g.s.size();
        g.s.tube(path, rad, a, c, sides);
        for (size_t i = from; i < g.s.size(); ++i)
            weights(i, g.s.data().vertices[i].position);
    };
    // The trunk, rump to chest to neck to head: one skin.
    {
        const vec3 rump = j[0] + glm::normalize(j[0] - j[1]) * girth * 1.0f, mid = (j[0] + j[1]) * 0.5f - vec3(0, girth * 0.08f, 0);
        const float neckThick = girth * r.range(0.4f, 0.62f), hd = b.head * h;
        const std::vector<vec3> path{rump, j[0] + (rump - j[0]) * 0.55f, j[0], mid, j[1], glm::mix(j[1], j[2], 0.8f), glm::mix(j[2], j[3], 0.35f), glm::mix(j[2], j[3], 0.8f), j[3]};
        const std::vector<float> rad{girth * 0.3f, girth * 0.78f, girth * 0.98f, girth * r.range(0.9f, 1.15f), girth * 0.95f, girth * 0.72f, neckThick, neckThick * 0.78f, hd * 0.42f};
        const size_t from = g.s.size();
        g.s.tube(path, rad, top, top, 16);
        for (size_t i = from; i < g.s.size(); ++i) {
            redline::Vertex& v = g.s.data().vertices[i];
            v.color = glm::mix(v.color, belly, smooth(-0.1f, -0.75f, v.normal.y));
            const float tb = clamp01(glm::dot(v.position - j[0], j[1] - j[0]) / glm::dot(j[1] - j[0], j[1] - j[0]));
            const float tn = glm::dot(v.position - j[2], j[3] - j[2]) / glm::dot(j[3] - j[2], j[3] - j[2]);
            if (i - from >= 9 * 16)
                g.set(i, i == g.s.size() - 1 ? 3 : 0, -1, 0);
            else if ((i - from) / 16 <= 4)
                g.set(i, 0, 1, tb);
            else if (tn < 0.6f)
                g.set(i, 1, 2, smooth(-0.3f, 0.35f, tn));
            else
                g.set(i, 2, 3, smooth(0.6f, 1.0f, tn));
        }
        // Head: skull, snout, jaw, eyes, whatever grows on it.
        size_t at = g.s.size();
        const float snout = r.range(0.5f, 1.3f), wide = r.range(0.75f, 1.15f);
        g.s.blob(j[3] + vec3(0, hd * 0.06f, -hd * 0.12f), vec3(hd * 0.44f * wide, hd * 0.42f, hd * 0.52f), top, low, 14, 10, 0.08f, uint32_t(b.seed));
        g.s.tube({j[3] - vec3(0, 0, hd * 0.2f), j[3] - vec3(0, hd * 0.06f, hd * (0.35f + 0.35f * snout)), j[3] - vec3(0, hd * 0.12f, hd * (0.4f + 0.62f * snout))}, {hd * 0.38f * wide, hd * 0.29f * wide, hd * 0.17f}, top, top, 12);
        const int eyes = r.chance(0.7f) ? 1 : 2;
        for (int e = 0; e < eyes; ++e)
            for (int s = -1; s <= 1; s += 2) {
                const vec3 q = j[3] + vec3(float(s) * hd * 0.36f * wide, hd * (0.2f + 0.13f * float(e)), -hd * (0.36f - 0.24f * float(e)));
                g.s.blob(q, vec3(hd * 0.1f), eye, eye, 8, 6, 0, 1);
                g.s.blob(q + vec3(float(s) * hd * 0.05f, hd * 0.035f, -hd * 0.06f), vec3(hd * 0.028f), {{0.9f, 0.9f, 0.9f}, 0.25f, 0, 0.5f}, {{0.9f, 0.9f, 0.9f}, 0.25f, 0, 0.5f}, 5, 4, 0, 1);
            }
        const int crown = r.pick(5);
        for (int s = -1; s <= 1; s += 2) {
            const float x = float(s) * hd * 0.24f;
            const vec3 root = j[3] + vec3(x, hd * 0.34f, hd * 0.08f);
            if (crown == 0) // horns
                g.s.tube({root, root + vec3(float(s) * 0.35f, 0.5f, 0.25f) * hd, root + vec3(float(s) * 0.45f, 1.1f, -0.1f) * hd, root + vec3(float(s) * 0.3f, 1.5f, -0.5f) * hd}, {hd * 0.12f, hd * 0.09f, hd * 0.05f, hd * 0.01f}, dark, {vec3(0.8f, 0.75f, 0.65f), 0, 0, 0.5f}, 7);
            else if (crown == 1) // stalks with lights
                {
                g.s.tube({root, root + vec3(float(s) * 0.2f, 0.7f, -0.1f) * hd, root + vec3(float(s) * 0.4f, 1.1f, -0.5f) * hd}, {hd * 0.05f, hd * 0.035f, hd * 0.03f}, top, bright, 6);
                g.s.blob(root + vec3(float(s) * 0.4f, 1.12f, -0.52f) * hd, vec3(hd * 0.09f), {p.bloom, 0.8f, 0, 0.5f}, {p.bloom, 0.8f, 0, 0.5f}, 8, 6, 0, 1);
            } else if (crown <= 3) // ears
                g.s.leaf(root, glm::normalize(vec3(float(s) * r.range(0.4f, 1.3f), 1.0f, 0.3f)), vec3(0, 0, -1), hd * r.range(0.5f, 1.3f), hd * r.range(0.25f, 0.55f), r.range(0.0f, 0.5f), top, bright, 3);
        }
        g.bind(at, 3);
        at = g.s.size();
        g.s.tube({j[4] + vec3(0, -hd * 0.1f, hd * 0.1f), j[4] - vec3(0, hd * 0.15f, hd * 0.22f * snout), j[4] - vec3(0, hd * 0.12f, hd * 0.55f * snout)}, {hd * 0.2f * wide, hd * 0.18f * wide, hd * 0.08f}, low, low, 9);
        g.bind(at, 4);
    }
    // Tail
    if (b.tail > 0.1f) {
        const vec3 end = j[7] + vec3(0, -0.03f, b.tail / 3.0f) * h;
        const float fat = girth * r.range(0.2f, 0.5f);
        along({j[0] + vec3(0, 0, girth * 0.4f), j[5], j[6], j[7], end}, {fat * 1.3f, fat, fat * 0.65f, fat * 0.4f, fat * 0.12f}, top, bright, 9, [&](size_t i, const vec3& q) {
            const float t = clamp01((q.z - j[5].z) / (end.z - j[5].z)) * 3.0f;
            const int k = std::min(int(t), 2);
            if (q.z < j[5].z)
                g.set(i, 0, kTail, 0.5f);
            else
                g.set(i, kTail + k, std::min(kTail + k + 1, kTail + 2), k < 2 ? t - float(k) : 0.0f);
        });
    }
    // Ridge or plates along the back
    if (r.chance(0.5f)) {
        const size_t at = g.s.size();
        const int n = 6 + r.pick(5);
        const float tall = girth * r.range(0.3f, 1.1f);
        for (int i = 0; i < n; ++i) {
            const float t = float(i) / float(n - 1);
            g.s.leaf(glm::mix(j[0], j[1], t) + vec3(0, girth * 0.85f, 0), glm::normalize(vec3(0, 1, 0.4f)), vec3(1, 0, 0), tall * (0.5f + std::sin(t * 3.1f) * 0.6f), girth * 0.55f, 0.1f, top, bright, 2);
        }
        for (size_t i = at; i < g.s.size(); ++i)
            g.set(i, 0, 1, clamp01((g.s.data().vertices[i].position.z - j[0].z) / (j[1].z - j[0].z)));
    }
    // Legs
    for (int l = 0; l < b.legs; ++l) {
        const int k = kLegs + l * 3;
        const vec3 a = j[size_t(k)], c = j[size_t(k + 1)], d = j[size_t(k + 2)];
        const float t = b.thick * h;
        along({a + vec3(0, t * 1.4f, 0), a, glm::mix(a, c, 0.5f), c, glm::mix(c, d, 0.5f), d}, {t * 1.4f, t * 1.9f, t * 1.4f, t * 0.95f, t * 0.72f, t * 0.68f}, top, dark, 10, [&](size_t i, const vec3& q) {
            const float below = clamp01((a.y - q.y) / std::max(a.y - d.y, 0.01f)), knee = clamp01((a.y - c.y) / std::max(a.y - d.y, 0.01f));
            if (b.body == Body::Crawler) {
                const float out = clamp01((std::abs(q.x) - std::abs(a.x)) / std::max(std::abs(d.x) - std::abs(a.x), 0.01f));
                g.set(i, k, k + 1, smooth(0.55f, 0.78f, out));
            } else
                g.set(i, k, k + 1, smooth(knee - 0.12f, knee + 0.12f, below));
        });
        const size_t at = g.s.size();
        g.s.blob(d + vec3(0, 0, -t * 0.5f), vec3(t * 1.0f, t * 0.62f, t * 1.5f), dark, dark, 9, 6, 0.1f, 2);
        g.bind(at, k + 2);
    }
    // Wings: two sheets of skin each side
    if (b.wing > 0.0f)
        for (int s = 0; s < 2; ++s) {
            const float side = s ? 1.0f : -1.0f;
            const int k = wingBone(b) + s * 2;
            const vec3 a = j[size_t(k)], c = j[size_t(k + 1)], tip = a + vec3(side * b.wing * h * 1.1f, 0, h * 0.25f);
            const float chord = b.wing * h * 0.42f;
            auto sheet = [&](const vec3& f0, const vec3& f1, const vec3& b1, const vec3& b0, int bone, int next) {
                const size_t at = g.s.size();
                for (int face = 0; face < 2; ++face) {
                    const vec3 n(0, face ? -1.0f : 1.0f, 0);
                    const uint32_t v0 = g.s.vertex(f0, n, top), v1 = g.s.vertex(f1, n, top), v2 = g.s.vertex(b1, n, bright), v3 = g.s.vertex(b0, n, bright);
                    if ((side > 0) != (face == 1)) {
                        g.s.triangle(v0, v3, v2);
                        g.s.triangle(v0, v2, v1);
                    } else {
                        g.s.triangle(v0, v2, v3);
                        g.s.triangle(v0, v1, v2);
                    }
                }
                for (size_t i = at; i < g.s.size(); ++i) {
                    const vec3& q = g.s.data().vertices[i].position;
                    g.set(i, bone, next, bone != next && std::abs(q.x - c.x) < 0.02f * h + 0.01f ? 1.0f : 0.0f);
                }
            };
            sheet(a + vec3(0, 0, -chord * 0.4f), c + vec3(0, 0, -chord * 0.55f), c + vec3(0, 0, chord * 0.7f), a + vec3(0, 0, chord * 0.9f), k, k + 1);
            sheet(c + vec3(0, 0, -chord * 0.55f), tip, tip + vec3(-side * chord * 0.2f, 0, chord * 0.25f), c + vec3(0, 0, chord * 0.7f), k + 1, k + 1);
            const size_t at = g.s.size();
            g.s.tube({a + vec3(0, 0, -chord * 0.4f), c + vec3(0, 0, -chord * 0.55f)}, {h * 0.05f, h * 0.035f}, top, top, 6);
            g.bind(at, k);
        }
    redline::MeshData m = g.s.finish();
    g.skin.resize(m.vertices.size());
    m.skin = std::move(g.skin);
    return m;
}

std::vector<Beast> beastsOf(const Planet& p, float hostility)
{
    std::vector<Beast> out;
    if (p.life < 0.05f)
        return out;
    Rng r(hashOf(p.seed, 700));
    const int n = 3 + r.pick(3) + (p.life > 0.6f ? 1 : 0);
    static const char* calm[] = {"animals/camel", "animals/bison", "animals/elephant", "animals/guanaco", "animals/elk_bugle", "animals/hippo", "animals/burro"};
    static const char* small[] = {"animals/raccoon", "animals/porcupine", "animals/squirrel", "animals/groundhog", "animals/lynx"};
    static const char* fierce[] = {"animals/tiger", "animals/lion", "animals/grizzly", "animals/alligator"};
    static const char* wings[] = {"birds/peafowl", "birds/crane", "birds/macaw", "birds/heron", "birds/eagle"};
    static const char* habits[] = {"Grazes at dawn and sleeps standing.", "Follows storms for the wet ground they leave.", "Hums to its young; you feel it more than hear it.",
                                   "Buries bright stones, then forgets them.", "Travels a hundred kilometres a season.", "Mates for life. Mourns for longer.", "Curious about ship lights."};
    for (int i = 0; i < n; ++i) {
        Beast b;
        b.seed = hashOf(p.seed, 701, i);
        Rng q(hashOf(b.seed, 1));
        b.name = makeName(b.seed, 1) + " " + makeName(hashOf(b.seed, 2), 1);
        b.body = i == 0 ? Body::Walker : (i == 1 ? Body::Flyer : Body(q.pick(5)));
        b.size = std::pow(q.unit(), 1.8f) * 2.6f + 0.35f;
        b.length = q.range(1.0f, 2.1f);
        b.girth = q.range(0.26f, 0.5f);
        b.neck = q.range(0.25f, 1.3f);
        b.neckUp = q.range(0.2f, 1.6f);
        b.head = q.range(0.3f, 0.55f) * (b.size > 1.6f ? 0.7f : 1.0f);
        b.tail = q.chance(0.8f) ? q.range(0.4f, 1.7f) : 0.0f;
        b.thick = q.range(0.06f, 0.11f);
        b.legs = q.chance(0.75f) ? 4 : 6;
        if (b.body == Body::Biped || b.body == Body::Hopper) {
            b.legs = 2;
            b.length = q.range(0.8f, 1.2f);
            b.tail = q.range(0.8f, 1.8f);
            b.thick *= 1.3f;
        } else if (b.body == Body::Crawler) {
            b.legs = 6 + 2 * q.pick(2);
            b.size *= 0.5f;
            b.neck = 0.25f;
            b.thick *= 0.8f;
        } else if (b.body == Body::Flyer) {
            b.legs = 2;
            b.size = q.range(0.3f, 1.1f);
            b.wing = q.range(1.8f, 3.4f);
            b.girth = q.range(0.2f, 0.3f);
            b.thick = 0.045f;
        }
        const float x = q.unit();
        b.temper = x < 0.2f * hostility && b.body != Body::Flyer ? Temper::Fierce : (x < 0.6f ? Temper::Calm : Temper::Shy);
        b.speed = 0.7f + std::sqrt(b.size) * 1.1f;
        b.health = 25.0f + b.size * b.size * 90.0f;
        b.bite = 7.0f + b.size * 9.0f;
        b.herd = b.temper == Temper::Fierce ? 1 + q.pick(2) : 2 + q.pick(b.size > 1.8f ? 3 : 7);
        b.voice = b.body == Body::Flyer ? wings[q.pick(5)] : (b.temper == Temper::Fierce ? fierce[q.pick(4)] : (b.size < 0.7f ? small[q.pick(5)] : calm[q.pick(7)]));
        b.voicePitch = q.range(0.65f, 1.35f);
        b.about = b.temper == Temper::Fierce ? "Territorial. Give it room, or a reason to leave." : habits[q.pick(7)];
        b.joints = jointsOf(b);
        b.mesh = std::make_shared<redline::Mesh>(shape(b, p));
        out.push_back(b);
    }
    return out;
}
} // namespace

Fauna::Fauna(const Globe& globe, const Universe& u) : m_globe(globe), m_rng(globe.planet().seed), m_hostility(u.hostility)
{
    m_kinds = beastsOf(globe.planet(), u.hostility);
}

void Fauna::populate(const glm::dvec3& around)
{
    const Planet& p = m_globe.planet();
    if (glm::distance(around, m_last) < 40.0)
        return;
    m_last = around;
    // Herds live in 220 m squares of the ground.
    const int level = int(std::round(std::log2(p.radius * kPi / 2.0 / 220.0)));
    const double side = double(1u << level);
    const glm::dmat3 a = axesFor(around, glm::dvec3(0, 0, 1));
    for (int x = -2; x <= 2; ++x)
        for (int y = -2; y <= 2; ++y) {
            double u, v;
            const int f = sphereToCube(glm::normalize(around + (a[0] * double(x) + a[2] * double(y)) * 170.0), u, v);
            const uint64_t key = hashOf(p.seed, 710, f, int64_t((u + 1) * 0.5 * side), int64_t((v + 1) * 0.5 * side));
            if (m_animals.size() > 70 || !m_herds.insert(key).second)
                continue;
            Rng r(key);
            if (!r.chance(0.34f * p.life + 0.08f))
                continue;
            const int kind = r.pick(int(m_kinds.size()));
            const Beast& b = m_kinds[size_t(kind)];
            const glm::dvec3 mid = cubeToSphere(f, (std::floor((u + 1) * 0.5 * side) + double(r.unit())) * 2 / side - 1, (std::floor((v + 1) * 0.5 * side) + double(r.unit())) * 2 / side - 1) * p.radius;
            const int n = 1 + r.pick(b.herd) + b.herd / 2;
            for (int i = 0; i < n; ++i) {
                Animal w;
                w.id = hashOf(key, i);
                w.kind = kind;
                const float spin = r.range(0, 6.28f);
                const glm::dvec3 q = mid + (a[0] * double(std::cos(spin)) + a[2] * double(std::sin(spin))) * double(r.range(0, 4.0f + b.size * 9.0f));
                const float h = m_globe.terrain().height(glm::normalize(q), &m_globe.edits());
                if (p.sea && h < 0.5f && b.body != Body::Flyer)
                    continue;
                w.at = glm::normalize(q) * (p.radius + double(h));
                w.up = glm::normalize(q);
                w.ahead = a[0] * double(std::cos(spin)) + a[2] * double(std::sin(spin));
                w.goal = w.at;
                w.scale = i > 1 && r.chance(0.3f) ? r.range(0.45f, 0.65f) : r.range(0.88f, 1.12f); // young ones
                w.health = b.health * w.scale;
                w.think = r.range(0, 5);
                w.call = r.range(3, 25);
                w.high = b.body == Body::Flyer ? r.range(9, 30) : 0;
                m_animals.push_back(w);
            }
        }
}

void Fauna::scare(const glm::dvec3& at, float radius)
{
    const glm::dvec3 c = at - m_globe.planet().center;
    for (Animal& a : m_animals)
        if (glm::distance(a.at, c) < radius && a.dead < 0) {
            a.alarm = std::max(a.alarm, 6.0f);
            a.goal = a.at + glm::normalize(a.at - c + glm::dvec3(0.01)) * 90.0;
            a.think = 5;
        }
}

void Fauna::hurt(size_t i, float damage, const glm::dvec3& from)
{
    Animal& a = m_animals[i];
    if (a.dead >= 0)
        return;
    a.health -= damage;
    a.alarm = 8;
    if (a.health <= 0)
        a.dead = 0;
    else if (m_kinds[size_t(a.kind)].temper != Temper::Fierce)
        scare(from, 60);
}

void Fauna::rockfall(const glm::dvec3& at, float radius, float damage)
{
    const glm::dvec3 c = at - m_globe.planet().center;
    for (size_t i = 0; i < m_animals.size(); ++i)
        if (const double d = glm::distance(m_animals[i].at + m_animals[i].up * double(m_animals[i].high), c); d < radius)
            hurt(i, damage * float(1.0 - d / radius), at);
}

FaunaEvents Fauna::update(float dt, const glm::dvec3& preyAt, bool onFoot, float night)
{
    FaunaEvents ev;
    if (m_kinds.empty())
        return ev;
    const Planet& p = m_globe.planet();
    const glm::dvec3 prey = preyAt - p.center;
    if (glm::length(prey) - p.radius < 2500)
        populate(prey);
    for (Animal& a : m_animals) {
        const Beast& b = m_kinds[size_t(a.kind)];
        a.up = glm::normalize(a.at);
        if (a.dead >= 0) {
            if (a.dead == 0)
                ev.killed.push_back(a.kind);
            a.dead += dt;
            a.high = std::max(0.0f, a.high - dt * 12.0f);
            a.pace = 0;
            continue;
        }
        const double away = glm::distance(a.at, prey);
        a.alarm = std::max(0.0f, a.alarm - dt);
        a.attack = std::max(0.0f, a.attack - dt);
        a.think -= dt;
        a.call -= dt * (a.alarm > 0 ? 3.0f : 1.0f);
        if (a.call < 0) {
            a.call = m_rng.range(9, 40);
            if (away < 180)
                ev.calls.push_back({a.kind, p.center + a.at + a.up * double(a.high)});
        }
        float want = 0;
        const bool hunting = b.temper == Temper::Fierce && onFoot && away < 26.0f + 14.0f * night + (a.alarm > 0 ? 60 : 0);
        if (hunting) {
            a.goal = prey;
            want = b.speed * 2.8f;
            if (away < b.size * b.length * 0.8f + 1.3f) {
                want = 0;
                if (a.attack <= 0) {
                    a.attack = 1.4f;
                    ev.bitten += b.bite;
                }
            }
        } else if (b.temper == Temper::Shy && onFoot && away < 16 && a.alarm <= 0) {
            a.alarm = 5;
            a.goal = a.at + glm::normalize(a.at - prey) * 60.0;
            a.think = 5;
        }
        if (!hunting) {
            if (a.think < 0) {
                a.think = m_rng.range(4, 14);
                const glm::dmat3 f = axesFor(a.up, a.ahead);
                const float spin = m_rng.range(-1.6f, 1.6f), far = m_rng.chance(0.45f * (1.0f - 0.6f * night)) || b.body == Body::Flyer ? m_rng.range(12, 60) : 0.0f;
                a.goal = a.at + (-f[2] * double(std::cos(spin)) + f[0] * double(std::sin(spin))) * double(far);
            }
            want = a.alarm > 0 ? b.speed * 3.0f : b.speed;
        }
        glm::dvec3 to = a.goal - a.at;
        to -= a.up * glm::dot(to, a.up);
        const double left = glm::length(to);
        if (left < 1.2 && !hunting)
            want = b.body == Body::Flyer ? b.speed * 2.5f : 0.0f;
        if (b.body == Body::Flyer)
            want = std::max(want, 5.0f);
        a.pace += std::clamp(want - a.pace, -dt * 6.0f, dt * 4.0f);
        if (left > 0.6) {
            const double turn = std::min(1.0, double(dt) * (a.alarm > 0 || hunting ? 5.0 : 1.8));
            a.ahead = glm::normalize(a.ahead + (to / left - a.ahead) * turn);
        }
        a.ahead = glm::normalize(a.ahead - a.up * glm::dot(a.ahead, a.up));
        if (a.pace > 0.02f) {
            const glm::dvec3 next = glm::normalize(a.at + a.ahead * double(a.pace * dt)) * p.radius;
            const float h = m_globe.terrain().height(glm::normalize(next), &m_globe.edits());
            if (p.sea && h < 0.3f && b.body != Body::Flyer) {
                a.goal = a.at - a.ahead * 25.0; // water: turn back
                a.think = 6;
                a.pace *= 0.5f;
            } else {
                const glm::dvec3 up = glm::normalize(next);
                const double now = glm::length(a.at), then = p.radius + double(b.body == Body::Flyer ? std::max(h, 0.0f) : h);
                a.at = up * (now + (then - now) * std::min(1.0, double(dt) * 12.0));
            }
        }
        a.stride += a.pace * dt / (b.size * a.scale * (b.body == Body::Hopper ? 2.6f : 1.5f));
        if (b.body == Body::Flyer)
            a.stride += dt * 0.55f;
    }
    std::erase_if(m_animals, [&](const Animal& a) { return a.dead > 45 || glm::distance(a.at, prey) > 700; });
    if (m_herds.size() > 400)
        m_herds.clear();
    return ev;
}

int Fauna::hit(const glm::dvec3& from, const glm::dvec3& dir, double reach, double* distance) const
{
    int best = -1;
    for (size_t i = 0; i < m_animals.size(); ++i) {
        const Animal& a = m_animals[i];
        const Beast& b = m_kinds[size_t(a.kind)];
        const double r = double(b.size * a.scale) * std::max(0.55, double(b.length) * 0.45);
        const glm::dvec3 c = m_globe.planet().center + a.at + a.up * (double(a.high) + double(b.size * a.scale) * (a.dead >= 0 ? 0.4 : 0.95));
        const glm::dvec3 o = c - from;
        const double t = glm::dot(o, dir);
        if (t < 0 || t - r > reach || glm::length(o - dir * t) > r)
            continue;
        reach = std::max(0.0, t - r * 0.6);
        best = int(i);
    }
    if (distance)
        *distance = reach;
    return best;
}

void Fauna::draw(const glm::dvec3& eye, const Frame& f, std::vector<redline::MeshInstance>& out, std::vector<glm::vec4>& bones) const
{
    const Planet& p = m_globe.planet();
    std::vector<glm::mat4> pose;
    for (const Animal& a : m_animals) {
        const Beast& b = m_kinds[size_t(a.kind)];
        const glm::dvec3 at = p.center + a.at + a.up * double(a.high);
        if (glm::distance(at, eye) > 500)
            continue;
        const std::vector<vec3>& j = b.joints;
        pose.assign(j.size(), glm::mat4(1.0f));
        const float w = a.stride * 6.2831853f, go = clamp01(a.pace / b.speed), run = clamp01(a.pace / b.speed - 1.0f);
        const float idle = a.stride * 0.3f + float(a.id & 63) + a.think * 0.4f;
        // Turn a bone about its joint, on top of its parent.
        auto joint = [&](int bone, int parent, const vec3& axis, float angle) {
            const vec3 o = j[size_t(bone)];
            pose[size_t(bone)] = (parent < 0 ? glm::mat4(1.0f) : pose[size_t(parent)]) * glm::translate(glm::mat4(1.0f), o) * glm::rotate(glm::mat4(1.0f), angle, axis) * glm::translate(glm::mat4(1.0f), -o);
        };
        const vec3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
        const float h = b.size;
        float bounce = std::sin(w * 2.0f) * 0.025f * go * h, roll = 0, pitch = std::sin(w * 2.0f + 1.0f) * (0.02f + 0.07f * run) * go;
        if (b.body == Body::Hopper)
            bounce = std::abs(std::sin(w * 0.5f)) * h * 0.7f * go, pitch = std::cos(w * 0.5f) * 0.25f * go;
        float dead = 0;
        if (a.dead >= 0) {
            dead = smooth(0.0f, 0.9f, a.dead);
            roll = dead * 1.45f;
            bounce = -dead * h * 0.55f;
        }
        const vec3 mid = j[0];
        pose[0] = glm::translate(glm::mat4(1.0f), vec3(0, bounce, 0)) * glm::translate(glm::mat4(1.0f), vec3(0, mid.y * (1 - dead), mid.z)) * glm::rotate(glm::mat4(1.0f), roll, Z) * glm::rotate(glm::mat4(1.0f), pitch, X) *
                  glm::translate(glm::mat4(1.0f), -vec3(0, mid.y * (1 - dead), mid.z));
        joint(1, 0, X, -pitch * 1.4f);
        // Head down to graze when it stands about; up when alarmed.
        const bool graze = a.alarm <= 0 && a.pace < 0.1f && b.temper != Temper::Fierce && b.body != Body::Flyer && (a.id + uint64_t(a.think * 0.25f)) % 3 != 0;
        const float down = graze ? 0.9f * smooth(0.2f, 1.0f, std::abs(std::sin(idle * 0.7f)) + 0.4f) : 0.0f;
        joint(2, 1, X, -down * 0.9f + std::sin(w * 2.0f + 2.0f) * 0.05f * go);
        joint(3, 2, X, down * 0.2f + (a.attack > 1.0f ? 0.5f : 0.0f) + std::sin(idle * 1.3f) * 0.05f);
        joint(4, 3, X, a.attack > 0.9f ? 0.6f : (graze ? 0.12f + 0.12f * std::sin(idle * 9.0f) : 0.03f));
        for (int i = 0; i < 3; ++i)
            joint(kTail + i, i ? kTail + i - 1 : 0, Y, std::sin(idle * 1.7f + w - float(i) * 0.8f) * 0.22f);
        for (int l = 0; l < b.legs; ++l) {
            const int k = kLegs + l * 3;
            const int row = l / 2, side = l % 2;
            float phase = w + (side ? 3.14159f : 0.0f) + float(row) * (run > 0.3f ? 2.2f : 1.5708f);
            if (b.body == Body::Hopper)
                phase = w * 0.5f;
            const float swing = std::sin(phase) * (0.42f + 0.3f * run) * go, lift = std::max(0.0f, std::cos(phase)) * (0.7f + 0.5f * run) * go;
            const float fore = b.legs > 2 && row == 0 ? -1.0f : 1.0f;
            if (b.body == Body::Flyer) {
                joint(k, 0, X, -1.0f);
                joint(k + 1, k, X, 0.8f);
            } else if (b.body == Body::Crawler) {
                joint(k, 0, Y, swing * (side ? -1.0f : 1.0f));
                joint(k + 1, k, Z, lift * 0.35f * (side ? 1.0f : -1.0f));
            } else {
                joint(k, 0, X, swing + dead * 0.4f * fore);
                joint(k + 1, k, X, -lift * fore - swing * 0.25f);
            }
            joint(k + 2, k + 1, X, b.body == Body::Crawler ? 0.0f : lift * fore * 0.5f - swing * 0.5f);
        }
        const float flap = b.body == Body::Flyer ? std::sin(w * 1.6f) * (0.55f - 0.3f * smooth(0.2f, 0.8f, std::sin(a.stride * 0.35f))) : -0.9f;
        for (int s = 0; s < 2; ++s) {
            const int k = wingBone(b) + s * 2;
            const float side = s ? 1.0f : -1.0f;
            joint(k, 1, Z, side * (flap * (1 - dead) - dead * 0.4f));
            joint(k + 1, k, Z, side * (b.body == Body::Flyer ? std::sin(w * 1.6f - 0.9f) * 0.45f * (1 - dead) : 1.4f));
        }
        redline::MeshInstance i;
        i.mesh = b.mesh.get();
        i.position = f.toLocal(at);
        i.bones = int32_t(bones.size() / 3);
        // The palette goes straight from the bind pose to where it is drawn.
        const glm::mat3 turn = f.rotToLocal(axesFor(a.up, a.ahead)) * a.scale;
        for (const glm::mat4& m : pose) {
            const glm::mat3 r = turn * glm::mat3(m);
            const vec3 t = turn * vec3(m[3]);
            for (int row = 0; row < 3; ++row)
                bones.push_back({r[0][row], r[1][row], r[2][row], t[row]});
        }
        const float reach = h * a.scale * (b.length + b.neck + b.tail + b.wing + 1.5f);
        i.bounds.include(i.position - vec3(reach));
        i.bounds.include(i.position + vec3(reach));
        out.push_back(i);
    }
}

} // namespace farwake
