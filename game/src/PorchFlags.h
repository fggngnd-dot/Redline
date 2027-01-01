#pragma once

// Seasons S12: flags on the houses. A bracket on the porch post or beside the
// door holds a 6 ft pole out at 45 degrees with a 3x5 ft flag on it, the way
// American houses fly them. Some houses fly one all year; many more put one
// out for Memorial Day, Flag Day and the Fourth, until Labor Day, and again
// round Veterans Day; in June a few fly a rainbow flag; and Shy Towners fly
// the city's own flag (white, two sky-blue bars, red stars).
//
// The near flags are real cloth (weather/FlagCloth) in the weather's wind:
// limp on a calm evening, rippling in a breeze, streaming and cracking in a
// gale, hanging heavy after rain. Further off they hang still.

#include "weather/FlagCloth.h"

#include <glm/glm.hpp>
#include <redline/Mesh.h>
#include <redline/Renderer.h>

#include <map>
#include <memory>
#include <vector>

namespace sandbox {

class World;

enum class FlagKind : uint8_t { StarsAndStripes, ShyTown, Rainbow };

// The share of houses with a flag out on a day of the year (0-based), and
// which a household flies (from its habit rolls).
float flagShare(int year, int dayOfYear);

class PorchFlags {
public:
    static constexpr float kRange = 140.0f;      // flags placed this far out
    static constexpr float kClothRange = 70.0f;  // ... and real cloth this near
    static constexpr int kMaxCloth = 16;

    // Finds the flags round `view` (a few blocks a frame: `budget`), steps the
    // near ones' cloth in `wind` (m/s in the open at roof height: the houses
    // and trees break it up), `wet` 0..1.
    void update(const World& world, const glm::vec3& view, float dayOfYear, float dt, int budget, const glm::vec3& wind, float wet);
    void draw(std::vector<redline::MeshInstance>& out, const glm::vec3& view);

    struct Flag {
        glm::vec3 socket{0.0f};   // the bracket on the post
        glm::vec3 top{0.0f};      // the pole's tip end of the hoist
        glm::vec3 down{0.0f};     // along the pole toward the socket
        glm::vec2 out{0.0f};      // away from the house
        FlagKind kind = FlagKind::StarsAndStripes;
        float phase = 0.0f;
    };
    size_t flagCount() const;
    const std::vector<Flag>* flagsOf(int bx, int bz) const;
    int clothCount() const;

private:
    struct Block {
        glm::vec2 centre{0.0f};
        std::vector<Flag> flags;
        std::unique_ptr<redline::Mesh> still;   // poles and brackets
        std::unique_ptr<redline::Mesh> hanging; // the flags hanging still (far off)
        bool cloth = false;                     // near: its flags are cloth instead
    };
    struct Cloth {
        weather::FlagCloth sim;
        std::pair<int, int> block{0, 0};
        int index = -1;
        std::unique_ptr<redline::Mesh> mesh;
        glm::vec3 origin{0.0f};
        bool used = false;
        FlagKind kind = FlagKind::StarsAndStripes;
    };
    float m_time = 0.0f;
    std::map<std::pair<int, int>, Block> m_blocks;
    std::vector<Cloth> m_cloth;
    int m_day = -1000;
    bool m_meshes = true;

public:
    // Tests: no meshes (no renderer).
    void headless() { m_meshes = false; }
};

} // namespace sandbox
