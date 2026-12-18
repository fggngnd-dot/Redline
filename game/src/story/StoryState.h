#pragma once
// What the story remembers: every flag, choice, loyalty and standing, as
// named whole numbers. Missions read and write it (story/Missions.h) and the
// save file keeps it ("story ..." lines).
//
// Names are free-form, with a few conventions the game and the mission files share:
//   done.<mission>        1 once a mission is passed (failed.<mission> counts fails)
//   choice.<mission>.<name>  the option picked (1, 2, 3...; 0 = none yet)
//   loyalty.<companion>   0..100 (roz, chuy, ozzie, margo, benny)
//   alive.<companion>     1 alive, 0 dead (missing = alive)
//   joined.<companion>    1 once they're in Teo's crew
//   standing.<faction>    -100..100 (combine, cityhall, unit9, fbi, calle26, lantern...)
//   heat.<something>      how much a past act still follows Teo
//
// Conditions (mission files' `if`, `requires`):
//   done.out                 the flag is non-zero
//   !done.out                the flag is zero (or missing)
//   loyalty.roz >= 60        compare: == != < <= > >=
//   choice.out.teller == 2   (options can be named: see Missions.h)
//   a and b / a or b         ("and" binds tighter than "or"; no brackets)

#include <iosfwd>
#include <map>
#include <string>
#include <vector>

namespace sandbox::story {

class StoryState {
public:
    int get(const std::string& key, int fallback = 0) const;
    bool has(const std::string& key) const { return m_flags.count(key) != 0; }
    void set(const std::string& key, int value);
    void add(const std::string& key, int delta);
    void erase(const std::string& key) { m_flags.erase(key); }
    // Forgets every flag whose name starts with `prefix` (a repeatable job's last run).
    void erasePrefix(const std::string& prefix)
    {
        for (auto it = m_flags.lower_bound(prefix); it != m_flags.end() && it->first.compare(0, prefix.size(), prefix) == 0;)
            it = m_flags.erase(it);
    }
    const std::map<std::string, int>& flags() const { return m_flags; }

    // Companions: alive unless a flag says they died.
    bool alive(const std::string& who) const { return get("alive." + who, 1) != 0; }

    // A condition as written in a mission file. `error` gets what's wrong with it (it's then false).
    bool test(const std::string& condition, std::string* error = nullptr) const;
    // Just checks how a condition is written (for the mission loader).
    static bool valid(const std::string& condition, std::string* error);

    // Everything the run did, in order, for the end-of-story summary ("Out: took the teller hostage").
    void log(const std::string& line) { m_log.push_back(line); }
    const std::vector<std::string>& history() const { return m_log; }

    void clear()
    {
        m_flags.clear();
        m_log.clear();
    }
    // Save file lines: "story flag <key> <value>", "story log <text>".
    void save(std::ostream& out) const;
    bool loadLine(const std::string& line); // false if the line isn't the story's

private:
    std::map<std::string, int> m_flags;
    std::vector<std::string> m_log;
};

} // namespace sandbox::story
