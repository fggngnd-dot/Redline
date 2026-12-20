#include "shops/Kiosk.h"

#include "Random.h"
#include "World.h"
#include "destruction/GlassSystem.h"
#include "fuel/FuelSystem.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <ostream>
#include <redline/MeshBuilder.h>
#include <sstream>

namespace sandbox::shops {

using redline::Bounds;
using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;

namespace {

constexpr float kWall = 0.25f;     // block wall with the inside skin
constexpr float kSkin = 0.05f;     // the painted inside layer
constexpr float kFloorTop = 0.04f; // vinyl tile on the slab, a step up from the forecourt
constexpr float kRoofTop = 4.4f;   // = fuel kioskMax.y
constexpr float kSill = 0.35f;     // the storefront's bulkhead
constexpr float kHead = 2.95f;     // the storefront's top rail (the fascia above)
constexpr float kMullion = 0.05f;

const glm::vec3 kBlock{0.70f, 0.66f, 0.60f};       // split-face block
const glm::vec3 kPaint{0.74f, 0.72f, 0.67f};       // inside walls, eggshell
const glm::vec3 kAlu{0.62f, 0.64f, 0.66f};         // clear anodised storefront
const glm::vec3 kCeilingTile{0.78f, 0.77f, 0.74f}; // lay-in tile
const glm::vec3 kTee{0.82f, 0.82f, 0.80f};         // the grid's tees
const glm::vec3 kTileA{0.66f, 0.64f, 0.59f}, kTileB{0.50f, 0.50f, 0.49f}; // VCT
const glm::vec3 kRubber{0.10f, 0.10f, 0.11f};      // cove base, door mats
const glm::vec3 kSoot{0.045f, 0.04f, 0.035f};
const glm::vec3 kYellow{0.95f, 0.78f, 0.08f};

// How much room each kit node takes (its glTF bounds, kit front toward +z), so
// collision doesn't need the kit loaded.
struct NodeBox {
    const char* node;
    glm::vec3 lo, hi;
};
const NodeBox kNodes[] = {
    {"atm", {-0.29f, 0.0f, -0.36f}, {0.29f, 1.55f, 0.27f}},
    {"coffee", {-0.93f, 0.0f, -0.34f}, {0.91f, 1.63f, 0.34f}},
    {"cooler", {-1.18f, 0.0f, -0.45f}, {1.18f, 2.1f, 0.5f}},
    {"counter", {-1.52f, 0.0f, -0.38f}, {1.52f, 1.05f, 0.45f}}, // (the till and the racks on top don't stop you)
    {"gondola_a", {-0.6f, 0.0f, -0.45f}, {0.6f, 1.39f, 0.45f}},
    {"gondola_b", {-0.6f, 0.0f, -0.45f}, {0.6f, 1.39f, 0.45f}},
    {"gondola_c", {-0.6f, 0.0f, -0.45f}, {0.6f, 1.39f, 0.45f}},
    {"gondola_end", {-0.45f, 0.0f, -0.23f}, {0.45f, 1.66f, 0.23f}},
    {"ice_chest", {-0.76f, 0.0f, -0.41f}, {0.76f, 1.23f, 0.44f}},
    {"tobacco", {-1.2f, 0.0f, -0.17f}, {1.2f, 2.4f, 0.2f}},
};

// Boxes with all six faces: from inside the shop you see the undersides (ceiling, deck, soffits).
struct Builder : MeshBuilder {
    void box(const glm::vec3& a, const glm::vec3& b, const glm::vec3& col, Material m) { MeshBuilder::box(a, b, col, m, false); }
};

Bounds turnedBox(const std::string& node, const glm::vec3& at, float yaw)
{
    Bounds b;
    for (const NodeBox& n : kNodes)
        if (node == n.node) {
            const glm::quat q = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
            for (int i = 0; i < 4; ++i) {
                const glm::vec3 c{(i & 1) ? n.hi.x : n.lo.x, 0.0f, (i & 2) ? n.hi.z : n.lo.z};
                const glm::vec3 p = at + q * c;
                b.include({p.x, at.y, p.z});
                b.include({p.x, at.y + n.hi.y, p.z});
            }
        }
    return b;
}

constexpr float kHalfPi = 1.5707963f;

void add(KioskLayout& k, uint64_t seed, const std::string& node, const glm::vec3& at, float yaw, bool outside = false)
{
    KioskItem it;
    it.node = node;
    it.local = at;
    it.yaw = yaw;
    it.key = hashOf(seed, 0x4B105C, uint64_t(k.items.size()));
    it.box = turnedBox(node, at, yaw);
    it.outside = outside;
    k.items.push_back(it);
}

} // namespace

KioskLayout kioskLayout(const FuelSite& site)
{
    return kioskLayout(fuel::forecourtLayout(site), hashOf(std::hash<std::string>{}(site.name), 0x4B10));
}

KioskLayout kioskLayout(const fuel::ForecourtLayout& L, uint64_t seed)
{
    KioskLayout k;
    k.shellMin = L.kioskMin;
    k.shellMax = L.kioskMax;
    k.glassZ = L.kioskMax.z - 0.15f;
    k.doorX = L.kioskDoor.x;
    k.inMin = {L.kioskMin.x + kWall, kFloorTop, L.kioskMin.z + kWall};
    k.inMax = {L.kioskMax.x - kWall, KioskLayout::kCeiling, k.glassZ - 0.08f};
    const float ix0 = k.inMin.x, ix1 = k.inMax.x, iz0 = k.inMin.z, iz1 = k.inMax.z;
    const float y = kFloorTop;
    Random rng(seed);

    // The storefront: panes between mullions either side of the doors, a transom row above.
    const float xa = L.kioskMin.x + 0.35f, xb = L.kioskMax.x - 0.35f;
    const float da = k.doorX - KioskLayout::kDoorHalf - kMullion, db = k.doorX + KioskLayout::kDoorHalf + kMullion;
    auto run = [&](float x0, float x1) {
        const int n = std::max(1, int(std::ceil((x1 - x0) / 1.6f)));
        for (int i = 0; i < n; ++i) {
            const float a = x0 + (x1 - x0) * float(i) / float(n), b = x0 + (x1 - x0) * float(i + 1) / float(n);
            k.panes.push_back({a + kMullion * 0.5f, b - kMullion * 0.5f, kSill + 0.03f, KioskLayout::kTransom - 0.03f});
            k.panes.push_back({a + kMullion * 0.5f, b - kMullion * 0.5f, KioskLayout::kTransom + 0.03f, kHead - 0.03f});
        }
    };
    run(xa, da);
    run(db, xb);
    k.panes.push_back({k.doorX - KioskLayout::kDoorHalf, k.doorX + KioskLayout::kDoorHalf, KioskLayout::kTransom + 0.03f, kHead - 0.03f});

    // Back wall: the walk-in coolers, glass doors forward, leaving the clerk's corner for the back-room door.
    const float coolerW = 2.36f;
    const int coolers = std::clamp(int((ix1 - ix0 - 1.5f) / coolerW), 1, 5);
    for (int i = 0; i < coolers; ++i)
        add(k, seed, "cooler", {ix0 + 0.05f + coolerW * (float(i) + 0.5f), y, iz0 + 0.5f}, 0.0f);
    k.staffDoor = {ix1 - 0.7f, y, iz0};

    // The right side: tobacco rack on the wall, a 1 m clerk's lane, the counter facing the shop.
    const float counterZ = iz1 - 1.3f - 1.52f;
    add(k, seed, "tobacco", {ix1 - 0.18f, y, counterZ}, -kHalfPi);
    const float counterX = ix1 - 1.75f;
    add(k, seed, "counter", {counterX, y, counterZ}, -kHalfPi);
    k.clerk = {ix1 - 0.87f, y, counterZ + 0.2f};
    k.customer = {counterX - 0.6f - 0.45f, y, counterZ + 0.25f};
    k.register_ = {counterX, y + 1.0f, counterZ + 0.25f};

    // The left side: coffee bar (with the roller grill) on the wall, the ATM by the front.
    const float coffeeZ = std::min(iz0 + 0.95f + 1.2f + 0.95f, iz1 - 3.2f);
    add(k, seed, "coffee", {ix0 + 0.36f, y, coffeeZ}, kHalfPi);
    add(k, seed, "atm", {ix0 + 0.37f, y, iz1 - 0.95f}, kHalfPi);

    // Gondola runs down the middle, end caps at both ends.
    const float gx0 = ix0 + 0.7f + 1.1f, gx1 = counterX - 0.6f - 1.4f;
    const float gz0 = iz0 + 0.95f + 1.15f + 0.46f, gz1 = iz1 - 1.5f - 0.46f;
    const int segs = int((gz1 - gz0) / 1.2f);
    const int rows = std::clamp(int((gx1 - gx0 + 1.05f + 1e-3f) / 1.95f), 0, 4);
    if (segs >= 1 && rows >= 1) {
        const float used = float(rows) * 0.9f + float(rows - 1) * 1.05f;
        const float zMid = (gz0 + gz1) * 0.5f, len = float(segs) * 1.2f;
        for (int r = 0; r < rows; ++r) {
            const float x = (gx0 + gx1) * 0.5f - used * 0.5f + 0.45f + float(r) * 1.95f;
            for (int s = 0; s < segs; ++s) {
                static const char* kinds[3] = {"gondola_a", "gondola_b", "gondola_c"};
                add(k, seed, kinds[rng.range(0, 2)], {x, y, zMid - len * 0.5f + 0.6f + float(s) * 1.2f}, kHalfPi);
            }
            add(k, seed, "gondola_end", {x, y, zMid + len * 0.5f + 0.23f}, 0.0f);
            add(k, seed, "gondola_end", {x, y, zMid - len * 0.5f - 0.23f}, 2.0f * kHalfPi);
        }
    }

    // The ice chest outside, left of the doors (the propane cage is on the right).
    add(k, seed, "ice_chest", {k.doorX - 2.4f, 0.03f, L.kioskMax.z + 0.55f}, 0.0f, true);
    return k;
}

void kioskColliders(const KioskLayout& k, std::vector<Bounds>& out)
{
    auto box = [&](glm::vec3 a, glm::vec3 b) { out.push_back({a, b}); };
    const glm::vec3 s0 = k.shellMin, s1 = k.shellMax;
    box({s0.x, 0.0f, s0.z}, {s1.x, kRoofTop, s0.z + kWall});                      // back wall
    box({s0.x, 0.0f, s0.z}, {s0.x + kWall, kRoofTop, s1.z});                      // left
    box({s1.x - kWall, 0.0f, s0.z}, {s1.x, kRoofTop, s1.z});                      // right
    box({s0.x, KioskLayout::kCeiling, s0.z}, {s1.x, kRoofTop, s1.z});             // ceiling and roof
    box({s0.x, 0.0f, s0.z}, {s1.x, kFloorTop, s1.z});                             // the floor's step
    const float da = k.doorX - KioskLayout::kDoorHalf, db = k.doorX + KioskLayout::kDoorHalf;
    // The storefront either side of the doors (glass or not: the frame keeps its shape),
    // and the header over them.
    box({s0.x, 0.0f, k.glassZ - 0.1f}, {da, kRoofTop, k.glassZ + 0.08f});
    box({db, 0.0f, k.glassZ - 0.1f}, {s1.x, kRoofTop, k.glassZ + 0.08f});
    box({da, KioskLayout::kDoorTop, k.glassZ - 0.1f}, {db, kRoofTop, k.glassZ + 0.08f});
    for (const KioskItem& it : k.items)
        if (it.box.valid())
            out.push_back(it.box);
    // The pipe bollards along the walk.
    for (float x = s0.x + 0.6f; x < s1.x - 0.3f; x += 1.8f)
        if (std::abs(x - k.doorX) > 1.4f)
            box({x - 0.11f, 0.0f, s1.z + 1.14f}, {x + 0.11f, 1.1f, s1.z + 1.36f});
}

MeshData buildKiosk(const FuelSite& site, const KioskLayout& k, KioskPart part)
{
    Builder mb;
    glm::vec3 brandMain, brandAccent;
    fuel::brandColours(fuel::brandOf(site.name), brandMain, brandAccent);
    const glm::vec3 s0 = k.shellMin, s1 = k.shellMax;
    const glm::vec3 i0 = k.inMin, i1 = k.inMax;
    const float da = k.doorX - KioskLayout::kDoorHalf, db = k.doorX + KioskLayout::kDoorHalf;
    Random rng(hashOf(std::hash<std::string>{}(site.name), 0x4B11));

    if (part == KioskPart::Lights) {
        // 2x4 lay-in troffers on a 2.4 x 1.8 m spacing, the lens a hair under the tiles.
        for (float x = i0.x + 1.2f; x < i1.x - 0.6f; x += 2.4f)
            for (float z = i0.z + 1.2f; z < i1.z - 0.5f; z += 1.8f)
                mb.box({x - 0.6f, KioskLayout::kCeiling - 0.012f, z - 0.3f}, {x + 0.6f, KioskLayout::kCeiling - 0.004f, z + 0.3f},
                       {1.0f, 0.98f, 0.93f}, Material::Emissive);
        // Downlights in the awning's soffit over the walk.
        for (float x = s0.x + 1.2f; x < s1.x - 0.6f; x += 2.0f)
            mb.box({x - 0.12f, 3.0f - 0.01f, s1.z + 0.5f}, {x + 0.12f, 3.0f, s1.z + 0.74f}, {1.0f, 0.95f, 0.85f}, Material::Emissive);
        // The lit band along the fascia, in the brand's accent.
        mb.box({s0.x + 0.2f, 3.55f, s1.z + 0.06f}, {s1.x - 0.2f, 3.7f, s1.z + 0.075f}, brandAccent, Material::Emissive);
        // OPEN in the window right of the doors: a red ring round blue letters' strip.
        const float ox = db + 0.9f, oy = 1.75f, oz = k.glassZ - 0.05f;
        mb.box({ox - 0.42f, oy - 0.17f, oz}, {ox + 0.42f, oy - 0.14f, oz + 0.02f}, {1.0f, 0.12f, 0.1f}, Material::Emissive);
        mb.box({ox - 0.42f, oy + 0.14f, oz}, {ox + 0.42f, oy + 0.17f, oz + 0.02f}, {1.0f, 0.12f, 0.1f}, Material::Emissive);
        mb.box({ox - 0.42f, oy - 0.17f, oz}, {ox - 0.39f, oy + 0.17f, oz + 0.02f}, {1.0f, 0.12f, 0.1f}, Material::Emissive);
        mb.box({ox + 0.39f, oy - 0.17f, oz}, {ox + 0.42f, oy + 0.17f, oz + 0.02f}, {1.0f, 0.12f, 0.1f}, Material::Emissive);
        // O P E N as tube strokes (block letters 0.18 tall).
        const glm::vec3 blue{0.2f, 0.45f, 1.0f};
        auto bar = [&](float x0, float y0, float x1, float y1) {
            mb.box({ox + x0, oy + y0, oz}, {ox + x1, oy + y1, oz + 0.02f}, blue, Material::Emissive);
        };
        const float t = 0.022f, h = 0.09f;
        float cx = -0.3f;
        bar(cx, -h, cx + t, h); bar(cx + 0.12f, -h, cx + 0.12f + t, h); bar(cx, -h, cx + 0.14f, -h + t); bar(cx, h - t, cx + 0.14f, h); // O
        cx += 0.17f;
        bar(cx, -h, cx + t, h); bar(cx, h - t, cx + 0.12f, h); bar(cx, 0.0f, cx + 0.12f, t); bar(cx + 0.12f - t, 0.0f, cx + 0.12f, h); // P
        cx += 0.17f;
        bar(cx, -h, cx + t, h); bar(cx, h - t, cx + 0.12f, h); bar(cx, -t * 0.5f, cx + 0.09f, t * 0.5f); bar(cx, -h, cx + 0.12f, -h + t); // E
        cx += 0.17f;
        bar(cx, -h, cx + t, h); bar(cx + 0.12f - t, -h, cx + 0.12f, h);
        for (int i = 0; i < 4; ++i) // N's diagonal in steps
            bar(cx + t + float(i) * 0.025f, h - t - float(i + 1) * 0.045f, cx + t + float(i + 1) * 0.025f, h - float(i) * 0.045f);
        // EXIT over the back-room door.
        mb.box({k.staffDoor.x - 0.17f, 2.35f, i0.z + 0.01f}, {k.staffDoor.x + 0.17f, 2.5f, i0.z + 0.06f}, {1.0f, 0.1f, 0.08f}, Material::Emissive);
        return mb.data();
    }

    const bool burnt = part == KioskPart::ShellBurnt;
    auto c = [&](const glm::vec3& col) { return burnt ? kSoot + col * 0.05f : col; };

    // Floor: 12" vinyl tiles laid in a two-tone check every other course, the slab under them.
    mb.box({s0.x, 0.0f, s0.z}, {s1.x, kFloorTop - 0.004f, s1.z}, c({0.6f, 0.6f, 0.58f}), Material::Concrete);
    const float tile = 0.6096f; // laid two tiles a square (the real ones are 12")
    for (float x = i0.x; x < i1.x - 0.01f; x += tile)
        for (float z = i0.z; z < k.glassZ - 0.01f; z += tile) {
            const bool dark = (int(std::floor((x - i0.x) / tile)) + int(std::floor((z - i0.z) / tile))) % 2 == 1;
            mb.quadXZ(x, z, std::min(x + tile, i1.x), std::min(z + tile, k.glassZ), kFloorTop, c(dark ? kTileB : kTileA), Material::Plain);
        }
    // Walls: split-face block outside, painted skin inside, rubber cove base.
    mb.box({s0.x, 0.0f, s0.z}, {s1.x, kRoofTop - 0.5f, s0.z + kWall - kSkin}, c(kBlock), Material::Plain);
    mb.box({s0.x, 0.0f, s0.z}, {s0.x + kWall - kSkin, kRoofTop - 0.5f, k.glassZ}, c(kBlock), Material::Plain);
    mb.box({s1.x - kWall + kSkin, 0.0f, s0.z}, {s1.x, kRoofTop - 0.5f, k.glassZ}, c(kBlock), Material::Plain);
    mb.box({i0.x - kSkin, kFloorTop, i0.z - kSkin}, {i1.x + kSkin, KioskLayout::kCeiling, i0.z}, c(kPaint), Material::Plain);
    mb.box({i0.x - kSkin, kFloorTop, i0.z}, {i0.x, KioskLayout::kCeiling, k.glassZ - 0.08f}, c(kPaint), Material::Plain);
    mb.box({i1.x, kFloorTop, i0.z}, {i1.x + kSkin, KioskLayout::kCeiling, k.glassZ - 0.08f}, c(kPaint), Material::Plain);
    mb.box({i0.x, kFloorTop, i0.z}, {i1.x, kFloorTop + 0.1f, i0.z + 0.012f}, c(kRubber), Material::Plain);
    mb.box({i0.x, kFloorTop, i0.z}, {i0.x + 0.012f, kFloorTop + 0.1f, k.glassZ - 0.1f}, c(kRubber), Material::Plain);
    mb.box({i1.x - 0.012f, kFloorTop, i0.z}, {i1.x, kFloorTop + 0.1f, k.glassZ - 0.1f}, c(kRubber), Material::Plain);
    // Front: corner piers, the bulkhead under the glass, the fascia over it.
    mb.box({s0.x, 0.0f, k.glassZ - 0.1f}, {s0.x + 0.35f, kRoofTop - 0.5f, s1.z}, c(kBlock * 0.95f), Material::Plain);
    mb.box({s1.x - 0.35f, 0.0f, k.glassZ - 0.1f}, {s1.x, kRoofTop - 0.5f, s1.z}, c(kBlock * 0.95f), Material::Plain);
    mb.box({s0.x + 0.35f, 0.0f, k.glassZ - 0.1f}, {da - kMullion, kSill, k.glassZ + 0.1f}, c(kBlock * 0.9f), Material::Plain);
    mb.box({db + kMullion, 0.0f, k.glassZ - 0.1f}, {s1.x - 0.35f, kSill, k.glassZ + 0.1f}, c(kBlock * 0.9f), Material::Plain);
    mb.box({s0.x + 0.35f, kHead, k.glassZ - 0.1f}, {s1.x - 0.35f, KioskLayout::kCeiling + 0.1f, s1.z}, c(kBlock * 0.92f), Material::Plain);
    // Roof deck with the brand's fascia band round the top, and a little awning over the walk.
    mb.box({s0.x - 0.1f, kRoofTop - 0.5f, s0.z - 0.1f}, {s1.x + 0.1f, kRoofTop, s1.z + 0.05f}, c(brandMain), Material::Plain);
    mb.box({s0.x - 0.12f, kRoofTop - 0.32f, s1.z + 0.05f}, {s1.x + 0.12f, kRoofTop - 0.18f, s1.z + 0.07f}, c(brandAccent), Material::Plain);
    mb.box({s0.x + 0.1f, 3.05f, s1.z}, {s1.x - 0.1f, 3.9f, s1.z + 0.06f}, c(brandMain * 0.92f), Material::Plain);
    mb.box({s0.x, 3.0f, s1.z}, {s1.x, 3.12f, s1.z + 1.0f}, c(brandMain * 0.85f), Material::Plain);
    mb.box({s0.x, 2.99f, s1.z}, {s1.x, 3.0f, s1.z + 0.98f}, c(glm::vec3(0.88f)), Material::Plain); // soffit
    // The storefront frame: rails, mullions at every pane edge, the door frame.
    {
        const size_t first = mb.vertexCount();
        const float fz0 = k.glassZ - 0.075f, fz1 = k.glassZ + 0.075f;
        auto rail = [&](float x0, float x1, float y0, float y1) { mb.box({x0, y0, fz0}, {x1, y1, fz1}, c(kAlu), burnt ? Material::Plain : Material::Metal); };
        rail(s0.x + 0.35f, da - kMullion, kSill - 0.04f, kSill + 0.03f);
        rail(db + kMullion, s1.x - 0.35f, kSill - 0.04f, kSill + 0.03f);
        rail(s0.x + 0.35f, s1.x - 0.35f, KioskLayout::kTransom - 0.03f, KioskLayout::kTransom + 0.03f);
        rail(s0.x + 0.35f, s1.x - 0.35f, kHead - 0.03f, kHead + 0.02f);
        for (const KioskPane& p : k.panes) {
            rail(p.x0 - kMullion, p.x0, kSill - 0.04f, kHead);
            rail(p.x1, p.x1 + kMullion, kSill - 0.04f, kHead);
        }
        rail(da - kMullion, da, 0.0f, kHead);
        rail(db, db + kMullion, 0.0f, kHead);
        rail(da, db, KioskLayout::kDoorTop, KioskLayout::kTransom);
        rail(da, db, 0.0f, 0.012f); // threshold
        if (!burnt)
            for (size_t i = first; i < mb.vertexCount(); ++i)
                mb.data().vertices[i].uv = {0.35f, 0.0f};
    }
    // The drop ceiling: lay-in tiles on a 2 x 4 grid of white tees, troffers among them.
    const float cy = KioskLayout::kCeiling;
    if (!burnt) {
        mb.box({i0.x, cy, i0.z}, {i1.x, cy + 0.02f, k.glassZ - 0.08f}, kCeilingTile, Material::Plain);
        for (float x = i0.x + 1.2f; x < i1.x; x += 1.2f)
            mb.box({x - 0.012f, cy - 0.01f, i0.z}, {x + 0.012f, cy, k.glassZ - 0.08f}, kTee, Material::Plain);
        for (float z = i0.z + 0.6f; z < k.glassZ - 0.08f; z += 0.6f)
            mb.box({i0.x, cy - 0.01f, z - 0.012f}, {i1.x, cy, z + 0.012f}, kTee, Material::Plain);
        // The troffers' frames (their lenses are the Lights part).
        for (float x = i0.x + 1.2f; x < i1.x - 0.6f; x += 2.4f)
            for (float z = i0.z + 1.2f; z < i1.z - 0.5f; z += 1.8f)
                mb.box({x - 0.62f, cy - 0.011f, z - 0.32f}, {x + 0.62f, cy - 0.003f, z + 0.32f}, {0.78f, 0.78f, 0.76f}, Material::Plain);
        // A smoked camera dome over the counter, a convex mirror up in the far corner.
        mb.ellipsoid({i1.x - 2.0f, cy - 0.02f, i1.z - 1.0f}, {0.09f, 0.07f, 0.09f}, {0.08f, 0.08f, 0.09f}, Material::CarGlass, 10, 5);
        mb.ellipsoid({i0.x + 0.25f, cy - 0.4f, i0.z + 0.25f}, {0.22f, 0.22f, 0.08f}, {0.75f, 0.77f, 0.8f}, Material::Metal, 12, 6);
    } else {
        // Burnt out: the tiles came down, only the bent grid and the deck above.
        mb.box({s0.x, cy + 0.9f, s0.z}, {s1.x, cy + 0.92f, s1.z}, kSoot, Material::Plain);
        for (float x = i0.x + 1.2f; x < i1.x; x += 2.4f)
            mb.box({x - 0.012f, cy - 0.01f, i0.z}, {x + 0.012f, cy, k.glassZ - 0.08f}, kSoot * 2.0f, Material::Plain);
        for (int i = 0; i < 24; ++i) {
            const glm::vec3 p{rng.range(i0.x + 0.3f, i1.x - 0.3f), kFloorTop, rng.range(i0.z + 0.3f, i1.z - 0.3f)};
            const glm::vec3 h{rng.range(0.15f, 0.3f), 0.008f, rng.range(0.15f, 0.6f)};
            mb.box(p - glm::vec3(h.x, 0.0f, h.z), p + glm::vec3(h.x, 2.0f * h.y, h.z), kSoot * 3.0f, Material::Plain);
        }
    }
    // The back-room door in the clerk's corner (the restroom and the stock room are through it):
    // frame, a kick plate and a push bar.
    {
        const float x = k.staffDoor.x;
        mb.box({x - 0.5f, kFloorTop, i0.z}, {x + 0.5f, 2.18f, i0.z + 0.02f}, c(kAlu * 0.8f), Material::Plain);
        mb.box({x - 0.46f, kFloorTop, i0.z}, {x + 0.46f, 2.13f, i0.z + 0.04f}, c({0.42f, 0.3f, 0.2f}), Material::Plain);
        mb.box({x - 0.43f, kFloorTop + 0.02f, i0.z + 0.04f}, {x + 0.43f, 0.3f, i0.z + 0.045f}, c(kAlu), Material::Plain);
        mb.box({x - 0.38f, 1.0f, i0.z + 0.04f}, {x + 0.38f, 1.06f, i0.z + 0.1f}, c(kAlu), Material::Plain);
    }
    if (!burnt) {
        // A fire extinguisher on its bracket by the back-room door, an "employees only" plate.
        mb.cylinder({k.staffDoor.x - 0.85f, 1.05f, i0.z + 0.1f}, 0.075f, 0.45f, {0.75f, 0.06f, 0.05f}, Material::Plain, 10);
        mb.box({k.staffDoor.x - 0.15f, 1.55f, i0.z + 0.04f}, {k.staffDoor.x + 0.15f, 1.65f, i0.z + 0.05f}, {0.9f, 0.9f, 0.88f}, Material::Plain);
        // A walk-off mat inside the doors.
        mb.box({k.doorX - 1.0f, kFloorTop, k.glassZ - 1.6f}, {k.doorX + 1.0f, kFloorTop + 0.012f, k.glassZ - 0.1f}, kRubber * 1.6f, Material::Plain);
        // Posters taped inside a few panes (deals on drinks, lottery jackpot, now hiring).
        const glm::vec3 posters[5] = {{0.85f, 0.15f, 0.12f}, {0.95f, 0.75f, 0.1f}, {0.1f, 0.4f, 0.8f}, {0.15f, 0.6f, 0.25f}, {0.9f, 0.9f, 0.88f}};
        for (size_t i = 0; i < k.panes.size(); i += 2) {
            const KioskPane& p = k.panes[i];
            if (p.y0 > 1.0f || rng.chance(0.45f) || (p.x1 > db && p.x0 < db + 1.8f))
                continue;
            const float w = std::min(0.6f, (p.x1 - p.x0) * 0.6f), mid = rng.range(p.x0 + w * 0.5f + 0.05f, p.x1 - w * 0.5f - 0.05f);
            const glm::vec3 col = posters[rng.range(0, 4)];
            mb.box({mid - w * 0.5f, 1.1f, k.glassZ - 0.03f}, {mid + w * 0.5f, 1.1f + w * 1.3f, k.glassZ - 0.025f}, col, Material::Plain);
            mb.box({mid - w * 0.4f, 1.1f + w * 0.9f, k.glassZ - 0.024f}, {mid + w * 0.4f, 1.1f + w * 1.15f, k.glassZ - 0.02f}, {0.98f, 0.97f, 0.93f},
                   Material::Plain);
        }
        // The bollards along the walk (concrete-filled pipe, painted yellow), a trash can by the doors.
        for (float x = s0.x + 0.6f; x < s1.x - 0.3f; x += 1.8f)
            if (std::abs(x - k.doorX) > 1.4f)
                mb.cylinder({x, 0.0f, s1.z + 1.25f}, 0.11f, 1.1f, kYellow, Material::Plain, 12);
        mb.cylinder({k.doorX + 1.35f, 0.0f, s1.z + 0.45f}, 0.25f, 0.95f, {0.15f, 0.16f, 0.17f}, Material::Plain, 12);
    }
    return mb.data();
}

MeshData buildKioskPane()
{
    MeshBuilder mb;
    mb.box({-0.5f, -0.5f, -0.006f}, {0.5f, 0.5f, 0.006f}, {0.42f, 0.48f, 0.5f}, Material::CarGlass, false);
    return mb.data();
}

MeshData buildKioskBoard()
{
    MeshBuilder mb;
    mb.box({-0.5f, -0.5f, -0.009f}, {0.5f, 0.5f, 0.009f}, {0.66f, 0.55f, 0.38f}, Material::Plain, false);
    return mb.data();
}

glm::vec3 kioskCustomerPoint(const World& world, const FuelSite& site, float* yaw)
{
    const KioskLayout k = kioskLayout(site);
    if (yaw) {
        // Facing the clerk (+x in the forecourt's frame).
        const glm::vec3 d = fuel::forecourtRotation(site) * glm::vec3(1.0f, 0.0f, 0.0f);
        *yaw = std::atan2(d.x, d.z);
    }
    return fuel::forecourtToWorld(world, site, k.customer);
}

// ---- the storefront glass ----

Kiosks::Kiosks(const World& world) : m_world(world)
{
    for (const FuelSite& s : world.fuelSites()) {
        m_layouts.push_back(kioskLayout(s));
        m_glass.push_back({});
        m_glass.back().panes.assign(m_layouts.back().panes.size(), PaneState::Intact);
    }
}

WindowPane Kiosks::pane(size_t site, size_t i) const
{
    const FuelSite& s = m_world.fuelSites()[site];
    const KioskLayout& k = m_layouts[site];
    const KioskPane& p = k.panes[i];
    WindowPane w;
    const float z = k.glassZ;
    w.corner[0] = fuel::forecourtToWorld(m_world, s, {p.x0, p.y0, z});
    w.corner[1] = fuel::forecourtToWorld(m_world, s, {p.x1, p.y0, z});
    w.corner[2] = fuel::forecourtToWorld(m_world, s, {p.x1, p.y1, z});
    w.corner[3] = fuel::forecourtToWorld(m_world, s, {p.x0, p.y1, z});
    w.normal = fuel::forecourtRotation(s) * glm::vec3(0.0f, 0.0f, 1.0f);
    return w;
}

void Kiosks::breakPane(size_t site, size_t i, const glm::vec3& from, std::vector<destruction::GlassBreak>& out)
{
    KioskGlass& g = m_glass[site];
    if (g.panes[i] != PaneState::Intact)
        return;
    g.panes[i] = PaneState::Broken;
    g.brokenFor = 0.0f;
    ++g.version;
    const WindowPane w = pane(site, i);
    const glm::vec3 c = (w.corner[0] + w.corner[2]) * 0.5f;
    const float area = glm::length(w.corner[1] - w.corner[0]) * glm::length(w.corner[3] - w.corner[0]);
    // One break per site and moment: fold into the last if it's this kiosk's.
    if (!out.empty() && glm::length(out.back().position - c) < 12.0f && out.back().from == from) {
        destruction::GlassBreak& b = out.back();
        b.position = (b.position * float(b.panes) + c) / float(b.panes + 1);
        ++b.panes;
        b.area += area;
        return;
    }
    destruction::GlassBreak b;
    b.position = c;
    b.from = from;
    b.panes = 1;
    b.area = area;
    out.push_back(b);
}

void Kiosks::blast(const glm::vec3& centre, float tntKg, float reach, std::vector<destruction::GlassBreak>& out)
{
    if (tntKg <= 0.0f)
        return;
    const auto& sites = m_world.fuelSites();
    for (size_t s = 0; s < m_layouts.size(); ++s) {
        const glm::vec3 o = fuel::forecourtToWorld(m_world, sites[s], glm::vec3(0.0f));
        if (glm::length(o - centre) > std::min(reach, 400.0f) + 20.0f)
            continue;
        const uint64_t seed = hashOf(std::hash<std::string>{}(sites[s].name), 0x4B12);
        for (size_t i = 0; i < m_layouts[s].panes.size(); ++i) {
            const WindowPane w = pane(s, i);
            if (destruction::GlassSystem::loadOn(w, centre, tntKg) >= destruction::GlassSystem::strengthOf(w, seed, i))
                breakPane(s, i, centre, out);
        }
    }
}

int Kiosks::strike(const glm::vec3& point, float radius, const glm::vec3& from, std::vector<destruction::GlassBreak>& out)
{
    int n = 0;
    const auto& sites = m_world.fuelSites();
    for (size_t s = 0; s < m_layouts.size(); ++s) {
        const glm::vec3 l = fuel::worldToForecourt(m_world, sites[s], point);
        const KioskLayout& k = m_layouts[s];
        if (std::abs(l.z - k.glassZ) > 0.4f + radius * 0.5f || l.x < k.shellMin.x - radius || l.x > k.shellMax.x + radius)
            continue;
        for (size_t i = 0; i < k.panes.size(); ++i) {
            const KioskPane& p = k.panes[i];
            const float dx = std::max({p.x0 - l.x, 0.0f, l.x - p.x1}), dy = std::max({p.y0 - l.y, 0.0f, l.y - p.y1});
            if (dx * dx + dy * dy <= radius * radius && m_glass[s].panes[i] == PaneState::Intact) {
                breakPane(s, i, from, out);
                ++n;
            }
        }
    }
    return n;
}

void Kiosks::step(float dt, const fuel::FuelSystem& fuel, const glm::vec3& viewer, std::vector<destruction::GlassBreak>& out)
{
    const auto& sites = m_world.fuelSites();
    for (size_t s = 0; s < m_layouts.size(); ++s) {
        KioskGlass& g = m_glass[s];
        bool fire = false, rebuilt = false;
        for (const fuel::Station& st : fuel.stations())
            if (st.site == int(s)) {
                fire = st.kioskBurning || st.kioskBurnt;
                rebuilt = fuel.rebuildStage(int(s)) >= 1;
            }
        if (fire) {
            // The heat takes the glass out (it goes at ~150-200 °C across a pane).
            const glm::vec3 inside = fuel::forecourtToWorld(m_world, sites[s], (m_layouts[s].inMin + m_layouts[s].inMax) * 0.5f);
            for (size_t i = 0; i < g.panes.size(); ++i)
                breakPane(s, i, inside, out);
            g.brokenFor = 0.0f; // (nobody glazes a burning shop)
            continue;
        }
        bool any = false;
        for (PaneState p : g.panes)
            any = any || p != PaneState::Intact;
        if (!any)
            continue;
        g.brokenFor += dt;
        const glm::vec3 o = fuel::forecourtToWorld(m_world, sites[s], glm::vec3(0.0f));
        const bool unseen = glm::length(o - viewer) > kOutOfSight;
        if (rebuilt || (unseen && g.brokenFor > kGlazeAfter)) {
            std::fill(g.panes.begin(), g.panes.end(), PaneState::Intact);
            g.brokenFor = 0.0f;
            ++g.version;
        } else if (unseen && g.brokenFor > kBoardAfter) {
            for (PaneState& p : g.panes)
                if (p == PaneState::Broken) {
                    p = PaneState::Boarded;
                    ++g.version;
                }
        }
    }
}

int Kiosks::brokenPanes() const
{
    int n = 0;
    for (const KioskGlass& g : m_glass)
        for (PaneState p : g.panes)
            n += p != PaneState::Intact ? 1 : 0;
    return n;
}

void Kiosks::save(std::ostream& f) const
{
    for (size_t s = 0; s < m_glass.size(); ++s) {
        const KioskGlass& g = m_glass[s];
        std::string states;
        bool any = false;
        for (PaneState p : g.panes) {
            states += char('0' + int(p));
            any = any || p != PaneState::Intact;
        }
        if (any)
            f << "kiosk_glass " << s << ' ' << states << ' ' << g.brokenFor << '\n';
    }
}

bool Kiosks::loadLine(const std::string& line)
{
    if (line.rfind("kiosk_glass ", 0) != 0)
        return false;
    std::istringstream in(line.substr(12));
    size_t s = 0;
    std::string states;
    float t = 0.0f;
    if (!(in >> s >> states >> t) || s >= m_glass.size())
        return true;
    KioskGlass& g = m_glass[s];
    for (size_t i = 0; i < g.panes.size() && i < states.size(); ++i)
        g.panes[i] = PaneState(std::clamp(states[i] - '0', 0, 2));
    g.brokenFor = t;
    ++g.version;
    return true;
}

void Kiosks::reset()
{
    for (KioskGlass& g : m_glass) {
        std::fill(g.panes.begin(), g.panes.end(), PaneState::Intact);
        g.brokenFor = 0.0f;
        ++g.version;
    }
}

} // namespace sandbox::shops
