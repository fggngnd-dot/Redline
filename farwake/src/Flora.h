#pragma once
// What grows on a planet, and the stones lying about: a set of kinds worked
// out from the planet's seed, and where each one stands. Nothing is stored
// but what has been taken.
#include "Globe.h"

#include <memory>
#include <unordered_set>

namespace farwake {

enum class Growth { Tree, Palm, Mushroom, Bush, Fern, Cactus, Tendril, Crystal, Flower, Pod, Grass, Boulder, Pebble, Ore };

struct Species {
    Growth growth = Growth::Bush;
    std::string name, about;
    uint64_t seed = 0;
    float height = 2.0f;       // metres at scale 1
    float solid = 0.0f;        // radius you bump into, 0 = walk through
    float perHectare = 5.0f;
    float reach = 300.0f;      // drawn this far
    glm::vec2 wet{0.0f, 1.0f}; // where it likes to be
    float steepest = 0.45f;    // slope
    float highest = 900.0f;
    int item = -1;             // Item it gives, and how many
    int amount = 0;
    bool plant = true;         // sways, counts as flora for the catalogue
    std::shared_ptr<redline::Mesh> near, far;
};

struct Spot { // one thing standing somewhere
    uint64_t id = 0;
    int species = 0;
    glm::dvec3 at{0.0}; // from the planet's centre
    glm::dmat3 axes{1.0};
    float scale = 1.0f;
};

class Flora {
public:
    Flora(const Globe& globe, Workers& workers, const LookLayers& layers);
    const std::vector<Species>& species() const { return m_species; }
    // Adds what stands near the eye. gone: ids that have been taken or blown away.
    // ahead: the way the camera looks (frame axes), and the cosine of half its widest view.
    void draw(const glm::dvec3& eye, const Frame& f, const glm::vec3& ahead, float cosView, const glm::vec2& wind, const std::unordered_set<uint64_t>& gone, std::vector<redline::MeshInstance>& out);
    // Everything within `radius` of a point (from cells already worked out).
    std::vector<Spot> near(const glm::dvec3& at, double radius, const std::unordered_set<uint64_t>& gone) const;
    bool settled() const { return m_waiting == 0; }
    void forget(); // the ground moved: work the places out again

private:
    struct Cell {
        std::vector<Spot> spots;
        bool ready = false;
        uint64_t used = 0;
        glm::dvec3 center{0.0};
    };
    using Layer = std::unordered_map<uint64_t, Cell>;
    struct Inbox {
        std::mutex mutex;
        std::vector<std::tuple<uint32_t, int, uint64_t, std::vector<Spot>>> done;
    };
    void want(int layer, const glm::dvec3& eye);
    static std::vector<Spot> grow(const Terrain& t, const Edits& e, const std::vector<Species>& kinds, const PatchKey& k, bool small);

    const Globe& m_globe;
    Workers& m_workers;
    std::vector<Species> m_species;
    std::shared_ptr<std::vector<Species>> m_shared; // for the workers (no meshes)
    Layer m_cells[2];                               // big things; grass and pebbles
    int m_level[2] = {0, 0};
    float m_reach[2] = {900.0f, 85.0f};
    glm::dvec3 m_asked[2] = {glm::dvec3(1e18), glm::dvec3(1e18)};
    std::shared_ptr<Inbox> m_inbox = std::make_shared<Inbox>();
    uint64_t m_frame = 0;
    uint32_t m_version = 0;
    int m_waiting = 0;
};

const char* itemName(Item i);

} // namespace farwake
