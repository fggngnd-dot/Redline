#include "Flora.h"

#include "Sculpt.h"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace farwake {

const char* itemName(Item i)
{
    static const char* n[] = {"Iron", "Carbon", "Silica", "Copper", "Lumen", "Nectar", "Ice", "Voidglass", "Relic",
                              "Circuit", "Hull plate", "Jump cell", "Gulf core", "Veil key", "Blasting charge", "Medkit",
                              "Thruster", "Pulse engine", "Jump drive", "Gulf drive", "Veil drive", "Shield coil", "Ship cannon", "Deep scanner"};
    return n[int(i)];
}

namespace {
using glm::vec3;
vec3 around(float a, float y = 0.0f) { return {std::cos(a), y, std::sin(a)}; }
vec3 onBall(Rng& r)
{
    const float z = r.range(-1, 1), a = r.range(0, 6.2831853f), q = std::sqrt(1 - z * z);
    return {q * std::cos(a), z, q * std::sin(a)};
}

struct Colours {
    vec3 bark, leaf, leaf2, bloom, rock, soil;
    float glow;
    int rockLayer;
};

// `fine`: the near model; otherwise a plain stand-in for far off.
redline::MeshData model(const Species& s, const Colours& c, bool fine)
{
    Sculpt m;
    Rng r(hashOf(s.seed, 40));
    const float h = s.height;
    const Paint bark{c.bark, 0, 2, 0.3f}, barkTop{c.bark * 1.25f, 0, 2, 0.3f};
    const Paint leafLow{c.leaf * 0.62f, 0, 0, 0.5f}, leafTop{glm::mix(c.leaf, c.leaf2, 0.6f) * 1.15f, c.glow * 0.15f, 0, 0.5f};
    const Paint bloom{c.bloom, std::max(c.glow, 0.12f), 0, 0.5f};
    switch (s.growth) {
    case Growth::Tree: {
        const int style = r.pick(3); // round crowns, tiers, or spreading umbrellas
        const float bend = r.range(0.0f, 0.12f) * h, trunk = h * r.range(0.022f, 0.04f);
        std::vector<vec3> path;
        std::vector<float> rad;
        const int joints = fine ? 7 : 4;
        for (int i = 0; i < joints; ++i) {
            const float t = float(i) / float(joints - 1);
            path.push_back({std::sin(t * 2.6f) * bend, t * h * 0.8f - 0.4f, std::cos(t * 2.1f) * bend - bend});
            rad.push_back(trunk * (1.0f - 0.72f * t) * (i == 0 ? 1.7f : 1.0f));
        }
        m.tube(path, rad, bark, barkTop, fine ? 9 : 5, false);
        std::vector<glm::vec4> crowns; // xyz, size
        if (style == 0) {
            crowns.push_back({path.back(), h * 0.21f});
            const int n = 5 + r.pick(4);
            for (int i = 0; i < n; ++i)
                crowns.push_back({path[size_t(joints - 2)] + around(float(i) * 2.4f + r.unit(), r.range(-0.4f, 0.5f)) * h * r.range(0.16f, 0.27f), h * r.range(0.11f, 0.17f)});
        } else if (style == 1) {
            for (int i = 0; i < 5; ++i)
                crowns.push_back({vec3(path.back().x, h * (0.36f + 0.145f * float(i)), path.back().z * 0.7f), h * (0.25f - 0.042f * float(i))});
        } else {
            const int n = 5 + r.pick(3);
            for (int i = 0; i < n; ++i)
                crowns.push_back({path.back() + around(float(i) * 6.28f / float(n) + r.range(-0.3f, 0.3f), 0) * h * r.range(0.2f, 0.36f) + vec3(0, h * r.range(-0.03f, 0.08f), 0), h * r.range(0.13f, 0.19f)});
            crowns.push_back({path.back() + vec3(0, h * 0.08f, 0), h * 0.2f});
        }
        const float flat = style == 0 ? 0.8f : (style == 1 ? 0.45f : 0.34f);
        for (size_t k = 0; k < crowns.size(); ++k) {
            const vec3 at(crowns[k]);
            const float size = crowns[k].w;
            if (fine && style != 1) { // a branch out to it
                const vec3 from = path[size_t(joints - 3)];
                m.tube({from, glm::mix(from, at, 0.55f) - vec3(0, size * 0.25f, 0), at}, {trunk * 0.42f, trunk * 0.28f, trunk * 0.12f}, barkTop, barkTop, 5, false);
            }
            if (!fine) {
                m.blob(at, vec3(size, size * flat, size), leafTop, leafLow, 7, 5, 0.25f, uint32_t(s.seed + k));
                continue;
            }
            m.blob(at, vec3(size, size * flat, size) * 0.72f, {c.leaf * 0.5f, 0, 0, 0.5f}, {c.leaf * 0.3f, 0, 0, 0.5f}, 8, 5, 0.3f, uint32_t(s.seed + k)); // dark inside, so it reads as deep
            const int leaves = int(std::clamp(size * size * 34.0f, 70.0f, 190.0f));
            for (int i = 0; i < leaves; ++i) {
                const vec3 d = onBall(r);
                const vec3 p = at + d * vec3(size, size * flat, size) * r.range(0.68f, 1.0f);
                const vec3 go = glm::normalize(d * 0.6f + onBall(r) * 0.7f + vec3(0, 0.05f, 0));
                const float light = smooth(-0.8f, 0.9f, d.y) * 0.8f + r.range(0.0f, 0.2f);
                Paint a = leafLow, b = leafTop;
                a.color = glm::mix(leafLow.color, leafTop.color, light * 0.8f);
                b.color = glm::mix(leafLow.color, leafTop.color, light) * r.range(0.88f, 1.12f);
                if (i % 23 == 0)
                    a = b = bloom;
                m.leaf(p - go * size * 0.12f, go, glm::normalize(d + vec3(0, 0.6f, 0)), size * r.range(0.34f, 0.5f), size * r.range(0.3f, 0.44f), 0.5f, a, b, 2);
            }
        }
        break;
    }
    case Growth::Palm: {
        std::vector<vec3> path;
        std::vector<float> rad;
        const float lean = r.range(0.05f, 0.25f) * h;
        for (int i = 0; i < 6; ++i) {
            const float t = float(i) / 5.0f;
            path.push_back({lean * t * t, t * h * 0.85f - 0.3f, 0});
            rad.push_back(h * 0.026f * (1.25f - 0.6f * t));
        }
        m.tube(path, rad, bark, barkTop, fine ? 9 : 5, false);
        const int n = fine ? 13 : 8;
        for (int i = 0; i < n; ++i) {
            const float a = float(i) * 2.399f;
            const vec3 d = glm::normalize(around(a, r.range(0.25f, 1.1f)));
            m.leaf(path.back(), d, vec3(0, 1, 0), h * r.range(0.34f, 0.46f), h * r.range(0.07f, 0.11f), r.range(0.6f, 1.0f), leafLow, leafTop, fine ? 7 : 3);
        }
        if (fine)
            for (int i = 0; i < 5; ++i)
                m.blob(path.back() + around(float(i) * 1.26f, -0.6f) * h * 0.035f, vec3(h * 0.022f), bloom, bloom, 7, 5, 0, 1);
        break;
    }
    case Growth::Mushroom: {
        const int stalks = 1 + r.pick(3);
        const Paint stem{glm::mix(c.bloom, vec3(0.85f, 0.8f, 0.72f), 0.75f), 0, 3, 0.4f}, foot{stem.color * 0.6f, 0, 3, 0.4f};
        const Paint top{glm::mix(c.leaf2, c.bloom, r.unit()), c.glow * 0.25f, 1, r.range(0.2f, 0.8f)}, under{c.bloom, std::max(0.25f, c.glow), 0, 0.5f};
        for (int i = 0; i < stalks; ++i) {
            const float k = i == 0 ? 1.0f : r.range(0.35f, 0.65f), hh = h * k;
            const vec3 at = i == 0 ? vec3(0) : around(r.range(0, 6.28f)) * h * r.range(0.16f, 0.3f);
            const vec3 lean = around(r.range(0, 6.28f)) * hh * 0.1f;
            m.tube({at - vec3(0, 0.3f, 0), at + lean * 0.4f + vec3(0, hh * 0.45f, 0), at + lean + vec3(0, hh * 0.82f, 0)}, {hh * 0.075f, hh * 0.045f, hh * 0.055f}, foot, stem, fine ? 10 : 6, false);
            m.cap(at + lean + vec3(0, hh * 0.72f, 0), hh * r.range(0.32f, 0.5f), hh * r.range(0.18f, 0.32f), top, under, fine ? 22 : 9, 0.1f, uint32_t(s.seed + uint64_t(i)));
        }
        break;
    }
    case Growth::Bush: {
        const int n = fine ? 46 : 9;
        for (int i = 0; i < n; ++i) {
            const vec3 d = glm::normalize(around(float(i) * 2.399f, r.range(0.15f, 1.6f)));
            m.leaf(d * h * 0.1f - vec3(0, 0.08f, 0), d, vec3(0, 1, 0), h * r.range(0.6f, 1.0f), h * r.range(0.16f, 0.3f) * (fine ? 1.0f : 2.0f), r.range(0.2f, 0.7f), leafLow, i % 9 == 0 ? bloom : leafTop, fine ? 2 : 1);
        }
        break;
    }
    case Growth::Fern: {
        const int n = fine ? 11 : 6;
        for (int i = 0; i < n; ++i) {
            const vec3 d = glm::normalize(around(float(i) * 2.399f, r.range(0.6f, 1.6f)));
            m.leaf(vec3(0, -0.05f, 0), d, vec3(0, 1, 0), h * r.range(0.9f, 1.4f), h * r.range(0.1f, 0.2f), r.range(0.7f, 1.2f), leafLow, leafTop, fine ? 6 : 3);
        }
        break;
    }
    case Growth::Cactus: {
        const Paint skin{glm::mix(c.leaf, c.soil, 0.2f), 0, 2, 0.15f}, tip{c.leaf2, 0, 2, 0.15f};
        m.tube({{0, -0.3f, 0}, {0, h * 0.3f, 0}, {0, h * 0.7f, 0}, {0, h * 0.95f, 0}}, {h * 0.07f, h * 0.1f, h * 0.095f, h * 0.04f}, skin, tip, fine ? 12 : 6);
        const int arms = 1 + r.pick(4);
        for (int i = 0; i < arms; ++i) {
            const float y = h * r.range(0.3f, 0.6f), k = h * r.range(0.15f, 0.24f);
            const vec3 d = around(float(i) * 2.2f + r.unit());
            m.tube({vec3(0, y, 0), d * k + vec3(0, y, 0), d * k * 1.2f + vec3(0, y + h * 0.12f, 0), d * k * 1.2f + vec3(0, y + h * r.range(0.2f, 0.33f), 0)}, {h * 0.05f, h * 0.055f, h * 0.055f, h * 0.025f}, skin, tip, fine ? 10 : 5);
        }
        m.blob({0, h * 0.98f, 0}, vec3(h * 0.045f), bloom, bloom, 8, 5, 0.2f, 3);
        break;
    }
    case Growth::Tendril: {
        const int n = 3 + r.pick(4);
        for (int i = 0; i < n; ++i) {
            const float a = float(i) * 2.399f, k = h * r.range(0.6f, 1.0f), curl = r.range(2.0f, 5.0f);
            std::vector<vec3> path;
            std::vector<float> rad;
            const int joints = fine ? 14 : 6;
            for (int j = 0; j < joints; ++j) {
                const float t = float(j) / float(joints - 1);
                path.push_back(around(a + t * curl) * (0.12f + 0.3f * t * (1 - t * 0.7f)) * k + vec3(0, t * k - 0.2f, 0));
                rad.push_back(k * 0.035f * (1.05f - t * 0.85f));
            }
            m.tube(path, rad, {c.leaf * 0.7f, 0, 3, 0.4f}, {c.leaf2, c.glow * 0.3f, 3, 0.4f}, fine ? 8 : 4, false);
            m.blob(path.back(), vec3(k * 0.055f), bloom, bloom, fine ? 10 : 5, fine ? 7 : 4, 0.1f, 5);
        }
        break;
    }
    case Growth::Crystal: {
        const int n = fine ? 7 + r.pick(6) : 5;
        const Paint low{glm::mix(c.bloom, c.rock, 0.5f), c.glow * 0.2f, 0, 0.5f}, high{c.bloom, std::max(0.35f, c.glow), 0, 0.5f};
        for (int i = 0; i < n; ++i) {
            const float k = i == 0 ? 1.0f : r.range(0.25f, 0.7f);
            m.crystal(around(float(i) * 2.399f) * h * 0.08f * float(i > 0) - vec3(0, h * 0.06f, 0), glm::normalize(vec3(0, 1, 0) + around(float(i) * 2.399f) * (i ? r.range(0.25f, 0.9f) : 0.08f)), h * k * 1.05f, h * k * 0.11f, low, high);
        }
        break;
    }
    case Growth::Flower: {
        m.tube({{0, -0.1f, 0}, {h * 0.05f, h * 0.5f, 0}, {h * 0.02f, h * 0.85f, 0}}, {h * 0.02f, h * 0.016f, h * 0.014f}, leafLow, leafTop, 5, false);
        const int n = 6 + r.pick(6);
        for (int i = 0; i < n; ++i)
            m.leaf({h * 0.02f, h * 0.85f, 0}, glm::normalize(around(float(i) * 6.2832f / float(n), 0.55f)), vec3(0, 1, 0), h * 0.32f, h * 0.15f, 0.5f, {c.bloom * 0.7f, 0, 0, 0.5f}, bloom, fine ? 3 : 1);
        m.blob({h * 0.02f, h * 0.88f, 0}, vec3(h * 0.055f), {c.leaf2, 0.4f, 0, 0.5f}, {c.leaf2, 0.4f, 0, 0.5f}, 8, 5, 0, 1);
        for (int i = 0; i < 3; ++i)
            m.leaf({0, 0, 0}, glm::normalize(around(float(i) * 2.1f, 0.6f)), vec3(0, 1, 0), h * 0.4f, h * 0.12f, 0.6f, leafLow, leafTop, 2);
        break;
    }
    case Growth::Pod: { // the fuel plant: fat glowing sacs of nectar
        const Paint sac{glm::mix(c.bloom, vec3(1.0f, 0.75f, 0.2f), 0.6f), 0.8f, 3, 0.4f};
        for (int i = 0; i < 5; ++i) {
            const float a = float(i) * 1.257f, k = r.range(0.7f, 1.1f);
            const vec3 top = around(a) * h * 0.42f * k + vec3(0, h * 0.72f * k, 0);
            m.tube({vec3(0, -0.1f, 0), around(a) * h * 0.14f + vec3(0, h * 0.55f, 0), top + vec3(0, h * 0.1f, 0), top}, {h * 0.05f, h * 0.035f, h * 0.025f, h * 0.02f}, leafLow, leafTop, 6, false);
            m.blob(top - vec3(0, h * 0.1f, 0), vec3(h * 0.12f, h * 0.17f, h * 0.12f) * k, sac, sac, fine ? 14 : 7, fine ? 9 : 5, 0.06f, 9);
        }
        for (int i = 0; i < 6; ++i)
            m.leaf({0, 0, 0}, glm::normalize(around(float(i) * 1.05f, 0.35f)), vec3(0, 1, 0), h * 0.7f, h * 0.26f, 0.5f, leafLow, leafTop, 3);
        break;
    }
    case Growth::Grass: {
        const int n = fine ? 22 : 9;
        for (int i = 0; i < n; ++i) {
            const vec3 at = around(r.range(0, 6.28f)) * std::sqrt(r.unit()) * 0.55f;
            const vec3 d = glm::normalize(vec3(0, 1, 0) + around(r.range(0, 6.28f)) * r.range(0.1f, 0.6f));
            const float k = r.range(0.6f, 1.15f);
            m.leaf(at - vec3(0, 0.05f, 0), d, around(r.range(0, 6.28f)), h * k, h * (fine ? 0.075f : 0.15f), r.range(0.2f, 0.7f), {glm::mix(c.soil, c.leaf, 0.5f) * 0.7f, 0, 0, 0.5f}, {glm::mix(c.leaf, c.leaf2, r.range(0.2f, 0.8f)), 0, 0, 0.5f}, fine ? 2 : 1);
        }
        // Light grass as the ground is lit, or every blade flickers.
        for (redline::Vertex& v : m.data().vertices)
            v.normal = glm::normalize(v.normal * 0.35f + vec3(0, 1, 0));
        break;
    }
    case Growth::Boulder:
    case Growth::Pebble:
        m.material = redline::Material::PlanetGround;
        m.layer = float(c.rockLayer);
        m.boulder({0, h * 0.25f, 0}, vec3(h * r.range(0.6f, 0.9f), h * r.range(0.45f, 0.65f), h * r.range(0.6f, 0.9f)), c.rock, uint32_t(s.seed), fine && s.growth == Growth::Boulder ? 2 : 0);
        break;
    case Growth::Ore: {
        m.material = redline::Material::PlanetGround;
        m.layer = float(c.rockLayer);
        m.boulder({0, h * 0.2f, 0}, vec3(h * 0.7f, h * 0.5f, h * 0.7f), c.rock * 0.9f, uint32_t(s.seed), fine ? 2 : 0);
        m.material = redline::Material::Living;
        m.layer = -1;
        static const vec3 tint[] = {{0.72f, 0.36f, 0.22f}, {0.12f, 0.12f, 0.13f}, {0.85f, 0.88f, 0.92f}, {0.2f, 0.62f, 0.5f}, {1.0f, 0.55f, 0.15f}, {1, 0.8f, 0.2f}, {0.6f, 0.85f, 1.0f}, {0.6f, 0.2f, 1.0f}, {1, 1, 1}};
        const Paint p{tint[std::clamp(s.item, 0, 8)], s.item == int(Item::Lumen) ? 0.9f : (s.item == int(Item::Voidglass) ? 0.6f : 0.03f), 0, 0.5f};
        for (int i = 0; i < (fine ? 11 : 6); ++i) {
            const vec3 d = glm::normalize(onBall(r) * vec3(1, 0.5f, 1) + vec3(0, 0.5f, 0));
            m.crystal(vec3(0, h * 0.2f, 0) + d * vec3(0.5f, 0.32f, 0.5f) * h, d, h * r.range(0.25f, 0.5f), h * r.range(0.05f, 0.11f), {p.color * 0.6f, p.glow * 0.4f, 0, 0.5f}, p);
        }
        break;
    }
    }
    return m.finish();
}

std::string latin(uint64_t seed)
{
    static const char* tail[] = {"alis", "ensis", "ora", "ifera", "anthus", "ophyta", "ella", "ata"};
    std::string a = makeName(hashOf(seed, 1), 1), b = makeName(hashOf(seed, 2), 1);
    b[0] = char(b[0] + 32);
    return a + " " + b + tail[seed % 8];
}

std::vector<Species> kindsOf(const Planet& p, const LookLayers& layers)
{
    std::vector<Species> out;
    Rng r(hashOf(p.seed, 500));
    Colours c;
    c.bark = hsv(r.range(0.02f, 0.12f), r.range(0.2f, 0.45f), r.range(0.22f, 0.4f));
    c.leaf = p.leaf;
    c.leaf2 = p.leaf2;
    c.bloom = p.bloom;
    c.rock = p.rock;
    c.soil = p.soil;
    c.glow = p.glow;
    c.rockLayer = layers.rock[size_t(std::clamp(p.rockTexture, 0, 1))];
    auto add = [&](Growth g, float height, float solid, float per, float reach, Item item, int amount) -> Species& {
        Species s;
        s.growth = g;
        s.seed = hashOf(p.seed, 501, int64_t(out.size()));
        s.height = height;
        s.solid = solid;
        s.perHectare = per;
        s.reach = reach;
        s.item = int(item);
        s.amount = amount;
        s.name = latin(s.seed);
        out.push_back(s);
        return out.back();
    };
    const Biome b = Biome(p.biome);
    const float life = p.life;
    if (life > 0.02f) {
        const bool woods = b == Biome::Lush || b == Biome::Toxic || b == Biome::Ocean || b == Biome::Strange;
        const int big = b == Biome::Desert || b == Biome::Scorched ? 1 : 3;
        for (int i = 0; i < big; ++i) {
            Growth g = Growth::Tree;
            if (b == Biome::Fungal || (b == Biome::Toxic && i == 1) || (b == Biome::Strange && i == 1))
                g = i == 2 ? Growth::Tendril : Growth::Mushroom;
            else if (b == Biome::Crystal)
                g = i == 0 ? Growth::Crystal : (i == 1 ? Growth::Tendril : Growth::Tree);
            else if (b == Biome::Desert || b == Biome::Scorched)
                g = Growth::Cactus;
            else if (b == Biome::Ocean || (woods && r.chance(0.3f)))
                g = Growth::Palm;
            else if (b == Biome::Frozen)
                g = i == 2 ? Growth::Crystal : Growth::Tree;
            const float h = g == Growth::Cactus ? r.range(2.5f, 5.5f) : (g == Growth::Tendril ? r.range(4, 9) : (g == Growth::Crystal ? r.range(2, 7) : (g == Growth::Mushroom ? r.range(5, 15) : r.range(7, 20))));
            Species& s = add(g, h, h * (g == Growth::Crystal ? 0.12f : 0.035f) + 0.1f, life * r.range(10, 26) * (woods ? 1.5f : 0.7f), 900, g == Growth::Crystal ? Item::Silica : Item::Carbon, int(4 + h));
            const float mid = (float(i) + 0.5f) / float(big);
            s.wet = {std::max(0.0f, mid - 0.45f), std::min(1.0f, mid + 0.45f)};
            s.about = g == Growth::Crystal ? "Not alive in any way we know, yet it grows back." : (g == Growth::Mushroom ? "Its cap drips a sweet, faintly electric dew." : "Slow wood. The rings count years far longer than ours.");
        }
        add(woods ? Growth::Bush : (b == Biome::Fungal ? Growth::Mushroom : Growth::Fern), r.range(0.7f, 1.7f), 0, life * r.range(40, 90), 260, Item::Carbon, 3).about = "Low, springy growth. Small things sleep in it.";
        add(b == Biome::Desert ? Growth::Bush : (r.chance(0.5f) ? Growth::Fern : Growth::Tendril), r.range(0.8f, 1.8f), 0, life * r.range(25, 60), 260, Item::Carbon, 3).about = "Leans toward footsteps. Nobody knows why.";
        add(Growth::Flower, r.range(0.4f, 1.1f), 0, life * r.range(30, 90), 130, Item::Nectar, 1).about = "Opens at dusk. Its nectar burns blue.";
    }
    // Fuel grows, or lies about, on every world.
    if (life > 0.02f)
        add(Growth::Pod, r.range(1.1f, 1.8f), 0.25f, 1.6f + life * 2.0f, 420, Item::Nectar, 9).about = "Fat sacs of nectar. Refines straight into ship fuel.";
    auto stone = [&](Growth g, float h, float per, float reach, Item it, int n) -> Species& {
        Species& s = add(g, h, g == Growth::Pebble ? 0.0f : h * 0.55f, per, reach, it, n);
        s.plant = false;
        s.steepest = 0.7f;
        s.highest = 1e9f;
        s.name = g == Growth::Ore ? std::string(itemName(it)) + " deposit" : "Boulder";
        return s;
    };
    stone(Growth::Boulder, r.range(1.2f, 2.4f), r.range(5, 14), 500, Item::Silica, 6);
    stone(Growth::Boulder, r.range(2.6f, 6.0f), r.range(1.0f, 3.5f), 900, Item::Silica, 14);
    for (int i = 0; i < 4; ++i)
        stone(Growth::Ore, i == 3 ? 1.1f : 1.4f, i == 3 ? (life > 0.02f ? 1.2f : 3.0f) : 1.7f, 420, Item(p.minerals[size_t(i)]), i == 3 ? 10 : 14);
    if (life > 0.15f && b != Biome::Scorched) {
        Species& g = add(Growth::Grass, b == Biome::Desert ? 0.35f : r.range(0.35f, 0.85f), 0, (b == Biome::Lush ? 7500.0f : 3800.0f) * life, 85, Item::Carbon, 0);
        g.item = -1;
        g.wet = {b == Biome::Desert ? 0.6f : 0.25f, 1.0f};
        g.name = "Grass";
    }
    Species& pebble = stone(Growth::Pebble, 0.22f, 420, 60, Item::Silica, 0);
    pebble.item = -1;
    pebble.name = "Stone";
    for (Species& s : out) {
        s.near = std::make_shared<redline::Mesh>(model(s, c, true));
        s.far = std::make_shared<redline::Mesh>(model(s, c, false));
    }
    return out;
}
bool isSmall(const Species& s) { return s.growth == Growth::Grass || s.growth == Growth::Pebble; }
} // namespace

Flora::Flora(const Globe& globe, Workers& workers, const LookLayers& layers) : m_globe(globe), m_workers(workers)
{
    m_species = kindsOf(globe.planet(), layers);
    m_shared = std::make_shared<std::vector<Species>>(m_species);
    for (Species& s : *m_shared)
        s.near = s.far = nullptr; // meshes stay on the main thread
    const double edge = globe.planet().radius * kPi / 2.0;
    m_level[0] = int(std::round(std::log2(edge / 90.0)));
    m_level[1] = int(std::round(std::log2(edge / 22.0)));
}

std::vector<Spot> Flora::grow(const Terrain& t, const Edits& e, const std::vector<Species>& kinds, const PatchKey& k, bool small)
{
    std::vector<Spot> out;
    const Planet& p = t.planet();
    // Ground that was levelled or dug is kept clear.
    std::vector<std::pair<glm::dvec3, double>> clear;
    {
        const double wide = p.radius * kPi / double(1u << k.level);
        const glm::dvec3 middle = cubeToSphere(k.face, -1.0 + (k.x + 0.5) * 2.0 / double(1u << k.level), -1.0 + (k.y + 0.5) * 2.0 / double(1u << k.level)) * p.radius;
        for (const Edit& q : e.all())
            if (const glm::dvec3 at = glm::normalize(q.at) * p.radius; glm::distance(at, middle) < wide + double(q.radius) * 1.3)
                clear.push_back({at, double(q.radius) * (q.kind == Edit::Level ? 1.15 : 0.8) + (small ? 0.0 : 1.5)});
    }
    const double s = 2.0 / double(1u << k.level), cell = p.radius * kPi / 2.0 / double(1u << k.level);
    const float hectares = float(cell * cell / 10000.0);
    const glm::vec2 cl = t.climate(cubeToSphere(k.face, -1.0 + (k.x + 0.5) * s, -1.0 + (k.y + 0.5) * s));
    for (size_t i = 0; i < kinds.size(); ++i) {
        const Species& sp = kinds[i];
        if (isSmall(sp) != small)
            continue;
        Rng r(hashOf(p.seed, 600, int64_t(k.packed()), int64_t(i)));
        // Thick in some places, bare in others.
        const glm::dvec3 mid = cubeToSphere(k.face, -1.0 + (k.x + 0.5) * s, -1.0 + (k.y + 0.5) * s) * p.radius;
        float density = sp.perHectare * hectares;
        if (sp.plant)
            density *= std::clamp(0.25f + 1.5f * clamp01(0.5f + fbm(uint32_t(p.seed) + uint32_t(i) * 7u, mid / 420.0, 2)), 0.0f, 2.0f);
        if (sp.plant && (cl.x < sp.wet.x || cl.x > sp.wet.y))
            density *= 0.08f;
        const int count = int(density + r.unit());
        for (int n = 0; n < count; ++n) {
            const double u = -1.0 + (k.x + double(r.unit())) * s, v = -1.0 + (k.y + double(r.unit())) * s;
            const float spin = r.range(0, 6.2831853f), big = r.range(0.72f, 1.3f);
            const glm::dvec3 dir = cubeToSphere(k.face, u, v);
            if (std::any_of(clear.begin(), clear.end(), [&](const auto& c) { return glm::distance(c.first, dir * p.radius) < c.second; }))
                continue;
            const float h = t.height(dir, &e);
            if ((p.sea && h < (sp.plant ? 1.2f : -4.0f)) || h > sp.highest)
                continue;
            const glm::dvec3 up = t.normal(dir, &e, small ? 0.8 : 1.5);
            if (1.0 - glm::dot(up, dir) > sp.steepest * 0.6f)
                continue;
            if (sp.plant && e.scorch(dir * p.radius) > 0.25f)
                continue;
            Spot q;
            q.id = hashOf(p.seed, 601, int64_t(k.packed()), int64_t(i), n);
            q.species = int(i);
            q.at = dir * (p.radius + double(h));
            const glm::dmat3 a = axesFor(small || !sp.plant ? up : glm::normalize(dir * 0.85 + up * 0.15), glm::dvec3(0.31, 0.7, 0.64));
            q.axes = a * glm::dmat3(glm::rotate(glm::dmat4(1.0), double(spin), glm::dvec3(0, 1, 0)));
            q.scale = big;
            out.push_back(q);
        }
    }
    return out;
}

void Flora::want(int layer, const glm::dvec3& eye)
{
    const double R = m_globe.planet().radius, cell = R * kPi / 2.0 / double(1u << m_level[layer]);
    if (glm::distance(eye, m_asked[layer]) < cell * 0.4)
        return;
    m_asked[layer] = eye;
    const glm::dmat3 a = axesFor(eye, glm::dvec3(0, 0, 1));
    const int n = int(m_reach[layer] / (cell * 0.6)) + 1;
    for (int x = -n; x <= n; ++x)
        for (int y = -n; y <= n; ++y) {
            const glm::dvec3 off = (a[0] * double(x) + a[2] * double(y)) * (cell * 0.6);
            if (glm::length(off) > m_reach[layer] + cell)
                continue;
            double u, v;
            const int f = sphereToCube(glm::normalize(glm::normalize(eye) * R + off), u, v);
            const double side = double(1u << m_level[layer]);
            const PatchKey k{f, m_level[layer], uint32_t(std::clamp((u + 1) * 0.5 * side, 0.0, side - 1)), uint32_t(std::clamp((v + 1) * 0.5 * side, 0.0, side - 1))};
            const auto [it, fresh] = m_cells[layer].try_emplace(k.packed());
            it->second.used = m_frame;
            if (!fresh)
                continue;
            it->second.center = cubeToSphere(f, -1 + (k.x + 0.5) * 2 / side, -1 + (k.y + 0.5) * 2 / side) * R;
            ++m_waiting;
            m_workers.run([t = std::make_shared<Terrain>(m_globe.terrain()), e = std::make_shared<Edits>(m_globe.edits()), kinds = m_shared, k, layer, inbox = m_inbox, version = m_version] {
                std::vector<Spot> s = grow(*t, *e, *kinds, k, layer == 1);
                std::lock_guard lock(inbox->mutex);
                inbox->done.emplace_back(version, layer, k.packed(), std::move(s));
            });
        }
}

void Flora::forget()
{
    ++m_version;
    m_waiting = 0;
    for (int l = 0; l < 2; ++l) {
        m_asked[l] = glm::dvec3(1e18);
        for (auto it = m_cells[l].begin(); it != m_cells[l].end();)
            it = it->second.ready ? std::next(it) : m_cells[l].erase(it);
    }
}

void Flora::draw(const glm::dvec3& eyeAt, const Frame& f, const glm::vec3& ahead, float cosView, const glm::vec2& wind, const std::unordered_set<uint64_t>& gone, std::vector<redline::MeshInstance>& out)
{
    ++m_frame;
    {
        std::lock_guard lock(m_inbox->mutex);
        for (auto& [version, layer, key, spots] : m_inbox->done) {
            if (version != m_version)
                continue;
            --m_waiting;
            if (const auto it = m_cells[layer].find(key); it != m_cells[layer].end()) {
                it->second.spots = std::move(spots);
                it->second.ready = true;
            }
        }
        m_inbox->done.clear();
    }
    const Planet& p = m_globe.planet();
    const glm::dvec3 eye = eyeAt - p.center;
    const double high = glm::length(eye) - p.radius;
    if (high > 6000)
        return;
    const glm::dvec3 up = glm::normalize(eye);
    const glm::dvec3 look = f.dirToWorld(ahead);
    for (int l = 0; l < 2; ++l) {
        const double ground = double(m_globe.terrain().height(up));
        if (high - ground > m_reach[l])
            continue;
        want(l, eye);
        for (auto it = m_cells[l].begin(); it != m_cells[l].end();) {
            Cell& c = it->second;
            const double away = glm::distance(c.center + up * (glm::length(eye) - p.radius), eye);
            if (away > m_reach[l] * 1.5 + 100) {
                if (c.ready)
                    it = m_cells[l].erase(it);
                else
                    ++it;
                continue;
            }
            ++it;
            for (const Spot& s : c.spots) {
                const Species& sp = m_species[size_t(s.species)];
                const glm::dvec3 off = s.at - eye;
                const float d = float(glm::length(off));
                // Out of sight, unless it is near enough for its shadow to be seen.
                if (d > (isSmall(sp) ? 4.0f : 30.0f + sp.height * 6.0f) && float(glm::dot(off, look)) < cosView * d - sp.height * s.scale)
                    continue;
                // Drop out a few at a time toward the edge.
                const float edge = sp.reach * (0.7f + 0.3f * float((s.id >> 20) & 255) / 255.0f);
                if (d > edge || (!gone.empty() && gone.count(s.id)))
                    continue;
                const float swap = isSmall(sp) ? 26.0f : 55.0f + sp.height * 9.0f;
                redline::MeshInstance i;
                i.rotation = f.rotToLocal(s.axes) * s.scale * std::min(1.0f, (edge - d) / (edge * 0.12f) + 0.15f);
                i.position = f.toLocal(p.center + s.at);
                if (sp.plant) {
                    const bool tree = sp.growth == Growth::Tree || sp.growth == Growth::Palm;
                    i.params = glm::vec4(wind, 0.0f, 1024.0f + (tree ? 2048.0f : 0.0f));
                }
                // The two models share the distance round the swap, dithered.
                const float t = (d - swap) / (swap * 0.16f);
                if (t < 1.0f) {
                    i.mesh = sp.near.get();
                    i.shadowMesh = sp.far.get();
                    i.fade = t > 0.0f ? -t : 0.0f;
                    out.push_back(i);
                }
                if (t > 0.0f) {
                    i.mesh = sp.far.get();
                    i.shadowMesh = nullptr;
                    i.fade = t < 1.0f ? t : 0.0f;
                    out.push_back(i);
                }
            }
        }
    }
}

std::vector<Spot> Flora::near(const glm::dvec3& at, double radius, const std::unordered_set<uint64_t>& gone) const
{
    std::vector<Spot> out;
    const glm::dvec3 p = at - m_globe.planet().center;
    for (const auto& [k, c] : m_cells[0])
        if (glm::distance(c.center, glm::normalize(p) * m_globe.planet().radius) < radius + 140)
            for (const Spot& s : c.spots)
                if (glm::distance(s.at, p) < radius && !gone.count(s.id))
                    out.push_back(s);
    return out;
}

} // namespace farwake
