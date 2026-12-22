#pragma once
// Shapes for things that grow or were built by hand: bent tubes, lumpy blobs,
// leaves, crystals and boulders, all from numbers.
#include "Core.h"

#include <redline/MeshBuilder.h>

namespace farwake {

struct Paint {
    glm::vec3 color{1.0f}; // sRGB
    float glow = 0.0f;
    int pattern = 0;       // Material::Living: 0 plain, 1 spots, 2 stripes, 3 veins
    float patternScale = 0.5f;
};

class Sculpt {
public:
    redline::Material material = redline::Material::Living;
    float layer = -1.0f;
    redline::MeshData& data() { return m_data; }
    size_t size() const { return m_data.vertices.size(); }

    uint32_t vertex(const glm::vec3& p, const glm::vec3& n, const Paint& c);
    void triangle(uint32_t a, uint32_t b, uint32_t c) { m_data.indices.insert(m_data.indices.end(), {a, b, c}); }
    // A tube along points; radius and paint at each.
    void tube(const std::vector<glm::vec3>& path, const std::vector<float>& radius, const Paint& from, const Paint& to, int sides, bool caps = true);
    // A rounded lump; bumps: how uneven (share of its size).
    void blob(const glm::vec3& at, const glm::vec3& radii, const Paint& top, const Paint& bottom, int sides, int rings, float bumps, uint32_t seed);
    // A mushroom cap or umbrella: a dome with a rim turned under.
    void cap(const glm::vec3& at, float radius, float height, const Paint& top, const Paint& under, int sides, float wobble, uint32_t seed);
    // One leaf, both sides: from base, along dir, drooping by `droop` of its length.
    void leaf(const glm::vec3& base, const glm::vec3& dir, const glm::vec3& up, float length, float width, float droop, const Paint& stem, const Paint& tip, int parts);
    // A pointed six-sided crystal.
    void crystal(const glm::vec3& base, const glm::vec3& dir, float length, float radius, const Paint& foot, const Paint& point);
    // A boulder: flat faces cut from a ball. (Give it Material::PlanetGround.)
    void boulder(const glm::vec3& at, const glm::vec3& radii, const glm::vec3& color, uint32_t seed, int detail);
    redline::MeshData finish(); // works out the bounds

private:
    redline::MeshData m_data;
};

} // namespace farwake
