#pragma once
// Building shapes: turned, bent and bevelled things with a finish on them.
#include "Core.h"

#include <redline/MeshBuilder.h>

#include <vector>

namespace deck {

// What something is finished in. layer >= 0: that texture, multiplied by colour.
struct Skin {
    glm::vec3 color{1.0f};
    redline::Material material = redline::Material::Plain;
    int layer = -1;
    float roughness = 0.25f; // bare metal only
};
inline Skin metal(glm::vec3 color, float roughness) { return {color, redline::Material::Metal, -1, roughness}; }
inline Skin glow(glm::vec3 color) { return {color, redline::Material::Emissive, -1}; }
inline Skin cloth(int layer, glm::vec3 color = glm::vec3(1.0f)) { return {color, redline::Material::Plain, layer}; }

namespace finish {
inline Skin brass() { return metal({0.88f, 0.68f, 0.36f}, 0.24f); }
inline Skin oldBrass() { return metal({0.74f, 0.55f, 0.29f}, 0.38f); }
inline Skin chrome() { return metal({0.86f, 0.87f, 0.88f}, 0.10f); }
inline Skin aluminium() { return metal({0.80f, 0.81f, 0.82f}, 0.34f); }
inline Skin gunmetal() { return metal({0.34f, 0.35f, 0.37f}, 0.42f); }
} // namespace finish

class Geo : public redline::MeshBuilder {
public:
    // One corner, its uv from the finish (metres, or the metal's roughness).
    uint32_t put(const glm::vec3& p, const glm::vec3& n, const Skin& s, glm::vec2 uv);
    // A flat four-cornered face, anticlockwise from the front, uv in metres.
    void face(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, const Skin& s);
    // The same with a picture on it: uv = (u0, v0, u1, v1); a is the picture's bottom left, then right, up.
    void picture(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, const Skin& s, const glm::vec4& uv);
    // A box with its edges taken off, so they catch the light.
    void block(const glm::vec3& lo, const glm::vec3& hi, float bevel, const Skin& s);
    // Turned on a lathe about a vertical axis: profile of (radius, height), bottom to top on the outside.
    void turned(const glm::vec3& base, const std::vector<glm::vec2>& profile, const Skin& s, int segments = 32, bool sharp = false);
    // A round bar bent through points. closed joins the ends.
    void bar(const std::vector<glm::vec3>& points, float radius, const Skin& s, int segments = 10, bool closed = false);
    // An upright rod.
    void rod(const glm::vec3& base, float radius, float height, const Skin& s, int segments = 16);
    // Flat, facing up (or down): a disc with a round picture's middle at uvMid.
    void disc(const glm::vec3& centre, float radius, const Skin& s, int segments = 32, glm::vec2 uvMid = glm::vec2(0.0f), float uvRadius = 0.0f,
              bool down = false);
    // An upright prism from an outline in (x, z), anticlockwise seen from above; top and sides.
    void slab(const std::vector<glm::vec2>& outline, float y0, float y1, const Skin& top, const Skin& side);
    // A cushion: a rounded, padded block.
    void cushion(const glm::vec3& centre, const glm::vec3& half, const Skin& s, float roundness = 4.0f);
};

// Rounded rectangle and stadium outlines, anticlockwise seen from above (x, z).
std::vector<glm::vec2> roundedOutline(glm::vec2 half, float radius, int perCorner = 8);

} // namespace deck
