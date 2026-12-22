// The old freight tunnels under The Ring: a loop of small egg-shaped concrete bores
// 12 m under the streets, two-foot-gauge track on the invert, an overhead trolley
// wire, junction chambers with the streets above painted on their walls by hand,
// and short adits through steel bulkhead doors into the subbasements they served.
// Modelled on the real thing that ran under a great lake city's downtown from
// 1906 to 1959 (bores about 6 ft by 7.5 ft, 40 ft down, coal in and ashes out by
// electric train); the layout, the names and the buildings are our own.
//
// Each junction is its own Site (its way in, for the streaming, is the junction
// under the crossing): the chamber, half of each bore out to the next junction
// (they meet end to end), and whatever opens off its free walls.

#include "underground/UgBuild.h"

#include "Random.h"
#include "Streets.h"
#include "Surfaces.h"
#include "World.h"

#include <redline/Neon.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::underground::build {

namespace {

constexpr float F = -12.0f;        // the bores' invert, below the crossing's road
constexpr float kHalfW = 1.0f;     // a bore: 2.0 m across the walls
constexpr float kWall = 1.3f;      // straight walls this high, then the egg's crown
constexpr float kCrown = 1.1f;     // ... rising this much more (2.4 m clear in all)
constexpr float kCham = 3.0f;      // a junction chamber: 6 m square
constexpr float kChamH = 3.4f;     // a junction's vault at its crown
constexpr float kSpring = 1.9f;    // ... springing from its walls this high
// Lime-washed concrete, as the real tunnels were: on the plaster texture (the wash fills the concrete's
// pits), a cool white so the tungsten bulbs don't turn it gold.
inline const glm::vec3 kWhitewash{0.86f, 0.87f, 0.86f};

// The junction's groin vault: two barrel vaults crossing, so its height over a point (x, z) from
// the centre is the higher barrel's there; each wall is a lunette arching over a bore's mouth.
float vaultAt(float x, float z)
{
    const float r = std::min(std::min(std::abs(x), std::abs(z)), kCham) / kCham;
    return kSpring + (kChamH - kSpring) * std::sqrt(std::max(0.0f, 1.0f - r * r));
}
constexpr float kGauge = 0.61f;    // two-foot track
constexpr float kWireY = 2.15f;    // the trolley wire over the track's centre
constexpr float kAdit = 11.6f;     // the manhole's passage: out past the crosswalk to the lane
constexpr float kHatchU = 2.0f;    // the manhole: off the centre line, in the inner lane
constexpr float kShaftU1 = 2.75f;  // the shaft widens sideways under it
constexpr float kHalfLink = 39.0f; // from a junction to where its bore meets the next one's

enum class Arm : uint8_t { None, Loop, Stub, Spur, Basement, Entrance };

struct Node {
    int lx = 0, lz = 0;
    Arm arm[4] = {}; // +x, -x, +z, -z
    const char* basement = nullptr;
};

const glm::vec3 kDirs[4] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};

// The loop: under two streets each way round the two-by-two blocks between them.
constexpr int kX0 = 135, kX1 = 137, kZ0 = 119, kZ1 = 121;

bool onLoop(int lx, int lz)
{
    if (lx < kX0 || lx > kX1 || lz < kZ0 || lz > kZ1)
        return false;
    return lx == kX0 || lx == kX1 || lz == kZ0 || lz == kZ1;
}

std::vector<Node> nodes()
{
    std::vector<Node> out;
    for (int lz = kZ0; lz <= kZ1; ++lz)
        for (int lx = kX0; lx <= kX1; ++lx) {
            if (!onLoop(lx, lz))
                continue;
            Node n;
            n.lx = lx, n.lz = lz;
            for (int k = 0; k < 4; ++k)
                n.arm[k] = onLoop(lx + int(kDirs[k].x), lz + int(kDirs[k].z)) ? Arm::Loop : Arm::None;
            // What opens off the free walls.
            if (lx == 136 && lz == kZ0) {
                n.arm[2] = Arm::Basement, n.basement = "the dry-goods store's subbasement";
                n.arm[3] = Arm::Stub;
            } else if (lx == kX1 && lz == 120) {
                n.arm[0] = Arm::Entrance;
                n.arm[1] = Arm::Basement, n.basement = "the newspaper's paper store";
            } else if (lx == 136 && lz == kZ1) {
                n.arm[3] = Arm::Basement, n.basement = "the hotel's coal cellar";
                n.arm[2] = Arm::Stub;
            } else if (lx == kX0 && lz == 120) {
                n.arm[0] = Arm::Spur;
                n.arm[1] = Arm::Stub;
            }
            out.push_back(n);
        }
    return out;
}

glm::vec2 crossing(const World& w, int lx, int lz) { return w.blockMin(lx, lz) - glm::vec2(w.roadWidth() * 0.5f); }

// The street over an arm: along x it's the line lz's, along z the line lx's.
std::string streetOver(const World& w, const Node& n, int k)
{
    return k < 2 ? w.streetNameX(n.lz, n.lx) : w.streetNameZ(n.lx, n.lz);
}

std::string upper(std::string s)
{
    for (char& c : s)
        c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// The bore's section: (across, up), the floor's edge round the crown to the other edge.
std::vector<glm::vec2> section()
{
    std::vector<glm::vec2> p;
    p.push_back({kHalfW, 0.0f});
    p.push_back({kHalfW, kWall});
    const int n = 14;
    for (int k = 1; k < n; ++k) {
        const float t = kPi * float(k) / float(n);
        p.push_back({kHalfW * std::cos(t), kWall + kCrown * std::sin(t)});
    }
    p.push_back({-kHalfW, kWall});
    p.push_back({-kHalfW, 0.0f});
    return p;
}

// The local point `u` across, `v` up, `s` along an arm from the chamber's centre.
struct Frame {
    glm::vec3 c, d, side; // centre (on the floor), along, across (right of along)
    glm::vec3 at(float s, float u, float v) const { return c + d * s + side * u + glm::vec3(0, v, 0); }
};

Frame armFrame(glm::vec3 centre, int k)
{
    Frame f;
    f.c = centre;
    f.d = kDirs[k];
    f.side = glm::normalize(glm::cross(f.d, glm::vec3(0, 1, 0)));
    return f;
}

// A run of bore from s0 to s1 along the frame: the lining (in rings, a joint every 1.5 m where
// the forms were struck), the invert, the track, the wire and its hangers, lamps every 13 m.
void bore(MeshBuilder& mb, const Frame& f, float s0, float s1, uint64_t seed, bool track = true, bool wire = true, bool lined = true)
{
    const Surfaces& sf = surfaces();
    Random r(seed);
    const std::vector<glm::vec2> sec = section();
    const glm::vec3 lining = kWhitewash;
    // Rings 1.5 m long, each a shade of its own (each pour cured its own colour).
    for (float a = s0; lined && a < s1 - 1e-3f; a += 1.5f) {
        const float b = std::min(a + 1.5f, s1);
        const float shade = r.range(0.9f, 1.06f);
        mb.texture = sf.plaster;
        for (size_t i = 0; i + 1 < sec.size(); ++i) {
            const glm::vec2 p = sec[i], q = sec[i + 1];
            const glm::vec3 inward = -glm::normalize(f.side * ((p.x + q.x) * 0.5f) + glm::vec3(0, (p.y + q.y) * 0.5f - kWall * 0.8f, 0));
            // Damp low on the walls: a darker band up to the tide line.
            const float damp = (p.y + q.y) * 0.5f < 0.35f ? 0.62f : 1.0f;
            // Soot over the wire, where the trolley poles sparked for forty years.
            const float soot = std::abs(p.x + q.x) * 0.5f < 0.3f ? 0.5f : std::abs(p.x + q.x) * 0.5f < 0.55f ? 0.72f : 1.0f;
            faceQuad(mb, f.at(a, p.x, p.y), f.at(b, p.x, p.y), f.at(b, q.x, q.y), f.at(a, q.x, q.y), inward, lining * shade * damp * soot,
                     Material::Plain);
        }
        // The invert: the floor the track is set in, damp and dark with a century of coal dust.
        mb.texture = sf.concrete;
        faceQuad(mb, f.at(a, -kHalfW, 0.0f), f.at(b, -kHalfW, 0.0f), f.at(b, kHalfW, 0.0f), f.at(a, kHalfW, 0.0f), {0, 1, 0},
                 kRawConcrete * 0.42f * shade, Material::Plain);
        // The joint: a dark seam round the ring.
        mb.texture = -1;
        for (size_t i = 0; i + 1 < sec.size(); ++i) {
            const glm::vec2 p = sec[i] * 0.995f, q = sec[i + 1] * 0.995f;
            const glm::vec3 inward = -glm::normalize(f.side * ((p.x + q.x) * 0.5f) + glm::vec3(0, (p.y + q.y) * 0.5f - kWall * 0.8f, 0));
            faceQuad(mb, f.at(a, p.x, p.y), f.at(a + 0.025f, p.x, p.y), f.at(a + 0.025f, q.x, q.y), f.at(a, q.x, q.y), inward,
                     {0.10f, 0.10f, 0.09f}, Material::Plain);
        }
        // Now and then a streak where water has come through the joint, white with lime at its head.
        if (r.chance(0.35f)) {
            const float u = r.chance(0.5f) ? kHalfW - 0.004f : -kHalfW + 0.004f, w = r.range(0.06f, 0.2f);
            const float top = r.range(0.7f, kWall), len = r.range(0.4f, top);
            const glm::vec3 n = -f.side * (u > 0 ? 1.0f : -1.0f);
            mb.texture = sf.concreteWall;
            faceQuad(mb, f.at(a + 0.02f, u, top), f.at(a + 0.02f + w, u, top), f.at(a + 0.02f + w * 0.7f, u, top - len),
                     f.at(a + 0.02f + w * 0.3f, u, top - len), n, lining * 0.55f, Material::Plain);
            mb.texture = -1;
            faceQuad(mb, f.at(a + 0.01f, u * 1.001f, top + 0.05f), f.at(a + 0.03f + w, u * 1.001f, top + 0.05f),
                     f.at(a + 0.03f + w, u * 1.001f, top - 0.03f), f.at(a + 0.01f, u * 1.001f, top - 0.03f), n, {0.62f, 0.62f, 0.58f},
                     Material::Plain);
        }
    }
    mb.texture = -1;
    if (track) {
        // The track set in the floor, as the real ones were: concrete poured up to the railhead, a
        // flangeway left inside each rail, and a drain channel along the left wall below it.
        mb.texture = sf.concrete;
        const float g = kGauge * 0.5f;
        for (const glm::vec2& span : {glm::vec2(-kHalfW + 0.22f, -g - 0.02f), glm::vec2(-g + 0.065f, g - 0.065f), glm::vec2(g + 0.02f, kHalfW)}) {
            if (!lined)
                break; // in a junction the rails lie on the chamber's floor, as the curves' do
            const glm::vec3 a = f.at(s0, span.x, 0.0f), b = f.at(s1, span.y, 0.088f);
            solid(mb, glm::min(a, b), glm::max(a, b), kRawConcrete * 0.38f, Material::Plain, sf.concrete);
        }
        mb.texture = -1;
        for (float u : {-kGauge * 0.5f, kGauge * 0.5f}) {
            const glm::vec3 a = f.at(s0, u - 0.02f, 0.0f), b = f.at(s1, u + 0.02f, 0.1f);
            solid(mb, glm::min(a, b), glm::max(a, b), kSteel * 0.75f, Material::Plain, -1);
            const glm::vec3 ta = f.at(s0, u - 0.022f, 0.098f), tb = f.at(s1, u + 0.022f, 0.104f);
            solid(mb, glm::min(ta, tb), glm::max(ta, tb), {0.30f, 0.29f, 0.28f}, Material::Plain, -1); // the worn running face
        }
        const glm::vec3 da = f.at(s0, -kHalfW + 0.02f, 0.0f), db = f.at(s1, -kHalfW + 0.22f, 0.006f);
        solid(mb, glm::min(da, db), glm::max(da, db), {0.10f, 0.10f, 0.09f}, Material::Plain, -1);
    }
    if (wire) {
        cylinderAlong(mb, f.at(s0, 0.0f, kWireY), f.at(s1, 0.0f, kWireY), 0.0055f, {0.30f, 0.20f, 0.12f}, Material::Plain, 4);
        for (float s = s0 + 1.5f; s < s1; s += 3.0f) {
            const float roof = lined ? kWall + kCrown - 0.01f : vaultAt(f.d.x * s, f.d.z * s) - 0.01f;
            cylinderAlong(mb, f.at(s, 0.0f, kWireY + 0.01f), f.at(s, 0.0f, roof), 0.008f, kSteel * 0.6f, Material::Plain, 4);
            const glm::vec3 a = f.at(s - 0.04f, -0.03f, kWireY + 0.01f), b = f.at(s + 0.04f, 0.03f, kWireY + 0.06f);
            solid(mb, glm::min(a, b), glm::max(a, b), {0.12f, 0.12f, 0.11f}, Material::Plain, -1); // the insulator
        }
    }
}

// A bore's end wall: the egg filled with brick laid in when the line was cut short.
void bulkheadWall(MeshBuilder& mb, const Frame& f, float s)
{
    const Surfaces& sf = surfaces();
    const std::vector<glm::vec2> sec = section();
    mb.texture = sf.brickDark;
    for (size_t i = 0; i + 1 < sec.size(); ++i) // a fan from the floor's middle
        faceQuad(mb, f.at(s, 0.0f, 0.0f), f.at(s, sec[i].x, sec[i].y), f.at(s, sec[i + 1].x, sec[i + 1].y), f.at(s, 0.0f, 0.0f), -f.d,
                 kBrick * 0.6f, Material::Plain);
    mb.texture = -1;
    // A buffer stop for the last car.
    const glm::vec3 a = f.at(s - 0.35f, -0.45f, 0.1f), b = f.at(s - 0.05f, 0.45f, 0.55f);
    solid(mb, glm::min(a, b), glm::max(a, b), {0.24f, 0.20f, 0.16f}, Material::Plain, sf.wood);
    for (float u : {-0.3f, 0.3f})
        cylinderAlong(mb, f.at(s - 0.35f, u, 0.33f), f.at(s - 0.55f, u, 0.33f), 0.06f, kSteel * 0.7f, Material::Plain, 8);
}

// Painted letters: single strokes (Hershey's), each segment a thin flat quad laid on a wall facing
// `normal`, centred on `centre` (its foot), reading left to right to someone facing the wall.
void paint(MeshBuilder& mb, glm::vec3 centre, glm::vec3 normal, const std::string& text, float height, const glm::vec3& colour,
           redline::neon::Lettering style = redline::neon::Lettering::Block)
{
    float width = 0.0f;
    const auto lines = redline::neon::strokeText(text, style, height, &width);
    const glm::vec3 up{0, 1, 0};
    const glm::vec3 along = glm::normalize(glm::cross(up, normal));
    const glm::vec3 start = centre - along * (width * 0.5f);
    const float w = height * 0.12f;
    const glm::vec3 lift = normal * 0.006f;
    // By hand, with a brush and a can: every point a little off, strokes fatter and thinner, the
    // paint thinner here and there, a few strokes worn short and a drip or two run down the wall.
    uint64_t h = 1469598103934665603ull;
    for (char ch : text)
        h = (h ^ uint64_t(uint8_t(ch))) * 1099511628211ull;
    Random r(h);
    const float wobble = height * 0.035f;
    for (size_t li = 0; li < lines.size(); ++li) {
        const auto& line = lines[li];
        std::vector<glm::vec2> pts(line.size());
        for (size_t i = 0; i < line.size(); ++i)
            pts[i] = glm::vec2(line[i].x, line[i].y) + glm::vec2(r.range(-wobble, wobble), r.range(-wobble, wobble));
        for (size_t i = 0; i + 1 < pts.size(); ++i) {
            glm::vec2 a = pts[i], b = pts[i + 1];
            if (r.chance(0.07f))
                b = a + (b - a) * r.range(0.45f, 0.8f); // worn away
            const float sw = w * r.range(0.8f, 1.25f);
            const glm::vec3 col = colour * r.range(0.72f, 1.0f);
            glm::vec2 d = b - a;
            const float len = glm::length(d);
            if (len < 1e-4f)
                continue;
            d /= len;
            const glm::vec2 n(-d.y, d.x);
            const glm::vec2 e = d * (sw * 0.5f);
            auto to = [&](glm::vec2 p) { return start + along * p.x + up * p.y + lift; };
            faceQuad(mb, to(a - e - n * sw * 0.5f), to(b + e - n * sw * 0.5f), to(b + e + n * sw * 0.5f), to(a - e + n * sw * 0.5f), normal,
                     col, Material::Plain);
            // A run where the brush was loaded too full: down from the stroke's lower end.
            if (r.chance(0.06f)) {
                const glm::vec2 base = a.y < b.y ? a : b;
                const float len = height * r.range(0.15f, 0.5f), dw = sw * 0.35f;
                faceQuad(mb, to(base + glm::vec2(-dw, 0.0f)), to(base + glm::vec2(dw, 0.0f)), to(base + glm::vec2(dw * 0.5f, -len)),
                         to(base + glm::vec2(-dw * 0.5f, -len)), normal, col * 0.9f, Material::Plain);
            }
        }
    }
}

float paintWidth(const std::string& text, float height)
{
    float width = 0.0f;
    redline::neon::strokeText(text, redline::neon::Lettering::Block, height, &width);
    return width;
}

// A chamber wall (the face at `k` from the centre, seen from inside), with the egg-shaped mouth
// of a bore through it or a rectangular doorway (w x h) for an adit, or neither.
void chamberWall(MeshBuilder& mb, glm::vec3 centre, int k, int hole, float doorW = 1.2f, float doorH = 2.1f)
{
    const Surfaces& sf = surfaces();
    const Frame f = armFrame(centre, k);
    const glm::vec3 n = -f.d, col = kWhitewash * 0.95f;
    const float s = kCham, side = kCham;
    mb.texture = sf.plaster;
    // A wall's top follows the vault: the lunette's arch.
    auto top = [&](float u) { return vaultAt(s, u); };
    auto rect = [&](float u0, float v0, float u1, float v1) {
        if (v1 < kChamH - 1e-3f) {
            faceQuad(mb, f.at(s, u0, v0), f.at(s, u1, v0), f.at(s, u1, v1), f.at(s, u0, v1), n, col, Material::Plain);
            return;
        }
        const int steps = std::max(1, int(std::ceil((u1 - u0) / 0.2f)));
        for (int i = 0; i < steps; ++i) {
            const float a = u0 + (u1 - u0) * float(i) / float(steps), b = u0 + (u1 - u0) * float(i + 1) / float(steps);
            faceQuad(mb, f.at(s, a, v0), f.at(s, b, v0), f.at(s, b, top(b)), f.at(s, a, top(a)), n, col, Material::Plain);
        }
    };
    if (hole == 0) {
        rect(-side, 0.0f, side, kChamH);
    } else if (hole == 1) { // a bore's mouth
        rect(-side, 0.0f, -kHalfW, kChamH);
        rect(kHalfW, 0.0f, side, kChamH);
        const std::vector<glm::vec2> sec = section();
        for (size_t i = 1; i + 2 < sec.size(); ++i) {
            const glm::vec2 p = sec[i], q = sec[i + 1];
            faceQuad(mb, f.at(s, p.x, p.y), f.at(s, q.x, q.y), f.at(s, q.x, top(q.x)), f.at(s, p.x, top(p.x)), n, col, Material::Plain);
        }
    } else { // a doorway
        rect(-side, 0.0f, -doorW * 0.5f, kChamH);
        rect(doorW * 0.5f, 0.0f, side, kChamH);
        rect(-doorW * 0.5f, doorH, doorW * 0.5f, kChamH);
    }
    // The damp band along its foot.
    mb.texture = -1;
    for (float u0 : {-side, hole ? (hole == 1 ? kHalfW : doorW * 0.5f) : -side}) {
        const float u1 = hole ? (u0 < 0 ? (hole == 1 ? -kHalfW : -doorW * 0.5f) : side) : side;
        faceQuad(mb, f.at(s - 0.004f, u0, 0.0f), f.at(s - 0.004f, u1, 0.0f), f.at(s - 0.004f, u1, 0.28f), f.at(s - 0.004f, u0, 0.28f), n,
                 {0.16f, 0.16f, 0.15f}, Material::Plain);
        if (!hole)
            break;
    }
}

// A curve of track (and wire) through a chamber from arm a's mouth to arm b's.
void curve(MeshBuilder& mb, glm::vec3 c, int a, int b)
{
    const glm::vec3 da = kDirs[a], db = kDirs[b];
    const glm::vec3 m = c + (da + db) * kCham; // the curve's centre: radius kCham
    const int n = 14;
    for (float off : {-kGauge * 0.5f, kGauge * 0.5f, 0.0f})
        for (int i = 0; i < n; ++i) {
            auto pt = [&](int j) {
                const float t = 0.5f * kPi * float(j) / float(n);
                // From a's mouth (m - db*R... ) round to b's: the point at angle t from -db toward -da.
                const glm::vec3 radial = -db * std::cos(t) - da * std::sin(t);
                return m + radial * (kCham + off);
            };
            const glm::vec3 p = pt(i), q = pt(i + 1);
            if (off == 0.0f) {
                cylinderAlong(mb, p + glm::vec3(0, kWireY, 0), q + glm::vec3(0, kWireY, 0), 0.0055f, {0.30f, 0.20f, 0.12f}, Material::Plain, 4);
            } else {
                const glm::vec3 dir = glm::normalize(q - p), side = glm::cross(dir, glm::vec3(0, 1, 0)) * 0.02f;
                faceQuad(mb, p - side + glm::vec3(0, 0.1f, 0), q - side + glm::vec3(0, 0.1f, 0), q + side + glm::vec3(0, 0.1f, 0),
                         p + side + glm::vec3(0, 0.1f, 0), {0, 1, 0}, {0.30f, 0.29f, 0.28f}, Material::Plain);
                faceQuad(mb, p - side, q - side, q - side + glm::vec3(0, 0.1f, 0), p - side + glm::vec3(0, 0.1f, 0), -side, kSteel * 0.75f,
                         Material::Plain);
                faceQuad(mb, p + side, q + side, q + side + glm::vec3(0, 0.1f, 0), p + side + glm::vec3(0, 0.1f, 0), side, kSteel * 0.75f,
                         Material::Plain);
            }
        }
}

// A little electric locomotive, its trolley pole up to the wire, and two cars behind it.
void train(MeshBuilder& mb, const Frame& f, float s, uint64_t seed)
{
    const Surfaces& sf = surfaces();
    Random r(seed);
    auto box = [&](float s0, float u0, float v0, float s1, float u1, float v1, glm::vec3 c, int tex = -1) {
        const glm::vec3 a = f.at(s0, u0, v0), b = f.at(s1, u1, v1);
        solid(mb, glm::min(a, b), glm::max(a, b), c, Material::Plain, tex);
    };
    auto wheels = [&](float s0, float s1) {
        for (float ws : {s0 + 0.3f, s1 - 0.3f})
            for (float u : {-kGauge * 0.5f, kGauge * 0.5f})
                cylinderAlong(mb, f.at(ws, u - 0.04f, 0.2f), f.at(ws, u + 0.04f, 0.2f), 0.13f, {0.08f, 0.08f, 0.08f}, Material::Plain, 12);
    };
    // The locomotive: a steel body with a cab at each end, a dark green paint gone grey with dust.
    const glm::vec3 green{0.12f, 0.17f, 0.13f};
    box(s, -0.48f, 0.22f, s + 2.6f, 0.48f, 0.42f, {0.08f, 0.08f, 0.08f});
    box(s + 0.05f, -0.45f, 0.42f, s + 2.55f, 0.45f, 1.05f, green);
    box(s + 0.05f, -0.42f, 1.05f, s + 0.65f, 0.42f, 1.55f, green);
    box(s + 1.95f, -0.42f, 1.05f, s + 2.55f, 0.42f, 1.55f, green);
    box(s + 0.06f, -0.3f, 1.12f, s + 0.04f, 0.3f, 1.42f, {0.05f, 0.06f, 0.07f}); // the cab windows
    box(s + 2.56f, -0.3f, 1.12f, s + 2.54f, 0.3f, 1.42f, {0.05f, 0.06f, 0.07f});
    box(s + 0.0f, -0.12f, 0.85f, s + 0.06f, 0.12f, 0.97f, {0.70f, 0.62f, 0.45f}); // a headlamp, cold
    wheels(s, s + 2.6f);
    for (float e : {s, s + 2.6f})
        box(e - 0.12f, -0.12f, 0.25f, e + 0.0f + (e > s ? 0.12f : 0.0f), 0.12f, 0.4f, kSteel * 0.6f); // couplers
    // The trolley pole, sprung up against the wire.
    cylinderAlong(mb, f.at(s + 1.3f, 0.0f, 1.08f), f.at(s + 2.6f, 0.0f, kWireY - 0.05f), 0.02f, {0.10f, 0.10f, 0.10f}, Material::Plain, 6);
    cylinderAlong(mb, f.at(s + 2.6f, -0.04f, kWireY - 0.04f), f.at(s + 2.6f, 0.04f, kWireY - 0.04f), 0.035f, kBrass * 0.7f, Material::Plain, 8);
    // A car of coal and a car of crates.
    float t = s + 2.75f;
    box(t, -0.45f, 0.22f, t + 2.2f, 0.45f, 0.36f, {0.08f, 0.08f, 0.08f});
    box(t, -0.45f, 0.36f, t + 2.2f, -0.41f, 1.0f, {0.16f, 0.15f, 0.14f});
    box(t, 0.41f, 0.36f, t + 2.2f, 0.45f, 1.0f, {0.16f, 0.15f, 0.14f});
    box(t, -0.45f, 0.36f, t + 0.04f, 0.45f, 1.0f, {0.16f, 0.15f, 0.14f});
    box(t + 2.16f, -0.45f, 0.36f, t + 2.2f, 0.45f, 1.0f, {0.16f, 0.15f, 0.14f});
    for (int i = 0; i < 90; ++i) {
        const float sz = r.range(0.03f, 0.07f), g = r.range(0.04f, 0.09f);
        const float ss = r.range(t + 0.1f, t + 2.1f), uu = r.range(-0.36f, 0.36f);
        const float vv = 0.95f + 0.12f * (1.0f - std::abs(uu) / 0.4f) - 0.1f * std::abs((ss - t - 1.1f) / 1.1f);
        mb.ellipsoid(f.at(ss, uu, vv), {sz, sz * 0.7f, sz}, {g, g, g}, Material::Plain, 6, 3);
    }
    wheels(t, t + 2.2f);
    t += 2.35f;
    box(t, -0.45f, 0.22f, t + 2.2f, 0.45f, 0.4f, {0.22f, 0.19f, 0.15f}, sf.wood);
    for (int i = 0; i < 4; ++i) {
        const float a = t + 0.1f + 0.52f * float(i), h = r.range(0.35f, 0.55f);
        box(a, -0.4f, 0.4f, a + 0.48f, 0.4f, 0.4f + h, kWood * r.range(0.85f, 1.05f), sf.wood);
    }
    wheels(t, t + 2.2f);
    // A flat car of sacks (flour, sugar, coffee for the stores), roped down in two layers.
    t += 2.35f;
    box(t, -0.45f, 0.22f, t + 2.2f, 0.45f, 0.4f, {0.20f, 0.17f, 0.14f}, sf.wood);
    for (int layer = 0; layer < 2; ++layer)
        for (int i = 0; i < 4 - layer; ++i)
            for (float u : {-0.2f, 0.2f}) {
                const float a = t + 0.35f + 0.5f * float(i) + 0.25f * float(layer);
                // A burlap sack lying slumped across the car, its neck gathered and tied with twine,
                // the end hanging out over the side.
                const glm::vec3 sack = glm::vec3(0.19f, 0.15f, 0.095f) * r.range(0.8f, 1.0f);
                const float sg = u < 0.0f ? -1.0f : 1.0f, base = 0.4f + 0.17f * float(layer), at = a + r.range(-0.03f, 0.03f);
                struct R { float t, w, h, c; };
                static const R prof[] = {{-0.21f, 0.10f, 0.05f, 0.9f}, {-0.17f, 0.19f, 0.085f, 1.0f}, {-0.08f, 0.23f, 0.095f, 1.0f},
                                         {0.06f, 0.22f, 0.09f, 1.05f}, {0.14f, 0.16f, 0.07f, 1.0f}, {0.19f, 0.05f, 0.035f, 0.85f},
                                         {0.2f, 0.032f, 0.026f, -1.0f}, {0.215f, 0.032f, 0.026f, -1.0f}, {0.225f, 0.045f, 0.032f, 0.8f},
                                         {0.25f, 0.055f, 0.03f, 0.75f}, {0.26f, 0.0f, 0.0f, 0.7f}};
                std::vector<redline::LoftRing> rings;
                for (const R& q : prof) {
                    const float w = q.w * r.range(0.9f, 1.1f), h = q.h * r.range(0.85f, 1.05f);
                    const float sag = q.t > 0.18f ? -0.03f : 0.0f; // the neck flops down
                    rings.push_back({f.at(at, sg * (0.22f + q.t), base + h + sag), w, h,
                                     q.c < 0.0f ? glm::vec3(0.30f, 0.26f, 0.17f) : sack * q.c});
                }
                mb.loft(rings, f.d, {0, 1, 0}, 16, Material::Plain, false, false);
            }
    for (float a : {t + 0.7f, t + 1.5f})
        cylinderAlong(mb, f.at(a, -0.46f, 0.4f), f.at(a, 0.0f, 0.86f), 0.008f, {0.30f, 0.26f, 0.18f}, Material::Plain, 3),
            cylinderAlong(mb, f.at(a, 0.0f, 0.86f), f.at(a, 0.46f, 0.4f), 0.008f, {0.30f, 0.26f, 0.18f}, Material::Plain, 3);
    wheels(t, t + 2.2f);
}

// A caged bulb on a bracket off the wall (the bulb itself glows: UndergroundMeshes' glow).
void cagedBulb(MeshBuilder& mb, glm::vec3 at, glm::vec3 toWall)
{
    cylinderAlong(mb, at + toWall * 0.25f + glm::vec3(0, 0.08f, 0), at + glm::vec3(0, 0.08f, 0), 0.01f, kSteel * 0.5f, Material::Plain, 4);
    mb.cylinder(at + glm::vec3(0, 0.04f, 0), 0.03f, 0.05f, {0.12f, 0.12f, 0.12f}, Material::Plain, 8);
    for (int k = 0; k < 4; ++k) {
        const float t = kPi * 0.5f * float(k);
        const glm::vec3 o{std::cos(t) * 0.055f, 0.0f, std::sin(t) * 0.055f};
        cylinderAlong(mb, at + o + glm::vec3(0, 0.05f, 0), at + o * 0.6f - glm::vec3(0, 0.1f, 0), 0.003f, {0.1f, 0.1f, 0.1f}, Material::Plain, 3);
    }
}

} // namespace

std::vector<Site> makeFreightTunnels(const World& w)
{
    std::vector<Site> out;
    if (w.springfield())
        return out;
    for (const Node& n : nodes()) {
        const glm::vec2 x = crossing(w, n.lx, n.lz);
        const int bx = w.blockX(x.x + 0.5f), bz = w.blockZ(x.y + 0.5f);
        if (w.blockKind(bx, bz) != BlockKind::Urban)
            continue; // its way in must stand in a town block (that's where sites are built)
        Site s;
        s.kind = SiteKind::FreightTunnel;
        s.id = 0xF7E16000ull + uint64_t(n.lx * 1000 + n.lz);
        s.origin = {x.x + 0.5f, streets::roadHeight(w, x), x.y + 0.5f};
        s.turn = 0;
        s.floor = F;
        s.paved = true;
        const glm::vec3 c{-0.5f, F, -0.5f}; // the crossing, on the invert
        const std::string ew = w.streetNameX(n.lz, n.lx), ns = w.streetNameZ(n.lx, n.lz);
        s.name = "the freight tunnels under " + ns + " and " + ew;
        s.rooms.push_back({{c + glm::vec3(-kCham, 0, -kCham), c + glm::vec3(kCham, kChamH, kCham)}, "the junction"});
        for (int k = 0; k < 4; ++k) {
            const Frame f = armFrame(c, k);
            auto room = [&](float s0, float s1, float halfW, float h, const char* name) {
                const glm::vec3 a = f.at(s0, -halfW, 0.0f), b = f.at(s1, halfW, h);
                s.rooms.push_back({{glm::min(a, b), glm::max(a, b)}, name});
            };
            switch (n.arm[k]) {
            case Arm::Loop: room(kCham, kHalfLink, kHalfW, kWall + kCrown, "the freight tunnel"); break;
            case Arm::Stub: room(kCham, kCham + 9.0f, kHalfW, kWall + kCrown, "the freight tunnel"); break;
            case Arm::Spur: room(kCham, kCham + 22.0f, kHalfW, kWall + kCrown, "the freight tunnel"); break;
            case Arm::Basement: {
                room(kCham, kCham + 5.0f, 0.75f, 2.2f, "the adit");
                room(kCham + 5.0f, kCham + 16.0f, 5.0f, 3.6f, n.basement);
                // The bulkhead door at the chamber's wall: steel, dogged shut, swinging into the adit.
                Door d;
                d.kind = DoorKind::Hinged;
                d.look = 3;
                d.hinge = f.at(kCham + 0.06f, 0.6f, 0.0f);
                d.across = -f.side * 1.2f;
                d.up = {0.0f, 2.1f, 0.0f};
                d.inward = f.d;
                d.thickness = 0.06f;
                d.openAngle = -1.55f;
                d.speed = 0.6f;
                d.handle = f.at(kCham - 0.3f, -0.3f, 1.0f);
                d.colour = {0.24f, 0.26f, 0.24f};
                s.doors.push_back(d);
                s.lamps.push_back({LightKind::Bulb, f.at(kCham + 10.5f, -2.0f, 3.25f), {}, 7.5f, int(s.rooms.size()) - 1});
                s.lamps.push_back({LightKind::Bulb, f.at(kCham + 10.5f, 2.6f, 3.25f), {}, 7.5f, int(s.rooms.size()) - 1});
                // Down the middle aisle too, by the door and at the far end, so the stock can be found.
                s.lamps.push_back({LightKind::Bulb, f.at(kCham + 6.8f, 0.3f, 3.25f), {}, 6.5f, int(s.rooms.size()) - 1});
                s.lamps.push_back({LightKind::Bulb, f.at(kCham + 14.2f, 0.3f, 3.25f), {}, 6.5f, int(s.rooms.size()) - 1});
                break;
            }
            case Arm::Entrance: {
                room(kCham, kCham + kAdit, 0.75f, 2.2f, "the adit");
                // The shaft up to the street: an iron ladder to a manhole lid in the road.
                const glm::vec3 a = f.at(kCham + kAdit, -0.75f, 0.0f), b = f.at(kCham + kAdit + 1.5f, kShaftU1, -F - 0.12f); // stops under the road: its light mustn't tint the street
                s.rooms.push_back({{glm::min(a, b), glm::max(a, b)}, "the shaft"});
                // A manhole in the street: its lid lies flush with the road (crowned: lower off the centre line).
                const glm::vec3 hw = s.origin + f.at(kCham + kAdit + 0.71f, kHatchU, 0.0f);
                const float walk = streets::roadHeight(w, {hw.x, hw.z}) - s.origin.y + 0.004f;
                const glm::vec3 h0 = f.at(kCham + kAdit + 0.4f, kHatchU - 0.31f, 0.0f), h1 = f.at(kCham + kAdit + 1.02f, kHatchU + 0.31f, 0.0f);
                Box cut{glm::min(h0, h1), glm::max(h0, h1)};
                cut.lo.y = cut.hi.y = 0.0f;
                s.cuts.push_back(cut);
                Door h;
                h.kind = DoorKind::Hatch;
                h.hinge = {cut.lo.x, walk + 0.01f, cut.hi.z};
                h.across = {cut.hi.x - cut.lo.x, 0.0f, 0.0f};
                h.up = {0.0f, 0.0f, -(cut.hi.z - cut.lo.z)};
                h.inward = {0.0f, -1.0f, 0.0f};
                h.thickness = 0.04f;
                h.openAngle = -1.75f;
                h.speed = 1.0f;
                h.handle = {(cut.lo.x + cut.hi.x) * 0.5f, walk, (cut.lo.z + cut.hi.z) * 0.5f};
                h.colour = {0.10f, 0.10f, 0.095f}; // cast iron, worn bright only where tyres run
                h.look = 1;                         // round
                s.doors.push_back(h);
                Ladder lad;
                lad.bottom = f.at(kCham + kAdit + 0.6f, kHatchU, 0.0f);
                lad.top = f.at(kCham + kAdit + 0.8f, kHatchU, 0.0f);
                lad.top.y = walk;
                lad.top = lad.top + f.d * 1.2f; // stepped off onto the road beyond the hatch
                lad.hatch = int(s.doors.size()) - 1;
                s.ladders.push_back(lad);
                s.lamps.push_back({LightKind::Bulb, f.at(kCham + 8.6f, 0.0f, 2.05f), {}, 5.0f, int(s.rooms.size()) - 2});
                s.lamps.push_back({LightKind::Bulb, f.at(kCham + 3.0f, 0.0f, 2.05f), {}, 5.0f, int(s.rooms.size()) - 2});
                break;
            }
            default: break;
            }
            // Lamps down the bores.
            const float len = n.arm[k] == Arm::Loop ? kHalfLink : n.arm[k] == Arm::Stub ? kCham + 9.0f : n.arm[k] == Arm::Spur ? kCham + 22.0f : 0.0f;
            for (float t = kCham + 4.0f; t < len - 1.0f; t += 8.0f)
                s.lamps.push_back({LightKind::Bulb, f.at(t, -0.72f, 1.78f), {}, 8.5f, -1});
        }
        for (const glm::vec2& g : {glm::vec2(-1.9f, -1.9f), glm::vec2(1.9f, -1.9f), glm::vec2(-1.9f, 1.9f), glm::vec2(1.9f, 1.9f)})
            s.lamps.push_back({LightKind::Bulb, c + glm::vec3(g.x, vaultAt(g.x, g.y) - 0.3f, g.y), {}, 6.5f, 0});
        for (Lamp& l : s.lamps)
            if (l.room < 0)
                l.room = s.roomAt(s.toWorld(l.at), 0.1f);
        if (n.lx == 136 && n.lz == kZ0)
            s.loot.push_back({"old_coin", c + glm::vec3(0.5f, 0.0f, kCham + 12.0f), 0.3f});
        finishSite(s);
        out.push_back(std::move(s));
    }
    return out;
}

void buildFreightTunnel(MeshBuilder& mb, const World& w, const Site& s, bool far)
{
    if (far)
        return;
    const Surfaces& sf = surfaces();
    const size_t first = mb.vertexCount();
    (void)first;
    Node n;
    for (const Node& m : nodes())
        if (s.id == 0xF7E16000ull + uint64_t(m.lx * 1000 + m.lz))
            n = m;
    const glm::vec3 c{-0.5f, F, -0.5f};
    const glm::vec3 paintC{0.66f, 0.64f, 0.56f};
    // The chamber: floor, flat roof on steel beams, its four walls.
    mb.texture = sf.concrete;
    faceQuad(mb, c + glm::vec3(-kCham, 0, -kCham), c + glm::vec3(kCham, 0, -kCham), c + glm::vec3(kCham, 0, kCham), c + glm::vec3(-kCham, 0, kCham),
             {0, 1, 0}, kRawConcrete * 0.7f, Material::Plain);
    // The groin vault: the bores' barrels crossing, sooty where the wires ran.
    mb.texture = sf.plaster;
    {
        // Smooth normals from the vault's slope, so the barrels shade as curves, not facets.
        const int N = 30;
        auto pos = [&](int i, int j) {
            const float x = -kCham + 2.0f * kCham * float(i) / float(N), z = -kCham + 2.0f * kCham * float(j) / float(N);
            return glm::vec3(x, vaultAt(x, z), z);
        };
        auto nrm = [&](glm::vec3 p) {
            const float e = 0.01f;
            const float dx = (vaultAt(p.x + e, p.z) - vaultAt(p.x - e, p.z)) / (2.0f * e), dz = (vaultAt(p.x, p.z + e) - vaultAt(p.x, p.z - e)) / (2.0f * e);
            return glm::normalize(glm::vec3(dx, -1.0f, dz));
        };
        const uint32_t base = uint32_t(mb.vertexCount());
        for (int j = 0; j <= N; ++j)
            for (int i = 0; i <= N; ++i) {
                const glm::vec3 p = pos(i, j);
                const float soot = std::min(std::abs(p.x), std::abs(p.z)) < 0.3f ? 0.6f : std::min(std::abs(p.x), std::abs(p.z)) < 0.55f ? 0.8f : 1.0f;
                redline::Vertex v;
                v.position = c + p;
                v.normal = nrm(p);
                v.color = kWhitewash * 0.9f * soot;
                v.material = float(Material::Plain);
                v.uv = glm::vec2(p.x, p.z) + glm::vec2(0.0f, p.y * 0.5f);
                v.layer = float(sf.plaster);
                mb.vertex(v);
            }
        for (int j = 0; j < N; ++j)
            for (int i = 0; i < N; ++i) {
                const uint32_t a = base + uint32_t(j * (N + 1) + i), b = a + 1, d = a + uint32_t(N + 1), e = d + 1;
                // Wound to face down (seen from below).
                mb.addTriangle(a, b, d);
                mb.addTriangle(b, e, d);
            }
    }
    mb.texture = -1;
    int straightPair = -1;
    for (int k = 0; k < 4; ++k) {
        const Arm a = n.arm[k];
        const int hole = (a == Arm::Loop || a == Arm::Stub || a == Arm::Spur) ? 1 : (a == Arm::Basement || a == Arm::Entrance) ? 2 : 0;
        chamberWall(mb, c, k, hole, a == Arm::Basement ? 1.2f : 1.5f, 2.2f);
        const Frame f = armFrame(c, k);
        const uint64_t seed = hashOf(s.id, uint64_t(k));
        switch (a) {
        case Arm::Loop:
            bore(mb, f, kCham, kHalfLink, seed);
            if (n.lx == 136 && n.lz == kZ1 && k == 0)
                train(mb, f, kCham + 2.2f, seed); // a train stood waiting under Thirty-Fifth-ish, just out of the junction
            break;
        case Arm::Stub:
            bore(mb, f, kCham, kCham + 9.0f, seed);
            bulkheadWall(mb, f, kCham + 9.0f);
            break;
        case Arm::Spur:
            bore(mb, f, kCham, kCham + 22.0f, seed);
            bulkheadWall(mb, f, kCham + 22.0f);
            train(mb, f, kCham + 13.5f, seed);
            break;
        case Arm::Basement:
        case Arm::Entrance: {
            // The adit: a plain concrete passage.
            const float len = a == Arm::Basement ? 5.0f : kAdit, half = 0.75f, h = 2.2f;
            Paint p;
            p.wallLow = kRawConcrete * 0.5f;
            p.wallHigh = kRawConcrete * 0.72f;
            p.floor = kRawConcrete * 0.7f;
            p.ceiling = kRawConcrete * 0.6f;
            p.dado = 0.3f;
            p.wallTex = sf.concreteWall;
            p.floorTex = sf.concrete;
            const glm::vec3 lo = f.at(kCham, -half, 0.0f), hi = f.at(kCham + len, half, h);
            const Box adit{glm::min(lo, hi), glm::max(lo, hi)};
            // Openings: into the chamber, and at the far end.
            std::vector<Box> open;
            {
                const glm::vec3 o0 = f.at(kCham - 0.05f, -half + 0.01f, 0.0f), o1 = f.at(kCham + 0.05f, half - 0.01f, h - 0.01f);
                open.push_back({glm::min(o0, o1), glm::max(o0, o1)});
                const glm::vec3 e0 = f.at(kCham + len - 0.05f, -half + 0.01f, 0.0f), e1 = f.at(kCham + len + 0.05f, half - 0.01f, h - 0.01f);
                open.push_back({glm::min(e0, e1), glm::max(e0, e1)});
            }
            shell(mb, adit, open, p);
            if (a == Arm::Basement) {
                // The subbasement: brick walls, a boarded floor gone grey, columns, what it held.
                const glm::vec3 r0 = f.at(kCham + len, -5.0f, 0.0f), r1 = f.at(kCham + len + 11.0f, 5.0f, 3.6f);
                const Box room{glm::min(r0, r1), glm::max(r0, r1)};
                Paint bp;
                bp.wallLow = glm::vec3(0.30f, 0.27f, 0.25f);
                bp.wallHigh = glm::vec3(0.66f, 0.62f, 0.56f); // whitewash over brick
                bp.floor = kRawConcrete * 0.72f;
                bp.ceiling = kRawConcrete * 0.55f;
                bp.dado = 0.9f;
                bp.wallTex = sf.brickRed;
                bp.floorTex = sf.concrete;
                std::vector<Box> o2{open[1]};
                shell(mb, room, o2, bp);
                Random r(seed);
                // Steel columns down the middle.
                for (float t : {kCham + len + 3.7f, kCham + len + 7.4f})
                    for (float u : {-1.8f, 1.8f}) {
                        const glm::vec3 b = f.at(t, u, 0.0f);
                        solid(mb, b - glm::vec3(0.12f, 0, 0.12f), b + glm::vec3(0.12f, 3.6f, 0.12f), kSteel * 0.5f);
                    }
                // The way up into the building, bricked up when the tunnels closed, and a warning painted over it.
                const float sEnd = kCham + len + 11.0f;
                {
                    const glm::vec3 b0 = f.at(sEnd - 0.02f, 2.6f, 0.0f), b1 = f.at(sEnd - 0.1f, 3.9f, 2.3f);
                    solid(mb, glm::min(b0, b1), glm::max(b0, b1), kBrick * 0.7f, Material::Plain, sf.brickDark);
                    const glm::vec3 l0 = f.at(sEnd - 0.1f, 2.5f, 2.3f), l1 = f.at(sEnd - 0.16f, 4.0f, 2.45f);
                    solid(mb, glm::min(l0, l1), glm::max(l0, l1), kSteel * 0.5f); // the old lintel
                    paint(mb, f.at(sEnd - 0.105f, 3.25f, 1.4f), -f.d, "NO ADMITTANCE", 0.12f, {0.55f, 0.16f, 0.10f});
                }
                if (std::string(n.basement).find("paper") != std::string::npos) {
                    // Rolls of newsprint stacked on end and on their sides.
                    for (int i = 0; i < 14; ++i) {
                        const float t = kCham + len + 1.0f + 1.0f * float(i % 7), u = (i < 7 ? -3.6f : 3.4f);
                        mb.cylinder(f.at(t, u, 0.0f), 0.42f, 1.3f, glm::vec3(0.62f, 0.58f, 0.48f) * r.range(0.85f, 1.0f), Material::Plain, 16);
                        if (r.chance(0.6f))
                            mb.cylinder(f.at(t, u, 1.3f), 0.42f, 1.3f, glm::vec3(0.62f, 0.58f, 0.48f) * r.range(0.85f, 1.0f), Material::Plain, 16);
                    }
                    for (int i = 0; i < 3; ++i)
                        cylinderAlong(mb, f.at(kCham + len + 3.0f + 1.0f * float(i), -0.6f, 0.42f), f.at(kCham + len + 3.0f + 1.0f * float(i), 0.7f, 0.42f),
                                      0.42f, {0.60f, 0.56f, 0.47f}, Material::Plain, 16);
                } else if (std::string(n.basement).find("dry-goods") != std::string::npos) {
                    // The dry-goods store's overflow: timber racks of cloth on the bolt down both walls, hat
                    // boxes stacked on top, and the floor full: trunks, crates off the last train, a roll of
                    // carpet, a dressmaker's form under a dust sheet.
                    const glm::vec3 cloth[] = {{0.30f, 0.12f, 0.10f}, {0.16f, 0.20f, 0.30f}, {0.48f, 0.44f, 0.36f}, {0.20f, 0.26f, 0.18f},
                                               {0.36f, 0.30f, 0.22f}, {0.12f, 0.12f, 0.14f}, {0.52f, 0.40f, 0.30f}, {0.40f, 0.18f, 0.24f}};
                    for (float u : {-4.95f, 4.3f}) {
                        const float u0 = u, u1 = u + 0.65f;
                        const float t0 = kCham + len + 0.5f, t1 = kCham + len + 10.0f;
                        auto bx = [&](float s0, float a0, float v0, float s1, float a1, float v1, glm::vec3 col, int tex) {
                            const glm::vec3 p0 = f.at(s0, a0, v0), p1 = f.at(s1, a1, v1);
                            solid(mb, glm::min(p0, p1), glm::max(p0, p1), col, Material::Plain, tex);
                        };
                        for (float t = t0; t <= t1 + 0.01f; t += (t1 - t0) / 5.0f) // uprights
                            for (float a : {u0, u1 - 0.05f})
                                bx(t - 0.03f, a, 0.0f, t + 0.03f, a + 0.05f, 2.35f, kWood * 0.5f, sf.wood);
                        for (int lv = 0; lv < 4; ++lv) {
                            const float y = 0.12f + 0.55f * float(lv);
                            bx(t0, u0, y, t1, u1, y + 0.03f, kWood * 0.55f, sf.wood);
                            // Bolts of cloth lying end-out, two or three deep.
                            for (float t = t0 + 0.12f; t < t1 - 0.1f; t += r.range(0.13f, 0.2f)) {
                                if (r.chance(0.12f))
                                    continue; // a gap where some were sold
                                const float rad = r.range(0.055f, 0.075f);
                                const glm::vec3 col = cloth[r.next() % 8] * r.range(0.8f, 1.05f);
                                cylinderAlong(mb, f.at(t, u0 + 0.03f, y + 0.03f + rad), f.at(t, u1 - 0.04f, y + 0.03f + rad), rad, col, Material::Plain, 24);
                                // The board in its middle, pale at the end.
                                const glm::vec3 e = f.at(t, (u0 < 0.0f ? u1 - 0.035f : u0 + 0.025f), y + 0.03f + rad);
                                const glm::vec3 b0 = e - glm::vec3(0.0f, rad * 0.82f, 0.0f) - f.d * 0.006f - f.side * 0.012f,
                                                b1 = e + glm::vec3(0.0f, rad * 0.82f, 0.0f) + f.d * 0.006f + f.side * 0.012f;
                                solid(mb, glm::min(b0, b1), glm::max(b0, b1), {0.50f, 0.47f, 0.40f}); // the flat card it's wound on
                            }
                        }
                        // Hat boxes on top of the racks, round and striped, stacked two and three high.
                        for (float t = t0 + 0.3f; t < t1 - 0.2f; t += r.range(0.45f, 0.6f)) {
                            float y = 2.38f;
                            const int high = 1 + int(r.next() % 3);
                            for (int k = 0; k < high; ++k) {
                                const float rad = r.range(0.17f, 0.21f), hh = r.range(0.16f, 0.22f);
                                const glm::vec3 base = f.at(t + r.range(-0.03f, 0.03f), (u0 + u1) * 0.5f, y);
                                const glm::vec3 col = (r.chance(0.5f) ? glm::vec3(0.55f, 0.47f, 0.36f) : glm::vec3(0.30f, 0.34f, 0.36f)) * r.range(0.85f, 1.0f);
                                mb.cylinder(base, rad, hh, col, Material::Plain, 18);
                                mb.cylinder(base + glm::vec3(0, hh - 0.035f, 0), rad + 0.008f, 0.04f, col * 0.7f, Material::Plain, 18); // the lid
                                y += hh + 0.005f;
                            }
                        }
                    }
                    // Trunks: canvas-covered, wooden ribs, brass corners and a leather handle.
                    for (int i = 0; i < 5; ++i) {
                        const float t = kCham + len + 2.2f + 1.5f * float(i) + r.range(-0.2f, 0.2f), u = (i % 2 ? 2.5f : -3.4f) + r.range(-0.2f, 0.2f);
                        const glm::vec3 b = f.at(t, u, 0.0f);
                        const glm::vec3 col = (i % 3 == 0 ? glm::vec3(0.22f, 0.16f, 0.10f) : i % 3 == 1 ? glm::vec3(0.16f, 0.20f, 0.14f) : glm::vec3(0.32f, 0.26f, 0.18f));
                        const glm::vec3 half = glm::abs(f.d) * 0.45f + glm::abs(f.side) * 0.3f;
                        const float hgt = r.range(0.5f, 0.62f);
                        solid(mb, b - glm::vec3(half.x, 0, half.z), b + glm::vec3(half.x, hgt, half.z), col);
                        for (float o : {-0.28f, 0.0f, 0.28f}) { // the ribs
                            const glm::vec3 rc = b + f.d * o;
                            solid(mb, rc - glm::vec3(std::abs(f.side.x) * 0.31f + std::abs(f.d.x) * 0.025f, -0.0f, std::abs(f.side.z) * 0.31f + std::abs(f.d.z) * 0.025f),
                                  rc + glm::vec3(std::abs(f.side.x) * 0.31f + std::abs(f.d.x) * 0.025f, hgt + 0.01f, std::abs(f.side.z) * 0.31f + std::abs(f.d.z) * 0.025f),
                                  kWood * 0.55f, Material::Plain, sf.wood);
                        }
                        for (float sx : {-1.0f, 1.0f})
                            for (float sz : {-1.0f, 1.0f})
                                solid(mb, b + glm::vec3(sx * half.x, hgt, sz * half.z) - glm::vec3(0.04f, 0.04f, 0.04f),
                                      b + glm::vec3(sx * half.x, hgt, sz * half.z) + glm::vec3(0.04f, 0.01f, 0.04f), kBrass * 0.7f);
                        if (i == 1) // one stacked on another
                            solid(mb, b - glm::vec3(half.x * 0.85f, -hgt, half.z * 0.85f), b + glm::vec3(half.x * 0.85f, hgt + 0.42f, half.z * 0.85f),
                                  glm::vec3(0.36f, 0.28f, 0.20f));
                    }
                    // Crates off the last train, stencilled lids, some stacked; one prised open, straw spilling.
                    for (int i = 0; i < 9; ++i) {
                        const float t = kCham + len + 0.9f + 0.62f * float(i % 5), u = -1.3f + 0.66f * float(i / 5);
                        const float hgt = r.range(0.45f, 0.6f);
                        const glm::vec3 b = f.at(t, u, 0.0f);
                        solid(mb, b - glm::vec3(0.28f, 0.0f, 0.28f), b + glm::vec3(0.28f, hgt, 0.28f), kWood * r.range(0.55f, 0.75f), Material::Plain, sf.wood);
                        if (i % 3 == 0)
                            solid(mb, b + glm::vec3(-0.24f, hgt, -0.22f), b + glm::vec3(0.22f, hgt + 0.4f, 0.24f), kWood * r.range(0.5f, 0.7f),
                                  Material::Plain, sf.wood);
                        if (i == 7)
                            for (int k = 0; k < 14; ++k)
                                mb.ellipsoid(b + glm::vec3(r.range(-0.4f, 0.4f), 0.02f, r.range(-0.4f, 0.4f)), {0.08f, 0.015f, 0.05f},
                                             glm::vec3(0.55f, 0.47f, 0.28f) * r.range(0.8f, 1.0f), Material::Plain, 6, 3);
                    }
                    // A roll of carpet along the floor, and a dressmaker's form under a dust sheet.
                    cylinderAlong(mb, f.at(kCham + len + 6.0f, 1.0f, 0.16f), f.at(kCham + len + 9.4f, 1.15f, 0.16f), 0.16f, {0.20f, 0.075f, 0.065f}, Material::Plain, 14);
                    {
                        const glm::vec3 b = f.at(kCham + len + 9.2f, -1.4f, 0.0f);
                        cylinderAlong(mb, b, b + glm::vec3(0, 0.9f, 0), 0.015f, {0.1f, 0.08f, 0.06f}, Material::Plain, 5);
                        mb.ellipsoid(b + glm::vec3(0, 1.28f, 0), {0.2f, 0.42f, 0.16f}, {0.62f, 0.60f, 0.55f}, Material::Plain, 12, 8);
                        mb.cylinder(b + glm::vec3(0, 0.6f, 0), 0.28f, 0.62f, {0.60f, 0.58f, 0.53f}, Material::Plain, 14, false, false); // the sheet hanging down
                    }
                } else {
                    // Coal: a bunker against the side wall under the hopper the cars tipped into.
                    const glm::vec3 b0 = f.at(kCham + len + 1.0f, 2.95f, 0.0f), b1 = f.at(kCham + len + 6.0f, 3.05f, 1.25f);
                    solid(mb, glm::min(b0, b1), glm::max(b0, b1), {0.26f, 0.22f, 0.18f}, Material::Plain, sf.wood); // the bunker's boards
                    const glm::vec3 c0 = f.at(kCham + len + 1.0f, 3.05f, 0.0f), c1 = f.at(kCham + len + 6.0f, 4.95f, 1.1f);
                    solid(mb, glm::min(c0, c1), glm::max(c0, c1), {0.05f, 0.05f, 0.05f});
                    for (int i = 0; i < 160; ++i) {
                        const float t = r.range(kCham + len + 1.0f, kCham + len + 6.0f), u = r.range(2.6f, 4.9f);
                        const float h2 = 1.2f * std::clamp((u - 2.6f) / 0.8f, 0.0f, 1.0f);
                        const float sz = r.range(0.03f, 0.07f), g = r.range(0.04f, 0.09f);
                        mb.ellipsoid(f.at(t, u, h2 + sz * 0.3f), {sz, sz * 0.7f, sz}, {g, g, g}, Material::Plain, 6, 3);
                    }
                    // The hopper overhead and its chute.
                    const glm::vec3 h0 = f.at(kCham + len + 2.0f, 3.2f, 2.6f), h1 = f.at(kCham + len + 5.0f, 4.9f, 3.58f);
                    solid(mb, glm::min(h0, h1), glm::max(h0, h1), kSteel * 0.45f);
                    // Ash cans waiting for the train out.
                    for (int i = 0; i < 4; ++i)
                        mb.cylinder(f.at(kCham + len + 1.0f + 0.6f * float(i), -4.4f, 0.0f), 0.25f, 0.68f, {0.16f, 0.16f, 0.15f}, Material::Plain, 14);
                }
                for (const Lamp& l : s.lamps)
                    if (l.room >= 0 && s.rooms[size_t(l.room)].name == n.basement)
                        cagedBulb(mb, l.at, {0, 1, 0});
                // Painted over the bulkhead, inside: whose door this is.
                const std::string who = upper(std::string(n.basement).substr(4));
                const float hh = 0.16f;
                paint(mb, f.at(kCham + len + 0.01f, 0.0f, 2.7f), f.d, who, hh, paintC * 0.9f);
            } else {
                // The shaft: concrete, the ladder's rungs set in the wall.
                const glm::vec3 a0 = f.at(kCham + len, -0.75f, 0.0f), a1 = f.at(kCham + len + 1.5f, kShaftU1, -F);
                const Box shaft{glm::min(a0, a1), glm::max(a0, a1)};
                std::vector<Box> o2{open[1]};
                Box top;
                const glm::vec3 t0 = f.at(kCham + kAdit + 0.4f, kHatchU - 0.31f, -F - 0.5f), t1 = f.at(kCham + kAdit + 1.02f, kHatchU + 0.31f, -F + 1.0f);
                top = {glm::min(t0, t1), glm::max(t0, t1)};
                o2.push_back(top);
                Paint sp = p;
                shell(mb, shaft, o2, sp, false, 1u << 3);
                // The roof of the shaft round the hatch (the road's slab).
                const glm::vec3 hw = s.origin + f.at(kCham + kAdit + 0.71f, kHatchU, 0.0f);
                const float road = streets::roadHeight(w, {hw.x, hw.z}) - s.origin.y;
                const float y0 = -F - 0.25f, y1 = -F + road - 0.03f; // just under the road's surface
                // A patch of newer asphalt over the shaft, the lid's iron frame set in it.
                const float L0 = kCham + len, L1 = kCham + len + 1.5f, H0 = kCham + kAdit + 0.4f, H1 = kCham + kAdit + 1.02f;
                const float U0 = kHatchU - 0.31f, U1 = kHatchU + 0.31f;
                for (const glm::vec4& q : {glm::vec4(L0, -0.75f, H0, kShaftU1), glm::vec4(H1, -0.75f, L1, kShaftU1), glm::vec4(H0, -0.75f, H1, U0),
                                           glm::vec4(H0, U1, H1, kShaftU1)}) {
                    const glm::vec3 q0 = f.at(q.x, q.y, y0), q1 = f.at(q.z, q.w, y1);
                    solid(mb, glm::min(q0, q1), glm::max(q0, q1), glm::vec3(0.42f, 0.42f, 0.43f), Material::Plain, sf.asphalt);
                }
                {
                    const glm::vec3 mid = f.at((H0 + H1) * 0.5f, kHatchU, -F + road + 0.003f);
                    // The iron frame's rim; round it a hand-raked patch of newer, blacker asphalt, its
                    // edge ragged where it was cut and filled, sealed with a band of tar.
                    const int seg = 40;
                    Random pr(s.id ^ 0x9A7C4ull);
                    std::vector<float> edge(seg);
                    for (int i = 0; i < seg; ++i) {
                        // A saw-cut square (the road crew's cut round the frame), its corners crumbled round and
                        // its sides wandering a little where the saw drifted.
                        const float t = 2.0f * kPi * float(i) / float(seg), c = std::abs(std::cos(t)), sn = std::abs(std::sin(t));
                        edge[size_t(i)] = 0.64f / std::pow(std::pow(c, 6.0f) + std::pow(sn, 6.0f), 1.0f / 6.0f) +
                                          0.012f * std::sin(float(i) * 1.7f + 0.4f) + pr.range(-0.008f, 0.008f);
                    }
                    // Each corner set on the crowned road where it lies (the patch is wider than the camber is flat).
                    auto on = [&](glm::vec3 q, float lift) {
                        q.y += streets::roadHeight(w, {s.origin.x + q.x, s.origin.z + q.z}) - s.origin.y - road + lift;
                        return q;
                    };
                    for (int i = 0; i < seg; ++i) {
                        const float t0 = 2.0f * kPi * float(i) / float(seg), t1 = 2.0f * kPi * float(i + 1) / float(seg);
                        const glm::vec3 e0{std::cos(t0), 0.0f, std::sin(t0)}, e1{std::cos(t1), 0.0f, std::sin(t1)};
                        const float r0 = edge[size_t(i)], r1 = edge[size_t((i + 1) % seg)];
                        mb.texture = -1;
                        faceQuad(mb, mid + e0 * 0.295f, mid + e1 * 0.295f, mid + e1 * 0.335f, mid + e0 * 0.335f, {0, 1, 0}, {0.08f, 0.075f, 0.07f},
                                 Material::Plain);
                        mb.texture = sf.asphalt;
                        faceQuad(mb, on(mid + e0 * 0.335f, 0.0f), on(mid + e1 * 0.335f, 0.0f), on(mid + e1 * (r1 - 0.015f), 0.0f),
                                 on(mid + e0 * (r0 - 0.015f), 0.0f), {0, 1, 0}, glm::vec3(0.36f, 0.36f, 0.37f) * pr.range(0.95f, 1.02f), Material::Plain);
                        faceQuad(mb, on(mid + e0 * (r0 - 0.015f), 0.0005f), on(mid + e1 * (r1 - 0.015f), 0.0005f), on(mid + e1 * (r1 + 0.02f), -0.001f),
                                 on(mid + e0 * (r0 + 0.02f), -0.001f), {0, 1, 0}, glm::vec3(0.09f, 0.09f, 0.09f),
                                 Material::Plain); // the tar seal, lapping onto the old road
                    }
                    mb.texture = -1;
                }
                ladder(mb, f.at(kCham + len + 1.45f, kHatchU - 0.22f, 0.0f), f.side * 0.45f, -F + road - 0.06f, {0.22f, 0.21f, 0.2f}); // stops under the lid
                paint(mb, f.at(kCham + 2.8f, -0.745f, 1.5f), f.side, "UP TO " + upper(w.streetNameZ(n.lx, n.lz)), 0.12f, paintC * 0.9f);
            }
            break;
        }
        default: break;
        }
        // Painted over the mouth, inside the chamber: the street the bore runs under.
        if (a == Arm::Loop || a == Arm::Stub || a == Arm::Spur) {
            std::string name = upper(streetOver(w, n, k));
            if (a == Arm::Stub)
                name += " - CLOSED";
            if (a == Arm::Spur)
                name = "CAR SPUR";
            const float h0 = a == Arm::Spur ? 0.17f : 0.2f, wdt = paintWidth(name, h0), hh = h0 * std::min(1.0f, 4.2f / std::max(wdt, 0.01f));
            paint(mb, f.at(kCham - 0.01f, 0.0f, kWall + kCrown + (a == Arm::Spur ? 0.12f : 0.2f)), -f.d, name, hh, paintC);
            // An arrow under it, and the next junction's crossing street.
            straightPair = straightPair < 0 && a == Arm::Loop ? k : straightPair;
        }
    }
    // The crossing itself, painted large on one wall without a bore.
    {
        int k = -1;
        for (int j = 0; j < 4; ++j)
            if (n.arm[j] == Arm::None)
                k = j;
        const std::string here = upper(w.streetNameZ(n.lx, n.lz)) + " & " + upper(w.streetNameX(n.lz, n.lx));
        int door = -1, spur = -1;
        for (int j = 0; j < 4; ++j) {
            if (n.arm[j] == Arm::Basement || n.arm[j] == Arm::Entrance)
                door = door < 0 ? j : door;
            if (n.arm[j] == Arm::Spur)
                spur = j;
        }
        auto put = [&](int j, float y, float hh, float room) {
            const Frame f = armFrame(c, j);
            const float scale = std::min(1.0f, room / std::max(paintWidth(here, hh), 0.01f));
            paint(mb, f.at(kCham - 0.01f, 0.0f, y), -f.d, here, hh * scale, paintC);
        };
        if (k >= 0)
            put(k, 1.75f, 0.24f, 5.4f); // large on a blank wall
        else if (door >= 0)
            put(door, 2.32f, 0.17f, 4.4f); // over the doorway
        else if (spur >= 0)
            put(spur, 2.93f, 0.11f, 3.2f); // high in the lunette over the spur's name
    }
    // Track and wire through the chamber: straight on between opposite bores, round the curve between two.
    auto track = [&](int k) { return n.arm[k] == Arm::Loop || n.arm[k] == Arm::Stub || n.arm[k] == Arm::Spur; };
    const bool alongX = track(0) && track(1), alongZ = track(2) && track(3);
    if (alongX)
        bore(mb, armFrame(c, 0), -kCham, kCham, hashOf(s.id, 9u), true, true, false);
    if (alongZ)
        bore(mb, armFrame(c, 2), -kCham, kCham, hashOf(s.id, 10u), true, true, false);
    (void)straightPair;
    for (int a = 0; a < 4; ++a)
        for (int b = a + 1; b < 4; ++b) {
            if (!track(a) || !track(b) || (a / 2) == (b / 2))
                continue;
            if ((alongX && a < 2 && b < 2) || (alongZ && a >= 2 && b >= 2))
                continue;
            // A curve only where the train has no straight way on (a corner), or into the spur.
            const bool corner = !alongX && !alongZ;
            const bool spur = n.arm[a] == Arm::Spur || n.arm[b] == Arm::Spur;
            if (corner || spur)
                curve(mb, c, a, b);
        }
    // Where the spur's curves leave the straight: the switch blades and a hand-thrown stand.
    for (int sp = 0; sp < 4; ++sp) {
        if (n.arm[sp] != Arm::Spur)
            continue;
        for (int j = 0; j < 4; ++j) {
            if (j / 2 == sp / 2 || !track(j))
                continue;
            const Frame f = armFrame(c, j);
            const float sg = glm::dot(f.side, kDirs[sp]) > 0.0f ? 1.0f : -1.0f, g = kGauge * 0.5f;
            for (float u : {-g, g}) {
                const glm::vec3 a = f.at(kCham + 0.2f, u, 0.0f), b = f.at(kCham - 1.3f, u + sg * 0.08f, 0.0f);
                const glm::vec3 sd = glm::normalize(glm::cross(b - a, glm::vec3(0, 1, 0))) * 0.018f;
                faceQuad(mb, a - sd + glm::vec3(0, 0.095f, 0), b - sd + glm::vec3(0, 0.095f, 0), b + sd + glm::vec3(0, 0.095f, 0),
                         a + sd + glm::vec3(0, 0.095f, 0), {0, 1, 0}, {0.32f, 0.31f, 0.30f}, Material::Plain);
                faceQuad(mb, a - sd, b - sd, b - sd + glm::vec3(0, 0.095f, 0), a - sd + glm::vec3(0, 0.095f, 0), -sd, kSteel * 0.7f, Material::Plain);
            }
            cylinderAlong(mb, f.at(kCham + 0.15f, -g - 0.1f, 0.05f), f.at(kCham + 0.15f, g + 0.1f, 0.05f), 0.015f, kSteel * 0.6f, Material::Plain, 5); // the throw rod
            const glm::vec3 st = f.at(kCham - 0.35f, -sg * 0.82f, 0.0f);
            solid(mb, st - glm::vec3(0.12f, 0, 0.12f), st + glm::vec3(0.12f, 0.25f, 0.12f), {0.10f, 0.10f, 0.10f});
            cylinderAlong(mb, st + glm::vec3(0, 0.25f, 0), st + glm::vec3(0, 1.05f, 0), 0.02f, {0.10f, 0.10f, 0.10f}, Material::Plain, 6);
            cylinderAlong(mb, st + glm::vec3(0, 0.25f, 0), st + glm::vec3(0, 0.75f, 0) + f.d * 0.25f, 0.015f, {0.12f, 0.12f, 0.12f}, Material::Plain, 5); // the lever
            // The target: a disc painted red on one face, white on the other, showing which way it's set.
            cylinderAlong(mb, st + glm::vec3(0, 1.0f, 0) - f.d * 0.008f, st + glm::vec3(0, 1.0f, 0), 0.11f, {0.45f, 0.08f, 0.06f}, Material::Plain, 16);
            cylinderAlong(mb, st + glm::vec3(0, 1.0f, 0), st + glm::vec3(0, 1.0f, 0) + f.d * 0.008f, 0.11f, {0.70f, 0.68f, 0.62f}, Material::Plain, 16);
        }
    }
    // Lamps.
    for (const Lamp& l : s.lamps) {
        if (l.room >= 0 && s.rooms[size_t(l.room)].name != "the freight tunnel" && s.rooms[size_t(l.room)].name != "the junction" &&
            s.rooms[size_t(l.room)].name != "the adit")
            continue;
        glm::vec3 toWall{0, 1, 0};
        if (l.room > 0) {
            const Box& b = s.rooms[size_t(l.room)].box;
            const glm::vec3 mid = (b.lo + b.hi) * 0.5f;
            toWall = (b.hi.x - b.lo.x) < (b.hi.z - b.lo.z) ? glm::vec3(l.at.x < mid.x ? -1.0f : 1.0f, 0, 0)
                                                           : glm::vec3(0, 0, l.at.z < mid.z ? -1.0f : 1.0f);
        }
        cagedBulb(mb, l.at, toWall);
    }
    // A slab under everything (no seam shows the sea's plane), as the speakeasy has.
    for (const Room& rm : s.rooms)
        solid(mb, {rm.box.lo.x - 0.4f, F - 0.3f, rm.box.lo.z - 0.4f}, {rm.box.hi.x + 0.4f, F - 0.01f, rm.box.hi.z + 0.4f}, kRawConcrete * 0.5f);
}

} // namespace sandbox::underground::build
