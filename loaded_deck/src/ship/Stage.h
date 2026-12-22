#pragma once
// Draws things given in the ship's own frame into the world, where she rolls.
// Aboard, floors stay level under your feet and the horizon does the moving.
#include "../Kit.h"

#include <redline/Renderer.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <vector>

namespace deck {

struct Stage {
    glm::mat3 turn{1.0f}; // ship frame -> world
    glm::vec3 at{0.0f};   // where the ship's origin is
    std::vector<redline::MeshInstance>* out = nullptr;
    std::vector<redline::LocalLight>* lights = nullptr;
    std::vector<glm::vec4>* bones = nullptr; // Renderer::bonePalette, for people

    glm::vec3 world(const glm::vec3& p) const { return turn * p + at; }
    void put(const redline::Mesh* mesh, const glm::vec3& p, const glm::mat3& r = glm::mat3(1.0f), const glm::vec4& params = glm::vec4(0.0f)) const
    {
        if (!mesh)
            return;
        redline::MeshInstance i;
        i.mesh = mesh;
        i.rotation = turn * r;
        i.position = world(p);
        i.params = params;
        out->push_back(i);
    }
    void lamp(const glm::vec3& p, const glm::vec3& color, float radius) const
    {
        redline::LocalLight l;
        l.position = world(p);
        l.color = color;
        l.radius = radius;
        lights->push_back(l);
    }
    // outer and inner are half angles, radians.
    void spot(const glm::vec3& p, const glm::vec3& dir, const glm::vec3& color, float radius, float outer, float inner) const
    {
        redline::LocalLight l;
        l.position = world(p);
        l.color = color;
        l.radius = radius;
        l.direction = turn * glm::normalize(dir);
        l.cosOuter = glm::cos(outer);
        l.cosInner = glm::cos(inner);
        lights->push_back(l);
    }
    void strip(const glm::vec3& a, const glm::vec3& b, const glm::vec3& color, float radius) const
    {
        redline::LocalLight l;
        l.position = world((a + b) * 0.5f);
        l.lineHalf = turn * ((b - a) * 0.5f);
        l.color = color;
        l.radius = radius;
        lights->push_back(l);
    }
};

// A piece of the kit with its lamps and panes.
inline void putKit(const Stage& s, const Kit& kit, const std::string& name, const glm::vec3& p, const glm::mat3& r = glm::mat3(1.0f))
{
    for (const Kit::Piece& k : kit.whole(name))
        s.put(k.mesh, p, r, {0, 0, 0, k.glass ? 32.0f : 0.0f});
}

// Turns a thing's front (its +z) toward (sin a, cos a).
inline glm::mat3 yawed(float a) { return glm::mat3(glm::rotate(glm::mat4(1.0f), a, glm::vec3(0, 1, 0))); }

} // namespace deck
