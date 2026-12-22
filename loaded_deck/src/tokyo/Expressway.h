#pragma once
// The stretch of expressway between Hamazaki and Shiba: built, paved, painted,
// and not yet open. In fact it opened on 1 October 1964, a week after this
// night, so on the 24th it stood there finished with nobody on it. The
// contractors' slip road at Shiba is the way up.
//
// This takes those decks over from the street builder (which draws a raised
// road to be looked at from below) and makes them something to drive on.
#include "City.h"

#include <redline/Renderer.h>
#include <redline/physics/PhysicsWorld.h>

#include <memory>

namespace deck::tokyo {

class Builder;

// A line to drive along, in the ground plan.
struct Way {
    std::vector<glm::vec2> points;
    std::vector<float> along; // metres at each point
    void add(glm::vec2 p);
    float length() const { return along.empty() ? 0.0f : along.back(); }
    glm::vec2 at(float s, glm::vec2* dir = nullptr) const; // past the ends: straight on
    float nearest(glm::vec2 p, float* off = nullptr) const; // metres along; off: how far to its right
};

class Expressway {
public:
    explicit Expressway(City& city); // before any CityView
    void upload(redline::physics::PhysicsWorld& physics); // once the textures are in
    void solid(redline::physics::PhysicsWorld& physics) const; // only what you can run into (upload does it too)
    void draw(const glm::vec3& eye, float seconds, float nightLights, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights) const;

    const Way& out() const { return m_out; }   // Shiba to the north end, on the left-hand deck
    const Way& back() const { return m_back; } // and home on the other one
    float merge() const { return m_mergeTo; }  // where the slip road has become the deck, along out()
    // The turn at the north end: round the last of the barrier, from one deck to the other.
    float turn() const { return m_turn; }      // along out(), where the barrier stops
    const Way& slip() const { return m_slip; } // from the street up; its height:
    float slipHeight(float s) const;
    glm::vec2 foot() const { return m_slip.points.front(); }
    bool on(const glm::vec3& p) const; // up there

    static constexpr float kHalf = 4.15f; // half a deck, edge to edge
    static constexpr float kClear = 3.80f; // and between its parapets

private:
    struct Deck {
        Way way;
        bool route = false;
    };
    struct Lamp {
        glm::vec3 at, toRoad;
        bool lit;
    };
    struct Chunk {
        glm::vec3 middle{0.0f};
        std::unique_ptr<redline::Mesh> near, far;
    };
    void ribbon(const Deck& d, bool solid, bool fine, std::map<std::pair<int, int>, Builder>& into) const;
    void slipRoad(bool solid, bool fine, std::map<std::pair<int, int>, Builder>& into) const;
    void furniture(std::map<std::pair<int, int>, Builder>& into) const;
    bool gapAt(const Deck& d, float s, float side) const; // no parapet on this side here

    const City& m_city;
    std::vector<Deck> m_decks; // out, back, then the branches nobody can reach
    Way m_out, m_back, m_slip;
    float m_mergeFrom = 0.0f, m_mergeTo = 0.0f, m_turn = 0.0f, m_cross = 0.0f;
    std::vector<Lamp> m_lamps;
    std::vector<glm::vec3> m_fires;
    std::vector<Chunk> m_chunks;
};

} // namespace deck::tokyo
