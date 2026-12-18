#pragma once
// Convex pieces and how to cut them (the maths under pre-fractured buildings).
//
// Every piece of a breakable building is a convex polyhedron: a wall pier,
// a floor slab, a gable end, or one of the shards those are cut into. A
// convex piece is exactly what Jolt wants for a collision hull, and cutting
// one with a plane always leaves a convex piece, so the whole fracture is
// "clip by planes" and nothing else.
//
// Voronoi fracture: scatter seed points inside a piece; each shard is the
// part of the piece closer to its seed than to any other seed, i.e. the
// piece clipped by the bisecting plane between its seed and every other.
// Seeds sit on a jittered grid (not purely random) so there are no slivers,
// which jitter in a physics engine and look like shrapnel, not masonry.
//
// Pure maths: no Jolt, no renderer. Deterministic on every compiler.

#include <glm/vec3.hpp>
#include <cstdint>
#include <vector>

namespace sandbox::destruction {

struct Plane {
    glm::vec3 n{0.0f, 1.0f, 0.0f}; // outward unit normal
    float d = 0.0f;                 // dot(n, p) = d on the plane; inside is dot(n, p) < d
    int tag = 0;                    // which face of the original shape this is (>= 0), or a cut (< 0)
};

// A tag for a face made by a Voronoi cut toward seed `j` (so neighbours can be found).
inline int cutTag(int j) { return -(j + 2); }
inline int cutSeed(int tag) { return -tag - 2; }
inline bool isCut(int tag) { return tag < 0; }

struct Face {
    std::vector<glm::vec3> points; // counter-clockwise seen from outside
    glm::vec3 n{0.0f, 1.0f, 0.0f};
    int tag = 0;
    float area() const;
    glm::vec3 centre() const;
};

class ConvexCell {
public:
    std::vector<Face> faces;

    bool empty() const { return faces.size() < 4; }
    // Keeps the part with dot(n, p) <= d. The new face (if any) gets the plane's tag.
    void clip(const Plane& p, float epsilon = 1e-5f);

    float volume() const;
    glm::vec3 centroid() const; // centre of mass (uniform density)
    void bounds(glm::vec3& lo, glm::vec3& hi) const;
    // Every corner, without repeats (for a collision hull).
    std::vector<glm::vec3> corners(float mergeDistance = 1e-4f) const;
    // How far the furthest corner is from `p`.
    float radiusFrom(const glm::vec3& p) const;

    // An axis-aligned box; face tags 0..5 = -X, +X, -Y, +Y, -Z, +Z.
    static ConvexCell box(const glm::vec3& lo, const glm::vec3& hi);
    // The intersection of half-spaces (each plane's inside), started from a
    // box that must contain the result. Faces keep their plane's tag.
    static ConvexCell fromPlanes(const std::vector<Plane>& planes, const glm::vec3& lo, const glm::vec3& hi);
};

// Seed points for fracturing a box-shaped region: a grid of roughly
// `cellSize` cells (at least 1 per axis), each point jittered inside its
// cell by up to `jitter` (0..0.5) of the cell. `seed` makes it repeatable.
std::vector<glm::vec3> jitteredSeeds(const glm::vec3& lo, const glm::vec3& hi, const glm::vec3& cellSize, float jitter,
                                     uint64_t seed);

// Cuts `cell` into Voronoi shards around `seeds`. Result i belongs to seeds[i]
// (empty if that seed's region missed the cell). Cut faces carry cutTag(j),
// j being the neighbouring seed, so shards that touch can be bonded.
std::vector<ConvexCell> voronoiFracture(const ConvexCell& cell, const std::vector<glm::vec3>& seeds);

} // namespace sandbox::destruction
