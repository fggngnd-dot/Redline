#pragma once
// Shop awnings and door curtains in the wind. chunkMesh() leaves them out of the nearest detail
// and lists them here instead, so the cloth near you can be moved every frame: the roof of it
// lifts and drums, the hanging edge flaps, and in the worst of the night some tear loose from
// their front rail and stream off the wall.
#include "Cloth.h"
#include "Wall.h"
#include "WindField.h"

#include "../Sound.h"

#include <redline/Renderer.h>

#include <map>
#include <memory>

namespace deck::tokyo {

struct Awning {
    enum class Kind : uint8_t { Shop, Curtain };
    Kind kind = Kind::Shop;
    Frame wall;
    float u0 = 0.0f, u1 = 1.0f, top = 3.0f; // along the wall, and where it hangs from
    glm::vec3 dye{0.5f};
};
// The builder's side: called while a chunk is made, on whatever thread that is.
void listAwning(const Awning& a);
void startList();                           // before a nearest-detail chunk
void endList(redline::ChunkCoord c);        // and after it
const std::vector<Awning>* awningsListed(redline::ChunkCoord c); // null until that chunk has been built up close

class Awnings {
public:
    explicit Awnings(const WindField& wind) : m_wind(wind) {}
    std::vector<glm::vec3> built; // doors with a front of our own over the street's: no other shop's cloth there
    void again(); // a new night: all mended
    // Each frame, outdoors.
    void update(float dt, const glm::vec3& eye, const glm::vec3& ahead, float hour);
    void draw(const glm::vec3& eye, std::vector<redline::MeshInstance>& out) const;
    void sound(Sound& s);
    std::string roll() const;

private:
    struct One {
        Awning a;
        Cloth cloth;
        float tears = 30.0f, rip = 0.0f; // the wind that has it off its rail; how far off it is
        glm::vec3 blows{0.0f};           // the wind on it
        size_t from = 0;                 // its first vertex
        uint32_t seed = 0;
    };
    struct Patch { // the ones close together, one mesh
        std::vector<One> all;
        glm::vec3 middle{0.0f};
        redline::MeshData data;
        std::unique_ptr<redline::Mesh> mesh, live; // as built; and the one that moves, only near you
        int stale = 0;
    };
    void build(Patch& p);
    void shape(Patch& p, One& o); // puts its vertices where the wind has them

    const WindField& m_wind;
    std::map<std::pair<int, int>, std::vector<Patch>> m_patches; // by chunk
    std::vector<std::pair<const char*, glm::vec3>> m_cues;
    glm::vec3 m_eye{0.0f};
    float m_worst = 0.0f; // the hardest it has blown tonight, in the open
    int m_torn = 0, m_frame = 0;
    std::vector<glm::vec3> m_grid;
};

} // namespace deck::tokyo
