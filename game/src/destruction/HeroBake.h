#pragma once
// A hero collapse, baked: the pieces a landmark structure breaks into and how
// each one moves, frame by frame, from the moment it gives way until the
// last piece comes to rest. Made offline by tools/bake/BakeHeroes.cpp (the
// same Jolt and Voronoi code as the live destruction, with no budget: many
// more pieces, a small time step, a "director" that breaks the structure the
// way real ones fail) and played back in the game as an animation, the way
// big set-piece collapses are done in open-world games: the look of a full
// simulation for the cost of moving a few hundred meshes.
//
// File (assets/collapses/<name>.hero, little-endian):
//   "RHB1", u32 version, f32 fps, u32 frames, u32 pieces, u32 events,
//   pieces: u8 material, u8 r g b, f32 mass, u16 faces, faces: u8 n, n x vec3 (local, about the piece's centre),
//   tracks: per piece u32 keys, keys x (vec3 position, i16 x4 rotation), the last key held,
//   events: f32 time, u8 kind, vec3 at, f32 size.

#include "destruction/Convex.h"
#include "destruction/Structure.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <vector>

namespace sandbox::destruction {

struct HeroPiece {
    std::vector<Face> faces; // about the piece's centre (its rest position is its first key)
    glm::vec3 colour{0.7f};
    StructMat mat = StructMat::Concrete;
    float mass = 1000.0f;   // kg
    float radius() const;   // farthest corner from its centre
};

struct HeroKey {
    glm::vec3 position{0.0f};
    glm::quat rotation{1, 0, 0, 0};
};

struct HeroBakeEvent {
    enum class Kind : uint8_t { Crack, Groan, Land, Collapse, Splash };
    float time = 0.0f;
    Kind kind = Kind::Land;
    glm::vec3 at{0.0f};
    float size = 1.0f; // kg for Land, metres across for Collapse/Splash
};

struct HeroBake {
    float fps = 20.0f;
    int frames = 0;
    std::vector<HeroPiece> pieces;
    std::vector<std::vector<HeroKey>> tracks; // per piece, from frame 0; shorter = at rest after its last key
    std::vector<HeroBakeEvent> events;        // by time

    float duration() const { return frames > 0 ? float(frames - 1) / fps : 0.0f; }
    // A piece's pose `t` seconds in (blended between keys; held after its last).
    HeroKey sample(size_t piece, float t) const;
    // Has this piece stopped moving by `t`?
    bool resting(size_t piece, float t) const;

    bool write(const std::string& path) const;
    bool read(const std::string& path);
};

} // namespace sandbox::destruction
