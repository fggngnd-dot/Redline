#include "StateAtlas.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace sandbox::states {

namespace {

// Misery sits a little south and Mittengan a little north, the way Missouri
// and Michigan sit beside Illinois. Their shapes (StateGround.cpp) are
// drawn so each strait is about 8 km wide, coast to coast.
const std::array<StateInfo, kStateCount> kStates = {{
    {State::Kaskaw, "Kaskaw", "kaskaw", "Shy Town", {0.0, 0.0}},
    {State::Misery, "Misery", "misery", "St. Lose", {-24000.0, 3500.0}},
    {State::Mittengan, "Mittengan", "mittengan", "Debtroit", {23500.0, -3000.0}},
}};

// Halfway across each strait (Kaskaw's west coast is at about x -8260 and
// Misery's east coast at -16200; the Outer Blanks reach 7270 and
// Mittengan's Dune Wall starts at 15500).
const std::array<Border, 2> kBorders = {{
    {State::Misery, State::Kaskaw, -12200.0},
    {State::Kaskaw, State::Mittengan, 11400.0},
}};

} // namespace

const StateInfo& info(State s) { return kStates[size_t(s)]; }
const std::array<StateInfo, kStateCount>& all() { return kStates; }

std::optional<State> fromKey(std::string_view key)
{
    std::string k(key);
    std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    for (const StateInfo& s : kStates)
        if (k == s.key)
            return s.id;
    return std::nullopt;
}

glm::dvec2 toAtlas(State s, glm::vec2 local) { return info(s).centre + glm::dvec2(local); }
glm::vec2 toLocal(State s, glm::dvec2 atlas) { return glm::vec2(atlas - info(s).centre); }
glm::vec2 offset(State from, State to) { return glm::vec2(info(from).centre - info(to).centre); }

const std::array<Border, 2>& borders() { return kBorders; }

State owner(glm::dvec2 atlas, State current)
{
    // West to east: Misery | Kaskaw | Mittengan. Walk from where you are.
    State s = current;
    for (int guard = 0; guard < kStateCount; ++guard) {
        bool moved = false;
        for (const Border& b : kBorders) {
            if (s == b.west && atlas.x > b.x + kBorderGive) {
                s = b.east;
                moved = true;
            } else if (s == b.east && atlas.x < b.x - kBorderGive) {
                s = b.west;
                moved = true;
            }
        }
        if (!moved)
            break;
    }
    return s;
}

std::optional<Approach> approaching(State current, glm::vec2 local, glm::vec2 velocity, float within)
{
    const glm::dvec2 at = toAtlas(current, local);
    std::optional<Approach> best;
    for (const Border& b : kBorders) {
        double to = 0.0;
        State next;
        if (current == b.west) {
            to = b.x + kBorderGive - at.x; // ahead, to the east
            next = b.east;
            if (velocity.x < -0.5f)
                continue;
        } else if (current == b.east) {
            to = at.x - (b.x - kBorderGive);
            next = b.west;
            if (velocity.x > 0.5f)
                continue;
        } else {
            continue;
        }
        if (to < 0.0 || to > double(within))
            continue;
        if (!best || float(to) < best->distance)
            best = Approach{next, float(to)};
    }
    return best;
}

std::array<std::optional<State>, 2> neighbours(State s)
{
    std::array<std::optional<State>, 2> out;
    for (const Border& b : kBorders) {
        if (b.east == s)
            out[0] = b.west;
        if (b.west == s)
            out[1] = b.east;
    }
    return out;
}

} // namespace sandbox::states
