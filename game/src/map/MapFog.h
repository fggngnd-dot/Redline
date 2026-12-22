#pragma once
// The pause map's fog of war: the parts of a state Teo has been near (one each). The
// island is cut into 40 m cells; a cell is explored once Teo comes within
// 220 m on foot, 320 m in a vehicle or 600 m in the air. Unexplored land
// draws dark navy on the pause map with a soft edge (county outlines and
// names stay on top, so the island's shape always reads). Saved with the game.

#include <glm/vec2.hpp>

#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

namespace sandbox::map {

class MapFog {
public:
    static constexpr float kCell = 40.0f;
    static constexpr float kFootRadius = 220.0f;
    static constexpr float kVehicleRadius = 320.0f;
    static constexpr float kAirRadius = 600.0f;

    MapFog(glm::vec2 worldMin, glm::vec2 worldMax);

    // Clears a disc round `at` (world x, z).
    void reveal(glm::vec2 at, float radius);
    void revealAll();
    void clear();
    bool explored(glm::vec2 at) const;
    // 0 (unexplored) .. 1 (explored) at a level of detail: the share of explored
    // 40 m cells in the (40 * 2^level) m cell at `at`.
    float coverage(glm::vec2 at, int level) const;
    int levels() const { return int(m_mips.size()); }
    float cellSize(int level) const { return kCell * float(1 << level); }
    glm::vec2 origin() const { return m_min; }
    // How much is explored (0..1 of the cells).
    float fraction() const;
    // Set once anything is revealed or a save line was read (a new game reveals the start).
    bool started() const { return m_started; }

    // Saving: one "mapfog" line (run lengths), keyed by the state it covers ("mapfog misery ...";
    // no key: an older save's line, Kaskaw's).
    void save(std::ostream& f, const std::string& state = {}) const;
    bool loadLine(const std::string& line);
    // A save line's state key ("" for an unkeyed line), or false if it isn't a fog line.
    static bool lineKey(const std::string& line, std::string& key);

    int width() const { return m_w; }
    int height() const { return m_h; }

private:
    void rebuild() const;

    glm::vec2 m_min{0.0f};
    int m_w = 0, m_h = 0;
    std::vector<uint8_t> m_cells; // 1 = explored
    bool m_started = false;
    // Coverage pyramid (0..255), rebuilt lazily where dirty.
    struct Mip {
        int w = 0, h = 0;
        std::vector<uint8_t> v;
    };
    mutable std::vector<Mip> m_mips;
    mutable bool m_dirty = true;
};

} // namespace sandbox::map
