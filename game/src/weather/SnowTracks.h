#pragma once
// Winter S3: tracks in the snow. Every tyre that rolls through snow or slush
// leaves a ribbon of tread (deep ruts with ridges in loose snow, a pressed,
// shinier band on packed snow, dark wet lines through slush); every person
// leaves boot prints, left and right; deer leave split hooves, dogs, coyotes
// and wolves paw prints, birds little arrows; someone knocked flat leaves
// their shape. New snow fills them in (faster in the wind), slush flows back
// in a few minutes, a thaw takes them away.
//
// Pure data (the simulation makes the marks; tests read them); the game draws
// them as Material::Decal cards from one atlas painted at startup
// (snowTrackAtlas), within ~120 m of the camera.

#include <redline/Mesh.h>
#include <redline/Textures.h>

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace sandbox::weather {

// The atlas cells (4 x 4).
enum class TrackKind : uint8_t {
    Tread,     // a tyre's tread pressed into loose snow: blocks and sipes, ridges either side
    Packed,    // a tyre on packed snow: a smooth, polished band with faint tread
    Slush,     // a tyre through slush: two dark wet lines where the asphalt shows
    BootLeft,  // a winter boot's lugged sole
    BootRight,
    Hoof,      // deer, elk, moose: a split heart, dew claws when running
    Paw,       // dogs, coyotes, wolves, foxes: four toes and a pad, claw marks
    CatPaw,    // cougars, bobcats, lynx: round, no claws showing
    Bird,      // crows, pigeons: three toes forward, one back
    Body,      // someone knocked flat
    Scuff,     // a slip: a smeared skid where a foot went
    Plowed,    // a plow blade's pass (S4): scraped, wet asphalt with streaks of packed snow, a ridge thrown to one side
    Salt,      // a spreader's throw (S4): rock salt grains, beet-brine brown ones, dark spots where it's melting in
    Count
};

struct TrackMark {
    glm::vec3 position{0.0f};   // centre, on the ground
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    float yaw = 0.0f;           // the way it points (0 = +Z)
    glm::vec2 size{0.3f};       // metres: across, along
    TrackKind kind = TrackKind::BootLeft;
    glm::vec3 tint{1.0f};       // multiplies the atlas (fresh snow ~white, slush ~dark grey)
    float made = 0.0f;          // game seconds
    float fill = 0.0f;          // 0 sharp .. 1 filled in and gone
    float capacity = 2.0f;      // mm of new snow (water) it takes to fill it
    uint32_t maker = 0;         // who made it (hunting: follow one animal's trail)
};

// What the ground is like where a mark lands (from the weather tile).
struct TrackGround {
    bool snow = false;     // anything to print in
    bool slush = false;    // slush on the road (prints dark, flows back fast)
    bool packed = false;   // packed snow on a road (a shallow print)
    float depth = 0.0f;    // m of loose snow (deeper = deeper prints)
    float fresh = 0.0f;    // 0..1 (fresh snow prints crisp and bright)
};

class SnowTracks {
public:
    static constexpr size_t kMaxMarks = 6000;

    // A wheel rolling at `contact`, heading `forward` (world), tyre `width` m.
    // Call every step per wheel on the ground; marks are laid every ~0.9 m.
    // `key` names the wheel (car id * 4 + wheel).
    void tyre(uint32_t key, const glm::vec3& contact, const glm::vec3& normal, const glm::vec3& forward, float width,
              const TrackGround& ground, float time);
    // A long band laid as something drives along (S4: a plow blade, a salt
    // spreader's throw): `kind` Plowed or Salt, `width` m across, cards every
    // ~1.6 m. A blade scrapes away every print and rut under it.
    void strip(uint32_t key, const glm::vec3& at, const glm::vec3& normal, const glm::vec3& forward, float width, TrackKind kind,
               const TrackGround& ground, float time);
    // Lifted off the snow (or gone): the next tyre() starts a new ribbon.
    void tyreLifted(uint32_t key) { m_ribbons.erase(key); }
    // One footfall (people and animals).
    void foot(const glm::vec3& at, const glm::vec3& normal, float yaw, TrackKind kind, float scale, const TrackGround& ground,
              float time, uint32_t maker = 0);

    // New snow (mm of water per hour falling here), wind (m/s) and slush
    // flowing back; `dt` seconds.
    void step(float dt, float snowfallMMh, float wind);
    // Drops marks where `gone` says the snow has melted or been cleared (call every few seconds).
    void prune(const std::function<bool(const TrackMark&)>& gone);
    void clear();

    // Oldest first.
    const std::vector<TrackMark>& marks() const { return m_marks; }
    size_t count() const { return m_marks.size(); }
    // Goes up whenever marks are added, filled further or removed (to rebuild the drawing).
    uint32_t version() const { return m_version; }

private:
    struct Ribbon {
        glm::vec3 last{0.0f};
        glm::vec3 normal{0.0f, 1.0f, 0.0f};
    };
    void add(const TrackMark& m);
    std::vector<TrackMark> m_marks; // oldest first; the oldest tenth goes when it's full
    uint32_t m_version = 0;
    std::unordered_map<uint32_t, Ribbon> m_ribbons;
};

// The atlas (colour, relief and coverage), painted at startup.
redline::TextureLayerDesc snowTrackAtlas();

// The same prints pressed into something else (trees T13: mud and sand use
// their own SnowTracks with an atlas painted in their colours). Linear colours.
struct TrackPalette {
    const char* name = "tracks";
    glm::vec3 ground{0.88f, 0.9f, 0.94f};  // the untouched surface round a print
    glm::vec3 pressed{0.4f, 0.48f, 0.66f}; // the bottom of a deep print
    glm::vec3 rim{0.96f, 0.97f, 0.99f};    // what is squeezed up round it
    float roughGround = 0.85f, roughPressed = 0.6f; // wet mud: water lies glossy in the prints
    float pressedShare = 0.7f;             // how far toward `pressed` a full print goes
    float coverInside = 1.0f;              // < 1: the ground's own texture shows through the bottom (stony mud)
    float normalStrength = 1.6f;           // how hard the relief catches the light
};
redline::TextureLayerDesc trackAtlas(const TrackPalette& palette);

// Decal cards for every mark within `range` m of `viewPos`, as quads (4
// vertices each, positions relative to `viewPos`), at most `maxQuads`; the
// rest of `verts` is zeroed. Returns how many quads were written.
size_t buildTrackQuads(const SnowTracks& tracks, const glm::vec3& viewPos, float range, int layer,
                       std::vector<redline::Vertex>& verts, size_t maxQuads, redline::Bounds& bounds);

} // namespace sandbox::weather
