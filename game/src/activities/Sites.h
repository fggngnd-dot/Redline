#pragma once
// Where the bar games are, for whoever fills the bars with people (the crowds
// thread, game/src/crowds/): each table, board and counter game as a site with
// where players stand, where onlookers can watch from, and whether Teo is
// playing it right now (then leave the players' places to the game).

#include <glm/vec3.hpp>

#include <vector>

namespace sandbox {
class PlaceSystem;
}

namespace sandbox::activities {

class BarPool;
class BarDarts;
class BarShuffle;
class BarDice;
class BarCornhole;
class ParkChess;

struct Site {
    enum class Kind { Pool, Darts, Shuffleboard, BarDice, Cornhole, Chess } kind = Kind::Pool;
    glm::vec3 position{0.0f}; // the table / board / counter spot (on the floor)
    float yaw = 0.0f;         // facing along the table, at the board, or at the bar
    bool teoPlaying = false;
    std::vector<glm::vec3> players;  // where people stand to play
    std::vector<glm::vec3> watchers; // a few places to stand and watch, clear of the play
};

std::vector<Site> sites(const PlaceSystem& places, const BarPool* pool, const BarDarts* darts, const BarShuffle* shuffle,
                        const BarDice* dice, const BarCornhole* bags = nullptr, const ParkChess* chess = nullptr);

} // namespace sandbox::activities
