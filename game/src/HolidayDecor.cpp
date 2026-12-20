#include "HolidayDecor.h"

#include "Random.h"
#include "ShyTown.h"
#include "Streets.h"
#include "World.h"
#include "WorldMeshes.h"
#include "weather/Holidays.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace sandbox {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshData;
namespace wh = weather;

namespace {
constexpr float kPi = 3.14159265f;

// Which keen group a house's lights belong to (on early and off late as it goes;
// the last group, about one house in eight, leaves them on all night).
int keenGroup(float keen) { return keen < 0.45f ? 0 : (keen < 0.88f ? 1 : 2); }
constexpr float kGroupKeen[3] = {0.2f, 0.6f, 0.95f};

// A bulb: two crossed quads (a C9 or mini bulb ~5 cm seen from any side). Cheap: 4 triangles.
void bulb(MeshBuilder& mb, glm::vec3 p, float s, const glm::vec3& c, Material m)
{
    mb.quad(p + glm::vec3(-s, -s, 0.0f), p + glm::vec3(s, -s, 0.0f), p + glm::vec3(s, s, 0.0f), p + glm::vec3(-s, s, 0.0f), c, m);
    mb.quad(p + glm::vec3(0.0f, -s, s), p + glm::vec3(0.0f, -s, -s), p + glm::vec3(0.0f, s, -s), p + glm::vec3(0.0f, s, s), c, m);
}

// A string of bulbs from a to b, hanging in shallow swags between the clips.
// Bulbs go to both the unlit and the lit mesh.
int lightString(MeshBuilder& offMb, MeshBuilder& onMb, glm::vec3 a, glm::vec3 b, float spacing, int palette, Random& r)
{
    static const glm::vec3 kMulti[5] = {{0.95f, 0.12f, 0.08f}, {0.1f, 0.75f, 0.2f}, {0.15f, 0.35f, 1.0f}, {1.0f, 0.62f, 0.08f}, {0.85f, 0.25f, 0.8f}};
    static const glm::vec3 kWarm{1.0f, 0.72f, 0.38f}, kCool{0.75f, 0.85f, 1.0f};
    static const glm::vec3 kHalloween[2] = {{1.0f, 0.4f, 0.04f}, {0.55f, 0.15f, 0.85f}};
    const float len = glm::length(b - a);
    const int n = std::max(2, int(len / spacing));
    // The wire: a thin dark strip along the run.
    const glm::vec3 d = (b - a) / len;
    const glm::vec3 up{0.0f, 0.008f, 0.0f};
    offMb.quad(a - up, b - up, b + up, a + up, glm::vec3(0.03f, 0.06f, 0.03f), Material::Plain);
    for (int i = 0; i <= n; ++i) {
        const float t = float(i) / float(n);
        const float sag = 0.04f * std::sin(std::fmod(t * len, 0.9f) / 0.9f * kPi); // between clips every 90 cm
        const glm::vec3 p = glm::mix(a, b, t) - glm::vec3(0.0f, 0.035f + sag, 0.0f) + d * r.range(-0.01f, 0.01f);
        glm::vec3 c = palette == 0 ? kMulti[size_t(i % 5)] : palette == 1 ? kWarm : palette == 2 ? kCool : kHalloween[size_t(i % 2)];
        bulb(offMb, p, 0.022f, c * 0.55f, Material::Plain);
        bulb(onMb, p, 0.036f, c, Material::Emissive); // (a lit bulb reads bigger: its glow)
    }
    return n + 1;
}

// A pumpkin on the ground at p (radius ~16-22 cm), ribbed by squashing two ellipsoids, a stem.
void pumpkin(MeshBuilder& mb, glm::vec3 p, float s, Random& r)
{
    const glm::vec3 orange = glm::vec3(0.85f, 0.38f, 0.04f) * r.range(0.85f, 1.05f);
    mb.ellipsoid(p + glm::vec3(0.0f, s * 0.7f, 0.0f), glm::vec3(s, s * 0.72f, s * 0.92f), orange, Material::Plain, 12, 8);
    mb.ellipsoid(p + glm::vec3(0.0f, s * 0.7f, 0.0f), glm::vec3(s * 0.9f, s * 0.76f, s * 1.0f), orange * 0.9f, Material::Plain, 12, 8);
    mb.cylinder(p + glm::vec3(0.0f, s * 1.35f, 0.0f), s * 0.1f, s * 0.35f, glm::vec3(0.25f, 0.3f, 0.1f), Material::Plain, 6);
}

// A jack-o'-lantern's face toward `out`: two eyes, a nose, a toothy grin. Dark by
// day, candle-lit (flickering orange) at night.
void lanternFace(MeshBuilder& offMb, MeshBuilder& onMb, glm::vec3 p, float s, glm::vec2 out, Random& r)
{
    const glm::vec3 o{out.x, 0.0f, out.y}, side{-out.y, 0.0f, out.x};
    const glm::vec3 c = p + glm::vec3(0.0f, s * 0.75f, 0.0f) + o * (s * 0.93f);
    auto tri = [&](glm::vec2 a, glm::vec2 b, glm::vec2 d) {
        const glm::vec3 A = c + side * (a.x * s) + glm::vec3(0, a.y * s, 0);
        const glm::vec3 B = c + side * (b.x * s) + glm::vec3(0, b.y * s, 0);
        const glm::vec3 D = c + side * (d.x * s) + glm::vec3(0, d.y * s, 0);
        offMb.triangle(A, B, D, glm::vec3(0.06f, 0.03f, 0.01f), Material::Plain);
        onMb.triangle(A + o * 0.003f, B + o * 0.003f, D + o * 0.003f, glm::vec3(1.0f, 0.55f, 0.12f), Material::Emissive);
    };
    const float tilt = r.range(-0.1f, 0.1f);
    tri({-0.5f, 0.15f}, {-0.15f, 0.15f + tilt}, {-0.32f, 0.45f});
    tri({0.15f, 0.15f - tilt}, {0.5f, 0.15f}, {0.32f, 0.45f});
    tri({-0.08f, -0.05f}, {0.08f, -0.05f}, {0.0f, 0.1f});
    for (int k = 0; k < 4; ++k) {
        const float x0 = -0.55f + 0.275f * float(k), x1 = x0 + 0.275f;
        tri({x0, -0.25f}, {x1, -0.25f}, {(x0 + x1) * 0.5f, -0.42f + (k % 2 ? 0.08f : 0.0f)});
        tri({x0, -0.25f}, {(x0 + x1) * 0.5f, -0.12f}, {x1, -0.25f});
    }
}

// A front-door wreath on the wall facing `out`: a ring of fir with a red bow.
void wreath(MeshBuilder& mb, glm::vec3 c, glm::vec2 out)
{
    const glm::vec3 o{out.x, 0.0f, out.y}, side{-out.y, 0.0f, out.x};
    for (int i = 0; i < 14; ++i) {
        const float a = float(i) / 14.0f * 2.0f * kPi;
        const glm::vec3 p = c + side * (std::cos(a) * 0.26f) + glm::vec3(0.0f, std::sin(a) * 0.26f, 0.0f) + o * 0.05f;
        mb.ellipsoid(p, glm::vec3(0.08f), glm::vec3(0.05f, 0.18f, 0.06f) * (0.8f + 0.2f * float(i % 3)), Material::Foliage, 6, 4);
    }
    mb.ellipsoid(c - glm::vec3(0.0f, 0.24f, 0.0f) + o * 0.1f, glm::vec3(0.1f, 0.06f, 0.04f), glm::vec3(0.7f, 0.04f, 0.04f), Material::Plain, 8, 5);
}

// A 1.8 m inflatable snowman, a little slack, tethered in the yard.
void snowman(MeshBuilder& mb, glm::vec3 p, glm::vec2 out)
{
    const glm::vec3 white{0.92f, 0.93f, 0.95f};
    mb.ellipsoid(p + glm::vec3(0, 0.4f, 0), glm::vec3(0.45f, 0.42f, 0.45f), white, Material::Plain, 14, 10);
    mb.ellipsoid(p + glm::vec3(0, 1.0f, 0), glm::vec3(0.33f, 0.31f, 0.33f), white, Material::Plain, 14, 10);
    mb.ellipsoid(p + glm::vec3(0, 1.45f, 0), glm::vec3(0.24f, 0.23f, 0.24f), white, Material::Plain, 12, 8);
    mb.cylinder(p + glm::vec3(0, 1.62f, 0), 0.17f, 0.24f, glm::vec3(0.04f), Material::Plain, 12);
    mb.cylinder(p + glm::vec3(0, 1.62f, 0), 0.25f, 0.02f, glm::vec3(0.04f), Material::Plain, 12);
    const glm::vec3 o{out.x, 0.0f, out.y};
    mb.ellipsoid(p + glm::vec3(0, 1.45f, 0) + o * 0.26f, glm::vec3(0.035f), glm::vec3(0.95f, 0.45f, 0.08f), Material::Plain, 6, 4);
    mb.ellipsoid(p + glm::vec3(0, 1.08f, 0) + o * 0.3f, glm::vec3(0.08f, 0.04f, 0.04f), glm::vec3(0.7f, 0.05f, 0.05f), Material::Plain, 6, 4); // scarf knot
}

// Cempasuchil (marigolds) in pots along the front and a string of papel picado.
void ofrenda(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, Random& r)
{
    const float len = glm::length(b - a);
    for (float t = 0.1f; t < 0.95f; t += 0.12f) {
        const glm::vec3 p = glm::mix(a, b, t);
        mb.cylinder(p, 0.12f, 0.2f, glm::vec3(0.55f, 0.28f, 0.16f), Material::Plain, 8);
        for (int k = 0; k < 5; ++k)
            mb.ellipsoid(p + glm::vec3(r.range(-0.08f, 0.08f), 0.26f + r.range(0.0f, 0.06f), r.range(-0.08f, 0.08f)), glm::vec3(0.05f),
                         glm::vec3(1.0f, 0.5f, 0.02f), Material::Foliage, 6, 4);
    }
    static const glm::vec3 kPapel[5] = {{0.9f, 0.1f, 0.5f}, {0.1f, 0.6f, 0.9f}, {1.0f, 0.8f, 0.1f}, {0.5f, 0.2f, 0.8f}, {0.2f, 0.75f, 0.3f}};
    const glm::vec3 d = (b - a) / std::max(len, 0.01f);
    const int n = int(len / 0.3f);
    for (int i = 0; i < n; ++i) {
        const glm::vec3 p = glm::mix(a, b, (float(i) + 0.5f) / float(n)) + glm::vec3(0.0f, 2.4f - 0.06f * std::sin(float(i) / float(n) * kPi), 0.0f);
        const glm::vec3 c = kPapel[size_t(i % 5)];
        mb.quad(p - d * 0.12f, p + d * 0.12f, p + d * 0.12f - glm::vec3(0, 0.22f, 0), p - d * 0.12f - glm::vec3(0, 0.22f, 0), c, Material::Plain);
        mb.quad(p + d * 0.12f, p - d * 0.12f, p - d * 0.12f - glm::vec3(0, 0.22f, 0), p + d * 0.12f - glm::vec3(0, 0.22f, 0), c, Material::Plain);
    }
}

float latinoShare(const World& world, glm::vec2 p)
{
    const District* d = world.districtAt(p);
    if (!d)
        return 0.0f;
    return (!std::strcmp(d->id, "pilsner") || !std::strcmp(d->id, "villita")) ? 0.8f : 0.0f;
}
} // namespace

void HolidayDecor::decorateHouse(const World& world, int bx, int bz, size_t lotIndex, int day, int year, MeshData* baseOut,
                                 MeshData* offOut, MeshData* onOut[3], Counts& counts)
{
    const BlockPlan plan = world.planBlock(bx, bz);
    if (lotIndex >= plan.lots.size() || plan.coastTown != CoastTown::None)
        return;
    const Lot& lot = plan.lots[lotIndex];
    if (!lot.house || lotRemoved(lot.seed))
        return;
    const HouseShape hs = houseShape(lot);
    const glm::vec2 centre{(lot.x0 + lot.x1) * 0.5f, (lot.z0 + lot.z1) * 0.5f};
    // The street side: the nearest edge of the block.
    const float gaps[4] = {centre.y - plan.z0, plan.z1 - centre.y, centre.x - plan.x0, plan.x1 - centre.x};
    int side = 0;
    for (int k = 1; k < 4; ++k)
        if (gaps[k] < gaps[side])
            side = k;
    const glm::vec2 out = side == 0 ? glm::vec2(0, -1) : side == 1 ? glm::vec2(0, 1) : side == 2 ? glm::vec2(-1, 0) : glm::vec2(1, 0);
    const float y0 = streets::roadHeight(world, centre) + world.settings().kerbHeight;
    // The front wall's two ends and middle.
    const glm::vec2 wallMid = out.y != 0.0f ? glm::vec2((hs.x0 + hs.x1) * 0.5f, out.y < 0.0f ? hs.z0 : hs.z1)
                                            : glm::vec2(out.x < 0.0f ? hs.x0 : hs.x1, (hs.z0 + hs.z1) * 0.5f);
    const glm::vec2 along{-out.y, out.x};
    const float halfWall = out.y != 0.0f ? (hs.x1 - hs.x0) * 0.5f : (hs.z1 - hs.z0) * 0.5f;

    // The household's habits (rolled up front, the same every day of the year),
    // then a separate stream for the shapes.
    Random r(hashOf(lot.seed, 0x5112));
    const float keen = r.range(0.0f, 1.0f);
    const bool christmasHouse = r.chance(wh::householdShare(wh::Holiday::Christmas));
    const int palette = r.chance(0.45f) ? 0 : (r.chance(0.8f) ? 1 : 2); // multicolour, warm white, cool white LEDs
    const bool doRake = r.chance(0.4f), doWreath = r.chance(0.6f), doSnowman = r.chance(0.1f);
    const bool halloweenHouse = r.chance(wh::householdShare(wh::Holiday::Halloween));
    const int pumpkins = r.range(1, 4);
    const bool orangeLights = r.chance(0.2f);
    const bool muertosHouse = r.chance(wh::householdShare(wh::Holiday::DiaDeMuertos, latinoShare(world, centre)));
    Random g(hashOf(lot.seed, 0x5113));
    const int group = keenGroup(keen);
    MeshBuilder base, off, on;
    bool any = false;

    // ---- Christmas ----
    if (christmasHouse && wh::decorationsUp(wh::Holiday::Christmas, year, day, keen) > 0.5f) {
        any = true;
        const float ey = y0 + hs.eaves - 0.02f, o = hs.overhang;
        const float ax0 = hs.x0 - o, ax1 = hs.x1 + o, az0 = hs.z0 - o, az1 = hs.z1 + o;
        int n = 0;
        // Along the eaves on the sides the roof slopes down to (the long sides).
        if (hs.ridgeAlongX) {
            n += lightString(off, on, {ax0, ey, az0}, {ax1, ey, az0}, 0.3f, palette, g);
            n += lightString(off, on, {ax0, ey, az1}, {ax1, ey, az1}, 0.3f, palette, g);
        } else {
            n += lightString(off, on, {ax0, ey, az0}, {ax0, ey, az1}, 0.3f, palette, g);
            n += lightString(off, on, {ax1, ey, az0}, {ax1, ey, az1}, 0.3f, palette, g);
        }
        if (doRake) {
            // Up the gable on the street side, if the gable faces the street.
            const bool gableFront = hs.ridgeAlongX ? out.x != 0.0f : out.y != 0.0f;
            if (gableFront) {
                const glm::vec3 a{wallMid.x - along.x * (halfWall + o), ey, wallMid.y - along.y * (halfWall + o)};
                const glm::vec3 b{wallMid.x + along.x * (halfWall + o), ey, wallMid.y + along.y * (halfWall + o)};
                const glm::vec3 top{wallMid.x + out.x * 0.05f, ey + hs.rise, wallMid.y + out.y * 0.05f};
                n += lightString(off, on, a + glm::vec3(out.x, 0, out.y) * 0.05f, top, 0.3f, palette, g);
                n += lightString(off, on, top, b + glm::vec3(out.x, 0, out.y) * 0.05f, 0.3f, palette, g);
            }
        }
        counts.lightStrings += 1;
        counts.bulbs += n;
        if (doWreath) {
            wreath(base, {wallMid.x, y0 + 1.75f, wallMid.y}, out);
            ++counts.wreaths;
        }
        if (doSnowman) {
            const glm::vec2 at = wallMid + out * 3.2f + along * (halfWall * 0.5f);
            snowman(base, {at.x, y0, at.y}, out);
            ++counts.snowmen;
        }
    }

    // ---- Halloween ----
    if (halloweenHouse && wh::decorationsUp(wh::Holiday::Halloween, year, day, keen) > 0.5f) {
        any = true;
        // Carved the last week before Halloween (they rot in a week or two once cut).
        const int k = wh::dayOfYearOf({year, 10, 31}) - day;
        const bool carved = k >= -1 && k <= 6;
        for (int i = 0; i < pumpkins; ++i) {
            const glm::vec2 at = wallMid + out * (0.6f + 0.3f * float(i % 2)) + along * (-0.6f - 0.45f * float(i));
            const float s = g.range(0.14f, 0.22f);
            pumpkin(base, {at.x, y0, at.y}, s, g);
            ++counts.pumpkins;
            if (carved && (i == 0 || g.chance(0.5f))) {
                lanternFace(off, on, {at.x, y0, at.y}, s, out, g);
                ++counts.lanterns;
            }
        }
        if (orangeLights) {
            const float ey = y0 + hs.eaves - 0.02f;
            const glm::vec2 a = wallMid - along * halfWall + out * hs.overhang, b = wallMid + along * halfWall + out * hs.overhang;
            counts.bulbs += lightString(off, on, {a.x, ey, a.y}, {b.x, ey, b.y}, 0.3f, 3, g);
            counts.lightStrings += 1;
        }
    }

    // ---- Dia de Muertos (Pilsner, La Villita) ----
    if (muertosHouse && wh::decorationsUp(wh::Holiday::DiaDeMuertos, year, day, keen) > 0.5f) {
        any = true;
        const glm::vec2 a = wallMid - along * (halfWall - 0.3f) + out * 0.4f, b = wallMid + along * (halfWall - 0.3f) + out * 0.4f;
        ofrenda(base, {a.x, y0, a.y}, {b.x, y0, b.y}, g);
        ++counts.ofrendas;
    }
    if (!any)
        return;
    ++counts.houses;
    auto append = [](MeshData* to, const MeshData& from) {
        if (!to || from.indices.empty())
            return;
        const uint32_t first = uint32_t(to->vertices.size());
        to->vertices.insert(to->vertices.end(), from.vertices.begin(), from.vertices.end());
        for (uint32_t i : from.indices)
            to->indices.push_back(first + i);
    };
    append(baseOut, base.data());
    append(offOut, off.data());
    append(onOut[group], on.data());
}

void HolidayDecor::update(const World& world, const glm::vec3& view, float dayOfYear, int budget)
{
    const int day = int(std::floor(dayOfYear));
    if (day != m_day) {
        m_blocks.clear();
        m_day = day;
    }
    const glm::vec2 v{view.x, view.z};
    for (auto it = m_blocks.begin(); it != m_blocks.end();)
        it = glm::length(it->second.centre - v) > kRange + 120.0f ? m_blocks.erase(it) : std::next(it);
    const int cx = world.blockX(view.x), cz = world.blockZ(view.z);
    const int reach = int(std::ceil(kRange / world.pitch())) + 1;
    std::vector<std::pair<float, std::pair<int, int>>> missing;
    for (int dz = -reach; dz <= reach; ++dz)
        for (int dx = -reach; dx <= reach; ++dx) {
            const int bx = cx + dx, bz = cz + dz;
            if (m_blocks.count({bx, bz}))
                continue;
            const glm::vec2 c = world.blockMin(bx, bz) + glm::vec2(world.settings().blockSize * 0.5f);
            const float d = glm::length(c - v);
            if (d < kRange + world.pitch())
                missing.push_back({d, {bx, bz}});
        }
    std::sort(missing.begin(), missing.end());
    const int year = weather::yearForDay(dayOfYear);
    for (size_t k = 0; k < missing.size() && int(k) < budget; ++k) {
        const auto [bx, bz] = missing[k].second;
        Block b;
        b.centre = world.blockMin(bx, bz) + glm::vec2(world.settings().blockSize * 0.5f);
        const BlockPlan plan = world.planBlock(bx, bz);
        MeshData base, off, on[3];
        MeshData* onp[3] = {&on[0], &on[1], &on[2]};
        for (size_t i = 0; i < plan.lots.size(); ++i)
                if (plan.lots[i].house)
                    decorateHouse(world, bx, bz, i, day, year, &base, &off, onp, b.counts);
        for (int g = 0; g < 3; ++g)
            b.bulbs[g] = int(on[g].indices.size() / 12); // (4 triangles a bulb; faces add a few)
        if (m_meshes) {
            auto make = [](MeshData& d) -> std::unique_ptr<redline::Mesh> {
                if (d.indices.empty())
                    return nullptr;
                for (const redline::Vertex& vx : d.vertices)
                    d.bounds.include(vx.position);
                return std::make_unique<redline::Mesh>(d);
            };
            b.base = make(base);
            b.off = make(off);
            for (int g = 0; g < 3; ++g)
                b.on[g] = make(on[g]);
        }
        m_blocks.emplace(std::make_pair(bx, bz), std::move(b));
    }
}

void HolidayDecor::draw(std::vector<redline::MeshInstance>& out, const glm::vec3& view, float hour, float sunsetHour) const
{
    const glm::vec2 v{view.x, view.z};
    for (const auto& [key, b] : m_blocks) {
        if (glm::length(b.centre - v) > kRange + 60.0f)
            continue;
        if (b.base)
            out.push_back({b.base.get(), glm::mat3(1.0f), glm::vec3(0.0f)});
        bool anyOff = false;
        for (int g = 0; g < 3; ++g) {
            if (!b.on[g])
                continue;
            if (weather::lightsOn(hour, sunsetHour, kGroupKeen[g]))
                out.push_back({b.on[g].get(), glm::mat3(1.0f), glm::vec3(0.0f)});
            else
                anyOff = true;
        }
        // The unlit bulbs: by day and after bedtime (lit ones draw over them; same spot, a touch bigger).
        (void)anyOff;
        if (b.off)
            out.push_back({b.off.get(), glm::mat3(1.0f), glm::vec3(0.0f)});
    }
}

HolidayDecor::Counts HolidayDecor::counts() const
{
    Counts c;
    for (const auto& [key, b] : m_blocks) {
        c.houses += b.counts.houses;
        c.lightStrings += b.counts.lightStrings;
        c.bulbs += b.counts.bulbs;
        c.wreaths += b.counts.wreaths;
        c.snowmen += b.counts.snowmen;
        c.pumpkins += b.counts.pumpkins;
        c.lanterns += b.counts.lanterns;
        c.ofrendas += b.counts.ofrendas;
    }
    return c;
}

int HolidayDecor::bulbsLit(float hour, float sunsetHour) const
{
    int n = 0;
    for (const auto& [key, b] : m_blocks)
        for (int g = 0; g < 3; ++g)
            if (weather::lightsOn(hour, sunsetHour, kGroupKeen[g]))
                n += b.bulbs[g];
    return n;
}

} // namespace sandbox
