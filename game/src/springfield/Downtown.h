#pragma once
// Two of Springfield's own buildings away from the square, each with a room you can walk into or look into:
//
//   Theater      South Jefferson Avenue, 1911 to 1961: the Jefferson, from 1930 the Plaza and from 1948 the
//                Jewell, where a country music show went out live to the whole nation on Saturday nights
//                (springfield/Calendar.h). A two-storey brick front with a big square marquee over the
//                pavement; behind it a sloping lobby, a hall of 714 seats under a balcony, and a stage 1.05 m up.
//                Pulled down in 1961.
//   AnimalShop   an animal dealer's one-storey shop on East St. Louis Street, open in the early 1950s. Its
//                name is ours.
//
// What they are, where and what is guessed: docs/springfield/SOURCES.md. What happens in them on a given day
// is DatedEvents.cpp's.

#include "../World.h"
#include "../WorldMeshes.h"

#include <redline/MeshBuilder.h>
#include <redline/Neon.h>

#include <optional>
#include <string>

namespace sandbox::springfield {

// A building's own coordinates, as seen from its street: u along the front from its left end, v up from the
// pavement, d out from the front wall (inside is negative).
struct Frame {
    glm::vec3 o{0.0f}, t{0.0f}, n{0.0f};
    float width = 0.0f, depth = 0.0f;
    glm::vec3 at(float u, float v, float d) const { return o + t * u + glm::vec3(0.0f, v, 0.0f) + n * d; }
    glm::vec3 local(const glm::vec3& p) const { return {glm::dot(p - o, t), p.y - o.y, glm::dot(p - o, n)}; }
    float yawIn() const;  // facing in through the doors (as Pedestrian::yaw)
    float yawOut() const;
    glm::mat3 basis() const { return glm::mat3(t, glm::vec3(0, 1, 0), n); } // a mesh drawn facing out of the front
    void box(redline::MeshBuilder& mb, float u0, float u1, float v0, float v1, float d0, float d1, glm::vec3 c,
             redline::Material m = redline::Material::Plain) const;
};
Frame frameOf(const Lot& lot, float baseY);

namespace theater {
constexpr float kWidth = 24.0f, kDepth = 49.8f;
constexpr float kLobby = 9.0f, kHall = 38.4f; // how far back the hall starts, and ends at the stage's arch
constexpr float kApron = 35.8f, kStageUp = 1.05f, kStageBack = 48.9f;
constexpr float kDoors[2][2] = {{5.2f, 8.2f}, {15.8f, 18.8f}}; // u of its two door openings
constexpr float kDoorHeight = 2.6f;
constexpr float kMarqueeU0 = 2.5f, kMarqueeU1 = 21.5f, kMarqueeOut = 3.3f, kBoard0 = 4.35f, kBoard1 = 6.25f;
float floorAt(float u, float d); // the floor's height at a point inside (the lobby and the hall slope)
struct Seat {
    float u, d;
    int row;
};
const std::vector<Seat>& seats(); // front row first
const char* name(int year);       // over the marquee that year ("" before it was built and after it came down)
} // namespace theater

bool theaterStands(int year);
bool animalShopStands(int year);

// Puts the two on their blocks (after World::townLots).
void downtownLots(BlockPlan& b, int year);
// The one of `front` in this world.
std::optional<Lot> downtownLot(const World& world, Front front);

// level: 0 close up, 1 a few blocks off, 2 far away. solid: the walls and floors you bump into and stand on.
void drawDowntown(redline::MeshBuilder& mb, const Lot& lot, float baseY, int level, bool solid);
// Their outside, as boxes.
void downtownShape(const Lot& lot, std::vector<BuildingBox>& out);
// The neon and bulbs on a front (the time travel game hangs them when it loads the town).
std::vector<redline::neon::Sign> downtownNeon(const Lot& lot, float baseY);

// Painted or stuck-on letters `height` tall, their strokes `width` wide and `proud` of the surface, centred on
// (u, v) of a wall. Returns how wide they came out. fit > 0: squeezed to at most that wide.
float letters(redline::MeshBuilder& mb, const std::string& text, const glm::vec3& centre, const glm::vec3& right, const glm::vec3& up,
              float height, float width, float proud, glm::vec3 colour, redline::Material m = redline::Material::Plain, float fit = 0.0f,
              redline::neon::Lettering style = redline::neon::Lettering::Block);

} // namespace sandbox::springfield
