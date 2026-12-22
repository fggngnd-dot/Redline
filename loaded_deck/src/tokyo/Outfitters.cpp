#include "Outfitters.h"

#include "../Look.h"
#include "../ship/Games.h"
#include "Hoardings.h"
#include "Wall.h"

#include <redline/Log.h>

#include <algorithm>

namespace deck::tokyo {

namespace {
constexpr glm::vec2 kBathStreet{854.0f, 177.0f}, kLenderStreet{-781.0f, 667.0f}, kPachinkoRow{-582.0f, 514.0f}; // as in the timetable

// Lettering painted on something flat: thin round strokes, half sunk in it.
void letter(Geo& g, const char* text, glm::vec3 middle, float height, float thick, const Skin& s)
{
    glm::vec2 size{0.0f};
    for (std::vector<glm::vec3> line : strokeJapanese(text, height, false, &size)) {
        for (glm::vec3& p : line)
            p += middle - glm::vec3(size * 0.5f, 0.0f);
        if (line.size() > 1)
            g.bar(line, thick, s, 6);
    }
}

// A blade sign off the wall, x along it.
void blade(Geo& g, redline::MeshData& tubes, std::vector<redline::neon::TubeLight>& glow, const char* id, float x, float bottom)
{
    const SignEntry* e = findSign(id);
    if (!e)
        return;
    const glm::mat4 side(glm::vec4(0, 0, 1, 0), glm::vec4(0, 1, 0, 0), glm::vec4(-1, 0, 0, 0), glm::vec4(x, bottom + e->size.y * 0.5f, e->size.x * 0.5f + kBladeGap, 1));
    addSignBody(g, *e, side);
    for (const redline::neon::Sign& s : placeSign(*e, 5, side)) {
        redline::neon::buildMesh(s, tubes);
        for (const auto& t : redline::neon::tubeLights(s, 2))
            glow.push_back(t);
    }
}
} // namespace

void Outfitters::pick(City& city, Shop& s, glm::vec2 near, float wide, float tall, glm::vec2 keepOff, bool timber)
{
    float best = 1e9f;
    Lot* house = nullptr;
    const auto lampInFront = [&](glm::vec2 p) {
        return std::any_of(city.posts.begin(), city.posts.end(), [&](const Post& q) { return glm::distance(q.at, p) < 3.4f; });
    };
    for (Lot& l : city.lots) {
        if (l.height < tall || l.kind == 2 || glm::distance(l.middle, near) > 120.0f)
            continue;
        for (size_t i = 0; i < l.points.size(); ++i) {
            const Frame f = wallOf(l, i);
            if (l.street[i] <= 0.0f || f.length < wide)
                continue;
            for (float u = wide * 0.5f; u <= f.length - wide * 0.5f + 0.01f; u += 0.5f) {
                const glm::vec3 p = f.at(u, kPave, 0.0f);
                const glm::vec2 at{p.x, p.z}, out{f.n.x, f.n.z};
                const float d = glm::distance(at, near);
                if (d > best || glm::distance(at, keepOff) < 22.0f || !city.pavement(at + out * 1.3f) || lampInFront(at + out * 1.8f))
                    continue;
                best = d;
                house = &l;
                s.door = p + f.n * 0.12f; // proud of the old name board
                s.right = f.t;
                s.out = f.n;
                const glm::vec3 m = glm::vec3(l.middle.x, kPave, l.middle.y) - p;
                s.middle = {glm::dot(m, f.t), 0.0f, glm::dot(m, f.n)};
            }
        }
    }
    if (!house) {
        redline::log::error("A shop has found no house");
        return;
    }
    if (timber) { // an old timber house, whatever stood here
        house->kind = 1;
        house->height = std::min(house->height, 7.2f);
    }
    // Nobody else's sign over his door.
    const auto crowded = [&] {
        for (const Hung& h : signsOn(*house)) {
            const glm::vec3 d = glm::vec3(h.place[3]) - s.door;
            if (std::abs(glm::dot(d, s.out)) < 2.0f && std::abs(glm::dot(d, s.right)) < wide * 0.5f + 1.2f && d.y < 6.0f)
                return true;
        }
        return false;
    };
    for (int k = 0; k < 400 && crowded(); ++k)
        ++house->seed;
}

Outfitters::Outfitters(City& city, const glm::vec3& lender)
{
    pick(city, m_shops[Bath], kBathStreet, 6.2f, 4.6f, glm::vec2(1e6f));
    pick(city, m_shops[Pawn], kLenderStreet, 5.0f, 3.6f, {lender.x, lender.z});
    pick(city, m_shops[Parlour], kPachinkoRow, 8.6f, 10.5f, {m_shops[Pawn].door.x, m_shops[Pawn].door.z}, false);
}

void Outfitters::clearFront(City& city) const
{
    for (const Shop& s : m_shops)
        for (float x : {-4.0f, 0.0f, 4.0f})
            for (float z : {-4.0f, 0.0f, 4.0f})
                if (auto* c = city.cellFor({s.door.x + x, s.door.z + z})) {
                    std::erase_if(c->sets, [&](const City::Set& t) { return glm::distance(t.at, s.door) < 3.9f; });
                    std::erase_if(c->blocks, [&](const City::Block& b) { return glm::distance(b.at, glm::vec2(s.door.x, s.door.z)) < 3.7f; });
                }
}

// A neighbourhood bath: two doors, men's and women's, under a curved gable
// like a temple's, and the boiler's chimney over the roofs.
void Outfitters::bath(Shop& s)
{
    const Look& l = look();
    const Finishes& f = finishes();
    const Skin wood = cloth(l.darkWood, {0.42f, 0.29f, 0.20f}), pale = cloth(l.darkWood, {0.72f, 0.57f, 0.40f}), plaster = cloth(l.plaster, {0.80f, 0.77f, 0.70f}),
               stone = cloth(l.plaster, {0.40f, 0.40f, 0.39f}), white = paint({0.86f, 0.85f, 0.80f}), warm = glow({0.17f, 0.118f, 0.062f});
    Geo g, lit;
    constexpr float kW = 2.7f, kD = 0.14f;
    g.block({-kW, 0, -0.17f}, {kW, 0.10f, kD + 0.30f}, 0.012f, stone);
    for (float side : {-1.0f, 1.0f}) {
        const float a = side > 0 ? 1.42f : -kW, b = side > 0 ? kW : -1.42f;
        g.block({a, 0.10f, -0.05f}, {b, 1.05f, kD - 0.02f}, 0.004f, tex(f.tile[0], {0.62f, 0.78f, 0.80f})); // tiled to the hip
        g.block({a, 1.05f, -0.05f}, {b, 2.62f, kD - 0.05f}, 0.004f, plaster);
        lit.face({a + 0.25f, 1.35f, kD - 0.046f}, {b - 0.25f, 1.35f, kD - 0.046f}, {b - 0.25f, 2.25f, kD - 0.046f}, {a + 0.25f, 2.25f, kD - 0.046f}, warm);
        for (int k = 0; k <= 4; ++k) {
            const float x = glm::mix(a + 0.25f, b - 0.25f, float(k) / 4.0f);
            g.block({x - 0.016f, 1.33f, kD - 0.05f}, {x + 0.016f, 2.27f, kD - 0.01f}, 0.003f, wood);
        }
        for (float y : {1.35f, 1.80f, 2.25f})
            g.block({a + 0.23f, y - 0.018f, kD - 0.05f}, {b - 0.23f, y + 0.018f, kD - 0.012f}, 0.003f, wood);
        // The door: two sliding leaves of frosted glass.
        const float d0 = side > 0 ? 0.19f : -1.30f, d1 = d0 + 1.11f, m = (d0 + d1) * 0.5f;
        lit.face({d0, 0.62f, 0.022f}, {d1, 0.62f, 0.022f}, {d1, 2.20f, 0.022f}, {d0, 2.20f, 0.022f}, warm);
        g.block({d0, 0.10f, -0.05f}, {d1, 0.62f, 0.045f}, 0.004f, pale);
        g.block({d0, 2.20f, -0.05f}, {d1, 2.64f, 0.10f}, 0.004f, pale);
        for (float x : {d0 + 0.02f, m - 0.05f, m + 0.05f, d1 - 0.02f})
            g.block({x - 0.022f, 0.10f, 0.0f}, {x + 0.022f, 2.22f, 0.055f}, 0.004f, pale);
        g.block({d0, 1.38f, 0.0f}, {d1, 1.42f, 0.052f}, 0.003f, pale);
        // Its curtain, in three, on a bamboo rod.
        const Skin dye = cloth(l.wool, side > 0 ? glm::vec3(0.40f, 0.05f, 0.06f) : glm::vec3(0.04f, 0.07f, 0.24f));
        for (int k = 0; k < 3; ++k)
            g.block({d0 + 0.37f * float(k) + 0.008f, 1.72f, 0.196f}, {d0 + 0.37f * float(k) + 0.362f, 2.30f, 0.204f}, 0.002f, dye);
        g.bar({{d0 - 0.06f, 2.315f, 0.20f}, {d1 + 0.06f, 2.315f, 0.20f}}, 0.014f, pale, 8);
        letter(g, "ゆ", {m, 2.00f, 0.204f}, 0.30f, 0.013f, white);
        g.block({m - 0.13f, 2.36f, 0.10f}, {m + 0.13f, 2.61f, 0.165f}, 0.004f, white); // men, women
        letter(g, side > 0 ? "女" : "男", {m, 2.485f, 0.165f}, 0.17f, 0.007f, paint({0.05f, 0.04f, 0.04f}));
    }
    for (float x : {-kW, -1.42f, 1.30f, kW - 0.12f})
        g.block({x, 0.08f, -0.17f}, {x + 0.12f, 2.66f, kD + 0.05f}, 0.008f, wood);
    g.block({-0.20f, 0.08f, -0.05f}, {0.20f, 2.66f, kD + 0.05f}, 0.008f, wood);
    g.block({-kW - 0.05f, 2.62f, -0.17f}, {kW + 0.05f, 2.84f, kD + 0.10f}, 0.010f, wood);
    // The gable: swells in the middle and turns up at the ends.
    constexpr int kN = 28;
    constexpr float kOut = 1.15f, kHalf = 3.0f;
    auto rise = [](float u) { return 2.90f + 0.36f * (1.0f + std::cos(kPi * u)) + 0.16f * u * u * u * u; };
    const Skin tiles = tex(f.kawara, {0.55f, 0.57f, 0.60f});
    for (int k = 0; k < kN; ++k) {
        const float u0 = -1.0f + 2.0f * float(k) / kN, u1 = -1.0f + 2.0f * float(k + 1) / kN, x0 = u0 * kHalf, x1 = u1 * kHalf, y0 = rise(u0), y1 = rise(u1);
        constexpr float t = 0.13f, back = -0.17f;
        g.face({x0, y0 + t, kOut}, {x1, y1 + t, kOut}, {x1, y1 + t, back}, {x0, y0 + t, back}, tiles);
        g.face({x0, y0, back}, {x1, y1, back}, {x1, y1, kOut}, {x0, y0, kOut}, pale);
        g.face({x0, y0, kOut}, {x1, y1, kOut}, {x1, y1 + t, kOut}, {x0, y0 + t, kOut}, wood);
        g.face({x0, 2.80f, 0.135f}, {x1, 2.80f, 0.135f}, {x1, y1, 0.135f}, {x0, y0, 0.135f}, plaster); // under it
    }
    for (float e : {-1.0f, 1.0f}) {
        const float y = rise(e), x = e * kHalf;
        if (e > 0)
            g.face({x, y, kOut}, {x, y, -0.05f}, {x, y + 0.13f, -0.05f}, {x, y + 0.13f, kOut}, wood);
        else
            g.face({x, y, -0.05f}, {x, y, kOut}, {x, y + 0.13f, kOut}, {x, y + 0.13f, -0.05f}, wood);
        g.bar({{e * 2.45f, 2.72f, 0.12f}, {e * 2.45f, 2.74f, 0.75f}, {e * 2.45f, rise(2.45f / kHalf), 1.0f}}, 0.045f, wood, 8); // brackets
    }
    g.block({-0.34f, 3.30f, kOut - 0.03f}, {0.34f, 3.64f, kOut + 0.035f}, 0.02f, wood); // the carved pendant
    letter(g, "ゆ", {0.0f, 3.46f, kOut + 0.035f}, 0.20f, 0.009f, metal({0.88f, 0.68f, 0.36f}, 0.3f));
    for (float x : {-1.36f, 1.36f}) { // a globe by each door
        lit.ellipsoid({x, 2.44f, 0.36f}, glm::vec3(0.11f), {0.9f, 0.68f, 0.44f}, redline::Material::Emissive, 20, 14);
        g.bar({{x, 2.70f, 0.16f}, {x, 2.72f, 0.36f}, {x, 2.54f, 0.36f}}, 0.013f, finish::gunmetal(), 8);
    }
    // The boiler's chimney, up through the roof behind.
    g.turned(s.middle, {{0.62f, 0.0f}, {0.60f, 3.0f}, {0.42f, 20.8f}, {0.50f, 21.0f}, {0.50f, 21.5f}, {0.36f, 21.6f}, {0.33f, 21.0f}}, tex(f.concrete, {0.62f, 0.60f, 0.57f}), 28);
    for (float y = 7.0f; y < 20.0f; y += 2.6f) {
        const float r = 0.63f - 0.0101f * (y - 3.0f);
        g.turned(s.middle + glm::vec3(0, y, 0), {{0.0f, 0.0f}, {r, 0.0f}, {r, 0.07f}, {0.0f, 0.07f}}, finish::gunmetal(), 28);
    }
    g.rod(s.middle + glm::vec3(0.47f, 21.0f, 0), 0.012f, 2.0f, finish::gunmetal(), 6);
    redline::MeshData tubes;
    blade(g, tubes, s.glow, "w_bath", 3.05f, 3.35f);
    s.front = std::make_unique<redline::Mesh>(g.data());
    s.lit = std::make_unique<redline::Mesh>(lit.data());
    if (!tubes.indices.empty())
        s.tubes = std::make_unique<redline::Mesh>(tubes);
}

// The pawnbroker's: white plaster over black tile like the storehouse behind
// it, a barred window of things nobody came back for, and a curtain to hide you.
void Outfitters::pawn(Shop& s)
{
    const Look& l = look();
    const Finishes& f = finishes();
    const Skin wood = cloth(l.darkWood, {0.28f, 0.21f, 0.16f}), pale = cloth(l.darkWood, {0.60f, 0.47f, 0.33f}), plaster = cloth(l.plaster, {0.84f, 0.83f, 0.79f}),
               black = tex(f.kawara, {0.20f, 0.21f, 0.23f}), white = paint({0.86f, 0.85f, 0.80f}), iron = finish::gunmetal();
    Geo g, lit;
    constexpr float kD = 0.14f;
    g.block({-2.4f, 0, -0.05f}, {2.4f, 0.08f, kD + 0.28f}, 0.012f, cloth(l.plaster, {0.36f, 0.36f, 0.35f}));
    // Left: tile below, plaster above, round the window. Right: the door.
    g.block({-2.4f, 0.08f, -0.05f}, {0.25f, 0.90f, kD - 0.02f}, 0.004f, black);
    for (int i = 0; i < 9; ++i) // the raised plaster lattice over the tile
        for (float d : {-1.0f, 1.0f}) {
            const float x = -2.28f + 0.30f * float(i);
            if (x + 0.13f < 0.25f)
                g.bar({{x - d * 0.13f, 0.12f, kD - 0.02f}, {x + d * 0.13f, 0.86f, kD - 0.02f}}, 0.022f, plaster, 6);
        }
    g.block({-2.4f, 0.90f, -0.05f}, {-2.1f, 2.66f, kD - 0.02f}, 0.004f, plaster);
    g.block({-0.05f, 0.90f, -0.05f}, {0.25f, 2.66f, kD - 0.02f}, 0.004f, plaster);
    g.block({-2.1f, 2.25f, -0.05f}, {-0.05f, 2.66f, kD - 0.02f}, 0.004f, plaster);
    lit.face({-2.1f, 0.90f, 0.012f}, {-0.05f, 0.90f, 0.012f}, {-0.05f, 2.25f, 0.012f}, {-2.1f, 2.25f, 0.012f}, glow({0.085f, 0.058f, 0.030f}));
    g.block({-2.1f, 0.90f, 0.0f}, {-0.05f, 0.94f, kD + 0.06f}, 0.006f, pale);
    g.block({-2.1f, 1.58f, 0.0f}, {-0.05f, 1.605f, 0.115f}, 0.004f, pale);
    // On the shelves: suitcases, a wireless, clocks, a camera, a vase, a cup.
    const Skin hide = cloth(l.leather, {0.42f, 0.25f, 0.14f}), tan = cloth(l.leather, {0.62f, 0.45f, 0.28f}), bake = paint({0.16f, 0.06f, 0.03f});
    g.block({-2.02f, 0.94f, 0.015f}, {-1.48f, 1.28f, 0.105f}, 0.02f, hide);
    g.block({-1.95f, 1.28f, 0.018f}, {-1.55f, 1.55f, 0.10f}, 0.02f, tan);
    g.block({-1.32f, 0.94f, 0.015f}, {-0.80f, 1.27f, 0.105f}, 0.03f, bake);
    lit.face({-1.27f, 1.12f, 0.107f}, {-1.05f, 1.12f, 0.107f}, {-1.05f, 1.22f, 0.107f}, {-1.27f, 1.22f, 0.107f}, glow({0.35f, 0.20f, 0.07f}));
    for (int k = 0; k < 7; ++k)
        g.block({-1.00f, 0.99f + 0.034f * float(k), 0.104f}, {-0.84f, 1.005f + 0.034f * float(k), 0.110f}, 0.002f, finish::oldBrass());
    for (float x : {-1.22f, -1.10f})
        g.ellipsoid({x, 1.035f, 0.108f}, {0.026f, 0.026f, 0.010f}, {0.80f, 0.74f, 0.60f}, redline::Material::Plain, 14, 8);
    auto clock = [&](float x, float bottom, float r, float turn) {
        const float y = bottom + r;
        g.ellipsoid({x, y, 0.055f}, {r, r, 0.045f}, finish::oldBrass().color, redline::Material::Metal, 24, 12);
        g.ellipsoid({x, y, 0.070f}, {r * 0.86f, r * 0.86f, 0.034f}, {0.88f, 0.85f, 0.76f}, redline::Material::Plain, 24, 12);
        for (float a : {turn, turn * 5.0f + 1.0f})
            g.bar({{x, y, 0.106f}, {x + r * 0.55f * std::sin(a), y + r * 0.55f * std::cos(a), 0.100f}}, 0.0035f, paint({0.03f, 0.03f, 0.03f}), 5);
    };
    clock(-0.50f, 0.94f, 0.17f, 1.2f);
    clock(-1.86f, 1.605f, 0.14f, 2.6f);
    clock(-1.50f, 1.605f, 0.10f, 4.0f);
    clock(-1.24f, 1.605f, 0.085f, 0.4f);
    g.block({-1.02f, 1.605f, 0.03f}, {-0.84f, 1.705f, 0.085f}, 0.012f, paint({0.05f, 0.05f, 0.05f}));
    g.block({-1.02f, 1.675f, 0.029f}, {-0.84f, 1.712f, 0.086f}, 0.008f, finish::chrome());
    g.ellipsoid({-0.93f, 1.645f, 0.088f}, {0.030f, 0.030f, 0.022f}, finish::chrome().color, redline::Material::Metal, 16, 8);
    g.turned({-0.55f, 1.605f, 0.062f}, {{0.0f, 0.0f}, {0.035f, 0.0f}, {0.05f, 0.05f}, {0.045f, 0.14f}, {0.018f, 0.22f}, {0.024f, 0.26f}, {0.0f, 0.26f}}, paint({0.12f, 0.24f, 0.42f}), 20);
    g.turned({-0.28f, 1.605f, 0.062f}, {{0.0f, 0.0f}, {0.04f, 0.0f}, {0.012f, 0.03f}, {0.012f, 0.12f}, {0.045f, 0.20f}, {0.040f, 0.26f}, {0.0f, 0.22f}}, finish::chrome(), 20);
    for (int k = 0; k <= 13; ++k) // iron bars
        g.rod({-2.06f + 0.151f * float(k), 0.92f, kD + 0.015f}, 0.009f, 1.34f, iron, 8);
    for (float y : {1.40f, 2.05f})
        g.block({-2.12f, y - 0.018f, kD + 0.003f}, {-0.03f, y + 0.018f, kD + 0.027f}, 0.003f, iron);
    // The door, half hidden behind a long curtain.
    g.block({-2.52f, 0.0f, -0.17f}, {-2.40f, 2.70f, kD + 0.05f}, 0.008f, wood);
    for (float x : {0.25f, 1.45f, 2.28f})
        g.block({x, 0.08f, -0.17f}, {x + 0.12f, 2.70f, kD + 0.05f}, 0.008f, wood);
    lit.face({0.37f, 0.55f, 0.022f}, {1.45f, 0.55f, 0.022f}, {1.45f, 2.30f, 0.022f}, {0.37f, 2.30f, 0.022f}, glow({0.10f, 0.066f, 0.033f}));
    g.block({0.37f, 0.08f, -0.05f}, {1.45f, 0.55f, 0.045f}, 0.004f, pale);
    g.block({0.37f, 2.30f, -0.05f}, {1.45f, 2.66f, 0.06f}, 0.004f, wood);
    for (float x : {0.39f, 0.88f, 0.94f, 1.43f})
        g.block({x - 0.022f, 0.08f, 0.0f}, {x + 0.022f, 2.30f, 0.055f}, 0.004f, pale);
    for (int k = 0; k < 3; ++k)
        g.block({0.375f + 0.357f * float(k), 1.10f, 0.196f}, {0.725f + 0.357f * float(k), 2.36f, 0.204f}, 0.002f, cloth(l.wool, {0.05f, 0.08f, 0.20f}));
    g.bar({{0.31f, 2.375f, 0.20f}, {1.51f, 2.375f, 0.20f}}, 0.014f, pale, 8);
    letter(g, "質", {0.907f, 1.86f, 0.204f}, 0.30f, 0.010f, white);
    // Right of it, a card: clothes for hire.
    g.block({1.57f, 0.08f, -0.05f}, {2.28f, 2.66f, kD - 0.04f}, 0.004f, tex(f.boards, {0.55f, 0.45f, 0.36f}));
    g.block({1.66f, 1.12f, kD - 0.04f}, {2.19f, 1.98f, kD - 0.015f}, 0.004f, white);
    const Skin ink = paint({0.04f, 0.04f, 0.05f});
    letter(g, "貸", {1.925f, 1.80f, kD - 0.015f}, 0.22f, 0.007f, paint({0.60f, 0.06f, 0.04f}));
    letter(g, "衣", {1.925f, 1.55f, kD - 0.015f}, 0.22f, 0.007f, ink);
    letter(g, "裳", {1.925f, 1.30f, kD - 0.015f}, 0.22f, 0.007f, ink);
    g.block({-2.57f, 2.66f, -0.17f}, {2.45f, 2.80f, kD + 0.10f}, 0.010f, wood);
    redline::MeshData tubes;
    blade(g, tubes, s.glow, "w_pawn", 2.15f, 3.30f);
    s.front = std::make_unique<redline::Mesh>(g.data());
    s.lit = std::make_unique<redline::Mesh>(lit.data());
    if (!tubes.indices.empty())
        s.tubes = std::make_unique<redline::Mesh>(tubes);
}

// The Silver Rain's front: a wall of light behind glass doors, its name in tubes over
// them, and the wreaths of paper flowers other shops send on opening day and nobody takes in.
void Outfitters::parlour(Shop& s)
{
    const Look& l = look();
    const Finishes& f = finishes();
    const Skin alu = finish::aluminium(), tiled = tex(f.tile[0], {0.62f, 0.16f, 0.13f}), white = paint({0.86f, 0.85f, 0.80f}), red = paint({0.66f, 0.05f, 0.05f});
    Geo g, lit;
    constexpr float kW = 3.1f, kD = 0.14f, kTop = 2.45f;
    g.block({-kW, 0, -0.17f}, {kW, 0.06f, kD + 0.20f}, 0.010f, cloth(l.marble, {0.50f, 0.46f, 0.40f}));
    for (float side : {-1.0f, 1.0f})
        g.block({side > 0 ? kW - 0.32f : -kW, 0.06f, -0.17f}, {side > 0 ? kW : -kW + 0.32f, 4.15f, kD}, 0.006f, tiled);
    g.block({-kW, kTop, -0.17f}, {kW, 4.15f, kD - 0.02f}, 0.006f, tiled);
    // Frosted to over your head, so nobody's wife can see who is in there; the tubes show above.
    constexpr float in = kW - 0.32f, back = 0.012f;
    lit.face({-in, 2.02f, back}, {in, 2.02f, back}, {in, kTop, back}, {-in, kTop, back}, glow({1.0f, 1.05f, 0.98f}));
    for (int k = 0; k < 48; ++k) { // brighter toward the top
        const float a = 0.06f + 1.96f * float(k) / 48.0f, b = 0.06f + 1.96f * float(k + 1) / 48.0f, t = float(k) / 47.0f;
        lit.face({-in, a, back}, {in, a, back}, {in, b, back}, {-in, b, back}, glow(glm::mix(glm::vec3(0.10f, 0.095f, 0.080f), glm::vec3(0.40f, 0.41f, 0.37f), t * t * (3.0f - 2.0f * t))));
    }
    const char* kana[] = {"パ", "チ", "ン", "コ"}; // one on each door, and the ball it's about
    for (int k = 0; k < 4; ++k) {
        const float x = -in + 2.0f * in * (float(k) + 0.5f) / 4.0f - 0.05f;
        letter(g, kana[k], {x, 1.42f, 0.020f}, 0.62f, 0.034f, red);
        for (int c = 0; c < 3; ++c)
            g.ellipsoid({x + 0.20f * float(c - 1), 0.78f, 0.016f}, {0.062f, 0.062f, 0.006f}, c == 1 ? glm::vec3(0.86f, 0.70f, 0.20f) : glm::vec3(0.36f, 0.40f, 0.46f), redline::Material::Plain, 20, 8);
    }
    for (int k = 0; k <= 4; ++k) { // four glass doors, long handles
        const float x = -in + 2.0f * in * float(k) / 4.0f;
        g.block({x - 0.030f, 0.06f, 0.02f}, {x + 0.030f, kTop, 0.085f}, 0.004f, alu);
        if (k > 0)
            g.bar({{x - 0.11f, 0.90f, 0.06f}, {x - 0.11f, 0.90f, 0.12f}, {x - 0.11f, 1.35f, 0.12f}, {x - 0.11f, 1.35f, 0.06f}}, 0.012f, finish::chrome(), 8);
    }
    for (float y : {0.06f, 2.10f, kTop - 0.06f})
        g.block({-in, y, 0.02f}, {in, y + 0.06f, 0.080f}, 0.004f, alu);
    // A canopy with bulbs along its lip.
    g.block({-kW - 0.05f, kTop, kD - 0.02f}, {kW + 0.05f, kTop + 0.13f, 0.95f}, 0.012f, cloth(l.lacquer, {0.62f, 0.06f, 0.05f}));
    for (int k = 0; k < 32; ++k)
        lit.ellipsoid({-kW + 0.05f + (2.0f * kW - 0.1f) * float(k) / 31.0f, kTop + 0.065f, 0.965f}, glm::vec3(0.028f), {3.4f, 2.1f, 0.9f}, redline::Material::Emissive, 10, 7);
    // Wreaths on easels.
    Rng r(31);
    for (float x : {-3.75f, 3.75f}) {
        const glm::vec3 m{x, 1.62f, 0.34f};
        for (float o : {-0.30f, 0.30f})
            g.bar({{x + o, 0.0f, 0.62f}, {x + o * 0.25f, 2.30f, 0.26f}}, 0.017f, cloth(l.darkWood, {0.85f, 0.70f, 0.48f}), 6);
        g.bar({{x, 0.0f, 0.06f}, {x, 2.20f, 0.24f}}, 0.015f, cloth(l.darkWood, {0.85f, 0.70f, 0.48f}), 6);
        g.ellipsoid(m, {0.50f, 0.50f, 0.05f}, {0.10f, 0.30f, 0.13f}, redline::Material::Plain, 30, 10);
        const glm::vec3 petals[] = {{0.80f, 0.10f, 0.22f}, {0.92f, 0.80f, 0.30f}, {0.90f, 0.88f, 0.84f}, {0.86f, 0.42f, 0.56f}};
        for (int ring = 0; ring < 3; ++ring) {
            const int n = ring == 0 ? 22 : ring == 1 ? 14 : 7;
            const float rad = 0.44f - 0.145f * float(ring);
            for (int k = 0; k < n; ++k) {
                const float a = kTau * (float(k) + 0.5f * float(ring)) / float(n);
                const glm::vec3 c = m + glm::vec3(std::cos(a) * rad, std::sin(a) * rad, 0.055f);
                for (int q = 0; q < 6; ++q) {
                    const float b = kTau * float(q) / 6.0f + a;
                    g.ellipsoid(c + glm::vec3(std::cos(b), std::sin(b), 0.0f) * 0.034f, {0.028f, 0.028f, 0.018f}, petals[(k + ring) % 4] * r.range(0.8f, 1.0f), redline::Material::Plain, 8, 5);
                }
                g.ellipsoid(c + glm::vec3(0, 0, 0.012f), glm::vec3(0.018f), {0.90f, 0.72f, 0.18f}, redline::Material::Plain, 8, 5);
            }
        }
        g.block({x - 0.13f, 1.44f, 0.41f}, {x + 0.13f, 1.80f, 0.425f}, 0.004f, white); // from whom
        g.block({x - 0.15f, 0.36f, 0.50f}, {x + 0.15f, 0.98f, 0.515f}, 0.004f, red);
        letter(g, x > 0 ? "開" : "祝", {x, 1.62f, 0.425f}, 0.20f, 0.008f, red);
    }
    redline::MeshData tubes;
    if (const SignEntry* e = findSign("silver_rain_front")) {
        glm::mat4 at(1.0f);
        at[3] = glm::vec4(0.0f, 3.38f, kD, 1.0f);
        addSignBody(g, *e, at);
        for (const redline::neon::Sign& n : placeSign(*e, 5, at)) {
            redline::neon::buildMesh(n, tubes);
            for (const auto& t : redline::neon::tubeLights(n, 3))
                s.glow.push_back(t);
        }
    }
    blade(g, tubes, s.glow, "pachinko_ginnoame", kW + 0.10f, 3.0f);
    s.front = std::make_unique<redline::Mesh>(g.data());
    s.lit = std::make_unique<redline::Mesh>(lit.data());
    if (!tubes.indices.empty())
        s.tubes = std::make_unique<redline::Mesh>(tubes);
}

void Outfitters::build()
{
    bath(m_shops[Bath]);
    pawn(m_shops[Pawn]);
    parlour(m_shops[Parlour]);
}

bool Outfitters::Shop::at(const glm::vec3& feet) const
{
    const glm::vec3 d = feet - door;
    return std::abs(glm::dot(d, right)) < 2.0f && std::abs(glm::dot(d, out)) < 1.9f && std::abs(d.y) < 1.5f;
}

bool Outfitters::use(const glm::vec3& feet, bool go, float& hour, Night& night, Attire& wear, std::string& hint)
{
    if (m_shops[Bath].at(feet)) {
        constexpr int price = kBath + kPress;
        if (hour >= kBathShuts) {
            hint = "Shut for the night. The water's let out at midnight";
            return true;
        }
        hint = "Bathe and have your suit dried and pressed, " + dollars(price) + ", twenty minutes";
        if (!go)
            return true;
        if (!night.pay(price))
            night.say("\"Two dollars, sir. The hot water isn't free.\"");
        else {
            hour += kBathHours;
            wear.wet = 0.0f;
            night.drunk = std::max(0.0f, night.drunk - 0.35f);
            m_dark = 1.6f;
            night.say("Water hot enough to hurt. Your suit comes back dry, with a crease in it.", 7.0f);
        }
        return true;
    }
    if (m_shops[Pawn].at(feet)) {
        hint = wear.jacket ? "The jacket is yours till morning" : "Hire a dinner jacket for the night, " + dollars(kHire);
        if (!go || wear.jacket)
            return true;
        if (!night.pay(kHire))
            night.say("\"Fifteen dollars, or leave me your watch.\" You haven't got a watch.");
        else {
            wear.jacket = true;
            m_dark = 1.2f;
            night.say("Somebody's, once. He wraps it in oiled paper so the rain can't get at it.", 7.0f);
        }
        return true;
    }
    return false;
}

void Outfitters::draw(const People& people, const glm::vec3& eye, float hour, float seconds, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights,
                      std::vector<glm::vec4>& bones) const
{
    for (int i = 0; i < 3; ++i) {
        const Shop& shop = m_shops[i];
        const float far = glm::distance(eye, shop.door);
        if (!shop.front || far > (i == Bath ? 420.0f : 160.0f)) // the chimney is seen a long way off
            continue;
        Stage s;
        s.turn = glm::mat3(shop.right, glm::vec3(0, 1, 0), shop.out);
        s.at = shop.door;
        s.out = &out;
        s.lights = &lights;
        s.bones = &bones;
        const bool open = i == Pawn || hour < (i == Bath ? kBathShuts : kParlourShuts);
        s.put(shop.front.get(), glm::vec3(0.0f));
        if (far > 160.0f)
            continue;
        if (open)
            s.put(shop.lit.get(), glm::vec3(0.0f));
        if (i == Parlour && !open)
            continue;
        s.put(shop.tubes.get(), glm::vec3(0.0f), glm::mat3(1.0f), {1, 0, 0, 0});
        for (const auto& t : shop.glow)
            s.strip(t.centre - t.half, t.centre + t.half, t.color * 0.35f, std::min(t.radius, 9.0f));
        if (i == Pawn) {
            s.lamp({-1.0f, 2.35f, 0.62f}, glm::vec3(1.0f, 0.68f, 0.38f) * 1.6f, 3.6f); // under the eaves, on the goods
            s.lamp({1.2f, 2.45f, 0.62f}, glm::vec3(1.0f, 0.68f, 0.38f) * 1.2f, 3.6f);
            continue;
        }
        if (i == Parlour) { // the light falls right across the street
            for (float x : {-2.0f, 0.0f, 2.0f})
                s.spot({x, 2.15f, 0.10f}, {0.0f, -0.55f, 1.0f}, glm::vec3(0.94f, 1.0f, 0.95f) * 7.0f, 11.0f, 1.25f, 0.5f);
            continue;
        }
        if (!open)
            continue;
        for (float x : {-1.36f, 1.36f})
            s.lamp({x, 2.40f, 0.62f}, glm::vec3(1.0f, 0.70f, 0.40f) * 3.0f, 5.0f);
        Person p; // on his way home, clean
        p.dress = Dress::Salaryman;
        p.at = {2.35f, 0, 1.75f};
        p.yaw = 0.5f;
        p.seed = 1177;
        p.umbrella = true;
        people.draw(s, p, eye, seconds);
    }
}

} // namespace deck::tokyo
