#pragma once
// The parking lot: one block of bays per kind of vehicle, wide aisles between them, a fence round it all,
// and the mess everything starts in.
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <random>
#include <vector>

namespace bay {

// A rectangle on the ground, turned. `half`: x across, y along the way it faces.
struct Box {
    glm::vec2 at{0.0f};
    float yaw = 0.0f; // 0 faces +z
    glm::vec2 half{1.0f};
    glm::vec2 along() const;
    glm::vec2 across() const;
    glm::vec2 local(const glm::vec2& p) const; // x across, y along
};
bool overlap(const Box& a, const Box& b, float gap = 0.0f);

struct Bay {
    Box box;       // faces its median
    int section = 0;
    int car = -1;  // parked in it for good
};

struct Section {
    int group = 0;
    int total = 0, parked = 0;
    int opensAt = 0; // how many vehicles must be parked before it opens (0: from the start)
    std::vector<int> bays;
    Box block;       // all of it
    bool narrow = false; // motorbikes: slim bays
    Box median;      // the kerbed strip between its two rows
    bool done() const { return parked >= total; }
};

struct Lot {
    std::vector<Section> sections; // in the order they open
    std::vector<Bay> bays;
    glm::vec2 half{100.0f}; // the fence
    glm::vec2 start{0.0f};  // where you walk in
    // sizes[i]: a vehicle's group, half width and half length.
    struct Size { int group; glm::vec2 half; };
    void build(const std::vector<Size>& sizes, const std::vector<bool>& always); // always[group]: open from the start
    // A place in the mess for a vehicle clear of `taken`. False if there is no room.
    bool scatter(std::mt19937& rng, int section, const glm::vec2& half, const std::vector<Box>& taken, Box& out) const;
    int sectionOfGroup(int group) const;
    int bayAt(const glm::vec2& p) const;
};

} // namespace bay
