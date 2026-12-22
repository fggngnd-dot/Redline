#pragma once
// Three island states side by side: Misery to the west, Kaskaw in the
// middle, Mittengan to the east, with open sea straits about 8 km wide
// between them (plan: "Three island states: Misery, Kaskaw and Mittengan").
//
// Each state is a World of its own, 20 km a side, in its own local metres
// centred on itself (x east, y south), so nothing is ever more than about
// 12 km from its origin and positions keep the precision they have today.
// The atlas places the three in one shared frame, in doubles: Kaskaw's
// centre is the atlas origin.
//
// Only the state you are in is live. Halfway across a strait you cross a
// border line; the game then swaps the next state's World in under you
// (main.cpp, like the time car swaps years) and moves everything by the
// offset between the two frames.

#include <array>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/ext/vector_double2.hpp>
#include <optional>
#include <string_view>

namespace sandbox::states {

enum class State : uint8_t { Kaskaw, Misery, Mittengan };
constexpr int kStateCount = 3;

struct StateInfo {
    State id;
    std::string_view name;    // "Misery"
    std::string_view key;     // for saves and flags: "misery"
    std::string_view city;    // its big city
    glm::dvec2 centre;        // where its local origin sits in the atlas (metres)
};

const StateInfo& info(State s);
const std::array<StateInfo, kStateCount>& all();
// "kaskaw", "misery", "mittengan" (case doesn't matter); nothing if unknown.
std::optional<State> fromKey(std::string_view key);

// Local metres in `s` <-> the atlas.
glm::dvec2 toAtlas(State s, glm::vec2 local);
glm::vec2 toLocal(State s, glm::dvec2 atlas);
// What to add to a point in `from`'s frame to get the same place in `to`'s.
glm::vec2 offset(State from, State to);

// A border between two states: a line north-south through the middle of
// their strait, at atlas x. `west` owns everything west of it.
struct Border {
    State west, east;
    double x;
};
const std::array<Border, 2>& borders();

// How far past a border you go before the state swaps (and as far back
// before it swaps back), so turning round on the line doesn't flicker.
constexpr double kBorderGive = 300.0;

// Which state owns an atlas point, seen from `current`: the border has to
// be passed by kBorderGive before the answer changes.
State owner(glm::dvec2 atlas, State current);

// The next state you are heading for, if you are within `within` metres of
// the border to it and moving toward it: start building that World now.
struct Approach {
    State next;
    float distance; // metres to the swap point (border + give), along x
};
std::optional<Approach> approaching(State current, glm::vec2 local, glm::vec2 velocity, float within);

// The neighbours of a state (west first), for far views across the water.
std::array<std::optional<State>, 2> neighbours(State s);

} // namespace sandbox::states
