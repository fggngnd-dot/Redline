#pragma once
// Places to take cover, read off the city as it really is.
//
// Hand-placed cover (Halo's firing positions, Killzone's waypoints) doesn't
// work in a generated city, so cover comes from what's there:
//   * building corners: two spots per street corner of each building, tucked
//     half a metre back from the edge, with the way to step out and peek;
//   * cars: parked, crashed, abandoned and the patrol car the officers came
//     in; crouch spots along both sides and at both ends. Cars are the most
//     common cover in any street shootout, and they move, so they're read
//     fresh every time from a snapshot the caller gives.
//
// A cover point only says "a solid thing is on this side of here". Whether it
// actually hides someone from a given threat is the tactical query's job
// (cheap direction test first, then a ray from the threat), because that
// depends on where the threat is.

#include <cstdint>
#include <functional>
#include <glm/vec2.hpp>
#include <unordered_map>
#include <vector>

namespace sandbox {
class World;
}

namespace sandbox::ai {

struct CoverPoint {
    enum class Kind : uint8_t { Corner, Car, Wall, Prop };
    glm::vec2 at{0.0f};     // where to crouch or stand
    glm::vec2 shield{0.0f}; // unit: from `at` toward the solid thing (a threat out that way is blocked)
    glm::vec2 peek{0.0f};   // unit: the step out to look and shoot (zero: rise up over it instead)
    float height = 1.2f;    // top of the cover above the ground (metres)
    float ground = 0.0f;    // the ground's height at `at`
    Kind kind = Kind::Car;
    uint32_t car = 0;       // the car it's beside (cars only)
    bool low() const { return height < 1.7f; }
};

// A car as cover sees it.
struct CoverCar {
    uint32_t id = 0;
    glm::vec2 centre{0.0f};
    glm::vec2 forward{0.0f, 1.0f};
    float halfLength = 2.3f, halfWidth = 0.95f, height = 1.45f;
    float ground = 0.0f;
};

class CoverField {
public:
    // `groundAt`: the walkable ground's height (sidewalk tops included).
    explicit CoverField(std::function<float(glm::vec2)> groundAt) : m_groundAt(std::move(groundAt)) {}

    // The cars this step (only those near anyone fighting need be given).
    void setCars(std::vector<CoverCar> cars) { m_cars = std::move(cars); }
    const std::vector<CoverCar>& cars() const { return m_cars; }

    // Every cover point within `radius` of `centre` (buildings near it are
    // worked out once and kept; cars from the last setCars).
    void gather(const World& world, glm::vec2 centre, float radius, std::vector<CoverPoint>& out);

    // The building boxes (footprints) near a point, for path checks.
    struct Box {
        glm::vec2 min{0.0f}, max{0.0f};
    };
    void buildingsNear(const World& world, glm::vec2 centre, float radius, std::vector<Box>& out);

    // Keep the cache small: forget blocks further than `radius` from `centre`.
    void forgetFar(glm::vec2 centre, float radius = 600.0f);
    size_t cachedBlocks() const { return m_blocks.size(); }

    // The cover spots round one car (also used for a car that isn't in the snapshot yet).
    static void carPoints(const CoverCar& car, std::vector<CoverPoint>& out);

private:
    struct BlockCover {
        std::vector<CoverPoint> points;
        std::vector<Box> boxes;
        glm::vec2 centre{0.0f};
    };
    const BlockCover& block(const World& world, int bx, int bz);

    std::function<float(glm::vec2)> m_groundAt;
    std::vector<CoverCar> m_cars;
    std::unordered_map<uint64_t, BlockCover> m_blocks;
};

} // namespace sandbox::ai
