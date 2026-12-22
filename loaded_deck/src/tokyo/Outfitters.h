#pragma once
// Three houses ashore: the public bath, which dries and presses what you came
// in; the pawnshop, which hires out a dinner jacket somebody never came back
// for; and the front of the pachinko parlour (rooms/Parlour.cpp is the inside).
#include "../Attire.h"
#include "../People.h"
#include "City.h"

#include <redline/Neon.h>

#include <string>

namespace deck {
struct Night;
}

namespace deck::tokyo {

class Outfitters {
public:
    Outfitters(City& city, const glm::vec3& lender); // picks both houses, clear of his door; before anything is built
    void clearFront(City& city) const; // after the streets are furnished
    void build();                      // once the textures are in

    static constexpr int kBath = 1, kPress = 1, kHire = 15; // dollars
    static constexpr float kBathHours = 1.0f / 3.0f, kBathShuts = 24.0f;
    // At a door: fills the hint, and does it when `go`. The bath moves the clock on.
    bool use(const glm::vec3& feet, bool go, float& hour, Night& night, Attire& wear, std::string& hint);
    void step(float dt) { m_dark = std::max(0.0f, m_dark - dt * 0.8f); }
    float dark() const { return std::min(1.0f, m_dark); }

    enum Which { Bath, Pawn, Parlour };
    static constexpr float kParlourShuts = 23.0f;
    bool at(Which which, const glm::vec3& feet) const { return m_shops[which].at(feet); }
    glm::vec3 door(int which) const { return m_shops[which].door; }
    glm::vec3 out(int which) const { return m_shops[which].out; }
    void draw(const People& people, const glm::vec3& eye, float hour, float seconds, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights,
              std::vector<glm::vec4>& bones) const;

private:
    struct Shop {
        glm::vec3 door{0.0f}, right{1, 0, 0}, out{0, 0, 1};
        glm::vec3 middle{0.0f}; // of the house, in the door's frame
        std::unique_ptr<redline::Mesh> front, lit, tubes;
        std::vector<redline::neon::TubeLight> glow;
        bool at(const glm::vec3& feet) const;
    };
    static void pick(City& city, Shop& s, glm::vec2 near, float wide, float tall, glm::vec2 keepOff, bool timber = true);
    void bath(Shop& s);
    void pawn(Shop& s);
    void parlour(Shop& s);
    Shop m_shops[3];
    float m_dark = 0.0f;
};

} // namespace deck::tokyo
