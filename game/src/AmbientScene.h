#pragma once
// A little scene of everyday life (Ambient.cpp): who's in it and how it's
// going. Private to PedestrianSystem.

#include "Pedestrians.h"

#include <glm/vec2.hpp>
#include <vector>

namespace sandbox {

struct PedestrianSystem::Scene {
    enum class Kind : int { Bench, Group, Loner, Worker, Argument, Busker, Play, Grass, Washer, Point, Count };
    uint32_t id = 0;
    Kind kind = Kind::Loner;
    glm::vec2 centre{0.0f};
    std::vector<uint32_t> members; // the first is the busker / the one who starts the argument
    float until = 0.0f;            // game time it breaks up
    float nextTurn = 0.0f;         // groups: when the talk passes to someone else
    uint32_t speaker = 0;
    float escalateAt = -1.0f;      // arguments: when it turns into a shove (< 0: it doesn't)
    bool ending = false;
};

} // namespace sandbox
