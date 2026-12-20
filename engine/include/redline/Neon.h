#pragma once
// Neon signs: real glass tubes bent into letters and shapes, lit by gas
// (neon red-orange, argon blue) or by a phosphor coat inside the glass.
//
// The game describes signs as data (neon::Sign) and registers them per
// world chunk; the renderer turns every tube into a glass mesh with a hot
// core and a soft glow, a line light that colours the walls and pavement
// around it (streaks on wet streets, glints on cars and glass), and the
// audio engine gives failing tubes their buzz.
//
// Lettering comes from strokeText(): single-stroke letters from the Hershey
// fonts (public domain, A. V. Hershey, U.S. National Bureau of Standards,
// 1967), the way real sign benders follow a single-stroke pattern.
#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace redline {
struct MeshData;
struct MeshInstance;
struct LocalLight;
} // namespace redline

namespace redline::neon {

// What lights the tube. Neon and argon are the two real gases; the rest
// are phosphor coats on argon tubes (how most colours are made).
enum class Gas : uint8_t {
    Neon,      // clear glass, neon: the classic red-orange (640 nm lines)
    Argon,     // clear glass, argon + mercury: pale blue-violet
    Pink,      // phosphor coats from here on
    Purple,
    Green,
    Gold,
    Turquoise,
    White,
    IceBlue,
    Uv,        // black light: deep violet, makes white paint glow
    Count
};

// How the tube behaves.
enum class State : uint8_t {
    On,      // steady
    Flicker, // a loose electrode: dips and stutters now and then
    Failing, // worn out: mostly dark, struggles on in fits, pink-ish at the ends
    Dead,    // dark glass (still drawn, still reflects)
    Buzz,    // steady light, loud transformer hum
};

// One glass tube: a polyline bent through `points` (its centreline, in the
// sign's own space, metres). Corners are bent round, like heated glass.
struct Tube {
    std::vector<glm::vec3> points;
    float radius = 0.006f;            // 12 mm glass, the usual sign tube
    Gas gas = Gas::Neon;
    glm::vec3 colorOverride{-1.0f};   // linear rgb; any component < 0 = the gas's own colour
    float brightness = 1.0f;          // x the measured brightness of that gas
    State state = State::On;
    uint32_t group = 0;               // tubes that switch together (Sign::blink)
    uint32_t seed = 0;                // its own flicker pattern
    bool painted = false;             // the whole tube blacked out (the "blockout" paint): drawn, not lit
    // Optional, one per segment (points.size() - 1): 1 = that run is painted
    // (the jumps between letters of one tube). addTubes fills it.
    std::vector<uint8_t> blockout;
    bool paintedAt(size_t segment) const { return painted || (segment < blockout.size() && blockout[segment] != 0); }
};

enum class Backing : uint8_t {
    None,    // tubes on stand-offs straight on the wall
    Raceway, // a narrow metal channel behind each line of letters
    Box,     // a painted sheet-metal box (marquees, projecting signs)
    Wall,    // a painted panel on the wall
};

// How a group of tubes switches: always on, blinking, or one after another.
struct Blink {
    uint32_t group = 0;
    float period = 0.0f;      // seconds per cycle (0 = steady)
    float duty = 1.0f;        // share of the cycle it's on
    float offset = 0.0f;      // seconds into the cycle at time 0 (chasers: step it per letter)
};

// Marquee bulbs: frosted incandescent lamps in a row (theatre marquees,
// chaser borders, arrows). Drawn as small glowing spheres; each row throws one
// line light along itself (no light per bulb).
struct BulbRow {
    std::vector<glm::vec3> points;       // bulb centres, sign space
    float radius = 0.025f;
    glm::vec3 color{1.0f, 0.62f, 0.32f}; // linear: a warm ~2700 K filament
    float brightness = 1.0f;
    int chase = 0;                       // 0 = steady; N = an N-phase chase marching along the row
    int chaseOn = 1;                     // how many of every N are lit at once
    float step = 0.25f;                  // seconds per chase step
    State state = State::On;             // Flicker / Failing / Dead work as for tubes (whole row)
    uint32_t group = 0;                  // steady rows also follow this group's Blink
};

struct Sign {
    std::vector<Tube> tubes;
    std::vector<BulbRow> bulbs;
    glm::mat4 transform{1.0f};            // sign space -> world
    Backing backing = Backing::None;
    glm::vec3 backingColor{0.05f};        // linear rgb
    glm::vec2 backingSize{0.0f};          // metres (0 = fitted round the tubes)
    float onHour = 18.0f, offHour = 2.0f; // game clock; onHour == offHour = always on
    std::vector<Blink> blink;
    bool onTheGrid = true;                // goes dark in a blackout (Renderer::blackouts)
};

// Polylines that spell `text` in a single-stroke letter style, `height` metres
// tall (cap height), starting at the origin, reading along +X, up = +Y, on z = 0.
enum class Lettering : uint8_t {
    Script, // joined handwriting (Hershey script): diners, bars, "Open"
    Block,  // plain capitals (Hershey simplex): motels, liquor, pawn
    Roman,  // serifs drawn in strokes (Hershey complex): theatres, hotels
};
std::vector<std::vector<glm::vec3>> strokeText(const std::string& text, Lettering style, float height,
                                               float* widthOut = nullptr);
// Shapes sign benders make all the time, `size` metres across, centred on the origin.
std::vector<std::vector<glm::vec3>> arrow(float size);
std::vector<std::vector<glm::vec3>> border(glm::vec2 size, float cornerRadius);
std::vector<std::vector<glm::vec3>> martiniGlass(float size);
std::vector<std::vector<glm::vec3>> star(float size, int points = 5);

// Turns polylines into tubes of one gas (the usual way to build a sign).
void addTubes(Sign& sign, const std::vector<std::vector<glm::vec3>>& lines, Gas gas, uint32_t group = 0,
              const glm::mat4& place = glm::mat4(1.0f));

// --- What the renderer and the audio need (shared with the shaders) ---

// The colour a gas or phosphor glows (linear rgb, roughly its measured hue;
// brightness 1 = a typical 12 mm tube).
glm::vec3 gasColor(Gas gas);
// Phosphor-coated glass looks white or pastel when it's off; clear neon and argon glass is clear.
bool phosphor(Gas gas);
// How lit a tube is at `time` (seconds, Environment::time), 0..1: its state's
// flicker and its group's blink. The shaders (Material::Neon) run the same sums,
// so a tube and the light it throws flicker together.
float level(State state, float seed01, float blinkCode, float time);
// The blink of `group` packed into one number (what the tube's vertices carry): 0 = steady.
float blinkCode(const Sign& sign, uint32_t group);
// 1 while the sign is switched on at `hour` (0..24 game clock), 0 when off.
float switchedOn(const Sign& sign, float hour);

// The sign as geometry, in world space (sign.transform applied): the glass tubes
// (Material::Neon, with their electrode legs and blockout paint), stand-offs,
// electrode boots and the backing. Appends to `out`.
void buildMesh(const Sign& sign, MeshData& out);

// A line light for the tubes of one colour (and group, and failing tube).
struct TubeLight {
    glm::vec3 centre{0.0f}, half{0.0f}; // world: runs centre - half .. centre + half
    glm::vec3 color{0.0f};              // linear colour x brightness at full level
    float radius = 10.0f;
    State state = State::On;
    float seed = 0.0f;
    float blink = 0.0f;                 // blinkCode
};
// At most `maxLights` lights that stand in for the sign's lit tubes.
std::vector<TubeLight> tubeLights(const Sign& sign, size_t maxLights = 4);

using SignHandle = uint32_t;

// What SignSet::draw needs to know about the frame.
struct DrawContext {
    glm::vec3 viewPos{0.0f};
    float time = 0.0f;       // Environment::time (the shaders' clock)
    float hour = 22.0f;      // game clock, 0..24
    float darkness = 1.0f;   // Environment::nightLights: line lights fade out by day (the glass stays lit)
    float meshDistance = 600.0f;
    float lightDistance = 180.0f;
    std::function<float(glm::vec2)> power; // the city grid at a spot (x, z), 0..1; empty = always 1
};

// A failing or buzzing tube near the listener, for the audio.
struct NoisyTube {
    glm::vec3 position{0.0f};
    float level = 0.0f; // how lit it is right now (failing tubes click and fizz as it jumps)
    State state = State::Buzz;
    float length = 1.0f;
};

// The signs in the world. Register them as a chunk is built; they go when
// that chunk unloads (removeChunk) or one by one (remove).
class SignSet {
public:
    SignSet();
    ~SignSet();
    SignSet(const SignSet&) = delete;
    SignSet& operator=(const SignSet&) = delete;

    SignHandle add(const Sign& sign, int64_t chunkKey = -1);
    void remove(SignHandle handle);
    void removeChunk(int64_t chunkKey);
    void clear();
    size_t size() const;
    const Sign* find(SignHandle handle) const;

    // Adds the signs in range to the frame: their meshes (built the first time
    // they're needed; main thread only, while the renderer exists) and line lights.
    void draw(const DrawContext& ctx, std::vector<MeshInstance>& instances, std::vector<LocalLight>& lights);
    // Failing / buzzing tubes within `range` of `listener`, nearest first.
    std::vector<NoisyTube> noisyTubes(const DrawContext& ctx, float range, size_t max = 8) const;

    // Totals from the last draw (dev overlay, tests).
    struct Stats {
        uint32_t signsDrawn = 0, lights = 0, meshesBuilt = 0;
        uint64_t triangles = 0;
    };
    const Stats& stats() const { return m_stats; }

private:
    struct Entry;
    std::vector<std::unique_ptr<Entry>> m_entries;
    SignHandle m_next = 1;
    Stats m_stats;
};

} // namespace redline::neon
