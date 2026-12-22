#include "Downtown.h"

#include "../Random.h"
#include "../Surfaces.h"
#include "HouseSurfaces.h"
#include "Springfield.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace sandbox::springfield {

using redline::Material;
using redline::MeshBuilder;
namespace neon = redline::neon;

namespace {

constexpr int kTheaterX = kSquareLine + 2, kTheaterZ = kSquareLine; // the east side of Jefferson, in the second block south of St. Louis
constexpr int kShopX = kSquareLine + 19, kShopZ = kSquareLine - 2;  // the 1400 block of St. Louis, its north side
constexpr float kPavement = 4.2f; // inside the block's edge (as Square.cpp's lots)
constexpr float kWall = 0.35f;

constexpr float kFrontTop = 9.4f, kHallTop = 10.8f, kFlyTop = 15.4f; // roofs: the front, the hall, over the stage
constexpr float kLobbyRise = 0.72f, kLobbyCeiling = 4.35f, kHallCeiling = 10.2f;
constexpr float kArch0 = 3.6f, kArch1 = 20.4f; // the opening onto the stage
constexpr float kHallDoors[2][2] = {{7.1f, 8.6f}, {15.4f, 16.9f}}; // where the aisles come in
constexpr float kBalcony = 16.6f;
constexpr float kShopH = 4.3f;

bool overlaps(const glm::vec4& a, const glm::vec4& b) { return a.x < b.z && a.z > b.x && a.y < b.w && a.w > b.y; }

// Out of a block goes whatever stands on `r`.
void clearGround(BlockPlan& b, const glm::vec4& r)
{
    auto hit = [&](const auto& s) { return overlaps({s.x0, s.z0, s.x1, s.z1}, r); };
    std::erase_if(b.lots, hit);
    std::erase_if(b.sheds, hit);
    std::erase_if(b.parking, [&](const glm::vec4& p) { return overlaps(p, r); });
    std::erase_if(b.drives, [&](const glm::vec4& p) { return overlaps(p, r); });
    std::erase_if(b.yardTrees, [&](const glm::vec2& t) { return overlaps({t.x - 1.0f, t.y - 1.0f, t.x + 1.0f, t.y + 1.0f}, r); });
}

int now(int year) { return year == 0 ? 2024 : year; }

} // namespace

float Frame::yawIn() const { return std::atan2(-n.x, -n.z); }
float Frame::yawOut() const { return std::atan2(n.x, n.z); }

void Frame::box(MeshBuilder& mb, float u0, float u1, float v0, float v1, float d0, float d1, glm::vec3 c, Material m) const
{
    const glm::vec3 a = at(u0, v0, d0), b = at(u1, v1, d1);
    mb.box(glm::min(a, b), glm::max(a, b), c, m, false);
}

Frame frameOf(const Lot& l, float y)
{
    const float w = l.x1 - l.x0, d = l.z1 - l.z0;
    switch (l.facing) {
    case 0: return {{l.x1, y, l.z0}, {-1, 0, 0}, {0, 0, -1}, w, d};
    case 1: return {{l.x0, y, l.z1}, {1, 0, 0}, {0, 0, 1}, w, d};
    case 2: return {{l.x0, y, l.z0}, {0, 0, 1}, {-1, 0, 0}, d, w};
    default: return {{l.x1, y, l.z1}, {0, 0, -1}, {1, 0, 0}, d, w};
    }
}

namespace theater {

float floorAt(float u, float d)
{
    const float in = -d;
    if (in < 0.0f)
        return 0.0f;
    if (in < kLobby)
        return 0.02f + kLobbyRise * std::clamp((in - 0.6f) / (kLobby - 1.2f), 0.0f, 1.0f);
    const float slope = 0.02f + kLobbyRise * std::clamp((33.0f - in) / (33.0f - kLobby - 1.0f), 0.0f, 1.0f);
    if (in < kApron)
        return slope;
    return in < kHall && (u < 3.0f || u > 21.0f) ? slope : kStageUp;
}

const std::vector<Seat>& seats()
{
    static const std::vector<Seat> all = [] {
        std::vector<Seat> s;
        for (int row = 0; row < 21; ++row) {
            const float d = -33.1f + 0.95f * float(row);
            for (const auto& [from, n] : {std::pair{0.72f, 11}, std::pair{8.72f, 12}, std::pair{17.0f, 11}})
                for (int i = 0; i < n; ++i)
                    s.push_back({from + 0.555f * (float(i) + 0.5f), d, row});
        }
        return s;
    }();
    return all;
}

const char* name(int year)
{
    const int y = now(year);
    return y < 1911 || y >= 1961 ? "" : y < 1930 ? "JEFFERSON" : y < 1948 ? "PLAZA" : "JEWELL";
}

} // namespace theater

bool theaterStands(int year) { return *theater::name(year) != 0; }
bool animalShopStands(int year) { return now(year) >= 1949 && now(year) < 1960; }

void downtownLots(BlockPlan& b, int year)
{
    if (b.bx == kTheaterX && b.bz == kTheaterZ && !b.lots.empty()) {
        // This end of the block is laid out round it: shops on the corners, and round the back.
        const float x0 = b.x0 + kPavement, x1 = b.x0 + 64.2f, z0 = b.z0 + kPavement, z1 = b.z1 - kPavement;
        const float t0 = b.z0 + 30.0f, t1 = t0 + theater::kWidth;
        const Lot pattern = b.lots.front();
        clearGround(b, {x0, z0, x1, z1});
        int count = 0;
        auto shop = [&](float ax, float az, float bx, float bz, int facing) {
            Lot l{ax, az, bx, bz, hashOf(b.seed, 0x7EA7, count++)};
            l.facing = facing;
            l.maxFloors = Random(hashOf(l.seed, 1)).chance(0.5f) ? 3 : 2;
            l.masonry = pattern.masonry;
            b.lots.push_back(l);
        };
        shop(x0, z0, b.x0 + 26.0f, t0 - 0.3f, 2);
        shop(b.x0 + 26.4f, z0, b.x0 + 44.6f, t0 - 0.3f, 0);
        shop(b.x0 + 45.0f, z0, x1, t0 - 0.3f, 0);
        shop(x0, t1 + 0.3f, b.x0 + 26.0f, z1, 2);
        shop(b.x0 + 26.4f, t1 + 0.3f, b.x0 + 44.6f, z1, 1);
        shop(b.x0 + 45.0f, t1 + 0.3f, x1, z1, 1);
        if (theaterStands(year)) {
            Lot l{x0, t0, x0 + theater::kDepth, t1, hashOf(b.seed, 0x7EA7)};
            l.front = Front::Theater;
            l.facing = 2;
            l.year = int16_t(year);
            l.masonry = true;
            l.maxFloors = 2;
            b.lots.push_back(l);
            b.parking.push_back({l.x1 + 0.6f, t0, x1, t1}); // the stage door's yard, off the alley
        } else if (now(year) >= 1961) {
            b.yards.push_back({x0, t0, x1, t1}); // grass and trees since
            for (const glm::vec2 t : {glm::vec2(6, 6), glm::vec2(8, 18), glm::vec2(22, 5), glm::vec2(26, 17), glm::vec2(41, 7), glm::vec2(44, 19)})
                b.yardTrees.push_back({x0 + t.x, t0 + t.y});
        } else {
            shop(x0, t0, b.x0 + 26.0f, t1, 2);
            b.parking.push_back({b.x0 + 26.4f, t0, x1, t1});
        }
    } else if (b.bx == kShopX && b.bz == kShopZ && animalShopStands(year)) {
        // Between two houses, where one more would be.
        const Lot* home = nullptr;
        for (const Lot& l : b.lots)
            if (l.house && l.facing == 1 && (!home || std::abs((l.x0 + l.x1) * 0.5f - (b.x0 + b.x1) * 0.5f) < std::abs((home->x0 + home->x1) * 0.5f - (b.x0 + b.x1) * 0.5f)))
                home = &l;
        if (!home)
            return;
        glm::vec4 yard{0.0f};
        for (const glm::vec4& y : b.yards)
            if (overlaps(y, {home->x0 + 1.0f, home->z0 + 1.0f, home->x1 - 1.0f, home->z1 - 1.0f}))
                yard = y;
        const uint64_t seed = hashOf(home->seed, 0xC0B7A);
        clearGround(b, yard + glm::vec4(0.5f, 0.5f, -0.5f, -0.5f));
        const float mid = (yard.x + yard.z) * 0.5f, half = std::min(4.6f, (yard.z - yard.x) * 0.5f - 0.6f), front = b.z1 - kPavement - 0.4f;
        Lot l{mid - half, front - 14.0f, mid + half, front, seed};
        l.front = Front::AnimalShop;
        l.facing = 1;
        l.year = int16_t(year);
        l.masonry = true;
        l.maxFloors = 1;
        b.lots.push_back(l);
    }
}

std::optional<Lot> downtownLot(const World& w, Front front)
{
    if (w.settings().town != Town::Springfield)
        return {};
    const BlockPlan b = front == Front::Theater ? w.planBlock(kTheaterX, kTheaterZ) : w.planBlock(kShopX, kShopZ);
    for (const Lot& l : b.lots)
        if (l.front == front)
            return l;
    return {};
}

float letters(MeshBuilder& mb, const std::string& text, const glm::vec3& centre, const glm::vec3& right, const glm::vec3& up, float height,
              float width, float proud, glm::vec3 colour, Material m, float fit, neon::Lettering style)
{
    float wide = 0.0f;
    const auto lines = neon::strokeText(text, style, height, &wide);
    const float squeeze = fit > 0.0f && wide > fit ? fit / wide : 1.0f;
    const glm::vec3 n = glm::cross(right, up);
    const glm::vec3 o = centre - right * (wide * squeeze * 0.5f) - up * (height * 0.5f) + n * proud;
    mb.texture = -1;
    for (const auto& line : lines)
        for (size_t i = 0; i + 1 < line.size(); ++i) {
            glm::vec3 a = o + right * (line[i].x * squeeze) + up * line[i].y, b = o + right * (line[i + 1].x * squeeze) + up * line[i + 1].y;
            const float len = glm::length(b - a);
            if (len < 1e-4f)
                continue;
            const glm::vec3 dir = (b - a) / len, side = glm::cross(n, dir) * (width * 0.5f);
            a -= dir * (width * 0.36f);
            b += dir * (width * 0.36f);
            mb.quad(a - side, b - side, b + side, a + side, colour, m);
            if (proud > 0.04f) { // cut-out letters: their edges
                const glm::vec3 back = n * proud;
                mb.quad(a + side, b + side, b + side - back, a + side - back, colour * 0.6f, m);
                mb.quad(b - side, a - side, a - side - back, b - side - back, colour * 0.6f, m);
            }
        }
    return wide * squeeze;
}

namespace {

const glm::vec3 kMilk{0.13f, 0.122f, 0.10f};   // white glass, lit from behind
const glm::vec3 kMaroon{0.33f, 0.06f, 0.07f}, kGold{0.62f, 0.46f, 0.18f}, kIvory{0.90f, 0.86f, 0.74f};

// A wall in the plane d = `at` .. `at` - kWall with openings cut in it. holes: u0, u1, v0, v1.
void wallWith(MeshBuilder& mb, const Frame& f, float u0, float u1, float v0, float v1, float d0, float d1, std::vector<glm::vec4> holes, glm::vec3 c,
              Material m = Material::Plain)
{
    std::sort(holes.begin(), holes.end(), [](const glm::vec4& a, const glm::vec4& b) { return a.x < b.x; });
    float u = u0;
    for (const glm::vec4& h : holes) {
        f.box(mb, u, h.x, v0, v1, d0, d1, c, m);
        if (h.z > v0 + 0.01f)
            f.box(mb, h.x, h.y, v0, h.z, d0, d1, c, m);
        if (h.w < v1 - 0.01f)
            f.box(mb, h.x, h.y, h.w, v1, d0, d1, c, m);
        u = h.y;
    }
    f.box(mb, u, u1, v0, v1, d0, d1, c, m);
}

void slope(MeshBuilder& mb, const Frame& f, float u0, float u1, float d0, float v0, float d1, float v1, glm::vec3 c, Material m)
{
    mb.quad(f.at(u0, v0, d0), f.at(u1, v0, d0), f.at(u1, v1, d1), f.at(u0, v1, d1), c, m);
}

void marquee(MeshBuilder& mb, const Frame& f, int year, bool plain)
{
    using namespace theater;
    const Surfaces& s = surfaces();
    const int y = now(year);
    mb.texture = s.metal;
    if (y < 1930) { // a plain iron canopy on chains
        f.box(mb, 4.0f, 20.0f, 3.5f, 3.75f, 0.0f, 2.6f, glm::vec3(0.16f, 0.2f, 0.17f));
        for (float u : {4.5f, 9.5f, 14.5f, 19.5f})
            mb.quad(f.at(u, 3.75f, 2.5f), f.at(u + 0.05f, 3.75f, 2.5f), f.at(u + 0.05f, 6.4f, 0.02f), f.at(u, 6.4f, 0.02f), glm::vec3(0.1f), Material::Plain);
        letters(mb, name(year), f.at(12.0f, 5.4f, 0.0f), f.t, {0, 1, 0}, 0.9f, 0.13f, 0.05f, kGold, Material::Plain, 13.0f, neon::Lettering::Roman);
        return;
    }
    // The big box, its letter boards on three sides, the theater's name across the top of each.
    const glm::vec3 shell = y < 1948 ? glm::vec3(0.12f, 0.24f, 0.34f) : kMaroon;
    f.box(mb, kMarqueeU0, kMarqueeU1, 4.0f, 8.2f, 0.0f, kMarqueeOut, shell);
    f.box(mb, kMarqueeU0 - 0.08f, kMarqueeU1 + 0.08f, 6.32f, 6.5f, 0.0f, kMarqueeOut + 0.08f, kGold);
    f.box(mb, kMarqueeU0 - 0.08f, kMarqueeU1 + 0.08f, 4.0f, 4.22f, 0.0f, kMarqueeOut + 0.08f, kGold);
    f.box(mb, kMarqueeU0 - 0.08f, kMarqueeU1 + 0.08f, 8.12f, 8.3f, 0.0f, kMarqueeOut + 0.08f, kGold);
    mb.texture = -1;
    if (plain)
        return;
    // Milk glass boards with the rails the letters hang on.
    f.box(mb, kMarqueeU0 + 0.35f, kMarqueeU1 - 0.35f, kBoard0, kBoard1, kMarqueeOut, kMarqueeOut + 0.03f, kMilk, Material::Emissive);
    f.box(mb, kMarqueeU0 - 0.03f, kMarqueeU0, kBoard0, kBoard1, 0.3f, kMarqueeOut - 0.25f, kMilk, Material::Emissive);
    f.box(mb, kMarqueeU1, kMarqueeU1 + 0.03f, kBoard0, kBoard1, 0.3f, kMarqueeOut - 0.25f, kMilk, Material::Emissive);
    for (float v = kBoard0; v <= kBoard1 + 0.01f; v += (kBoard1 - kBoard0) / 3.0f) {
        f.box(mb, kMarqueeU0 + 0.3f, kMarqueeU1 - 0.3f, v - 0.015f, v + 0.015f, kMarqueeOut, kMarqueeOut + 0.05f, glm::vec3(0.55f));
        f.box(mb, kMarqueeU0 - 0.05f, kMarqueeU0, v - 0.015f, v + 0.015f, 0.25f, kMarqueeOut - 0.2f, glm::vec3(0.55f));
        f.box(mb, kMarqueeU1, kMarqueeU1 + 0.05f, v - 0.015f, v + 0.015f, 0.25f, kMarqueeOut - 0.2f, glm::vec3(0.55f));
    }
    // The name in painted channels; its neon is hung on them (downtownNeon).
    letters(mb, name(year), f.at(12.0f, 7.3f, kMarqueeOut), f.t, {0, 1, 0}, 1.25f, 0.24f, 0.08f, kIvory, Material::Plain, 15.0f);
    letters(mb, name(year), f.at(kMarqueeU0, 7.3f, kMarqueeOut * 0.5f), f.n, {0, 1, 0}, 0.62f, 0.12f, 0.06f, kIvory, Material::Plain, 2.9f);
    letters(mb, name(year), f.at(kMarqueeU1, 7.3f, kMarqueeOut * 0.5f), -f.n, {0, 1, 0}, 0.62f, 0.12f, 0.06f, kIvory, Material::Plain, 2.9f);
    // The soffit: pressed tin with rows of bulb sockets.
    mb.texture = houseSurfaces().paint;
    f.box(mb, kMarqueeU0 + 0.1f, kMarqueeU1 - 0.1f, 3.94f, 4.0f, 0.1f, kMarqueeOut - 0.1f, kIvory);
    mb.texture = -1;
}

void theaterFront(MeshBuilder& mb, const Frame& f, bool solid)
{
    using namespace theater;
    const Surfaces& s = surfaces();
    const glm::vec3 brick{1.05f, 0.98f, 0.90f};
    mb.texture = s.brickYellow;
    wallWith(mb, f, 0.0f, kWidth, 0.0f, kFrontTop + 0.9f, -kWall, 0.0f,
             {{kDoors[0][0], kDoors[0][1], 0.0f, kDoorHeight}, {kDoors[1][0], kDoors[1][1], 0.0f, kDoorHeight}}, brick);
    if (solid)
        return;
    mb.texture = houseSurfaces().paint;
    // Terra cotta: piers, a belt over the ground floor, a cornice with a raised middle.
    for (float u : {0.0f, 5.75f, 17.35f, 23.1f})
        f.box(mb, u, u + 0.9f, 8.4f, kFrontTop + 1.2f, 0.0f, 0.18f, kIvory);
    for (float u : {0.0f, 23.1f})
        f.box(mb, u, u + 0.9f, 0.0f, 8.4f, 0.0f, 0.18f, kIvory);
    f.box(mb, 0.0f, kWidth, kFrontTop + 0.2f, kFrontTop + 0.5f, 0.0f, 0.32f, kIvory);
    f.box(mb, -0.05f, kWidth + 0.05f, kFrontTop + 0.9f, kFrontTop + 1.05f, -0.4f, 0.4f, kIvory);
    f.box(mb, 9.0f, 15.0f, kFrontTop + 1.05f, kFrontTop + 1.9f, -0.3f, 0.1f, kIvory);
    letters(mb, "1911", f.at(12.0f, kFrontTop + 1.48f, 0.1f), f.t, {0, 1, 0}, 0.45f, 0.06f, 0.015f, glm::vec3(0.35f, 0.3f, 0.22f), Material::Plain, 0.0f,
            neon::Lettering::Roman);
    // Black glass tile round the doors, a poster case between them on each side, the ticket window in the middle.
    mb.texture = -1;
    const glm::vec3 vitrolite{0.035f, 0.04f, 0.05f};
    for (const auto& [a, b] : {std::pair{0.9f, 5.05f}, std::pair{8.35f, 15.65f}, std::pair{18.95f, 23.1f}}) {
        f.box(mb, a, b, 0.0f, 3.9f, 0.0f, 0.05f, vitrolite, Material::CarGlass);
        f.box(mb, a, b, 0.95f, 1.0f, 0.05f, 0.07f, kGold, Material::Metal);
        f.box(mb, a, b, 3.1f, 3.15f, 0.05f, 0.07f, kGold, Material::Metal);
    }
    for (const auto& door : kDoors) {
        f.box(mb, door[0] - 0.15f, door[1] + 0.15f, kDoorHeight, kDoorHeight + 0.18f, -0.02f, 0.12f, glm::vec3(0.75f, 0.73f, 0.68f), Material::Metal);
        for (float u : {door[0] - 0.15f, door[1]})
            f.box(mb, u, u + 0.15f, 0.0f, kDoorHeight, -0.02f, 0.12f, glm::vec3(0.75f, 0.73f, 0.68f), Material::Metal);
    }
    for (float u : {2.9f, 9.75f, 14.25f, 21.1f}) {
        f.box(mb, u - 0.62f, u + 0.62f, 1.08f, 2.98f, 0.05f, 0.14f, kGold, Material::Metal);
        f.box(mb, u - 0.54f, u + 0.54f, 1.16f, 2.90f, 0.14f, 0.15f, glm::vec3(0.80f, 0.76f, 0.64f));
    }
    // Windows upstairs show either side of the marquee and over it.
    for (float u : {1.75f, 22.25f})
        for (float v : {5.0f, 7.4f}) {
            f.box(mb, u - 0.45f, u + 0.45f, v, v + 1.7f, 0.0f, 0.06f, glm::vec3(0.82f, 0.8f, 0.72f));
            f.box(mb, u - 0.38f, u + 0.38f, v + 0.08f, v + 1.62f, 0.06f, 0.07f, glm::vec3(0.10f, 0.12f, 0.13f), Material::CarGlass);
            f.box(mb, u - 0.38f, u + 0.38f, v + 0.82f, v + 0.87f, 0.07f, 0.09f, glm::vec3(0.82f, 0.8f, 0.72f));
        }
    // The box office.
    f.box(mb, 11.0f, 13.0f, 0.0f, 1.05f, 0.05f, 1.35f, kMaroon);
    f.box(mb, 10.95f, 13.05f, 1.05f, 1.12f, 0.05f, 1.42f, glm::vec3(0.8f, 0.78f, 0.72f), Material::Metal);
    f.box(mb, 11.05f, 12.95f, 1.12f, 2.25f, 0.05f, 1.28f, glm::vec3(0.25f, 0.24f, 0.2f), Material::CarGlass);
    f.box(mb, 10.95f, 13.05f, 2.25f, 2.6f, 0.05f, 1.42f, kMaroon);
    for (float u : {11.0f, 11.95f, 12.9f})
        f.box(mb, u, u + 0.08f, 1.12f, 2.25f, 1.24f, 1.32f, glm::vec3(0.8f, 0.78f, 0.72f), Material::Metal);
    letters(mb, "TICKETS", f.at(12.0f, 2.43f, 1.42f), f.t, {0, 1, 0}, 0.2f, 0.035f, 0.01f, kIvory);
    // Terrazzo under the marquee.
    mb.texture = s.marble;
    f.box(mb, 1.0f, 23.0f, 0.0f, 0.015f, 0.0f, 1.6f, glm::vec3(0.72f, 0.45f, 0.42f));
    mb.texture = -1;
}

void theaterInside(MeshBuilder& mb, const Frame& f, bool solid)
{
    using namespace theater;
    const Surfaces& s = surfaces();
    const float a = kWall, b = kWidth - kWall;
    const Material in = Material::Plain; // (lit by the rooms' own lights, DatedEvents.cpp: the house goes down for the show)
    const glm::vec3 plum{0.21f, 0.035f, 0.05f}, carpet{0.17f, 0.03f, 0.045f}, plasterCream{0.60f, 0.54f, 0.45f}, boards{0.92f, 0.84f, 0.70f};
    const glm::vec3 gilt = kGold * 0.75f;
    // Floors: up through the lobby, down through the hall.
    mb.texture = s.cotton;
    slope(mb, f, a, b, 0.0f, 0.02f, -0.6f, 0.02f, carpet, in);
    slope(mb, f, a, b, -0.6f, 0.02f, -(kLobby - 0.6f), 0.02f + kLobbyRise, carpet, in);
    slope(mb, f, a, b, -(kLobby - 0.6f), 0.02f + kLobbyRise, -(kLobby + 1.0f), 0.02f + kLobbyRise, carpet, in);
    slope(mb, f, a, b, -(kLobby + 1.0f), 0.02f + kLobbyRise, -33.0f, 0.02f, carpet, in);
    slope(mb, f, a, b, -33.0f, 0.02f, -kHall, 0.02f, carpet, in);
    // Between the lobby and the hall.
    mb.texture = houseSurfaces().paint; // smooth painted plaster
    const std::vector<glm::vec4> aisles{{kHallDoors[0][0], kHallDoors[0][1], 0.0f, 3.1f}, {kHallDoors[1][0], kHallDoors[1][1], 0.0f, 3.1f}};
    wallWith(mb, f, a, b, 0.0f, kHallCeiling, -(kLobby + 0.1f), -(kLobby - 0.1f), aisles, plasterCream, in);
    // Linings: plum below a gold rail, cream above.
    for (const auto& [d0, d1, top] : {std::tuple{-kLobby, -kWall, kLobbyCeiling}, std::tuple{-kHall, -kLobby, kHallCeiling}})
        for (const auto& [u0, u1] : {std::pair{a, a + 0.04f}, std::pair{b - 0.04f, b}}) {
            f.box(mb, u0, u1, 0.0f, 2.4f, d0, d1, plum * 1.25f, in);
            f.box(mb, u0, u1, 2.4f, top, d0, d1, plasterCream, in);
        }
    wallWith(mb, f, a, b, 0.0f, kLobbyCeiling, -kWall - 0.04f, -kWall, {{kDoors[0][0], kDoors[0][1], 0.0f, kDoorHeight}, {kDoors[1][0], kDoors[1][1], 0.0f, kDoorHeight}},
             plasterCream, in);
    // Ceilings.
    f.box(mb, a, b, kLobbyCeiling, kLobbyCeiling + 0.1f, -kLobby, -kWall, plasterCream, in);
    f.box(mb, a, b, kHallCeiling, kHallCeiling + 0.1f, -kHall, -kLobby, plasterCream * 0.85f, in);
    // The arch, and the wall round it.
    const int steps = solid ? 6 : 40;
    const float w = (kArch1 - kArch0) / float(steps);
    auto archAt = [&](int i) { // the curve's height at step i
        const float x = float(i) / float(steps) * 2.0f - 1.0f;
        return 6.2f + 1.7f * std::sqrt(std::max(0.0f, 1.0f - x * x));
    };
    f.box(mb, a, kArch0, 0.0f, kHallCeiling, -kHall - 0.35f, -kHall, plasterCream, in);
    f.box(mb, kArch1, b, 0.0f, kHallCeiling, -kHall - 0.35f, -kHall, plasterCream, in);
    for (int i = 0; i < steps; ++i) {
        const float u0 = kArch0 + w * float(i), u1 = u0 + w, v0 = archAt(i), v1 = archAt(i + 1);
        if (solid) {
            f.box(mb, u0, u1, std::max(v0, v1), kHallCeiling, -kHall - 0.35f, -kHall, plasterCream, in);
            continue;
        }
        // The wall over the opening, front and back, and the underside of the curve.
        mb.quad(f.at(u0, v0, -kHall), f.at(u1, v1, -kHall), f.at(u1, kHallCeiling, -kHall), f.at(u0, kHallCeiling, -kHall), plasterCream, in);
        mb.quad(f.at(u1, v1, -kHall - 0.35f), f.at(u0, v0, -kHall - 0.35f), f.at(u0, kHallCeiling, -kHall - 0.35f), f.at(u1, kHallCeiling, -kHall - 0.35f), plasterCream, in);
        mb.quad(f.at(u0, v0, -kHall - 0.35f), f.at(u1, v1, -kHall - 0.35f), f.at(u1, v1, -kHall), f.at(u0, v0, -kHall), gilt, in);
    }
    if (!solid) { // a gilt moulding round it, three beads deep, down to the stage
        mb.texture = -1;
        for (const auto& [out, r] : {std::pair{0.10f, 0.1f}, std::pair{0.27f, 0.06f}, std::pair{0.38f, 0.035f}}) {
            std::vector<glm::vec3> line{f.at(kArch0 - out, kStageUp, -kHall), f.at(kArch0 - out, 4.0f, -kHall)};
            for (int i = 0; i <= steps; ++i)
                line.push_back(f.at(kArch0 - out + (kArch1 - kArch0 + 2.0f * out) * float(i) / float(steps), archAt(i) + out, -kHall));
            line.push_back(f.at(kArch1 + out, 4.0f, -kHall));
            line.push_back(f.at(kArch1 + out, kStageUp, -kHall));
            for (size_t i = 0; i + 1 < line.size(); ++i) {
                const glm::vec3 along = glm::normalize(line[i + 1] - line[i]);
                mb.loft({{line[i] - along * r * 0.3f, r, r, gilt}, {line[i + 1] + along * r * 0.3f, r, r, gilt}}, f.n, glm::cross(along, f.n), 10, in);
            }
        }
        mb.texture = houseSurfaces().paint; // smooth painted plaster
    }
    // The stage, its apron and the steps up at both ends.
    mb.texture = s.wood;
    f.box(mb, a, b, 0.0f, kStageUp, -kStageBack - 0.5f, -kHall, boards, in);
    f.box(mb, 3.0f, 21.0f, 0.0f, kStageUp, -kHall, -kApron, boards, in);
    for (const auto& [u0, u1] : {std::pair{1.7f, 3.0f}, std::pair{21.0f, 22.3f}})
        for (int i = 0; i < 6; ++i)
            f.box(mb, u0, u1, 0.0f, kStageUp * float(i + 1) / 6.0f, -kHall, -kHall + 0.3f * float(6 - i), boards * 0.9f, in);
    // The balcony's front and floor.
    mb.texture = houseSurfaces().paint; // smooth painted plaster
    f.box(mb, a, b, 4.5f, 4.9f, -kBalcony, -kLobby, plasterCream * 0.8f, in);
    f.box(mb, a, b, 4.9f, 5.75f, -kBalcony, -kBalcony + 0.2f, plasterCream, in);
    if (solid) {
        mb.texture = -1;
        // One low wall for each run of seats.
        for (int row = 0; row < 21; ++row) {
            const float d = -33.1f + 0.95f * float(row), v = floorAt(12.0f, d);
            for (const auto& [u0, u1] : {std::pair{0.72f, 6.83f}, std::pair{8.72f, 15.38f}, std::pair{17.0f, 23.1f}}) {
                f.box(mb, u0, u1, v, v + 0.86f, d + 0.24f, d + 0.32f, plum, in);
                f.box(mb, u0, u1, v, v + 0.45f, d - 0.2f, d + 0.24f, plum, in);
            }
        }
        return;
    }
    mb.texture = -1;
    f.box(mb, a, b, 4.98f, 5.06f, -kBalcony - 0.04f, -kBalcony, gilt, in);
    f.box(mb, a, b, 5.7f, 5.8f, -kBalcony - 0.05f, -kBalcony + 0.25f, gilt, in);
    for (float u = 1.6f; u < b - 0.8f; u += 1.3f) // plaster swags along it
        for (int k = 0; k < 6; ++k) {
            const float x = float(k) / 5.0f * 2.0f - 1.0f;
            f.box(mb, u + 0.5f + x * 0.45f - 0.09f, u + 0.5f + x * 0.45f + 0.09f, 5.2f + 0.24f * x * x, 5.3f + 0.24f * x * x, -kBalcony - 0.05f, -kBalcony, gilt, in);
        }
    for (const auto& [u0, u1] : {std::pair{a, a + 0.06f}, std::pair{b - 0.06f, b}})
        f.box(mb, u0, u1, 2.36f, 2.46f, -kHall, -kWall, gilt, in);
    // Sconces along the hall, and three lamps in the lobby.
    const glm::vec3 lamp{0.34f, 0.22f, 0.10f};
    for (float d = -12.0f; d > -36.0f; d -= 5.5f)
        for (float u : {a + 0.04f, b - 0.2f}) {
            f.box(mb, u, u + 0.16f, 2.9f, 3.35f, d - 0.12f, d + 0.12f, lamp, Material::Emissive);
            f.box(mb, u, u + 0.16f, 2.75f, 2.9f, d - 0.06f, d + 0.06f, gilt, in);
        }
    for (float u : {5.0f, 12.0f, 19.0f})
        f.box(mb, u - 0.45f, u + 0.45f, kLobbyCeiling - 0.16f, kLobbyCeiling, -5.0f, -4.1f, lamp, Material::Emissive);
    // The candy counter, against the wall between the doors into the hall.
    mb.texture = s.marble;
    f.box(mb, 10.0f, 14.0f, 0.4f, 1.55f, -8.0f, -7.2f, glm::vec3(0.8f, 0.78f, 0.74f), in);
    mb.texture = -1;
    f.box(mb, 10.1f, 13.9f, 0.85f, 1.45f, -7.2f, -7.18f, glm::vec3(0.62f, 0.34f, 0.12f), in);
    for (float u = 10.2f; u < 13.8f; u += 0.24f)
        f.box(mb, u, u + 0.18f, 1.55f, 1.74f, -7.9f, -7.7f, glm::fract(glm::vec3(u * 3.1f, u * 5.7f, u * 1.3f)) * 0.7f + 0.15f, in);
    // The seats: plush over springs, a wooden arm, cast iron legs.
    const glm::vec3 up{0.0f, 1.0f, 0.0f}, iron{0.05f, 0.048f, 0.045f};
    for (const Seat& seat : seats()) {
        const float v = floorAt(seat.u, seat.d), h = 0.245f;
        const glm::vec3 plush = plum * (0.88f + 0.24f * glm::fract(std::sin(seat.u * 12.9f + seat.d * 78.2f) * 437.5f));
        mb.loft({{f.at(seat.u, v + 0.37f, seat.d - 0.21f), 0.20f, 0.025f, plush}, {f.at(seat.u, v + 0.40f, seat.d - 0.18f), 0.235f, 0.055f, plush},
                 {f.at(seat.u, v + 0.41f, seat.d), h, 0.06f, plush}, {f.at(seat.u, v + 0.39f, seat.d + 0.22f), 0.235f, 0.05f, plush}},
                f.t, up, 12, in);
        std::vector<redline::LoftRing> back;
        for (const auto& [y, lean, ra, rb] : {std::tuple{0.36f, 0.22f, 0.22f, 0.035f}, std::tuple{0.5f, 0.24f, h, 0.05f}, std::tuple{0.72f, 0.275f, h, 0.05f},
                                              std::tuple{0.84f, 0.295f, 0.225f, 0.045f}, std::tuple{0.89f, 0.30f, 0.17f, 0.028f}, std::tuple{0.905f, 0.302f, 0.09f, 0.012f}})
            back.push_back({f.at(seat.u, v + y, seat.d + lean), ra, rb, plush});
        mb.loft(back, f.t, -f.n, 12, in);
        const float e = seat.u - 0.265f;
        f.box(mb, e - 0.012f, e + 0.012f, v, v + 0.58f, seat.d + 0.10f, seat.d + 0.24f, iron, in);
        f.box(mb, e - 0.012f, e + 0.012f, v + 0.3f, v + 0.4f, seat.d - 0.14f, seat.d + 0.12f, iron, in);
        f.box(mb, e - 0.025f, e + 0.025f, v + 0.58f, v + 0.61f, seat.d - 0.17f, seat.d + 0.25f, glm::vec3(0.30f, 0.16f, 0.08f), in);
    }
}

void theaterBody(MeshBuilder& mb, const Frame& f, bool solid)
{
    using namespace theater;
    const Surfaces& s = surfaces();
    const glm::vec3 brick{0.95f, 0.9f, 0.86f};
    mb.texture = s.brickFactory;
    for (const auto& [u0, u1] : {std::pair{0.0f, kWall}, std::pair{kWidth - kWall, kWidth}}) {
        f.box(mb, u0, u1, 0.0f, kFrontTop + 0.6f, -kLobby, -kWall, brick);
        f.box(mb, u0, u1, 0.0f, kHallTop + 0.4f, -kHall, -kLobby, brick);
        f.box(mb, u0, u1, 0.0f, kFlyTop + 0.5f, -kDepth, -kHall, brick);
    }
    f.box(mb, 0.0f, kWidth, kFrontTop, kHallTop + 0.4f, -kLobby - 0.1f, -kLobby + 0.1f, brick);
    f.box(mb, 0.0f, kWidth, kHallCeiling, kFlyTop + 0.5f, -kHall - 0.35f, -kHall, brick);
    f.box(mb, 0.0f, kWidth, 0.0f, kFlyTop + 0.5f, -kDepth, -kStageBack - 0.5f, brick);
    mb.texture = s.roofGravel;
    f.box(mb, kWall, kWidth - kWall, kFrontTop - 0.2f, kFrontTop, -kLobby, -kWall, glm::vec3(1.0f));
    f.box(mb, kWall, kWidth - kWall, kHallTop - 0.2f, kHallTop, -kHall, -kLobby, glm::vec3(1.0f));
    f.box(mb, kWall, kWidth - kWall, kFlyTop - 0.2f, kFlyTop, -kDepth, -kHall, glm::vec3(1.0f));
    mb.texture = -1;
    if (solid)
        return;
    // The stage house inside: bare brick and the grid. The stage door, and an old painted wall outside.
    mb.texture = s.brickFactory;
    for (const auto& [u0, u1] : {std::pair{kWall, kWall + 0.03f}, std::pair{kWidth - kWall - 0.03f, kWidth - kWall}})
        f.box(mb, u0, u1, kStageUp, kFlyTop - 0.2f, -kStageBack - 0.5f, -kHall - 0.35f, brick * 0.7f, Material::Plain);
    f.box(mb, kWall, kWidth - kWall, kStageUp, kFlyTop - 0.2f, -kStageBack - 0.5f, -kStageBack - 0.47f, brick * 0.7f, Material::Plain);
    mb.texture = -1;
    f.box(mb, 3.0f, 4.1f, 0.0f, 2.2f, -kDepth - 0.05f, -kDepth, glm::vec3(0.18f, 0.24f, 0.2f));
    f.box(mb, 2.7f, 4.4f, 2.5f, 2.6f, -kDepth - 0.9f, -kDepth, glm::vec3(0.2f));
    letters(mb, "STAGE DOOR", f.at(3.55f, 2.36f, -kDepth), -f.t, {0, 1, 0}, 0.14f, 0.022f, 0.02f, kIvory);
}

void theaterFar(MeshBuilder& mb, const Frame& f)
{
    using namespace theater;
    const Surfaces& s = surfaces();
    mb.texture = s.brickYellow;
    f.box(mb, 0.0f, kWidth, 0.0f, kFrontTop + 0.9f, -kLobby, 0.0f, glm::vec3(1.05f, 0.98f, 0.90f));
    mb.texture = s.brickFactory;
    f.box(mb, 0.0f, kWidth, 0.0f, kHallTop + 0.3f, -kHall, -kLobby, glm::vec3(0.95f, 0.9f, 0.86f));
    f.box(mb, 0.0f, kWidth, 0.0f, kFlyTop + 0.4f, -kDepth, -kHall, glm::vec3(0.95f, 0.9f, 0.86f));
    mb.texture = -1;
}

// The animal dealer's: a show window either side of the door, stock in the windows, the name on a board over them.
void animalShop(MeshBuilder& mb, const Lot& lot, const Frame& f, int level, bool solid)
{
    const Surfaces& s = surfaces();
    const float W = f.width, D = f.depth, door = W * 0.5f;
    const glm::vec3 block{0.95f, 0.93f, 0.88f}, green{0.13f, 0.27f, 0.19f};
    mb.texture = s.brickRed;
    f.box(mb, 0.0f, W, 0.0f, kShopH, -D, -0.9f, glm::vec3(1.0f));
    if (level == 2 || solid) {
        f.box(mb, 0.0f, W, 0.0f, kShopH, -0.9f, 0.0f, glm::vec3(1.0f));
        mb.texture = -1;
        return;
    }
    f.box(mb, 0.0f, 0.4f, 0.0f, kShopH, -0.9f, 0.0f, glm::vec3(1.0f));
    f.box(mb, W - 0.4f, W, 0.0f, kShopH, -0.9f, 0.0f, glm::vec3(1.0f));
    f.box(mb, 0.4f, W - 0.4f, 2.75f, kShopH, -0.9f, 0.0f, glm::vec3(1.0f));
    f.box(mb, 0.4f, door - 0.6f, 0.0f, 0.6f, -0.9f, 0.0f, glm::vec3(1.0f));
    f.box(mb, door + 0.6f, W - 0.4f, 0.0f, 0.6f, -0.9f, 0.0f, glm::vec3(1.0f));
    mb.texture = s.concrete;
    f.box(mb, -0.08f, W + 0.08f, kShopH, kShopH + 0.18f, -D - 0.08f, 0.08f, block);
    mb.texture = s.roofGravel;
    f.box(mb, 0.0f, W, kShopH + 0.18f, kShopH + 0.2f, -D, 0.0f, glm::vec3(1.0f));
    mb.texture = -1;
    f.box(mb, 0.3f, W - 0.3f, 2.85f, 3.85f, 0.0f, 0.09f, green);
    f.box(mb, 0.24f, W - 0.24f, 2.79f, 2.85f, 0.0f, 0.12f, kIvory);
    f.box(mb, 0.24f, W - 0.24f, 3.85f, 3.91f, 0.0f, 0.12f, kIvory);
    letters(mb, "OZARK ANIMAL CO.", f.at(W * 0.5f, 3.5f, 0.09f), f.t, {0, 1, 0}, 0.42f, 0.08f, 0.012f, glm::vec3(0.88f, 0.72f, 0.28f), Material::Plain, W - 1.2f);
    letters(mb, "MONKEYS . REPTILES . BIRDS . TROPICAL FISH", f.at(W * 0.5f, 3.04f, 0.09f), f.t, {0, 1, 0}, 0.16f, 0.028f, 0.012f, kIvory, Material::Plain, W - 1.2f);
    // The door, back between the windows.
    f.box(mb, door - 0.6f, door + 0.6f, 0.0f, 2.75f, -0.92f, -0.86f, glm::vec3(0.4f, 0.26f, 0.15f));
    f.box(mb, door - 0.38f, door + 0.38f, 1.0f, 2.0f, -0.86f, -0.85f, glm::vec3(0.08f, 0.09f, 0.09f), Material::CarGlass);
    f.box(mb, door + 0.44f, door + 0.5f, 0.98f, 1.1f, -0.86f, -0.8f, kGold, Material::Metal);
    if (level > 0)
        return;
    letters(mb, "WE BUY & SELL", f.at(door, 1.72f, -0.85f), f.t, {0, 1, 0}, 0.07f, 0.012f, 0.004f, kIvory);
    letters(mb, "WILD ANIMALS", f.at(door, 1.55f, -0.85f), f.t, {0, 1, 0}, 0.07f, 0.012f, 0.004f, kIvory);
    Random r(hashOf(lot.seed, 3));
    for (int side = 0; side < 2; ++side) {
        const float a = side ? door + 0.6f : 0.4f, b = side ? W - 0.4f : door - 0.6f;
        f.box(mb, a, b, 0.6f, 2.75f, -0.92f, -0.9f, glm::vec3(0.52f, 0.50f, 0.40f)); // the back of the window
        for (float u : {a, b - 0.05f})
            f.box(mb, u, u + 0.05f, 0.6f, 2.75f, -0.08f, 0.0f, kIvory);
        f.box(mb, a, b, 0.6f, 0.66f, -0.08f, 0.02f, kIvory);
        f.box(mb, a, b, 2.69f, 2.75f, -0.08f, 0.0f, kIvory);
        for (float u = a + 0.15f; u + 0.75f < b; u += 0.85f) {
            if (side == 0) { // fish tanks, two high, with a lamp over the top one
                for (float v : {0.66f, 1.3f}) {
                    f.box(mb, u, u + 0.72f, v, v + 0.44f, -0.75f, -0.4f, glm::vec3(0.12f, 0.30f, 0.30f), Material::CarGlass);
                    f.box(mb, u - 0.01f, u + 0.73f, v, v + 0.07f, -0.76f, -0.39f, glm::vec3(0.45f, 0.36f, 0.24f));
                    f.box(mb, u - 0.01f, u + 0.73f, v + 0.42f, v + 0.46f, -0.76f, -0.39f, glm::vec3(0.12f), Material::Metal);
                    for (int i = 0; i < 5; ++i) {
                        const float x = u + r.range(0.08f, 0.6f), y = v + r.range(0.12f, 0.36f);
                        f.box(mb, x, x + 0.05f, y, y + 0.025f, -0.395f, -0.39f, i % 2 ? glm::vec3(0.9f, 0.4f, 0.08f) : glm::vec3(0.75f, 0.78f, 0.7f));
                    }
                }
                f.box(mb, u, u + 0.72f, 1.78f, 1.82f, -0.62f, -0.5f, glm::vec3(0.22f, 0.26f, 0.2f), Material::Emissive);
            } else { // wire cages
                const float v = 0.66f, h = 0.8f;
                f.box(mb, u, u + 0.7f, v, v + 0.05f, -0.8f, -0.35f, glm::vec3(0.3f, 0.3f, 0.32f), Material::Metal);
                f.box(mb, u, u + 0.7f, v + h, v + h + 0.04f, -0.8f, -0.35f, glm::vec3(0.3f, 0.3f, 0.32f), Material::Metal);
                for (float x = 0.0f; x <= 0.7f; x += 0.058f)
                    f.box(mb, u + x - 0.004f, u + x + 0.004f, v, v + h, -0.355f, -0.347f, glm::vec3(0.55f), Material::Metal);
                f.box(mb, u + 0.05f, u + 0.65f, v + 0.35f, v + 0.37f, -0.6f, -0.58f, glm::vec3(0.4f, 0.28f, 0.16f));
                const glm::vec3 bird = r.chance(0.5f) ? glm::vec3(0.2f, 0.55f, 0.15f) : glm::vec3(0.75f, 0.62f, 0.1f);
                mb.ellipsoid(f.at(u + 0.35f, v + 0.45f, -0.59f), {0.05f, 0.09f, 0.06f}, bird, Material::Plain, 8, 6);
                mb.ellipsoid(f.at(u + 0.35f, v + 0.55f, -0.57f), glm::vec3(0.04f), bird * 0.8f, Material::Plain, 8, 6);
            }
        }
    }
    // Crates by the door, the way his stock comes in.
    mb.texture = s.wood;
    for (const auto& [u, v, w] : {std::tuple{0.5f, 0.0f, 0.75f}, std::tuple{0.6f, 0.52f, 0.6f}, std::tuple{1.35f, 0.0f, 0.6f}}) {
        f.box(mb, u, u + w, v, v + 0.5f, 0.08f, 0.6f, glm::vec3(0.75f, 0.58f, 0.38f));
        mb.texture = -1;
        for (float x = u + 0.08f; x < u + w - 0.05f; x += 0.09f)
            f.box(mb, x, x + 0.03f, v + 0.1f, v + 0.4f, 0.6f, 0.605f, glm::vec3(0.05f));
        mb.texture = s.wood;
    }
    mb.texture = -1;
    letters(mb, "LIVE", f.at(0.88f, 0.44f, 0.6f), f.t, {0, 1, 0}, 0.07f, 0.014f, 0.01f, glm::vec3(0.5f, 0.05f, 0.03f));
}

} // namespace

void drawDowntown(MeshBuilder& mb, const Lot& lot, float baseY, int level, bool solid)
{
    const Frame f = frameOf(lot, baseY);
    if (lot.front == Front::AnimalShop) {
        animalShop(mb, lot, f, level, solid);
        return;
    }
    if (level > 0 && !solid) {
        theaterFar(mb, f);
        marquee(mb, f, lot.year, level == 2);
        return;
    }
    theaterFront(mb, f, solid);
    theaterBody(mb, f, solid);
    theaterInside(mb, f, solid);
    marquee(mb, f, lot.year, solid);
}

void downtownShape(const Lot& lot, std::vector<BuildingBox>& out)
{
    const float h = lot.front == Front::AnimalShop ? kShopH : kHallTop;
    out.push_back({{lot.x0, lot.z0}, {lot.x1, lot.z1}, 0.0f, h});
    if (lot.front == Front::Theater) {
        const Frame f = frameOf(lot, 0.0f);
        const glm::vec3 a = f.at(0.0f, 0.0f, -theater::kDepth), b = f.at(theater::kWidth, 0.0f, -theater::kHall);
        out.push_back({glm::min(glm::vec2(a.x, a.z), glm::vec2(b.x, b.z)), glm::max(glm::vec2(a.x, a.z), glm::vec2(b.x, b.z)), h, kFlyTop});
    }
}

std::vector<neon::Sign> downtownNeon(const Lot& lot, float baseY)
{
    using namespace theater;
    std::vector<neon::Sign> out;
    const Frame f = frameOf(lot, baseY);
    auto place = [&](const glm::vec3& at, const glm::vec3& right) {
        glm::mat4 m(1.0f);
        m[0] = glm::vec4(right, 0.0f);
        m[2] = glm::vec4(glm::cross(right, glm::vec3(0, 1, 0)), 0.0f);
        m[3] = glm::vec4(at, 1.0f);
        return m;
    };
    // Lettering centred on the sign's origin, two tubes to a stroke for the big ones.
    auto word = [&](neon::Sign& s, const std::string& text, float height, float fit, neon::Gas gas, glm::vec2 at = glm::vec2(0.0f)) {
        float wide = 0.0f;
        auto lines = neon::strokeText(text, neon::Lettering::Block, height, &wide);
        const float squeeze = fit > 0.0f && wide > fit ? fit / wide : 1.0f;
        for (auto& l : lines)
            for (glm::vec3& p : l)
                p = {p.x * squeeze - wide * squeeze * 0.5f + at.x, p.y - height * 0.5f + at.y, 0.0f};
        neon::addTubes(s, lines, gas);
    };
    if (lot.front == Front::AnimalShop) {
        neon::Sign s;
        s.transform = place(f.at(f.width - 1.3f, 2.3f, -0.12f), f.t);
        word(s, "PETS", 0.28f, 0.0f, neon::Gas::Green);
        s.onHour = 17.0f;
        s.offHour = 22.0f;
        out.push_back(s);
        return out;
    }
    if (lot.year < 1930)
        return out;
    const bool jewell = lot.year >= 1948;
    const std::string text = name(lot.year);
    struct Side { glm::vec3 at, right; float size, fit, wide; };
    const float midOut = kMarqueeOut * 0.5f;
    for (const Side& side : {Side{f.at(12.0f, 7.3f, kMarqueeOut + 0.13f), f.t, 1.25f, 15.0f, kMarqueeU1 - kMarqueeU0},
                             Side{f.at(kMarqueeU0 - 0.11f, 7.3f, midOut), f.n, 0.62f, 2.9f, kMarqueeOut},
                             Side{f.at(kMarqueeU1 + 0.11f, 7.3f, midOut), -f.n, 0.62f, 2.9f, kMarqueeOut}}) {
        neon::Sign s;
        s.transform = place(side.at, side.right);
        word(s, text, side.size, side.fit, jewell ? neon::Gas::Neon : neon::Gas::Turquoise);
        neon::addTubes(s, neon::border({side.wide - 0.3f, 1.55f}, 0.15f), jewell ? neon::Gas::Gold : neon::Gas::Pink);
        // Chasing bulbs along the bottom and top of the board.
        for (float v : {-3.19f, -0.89f}) {
            neon::BulbRow row;
            for (float x = -side.wide * 0.5f + 0.1f; x <= side.wide * 0.5f - 0.05f; x += 0.24f)
                row.points.push_back({x, v, 0.0f});
            row.chase = 3;
            row.chaseOn = 2;
            row.step = 0.16f;
            s.bulbs.push_back(row);
        }
        s.onHour = 16.5f;
        s.offHour = 23.5f;
        out.push_back(s);
    }
    // The bulbs under it, over the doors.
    neon::Sign under;
    under.transform = place(f.at(12.0f, 3.9f, midOut), f.t);
    for (float d : {-1.1f, -0.35f, 0.4f, 1.15f}) {
        neon::BulbRow row;
        for (float x = -9.0f; x <= 9.0f; x += 0.6f)
            row.points.push_back({x, 0.0f, d});
        row.radius = 0.035f;
        under.bulbs.push_back(row);
    }
    under.onHour = 16.5f;
    under.offHour = 23.5f;
    out.push_back(under);
    return out;
}

} // namespace sandbox::springfield
