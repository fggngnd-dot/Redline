#pragma once
// What each island state keeps while Teo is in another one: its homes,
// furniture and stored cars (PlaceSystem lines, never the cash he carries)
// and what happened there (ruins, rebuilds, the grid, who remembers him),
// as the same text lines the game saves. main.cpp fills it at a crossing
// and feeds a state's lines back when he returns; saves write it as
// "elsewhere <state key> <line>" (story/SaveGame.h).

#include "states/StateAtlas.h"

#include <map>
#include <string>
#include <vector>

namespace sandbox::states {

class StateStash {
public:
    // Keeps `text` (lines, as written for a save) for `s`, in place of what it had. Cash lines are left out.
    void keep(State s, const std::string& text);
    // Takes `s`'s lines out (empty if it has none).
    std::vector<std::string> take(State s);
    bool has(State s) const { return m_lines.count(s) != 0; }
    size_t lineCount(State s) const;
    void clear() { m_lines.clear(); }

    // For a save: every kept line, "<key> <line>".
    std::vector<std::string> saveLines() const;
    // From a save (its "elsewhere" lines, without that word): everything but
    // `current`'s lines, which the save holds as its own. Replaces what was kept.
    void readSaveLines(const std::vector<std::string>& lines, State current);

private:
    std::map<State, std::vector<std::string>> m_lines;
};

} // namespace sandbox::states
