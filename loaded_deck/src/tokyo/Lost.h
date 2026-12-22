#pragma once
// What people dropped running from the storm. It lies near the street lamps
// till somebody picks it up. The pawnbroker lends on it and asks your name; what
// has an owner's name in it he won't touch, but a police box will, and there's
// a finder's reward. docs/ROOM.md.
#include "City.h"

#include <redline/Renderer.h>

#include <memory>
#include <string>
#include <vector>

namespace deck {
struct Night;
}

namespace deck::tokyo {

class Lost {
public:
    struct Kind {
        const char *name, *shortly;
        int worth;  // dollars: what he lends, or what the finder gets
        bool named; // somebody's name is in it
        const char *found, *said; // when you pick it up; when you part with it
    };
    static const std::vector<Kind>& kinds();
    struct Thing {
        int kind = 0;
        glm::vec2 at{0.0f};
        float yaw = 0.0f, from = 18.0f; // the hour it's dropped
        bool gone = false;
    };
    static constexpr size_t kHands = 3;    // what you can carry
    static constexpr float kSpotted = 90.0f; // from this near it's on your compass

    Lost(const City& city, uint64_t seed); // after the streets are furnished
    void build();                          // once the textures are in

    // Something at your feet, or a police box with something to hand in.
    bool use(const glm::vec3& feet, float hour, bool go, Night& night, std::string& hint);
    // At the pawnbroker's door. False once there's nothing more he wants to see.
    bool pawn(bool go, Night& night, std::string& hint);
    void drop() { m_carried.clear(); } // into the harbour with you
    bool named() const; // carrying something a police box would want
    glm::vec2 box(const glm::vec3& feet) const; // the nearest
    std::string line() const;          // for the corner of the screen

    void carry(int kind) { m_carried.push_back(kind); } // for tests
    void allNow() // for pictures
    {
        for (Thing& t : m_things)
            t.from = 18.0f;
    }
    const std::vector<Thing>& things() const { return m_things; }
    const std::vector<glm::vec2>& boxes() const { return m_boxes; }
    const std::vector<int>& carried() const { return m_carried; }
    const Thing* nearest(const glm::vec3& feet, float hour, float within) const;
    void draw(const glm::vec3& eye, float hour, std::vector<redline::MeshInstance>& out) const;

private:
    std::vector<Thing> m_things;
    std::vector<glm::vec2> m_boxes; // the police boxes
    std::vector<int> m_carried, m_refused;
    std::vector<std::unique_ptr<redline::Mesh>> m_meshes; // by kind
};

} // namespace deck::tokyo
