#pragma once
// The hand-built pieces in the generated rooms (HandBuilt.h) that open: wardrobe
// and cabinet doors, drawers, chest lids, lamps. The player works the one he
// stands at and looks towards with E; the people at home open their wardrobes
// and drawers now and then while they're up (dressing in the morning, putting
// things away of an evening). Each piece's parts ease open and shut the way they
// do in an owned home (PlaceSystem), and stay as they were left: InteriorSystem
// keeps them by the piece's key (pieceOpen / setPieceOpen).

#include <glm/vec3.hpp>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace sandbox::furniture {
struct Piece;
}

namespace sandbox::interiors {

class InteriorSystem;

struct PieceUseInput {
    glm::vec3 feet{0.0f};    // the player's
    glm::vec3 viewPos{0.0f}; // the camera
    glm::vec3 viewDir{0.0f, 0.0f, -1.0f};
    bool canUse = true;      // on foot, nothing else on E
    bool interact = false;   // E this frame
    double hour = 12.0;      // 0..24, for the people's habits
    float dt = 1.0f / 60.0f;
};

// Someone at home who's up and about (Occupants::present, not asleep, standing).
struct PieceUser {
    uint32_t id = 0;
    glm::vec3 feet{0.0f};
    float yaw = 0.0f; // the way they face: (sin yaw, 0, cos yaw), as Occupants::Person::yaw
};

class PieceUse {
public:
    // `pieces`: the catalogue the stock was placed from (FurnitureStream::pieces()).
    void update(InteriorSystem& sys, const std::vector<furniture::Piece>& pieces, const PieceUseInput& in,
                const std::vector<PieceUser>& people);
    // "E: open the drawer", or empty.
    const std::string& prompt() const { return m_prompt; }
    // Did E just go to a piece (so nothing else takes it)?
    bool used() const { return m_used; }
    // How many pieces have a part moving or left open near the player (for tests and the profile).
    int moving() const { return m_moving; }
    // Opened by the people, all told (for tests).
    int openedByPeople() const { return m_byPeople; }
    void clear() { m_states.clear(); }

private:
    struct State {
        std::vector<float> open;
        std::vector<bool> goal;
        double personUntil = -1.0; // a person's opening: shut again after this (game hours)
        double restUntil = -1.0;   // and left alone till then
        uint32_t person = 0;
    };
    std::unordered_map<uint64_t, State> m_states; // by the piece's key
    std::string m_prompt;
    bool m_used = false;
    int m_moving = 0, m_byPeople = 0;
};

} // namespace sandbox::interiors
