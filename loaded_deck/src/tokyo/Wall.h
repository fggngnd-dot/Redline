#pragma once
// Shared by the building and street builders: a wall as a frame of reference,
// and the flat pieces that go on it.
#include "../Geo.h"
#include "City.h"

namespace deck::tokyo {

// The engine's lit rooms behind glass (Material::Window), by what is inside.
enum class Room { Flat, Office, Shop, Warehouse, Hotel, Loft };

struct Frame { // u along the wall to the right seen from outside, v up, d out
    glm::vec3 o{0.0f}, t{1, 0, 0}, n{0, 0, 1};
    float length = 0.0f;
    glm::vec3 at(float u, float v, float d) const { return o + t * u + glm::vec3(0, v, 0) + n * d; }
    static Frame between(glm::vec2 a, glm::vec2 b);
};
Frame wallOf(const Lot& l, size_t i);

inline Skin tex(int layer, glm::vec3 c = glm::vec3(1.0f)) { return {c, redline::Material::Plain, layer}; }
inline Skin paint(glm::vec3 c) { return {c, redline::Material::Plain, -1}; }

class Builder : public Geo {
public:
    void rect(const Frame& f, float u0, float u1, float v0, float v1, float d, const Skin& s);
    // A bar on the wall: front, ends, top and underside.
    void bar3(const Frame& f, float u0, float u1, float v0, float v1, float d0, float d1, const Skin& s);
    // Four corners anticlockwise from the front, uv 0..w by 0..h metres.
    void quad4(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, const glm::vec3& n, const Skin& s, float w, float h);
    // An opening set back `deep` in the wall: its four reveals.
    void reveal(const Frame& f, float u0, float u1, float v0, float v1, float deep, const Skin& s);
    void glass(const Frame& f, float u0, float u1, float v0, float v1, float d, Room room, float seed);
    void sash(const Frame& f, float u0, float u1, float v0, float v1, float d, int lights, const Skin& s);
    // Any simple outline (clockwise in x, z), flat, facing up.
    void roof(const std::vector<glm::vec2>& pts, float y, const Skin& s);
};

void buildLot(Builder& g, const Lot& l, int lod);
void buildSolid(Builder& g, const Lot& l); // for collision
void buildGround(Builder& g, const City& city, const City::Cell& c, int lod);
void buildPosts(Builder& g, const City& city, const City::Cell& c, int lod);
void buildRaised(Builder& g, const City& city, const City::Cell& c, int lod);

} // namespace deck::tokyo
