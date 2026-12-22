#include "Game.h"

#include "Sculpt.h"

#include <chrono>

#include "destruction/Blast.h"

#include <redline/Graphics.h>
#include <redline/Log.h>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace farwake {

using glm::vec3;
using glm::dvec3;

const ToolInfo& toolInfo(Tool t)
{
    static const ToolInfo k[] = {{"Cutter", "Cuts plants and minerals. Right button digs.", 26, 0, -1},
                                 {"Bolt rifle", "Straight and steady.", 24, 0.16f, -1},
                                 {"Scattergun", "Close work.", 13, 0.8f, -1},
                                 {"Thumper", "Lobs a charge. Mind the ceiling.", 0, 1.1f, int(Item::Charge)},
                                 {"Blasting charge", "Left places one, right sets them off.", 0, 0.5f, int(Item::Charge)}};
    return k[int(t)];
}

const std::vector<Recipe>& recipes()
{
    constexpr Item N = Item::Count;
    static const std::vector<Recipe> k = {
        {Item::Plate, 1, {{{Item::Iron, 10}, {N, 0}, {N, 0}}}, "Mends hulls."},
        {Item::Circuit, 1, {{{Item::Copper, 6}, {Item::Silica, 4}, {N, 0}}}, "Goes into anything clever."},
        {Item::Charge, 2, {{{Item::Carbon, 10}, {Item::Nectar, 4}, {N, 0}}}, "For vaults, caves and arguments."},
        {Item::Medkit, 1, {{{Item::Carbon, 8}, {Item::Nectar, 6}, {N, 0}}}, "H to use."},
        {Item::JumpCell, 1, {{{Item::Lumen, 25}, {Item::Copper, 8}, {N, 0}}}, "One jump to another star."},
        {Item::GulfCore, 1, {{{Item::Voidglass, 15}, {Item::Circuit, 4}, {Item::Lumen, 30}}}, "One crossing to another galaxy."},
        {Item::VeilKey, 1, {{{Item::Relic, 3}, {Item::Voidglass, 25}, {Item::Circuit, 4}}}, "One way out of this universe."},
        {Item::PartThruster, 1, {{{Item::Plate, 6}, {Item::Circuit, 3}, {Item::Copper, 20}}}, "Lifts you off the ground."},
    };
    return k;
}

int priceOf(Item i)
{
    static const int k[kItems] = {4, 3, 3, 7, 12, 8, 4, 45, 900, 110, 70, 420, 3200, 9000, 60, 90, 2400, 3600, 5200, 14000, 38000, 4200, 3900, 2800};
    return k[int(i)];
}

int BaseRecord::structural() const
{
    int n = 0;
    for (const PlacedPiece& p : pieces)
        n += pieceInfo(Piece(p.piece)).structure ? 1 : 0;
    return n;
}

// ---- Making the things every world shares ----

namespace {
Interior stationHall(const Look& look)
{
    Interior in;
    const vec3 pale(0.66f, 0.67f, 0.7f), amber(0.95f, 0.6f, 0.15f), teal(0.2f, 0.75f, 0.75f);
    in.rooms = {{"Concourse", {-9, 0, -16}, {9, 6.0f, 16}, pale, amber},
                {"Dock", {-6, 0, 16.4f}, {6, 4.5f, 27}, {0.5f, 0.51f, 0.53f}, amber},
                {"Market", {9.4f, 0, -13}, {19, 4.2f, -1}, {0.6f, 0.52f, 0.42f}, amber},
                {"Shipyard", {-19, 0, -13}, {-9.4f, 4.2f, -1}, {0.48f, 0.5f, 0.54f}, teal},
                {"Rest rooms", {9.4f, 0, 2}, {17, 3.2f, 12}, {0.62f, 0.58f, 0.52f}, teal},
                {"Workshop", {-17, 0, 2}, {-9.4f, 3.4f, 12}, {0.5f, 0.5f, 0.5f}, amber}};
    in.doors = {{{-1.6f, 0, 16}, {1.6f, 2.8f, 16.4f}}, {{9, 0, -8.4f}, {9.4f, 2.8f, -5.6f}}, {{-9.4f, 0, -8.4f}, {-9, 2.8f, -5.6f}}, {{9, 0, 6}, {9.4f, 2.2f, 7.4f}}, {{-9.4f, 0, 6}, {-9, 2.2f, 7.4f}},
                {{-7.5f, 0.8f, -16.05f}, {7.5f, 5.2f, -15.95f}, true}, {{18.95f, 1.0f, -12}, {19.05f, 3.6f, -2}, true}, {{-19.05f, 1.0f, -12}, {-18.95f, 3.6f, -2}, true}};
    in.console({14, 0, -12.3f}, 0, Use::Trader, "Trade goods", 4.0f);
    in.console({14, 0, -1.7f}, 2, Use::Trader, "Fuel and parts", 3.0f);
    in.console({-14, 0, -12.3f}, 0, Use::Shipyard, "Buy a ship", 4.0f);
    in.console({-6.2f, 0, -15.0f}, 0, Use::Missions, "Notices", 2.0f);
    in.console({6.2f, 0, -15.0f}, 0, Use::Map, "Star map", 2.0f);
    in.console({-13.2f, 0, 11.4f}, 2, Use::Workbench, "Workbench", 3.0f);
    in.console({-16.4f, 0, 4.6f}, 1, Use::Refiner, "Refiner", 2.2f);
    in.bunk({15.9f, 0, 4.4f}, 3, "Rest");
    in.bunk({15.9f, 0, 9.0f}, 3, "Rest");
    in.hatch({0, 0, 26.95f}, 2, Use::Hatch, "Back to your ship");
    for (float s : {-1.0f, 1.0f}) {
        in.planter({s * 4.5f, 0, -4}, {2.2f, 1.6f, 7}, {0.28f, 0.55f, 0.25f});
        in.planter({s * 4.5f, 0, 7}, {2.2f, 1.6f, 7}, {0.5f, 0.5f, 0.2f});
        in.crate({s * 4.6f, 0, 24.5f}, 1.6f, {0.75f, 0.42f, 0.16f});
        in.crate({s * 4.6f, 0, 21.5f}, 1.3f, {0.3f, 0.42f, 0.5f});
    }
    in.entry = {0, 0, 24.5f};
    in.entryYaw = 0;
    in.build(look);
    return in;
}

redline::MeshData stationShape(const Look& look)
{
    // A wheel round a spindle, with docking arms, solar wings and lit windows.
    redline::MeshBuilder b;
    using M = redline::Material;
    const vec3 white(0.72f, 0.73f, 0.76f), dark(0.24f, 0.25f, 0.28f), amber(0.9f, 0.5f, 0.12f);
    b.texture = look.plate;
    b.loft({{{0, 0, -170}, 6, 6, dark}, {{0, 0, -160}, 26, 26, white}, {{0, 0, -120}, 32, 32, white}, {{0, 0, -100}, 18, 18, dark}, {{0, 0, 60}, 18, 18, white}, {{0, 0, 80}, 34, 34, white}, {{0, 0, 130}, 34, 34, white}, {{0, 0, 140}, 22, 22, dark}}, {1, 0, 0}, {0, 1, 0}, 36, M::Plain);
    const int n = 48;
    for (int i = 0; i < n; ++i) {
        const float a0 = float(i) / n * 6.2831853f, a1 = float(i + 1) / n * 6.2831853f;
        auto p = [&](float a, float r, float z) { return vec3(std::cos(a) * r, std::sin(a) * r, z); };
        const vec3 c = i % 6 == 0 ? amber : white * (i % 2 ? 0.95f : 1.0f);
        b.quad(p(a0, 235, 22), p(a1, 235, 22), p(a1, 235, -22), p(a0, 235, -22), c, M::Plain); // rim, outside
        b.quad(p(a0, 200, -22), p(a1, 200, -22), p(a1, 200, 22), p(a0, 200, 22), dark, M::Plain);
        b.quad(p(a0, 200, 22), p(a1, 200, 22), p(a1, 235, 22), p(a0, 235, 22), white, M::Plain);
        b.quad(p(a0, 235, -22), p(a1, 235, -22), p(a1, 200, -22), p(a0, 200, -22), white, M::Plain);
        b.texture = -1;
        for (int w = 0; w < 5; ++w) // windows round the rim
            if ((i * 7 + w * 3) % 5 != 0) {
                const float q0 = a0 + (a1 - a0) * (0.1f + 0.18f * float(w)), q1 = q0 + (a1 - a0) * 0.1f;
                for (float z : {-13.0f, 3.0f})
                    b.quad(p(q0, 235.3f, z + 8), p(q1, 235.3f, z + 8), p(q1, 235.3f, z), p(q0, 235.3f, z), vec3(1.0f, 0.8f, 0.5f) * 0.8f, M::Emissive);
                b.quad(p(q0, 210, 22.3f), p(q1, 210, 22.3f), p(q1, 224, 22.3f), p(q0, 224, 22.3f), vec3(1.0f, 0.8f, 0.5f) * 0.6f, M::Emissive);
            }
        b.texture = look.plate;
    }
    for (int i = 0; i < 4; ++i) {
        const float a = float(i) * 1.5707963f;
        const vec3 d(std::cos(a), std::sin(a), 0), s(-d.y, d.x, 0);
        b.loft({{d * 16.0f, 7, 7, white}, {d * 203.0f, 7, 7, white}}, s, {0, 0, 1}, 14, M::Plain);
        const vec3 w0 = d * 40.0f + vec3(0, 0, -140); // panels
        b.texture = -1;
        for (int k = 0; k < 5; ++k) {
            const vec3 p0 = w0 + d * (float(k) * 30.0f), e = s * 15.0f;
            const vec3 q[4] = {p0 - e, p0 + e, p0 + e + d * 27.0f, p0 - e + d * 27.0f};
            b.quad(q[0], q[1], q[2], q[3], {0.05f, 0.08f, 0.2f}, M::CarGlass);
            b.quad(q[3], q[2], q[1], q[0], {0.3f, 0.3f, 0.32f}, M::Metal);
        }
        b.texture = look.plate;
    }
    b.texture = -1; // the way in
    b.box({-16, -9, 139}, {16, 9, 141}, {0.2f, 0.55f, 1.0f}, M::Emissive, false);
    for (int i = 0; i < 12; ++i)
        for (float s : {-1.0f, 1.0f})
            b.box({s * 24 - 0.7f, -0.7f, 145 + float(i) * 18}, {s * 24 + 0.7f, 0.7f, 146.4f + float(i) * 18}, i % 2 ? vec3(0.2f, 1, 0.4f) : vec3(1, 0.7f, 0.2f), M::Emissive, false);
    return b.data();
}

redline::MeshData toolShape(Tool t, const Look& look)
{
    redline::MeshBuilder b;
    using M = redline::Material;
    const vec3 steel(0.5f, 0.52f, 0.55f), dark(0.13f, 0.14f, 0.16f), orange(0.92f, 0.42f, 0.08f), blue(0.3f, 0.8f, 1.0f);
    auto body = [&](const vec3& lo, const vec3& hi, const vec3& c) { b.box(lo, hi, c, M::Plain, false); };
    auto barrel = [&](float x, float y, float z0, float z1, float r, const vec3& c, M m) { b.loft({{{x, y, z0}, r, r, c}, {{x, y, z1}, r, r, c}}, {1, 0, 0}, {0, 1, 0}, 14, m); };
    (void)look;
    body({-0.022f, -0.15f, 0.02f}, {0.022f, -0.02f, 0.075f}, dark); // grip
    switch (t) {
    case Tool::Cutter:
        body({-0.045f, -0.035f, -0.26f}, {0.045f, 0.055f, 0.12f}, orange);
        body({-0.05f, 0.02f, -0.2f}, {0.05f, 0.03f, 0.08f}, dark);
        barrel(0, 0.01f, -0.26f, -0.4f, 0.032f, steel, M::Metal);
        barrel(0, 0.01f, -0.4f, -0.43f, 0.022f, blue, M::Emissive);
        body({-0.012f, 0.055f, -0.1f}, {0.012f, 0.075f, 0.05f}, blue * 0.5f);
        break;
    case Tool::Bolt:
        body({-0.03f, -0.03f, -0.34f}, {0.03f, 0.05f, 0.24f}, steel * 0.8f);
        body({-0.026f, -0.1f, -0.12f}, {0.026f, -0.03f, -0.03f}, dark);
        barrel(0, 0.015f, -0.34f, -0.62f, 0.016f, dark, M::Metal);
        body({-0.035f, 0.05f, -0.16f}, {0.035f, 0.075f, 0.06f}, dark);
        b.box({-0.031f, 0.005f, -0.3f}, {0.031f, 0.015f, 0.0f}, {1.0f, 0.45f, 0.12f}, M::Emissive, false);
        break;
    case Tool::Scatter:
        body({-0.045f, -0.03f, -0.2f}, {0.045f, 0.05f, 0.2f}, {0.35f, 0.2f, 0.12f});
        for (float x : {-0.022f, 0.022f})
            barrel(x, 0.025f, -0.2f, -0.52f, 0.02f, dark, M::Metal);
        body({-0.05f, -0.035f, -0.42f}, {0.05f, -0.0f, -0.28f}, {0.35f, 0.2f, 0.12f});
        break;
    case Tool::Thumper:
        body({-0.045f, -0.03f, -0.12f}, {0.045f, 0.05f, 0.22f}, {0.25f, 0.3f, 0.2f});
        barrel(0, 0.02f, -0.12f, -0.42f, 0.052f, dark, M::Metal);
        barrel(0, -0.05f, -0.02f, -0.14f, 0.055f, steel, M::Metal);
        break;
    default:
        body({-0.07f, -0.05f, -0.16f}, {0.07f, 0.04f, 0.0f}, {0.75f, 0.68f, 0.5f});
        b.box({-0.05f, 0.04f, -0.13f}, {0.05f, 0.05f, -0.03f}, {1.0f, 0.15f, 0.08f}, M::Emissive, false);
        break;
    }
    b.ellipsoid({0.0f, -0.1f, 0.05f}, {0.045f, 0.055f, 0.055f}, {0.8f, 0.78f, 0.72f}, M::Plain, 12, 8); // glove and sleeve
    b.loft({{{0.0f, -0.1f, 0.07f}, 0.045f, 0.045f, vec3(0.75f, 0.42f, 0.16f)}, {{0.08f, -0.26f, 0.42f}, 0.065f, 0.065f, vec3(0.75f, 0.73f, 0.68f)}}, {1, 0, 0}, glm::normalize(vec3(0, 0.9f, 0.4f)), 14, M::Plain);
    return b.data();
}

// A person in a suit. Bones: 0 hips, 1 chest, 2 head, 3-4 left arm, 5-6 right arm, 7-8 left leg, 9-10 right leg.
redline::MeshData figureShape(std::vector<vec3>& j, bool raider)
{
    Sculpt s;
    std::vector<redline::SkinVertex> skin;
    j = {{0, 0.98f, 0}, {0, 1.12f, 0}, {0, 1.5f, 0}, {-0.24f, 1.4f, 0}, {-0.29f, 1.12f, 0}, {0.24f, 1.4f, 0}, {0.29f, 1.12f, 0}, {-0.11f, 0.94f, 0}, {-0.12f, 0.5f, 0}, {0.11f, 0.94f, 0}, {0.12f, 0.5f, 0}};
    const Paint suit{raider ? vec3(0.2f, 0.17f, 0.17f) : vec3(0.82f, 0.8f, 0.74f), 0, 0, 0.5f}, trim{raider ? vec3(0.62f, 0.06f, 0.05f) : vec3(0.9f, 0.42f, 0.1f), 0, 0, 0.5f}, dark{{0.16f, 0.17f, 0.2f}, 0, 0, 0.5f}, glass{{0.9f, 0.55f, 0.12f}, 0.12f, 0, 0.5f}, lamp{{0.4f, 0.85f, 1.0f}, 0.9f, 0, 0.5f};
    auto bone = [&](int k) {
        redline::SkinVertex v;
        v.bone[0] = uint8_t(k);
        skin.resize(s.size(), v);
    };
    s.tube({{0, 0.86f, 0}, {0, 0.98f, 0}, {0, 1.1f, 0}}, {0.15f, 0.17f, 0.155f}, suit, suit, 14);
    s.tube({{0, 1.02f, 0}, {0, 1.07f, 0}}, {0.172f, 0.17f}, dark, dark, 14);
    bone(0);
    s.tube({{0, 1.06f, 0}, {0, 1.2f, 0.0f}, {0, 1.36f, 0}, {0, 1.47f, 0}}, {0.155f, 0.19f, 0.2f, 0.12f}, suit, suit, 16);
    s.blob({0, 1.27f, 0.2f}, {0.17f, 0.24f, 0.1f}, dark, dark, 10, 8, 0, 1); // pack
    s.blob({0.07f, 1.32f, -0.185f}, vec3(0.022f), lamp, lamp, 8, 6, 0, 1);
    for (float x : {-0.215f, 0.215f})
        s.blob({x, 1.41f, 0}, {0.085f, 0.075f, 0.09f}, trim, trim, 10, 7, 0, 1);
    bone(1);
    s.blob({0, 1.62f, 0}, {0.155f, 0.17f, 0.17f}, suit, suit, 18, 12, 0, 1);
    s.blob({0, 1.63f, -0.055f}, {0.128f, 0.115f, 0.135f}, glass, glass, 16, 10, 0, 1);
    s.tube({{0, 1.44f, 0}, {0, 1.5f, 0}}, {0.115f, 0.12f}, dark, dark, 14);
    bone(2);
    for (int side = 0; side < 2; ++side) {
        const vec3 a = j[size_t(3 + side * 2)], e = j[size_t(4 + side * 2)], h(e.x + (side ? 0.02f : -0.02f), 0.86f, -0.03f);
        s.tube({a, glm::mix(a, e, 0.5f), e}, {0.068f, 0.062f, 0.055f}, suit, suit, 10);
        bone(3 + side * 2);
        s.tube({e, glm::mix(e, h, 0.6f), h}, {0.056f, 0.052f, 0.045f}, suit, trim, 10);
        s.blob(h - vec3(0, 0.05f, 0), {0.045f, 0.065f, 0.05f}, dark, dark, 9, 7, 0, 1);
        bone(4 + side * 2);
    }
    for (int side = 0; side < 2; ++side) {
        const vec3 a = j[size_t(7 + side * 2)], k = j[size_t(8 + side * 2)], f(k.x, 0.1f, 0.01f);
        s.tube({a, glm::mix(a, k, 0.5f), k}, {0.095f, 0.085f, 0.068f}, suit, suit, 12);
        bone(7 + side * 2);
        s.tube({k, glm::mix(k, f, 0.4f), f}, {0.07f, 0.075f, 0.06f}, suit, dark, 12);
        s.blob(f + vec3(0, -0.04f, -0.05f), {0.062f, 0.062f, 0.13f}, dark, dark, 10, 7, 0, 1);
        bone(8 + side * 2);
    }
    redline::MeshData m = s.finish();
    m.skin = std::move(skin);
    return m;
}

std::shared_ptr<redline::Mesh> ball(const vec3& c, redline::Material m, int sides = 10)
{
    redline::MeshBuilder b;
    b.ellipsoid(vec3(0), vec3(1), c, m, sides, sides * 2 / 3);
    return std::make_shared<redline::Mesh>(b.data());
}
} // namespace

Game::Game(redline::Window& window, redline::Renderer& renderer, const Look& look, const Options& o)
    : m_window(window), m_renderer(renderer), m_look(look), m_options(o), m_types(makeShips(look)), m_hall(stationHall(look))
{
    using M = redline::Material;
    m_stationMesh = std::make_shared<redline::Mesh>(stationShape(look));
    m_raider = std::make_shared<redline::Mesh>(figureShape(m_figureJoints, true));
    m_figure = std::make_shared<redline::Mesh>(figureShape(m_figureJoints, false));
    m_puffMesh[Puff::Smoke] = ball({0.35f, 0.34f, 0.33f}, M::Plain);
    m_puffMesh[Puff::Dust] = ball({0.62f, 0.55f, 0.46f}, M::Plain);
    m_puffMesh[Puff::Fire] = ball({1.0f, 0.6f, 0.2f}, M::Emissive);
    m_puffMesh[Puff::Spark] = ball({1.0f, 0.75f, 0.35f}, M::Emissive, 6);
    {
        redline::MeshBuilder b;
        b.loft({{{0, 0, 0}, 0.2f, 0.2f, vec3(1, 0.9f, 0.7f)}, {{0, 0, 0.12f}, 1, 1, vec3(1.0f, 0.55f, 0.2f)}, {{0, 0, 1}, 0.15f, 0.15f, vec3(1.0f, 0.3f, 0.08f)}}, {1, 0, 0}, {0, 1, 0}, 8, M::Emissive);
        m_boltMesh = std::make_shared<redline::Mesh>(b.data());
    }
    for (int t = 0; t < int(Tool::Count); ++t)
        m_toolMesh[t] = std::make_shared<redline::Mesh>(toolShape(Tool(t), look));
    m_chargeMesh = m_toolMesh[int(Tool::Charge)];
    {
        redline::MeshBuilder b;
        b.texture = look.panel;
        b.box({-0.55f, 0, -0.38f}, {0.55f, 0.62f, 0.38f}, {0.8f, 0.5f, 0.2f}, M::Plain);
        b.texture = -1;
        b.box({-0.57f, 0.42f, -0.4f}, {0.57f, 0.48f, 0.4f}, {0.15f, 0.16f, 0.18f}, M::Plain);
        b.box({-0.08f, 0.3f, -0.42f}, {0.08f, 0.38f, -0.38f}, {0.3f, 1.0f, 0.5f}, M::Emissive, false);
        m_crateMesh = std::make_shared<redline::Mesh>(b.data());
    }
    {
        redline::MeshBuilder b;
        b.cylinder({0, 0, 0}, 0.5f, 0.7f, {0.3f, 0.31f, 0.35f}, M::Plain, 6);
        b.ellipsoid({0, 1.15f, 0}, {0.16f, 0.26f, 0.16f}, {0.42f, 0.2f, 0.8f}, M::Emissive, 8, 6);
        m_relicMesh = std::make_shared<redline::Mesh>(b.data());
    }
    {
        redline::MeshBuilder b;
        b.box({-0.2f, 0, -0.15f}, {0.2f, 0.3f, 0.15f}, {0.95f, 0.45f, 0.1f}, M::Plain);
        b.cylinder({0.12f, 0.3f, 0}, 0.012f, 0.9f, {0.6f, 0.6f, 0.6f}, M::Metal, 6);
        b.ellipsoid({0.12f, 1.22f, 0}, vec3(0.04f), {1.0f, 0.2f, 0.1f}, M::Emissive, 8, 6);
        m_logMesh = std::make_shared<redline::Mesh>(b.data());
    }
    for (int i = 0; i < 6; ++i) {
        Sculpt s;
        s.material = M::PlanetGround;
        s.layer = float(look.ground.rock[0]);
        s.boulder(vec3(0), {1.0f, 0.72f, 0.85f}, i == 5 ? vec3(0.55f, 0.42f, 0.28f) : vec3(0.38f + 0.03f * float(i)), uint32_t(900 + i), 2);
        if (i >= 3) { // veins of something worth having
            s.material = M::Living;
            s.layer = -1;
            Rng r(uint64_t(i) + 40);
            const Paint p{i == 3 ? vec3(1.0f, 0.6f, 0.15f) : (i == 4 ? vec3(0.6f, 0.85f, 1.0f) : vec3(0.3f, 0.8f, 0.6f)), 0.8f, 0, 0.5f};
            for (int k = 0; k < 14; ++k) {
                const vec3 d = glm::normalize(vec3(r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)));
                s.crystal(d * vec3(0.72f, 0.5f, 0.6f), d, r.range(0.2f, 0.36f), r.range(0.04f, 0.08f), p, p);
            }
        }
        m_rockMeshes.push_back(std::make_shared<redline::Mesh>(s.finish()));
    }
    for (int i = 0; i < int(Piece::Count); ++i)
        m_pieceMeshes.push_back(std::make_shared<redline::Mesh>(pieceMesh(Piece(i), look)));
    m_canvas.loadFont(redline::assetPath("fonts/barlow/Barlow-SemiBold.ttf"));
    m_renderer.setOverlayImage(m_canvas.imageWidth(), m_canvas.imageHeight(), m_canvas.image());
    m_sounds = std::make_unique<Sounds>(!o.mute);
    if (o.fresh)
        keepOldSave();
    if (o.fresh || !load())
        newGame();
    m_window.scripted = !o.script.empty();
    m_window.setCursorCaptured(true);
}

Game::~Game() { leavePlanet(); }

// ---- Beginning, and going places ----

PlanetRecord& Game::record(int planet)
{
    PlanetRecord& r = m_records[{m_system.at.key(), planet}];
    if (r.planet.seed == 0) {
        r.planet = m_system.planets[size_t(planet)];
        r.finder = "you";
    }
    return r;
}

void Game::enterSystem(const SystemAddress& at)
{
    leavePlanet();
    m_globes.clear();
    m_universe = universeOf(at.universe);
    m_galaxy = galaxyOf(at.universe, at.galaxy);
    m_system = systemOf(at);
    // What has been found stays as it was found, whatever this version of the game would make.
    for (size_t i = 0; i < m_system.planets.size(); ++i)
        if (const auto it = m_records.find({at.key(), int(i)}); it != m_records.end())
            m_system.planets[i] = it->second.planet;
    for (const Planet& p : m_system.planets)
        m_globes.push_back(std::make_unique<Globe>(p, m_workers, m_look.ground));
    m_crafts.clear();
    m_rocks.clear();
    m_belt = -1;
    m_bolts.clear();
    m_puffs.clear();
    m_meteors.clear();
    m_target = -1;
    m_targetName.clear();
    m_ringMeshes.clear();
    m_fallen.clear();
    if (m_visited.insert(at.key()).second && m_visited.size() > 1) {
        m_credits += 200;
        say("First to chart " + m_system.name + ". 200 credits.");
    }
}

void Game::newGame()
{
    int planet = 0;
    const SystemAddress at = startingSystem(firstUniverse(), &planet);
    enterSystem(at);
    m_near = planet;
    const Globe& g = *m_globes[size_t(planet)];
    const Planet& p = world();
    // A gentle, green, dry place in the morning.
    Rng r(hashOf(p.seed, 4000));
    dvec3 best(0, 1, 0);
    float score = -1e9f;
    for (int i = 0; i < 1500; ++i) {
        const float z = r.range(-0.5f, 0.5f), a = r.range(0, 6.28f);
        const dvec3 d = glm::normalize(dvec3(std::cos(a), z, std::sin(a)));
        const float h = g.terrain().height(d);
        if (h < 12 || h > 260)
            continue;
        const float slope = float(1.0 - glm::dot(g.terrain().normal(d, nullptr, 25), d));
        const float s = g.terrain().climate(d).x - slope * 14 - std::abs(h - 60) * 0.002f;
        if (s > score) {
            score = s;
            best = d;
        }
    }
    double brightest = -2;
    for (double t = 0; t < kDaySeconds; t += 5) {
        const double c = glm::dot(m_system.toStar(t), best), later = glm::dot(m_system.toStar(t + 20), best);
        if (later > c && -std::abs(c - 0.5) > brightest) {
            brightest = -std::abs(c - 0.5);
            m_time = t + kDaySeconds;
        }
    }
    const glm::dmat3 a = axesFor(best, m_system.toStar(m_time));
    // Your ship: somebody left it here.
    m_ship = {};
    m_ship.type = int(ShipClass::Wren);
    m_ship.name = makeName(hashOf(p.seed, 88), 1);
    m_ship.hull = 70;
    m_ship.fuel = 0;
    m_ship.thruster = 0;
    m_ship.breaches = {{0.2f, 0, 1.4f, 0.8f}};
    m_shipAxes = axesFor(g.terrain().normal(best, nullptr, 4), -a[2] + a[0] * 0.6);
    m_shipAt = g.onGround(p.center + best * p.radius + a[0] * 15.0 - a[2] * 22.0, type().legs);
    m_landing = Landing::Landed;
    m_clearShip = true;
    // The one it was looking for: a wreck with a sound thruster in it.
    PlanetRecord& rec = record(planet);
    m_at = g.onGround(p.center + best * p.radius, 0.2);
    m_headAhead = -a[2];
    m_mode = Mode::OnFoot;
    m_health = m_shield = m_guard = 100;
    m_bag = {};
    m_bag[size_t(Item::Charge)] = 4;
    m_bag[size_t(Item::Medkit)] = 1;
    m_wakePlanet = planet;
    m_wakePlace = m_at - p.center;
    m_wakeSystem = m_startSystem = at;
    m_startPlanet = planet;
    m_startPlace = m_at - p.center;
    m_startAhead = m_headAhead;
    (void)rec;
    anchor(true);
    nearPlanet();
    say("You wake to birdsong that is not birdsong.", 8);
}

glm::dvec3 Game::upHere() const
{
    if (m_near < 0)
        return m_frame.axes[1];
    return world().up(m_mode == Mode::OnFoot ? m_at : m_shipAt);
}

double Game::groundAt(const dvec3& p) const
{
    const dvec3 up = world().up(p);
    const double h = m_globes[size_t(m_near)]->terrain().height(up, &m_globes[size_t(m_near)]->edits());
    return world().radius + (world().sea ? std::max(h, 0.0) : h);
}

void Game::anchor(bool force)
{
    const dvec3 here = m_mode == Mode::OnFoot || m_mode == Mode::Eva ? m_at : m_shipAt;
    if (!force && glm::distance(here, m_frame.origin) < 1200)
        return;
    double alt = 1e18;
    const int near = m_system.nearest(here, &alt);
    const Frame old = m_frame;
    m_frame.origin = here;
    if (near >= 0 && alt < m_system.planets[size_t(near)].radius)
        m_frame.axes = axesFor(m_system.planets[size_t(near)].up(here), glm::dvec3(m_frame.axes[2]) * -1.0);
    glm::mat4 back(old.rotToLocal(m_frame.axes));
    back[3] = glm::vec4(old.toLocal(m_frame.origin), 1.0f);
    m_renderer.moveOrigin(back);
    if (m_mode == Mode::OnFoot || m_mode == Mode::Eva)
        m_velocity = glm::transpose(glm::mat3(back)) * m_velocity;
    if (m_solids) {
        m_solids->reanchor(m_frame);
        if (m_mode == Mode::OnFoot) {
            m_solids->around(m_frame.toLocal(m_at), *m_flora, record(m_near).gone);
            m_solids->walker().teleport(m_frame.toLocal(m_at));
        }
        if (m_landing == Landing::Landed)
            settleShip();
    }
}

void Game::storeBuildings()
{
    if (!m_solids || m_near < 0)
        return;
    PlanetRecord& r = record(m_near);
    for (const auto& b : m_solids->buildings()) {
        if (!b->structure)
            continue;
        if (b->base) {
            for (BaseRecord& q : r.bases)
                if (q.id == b->id)
                    q.state = b->structure->saveState();
        } else if (b->structure->standingFraction() < 0.9999f)
            r.ruins[b->id] = b->structure->saveState();
    }
}

void Game::leavePlanet()
{
    storeBuildings();
    m_people.clear();
    m_sites.clear();
    m_sitesAt = dvec3(1e18);
    m_solids.reset();
    m_flora.reset();
    m_fauna.reset();
    m_charges.clear();
    m_meteors.clear();
    m_near = -1;
}

void Game::nearPlanet()
{
    const dvec3 here = m_mode == Mode::OnFoot || m_mode == Mode::Eva ? m_at : m_shipAt;
    double alt = 1e18;
    const int near = m_system.nearest(here, &alt);
    if (m_near >= 0 && (near != m_near || alt > 45000))
        leavePlanet();
    if (near < 0 || alt > 22000)
        return;
    if (!m_solids) {
        m_near = near;
        const bool fresh = !m_records.count({m_system.at.key(), near});
        PlanetRecord& r = record(near);
        Globe& g = *m_globes[size_t(near)];
        if (!r.edits.empty() && g.edits().all().size() != r.edits.size()) {
            auto e = std::make_shared<Edits>();
            for (const Edit& q : r.edits)
                e->add(q);
            g.setEdits(e);
        }
        m_flora = std::make_unique<Flora>(g, m_workers, m_look.ground);
        m_fauna = std::make_unique<Fauna>(g, m_universe);
        m_solids = std::make_unique<Solids>(g, m_frame);
        for (BaseRecord& b : r.bases)
            placeBase(b);
        if (fresh) {
            m_credits += 100;
            say("Discovered " + r.planet.name + ", a " + biomeName(Biome(r.planet.biome)) + " world. 100 credits.", 7);
        }
        if (m_landing == Landing::Landed)
            settleShip();
        if (m_mode == Mode::OnFoot) {
            m_solids->around(m_frame.toLocal(m_at), *m_flora, r.gone);
            m_solids->walker().teleport(m_frame.toLocal(m_at));
        }
    }
    if (alt < 9000)
        useSites();
}

void Game::placeBase(BaseRecord& b)
{
    if (!b.structural())
        return;
    auto s = std::make_unique<Building>();
    s->id = b.id;
    s->at = b.at;
    s->axes = b.axes;
    s->base = true;
    s->state = b.state;
    s->spec.id = b.id;
    for (const PlacedPiece& p : b.pieces)
        if (pieceInfo(Piece(p.piece)).structure)
            addPiece(s->spec, Piece(p.piece), p.at, p.turns, m_look);
    m_solids->add(std::move(s));
}

void Game::useSites()
{
    const dvec3 here = fromCentre(m_mode == Mode::OnFoot ? m_at : m_shipAt);
    if (glm::distance(here, m_sitesAt) < 500)
        return;
    m_sitesAt = here;
    PlanetRecord& r = record(m_near);
    Globe& g = *m_globes[size_t(m_near)];
    std::vector<Site> found = sitesNear(g, m_system, here, 2600, m_look);
    // The first wreck of the story: a short walk from where you woke, with a sound thruster in it.
    if (m_startSystem == m_system.at && m_startPlanet == m_near && glm::distance(here, m_startPlace) < 4000) {
        const glm::dmat3 a = axesFor(glm::normalize(m_startPlace), m_startAhead);
        std::erase_if(found, [&](const Site& s) { return glm::distance(s.at, m_startPlace) < 320; });
        Site s = makeSite(g, m_system, SiteKind::Wreck, hashOf(r.planet.seed, 4242), m_startPlace - a[2] * 190.0 + a[0] * 60.0, m_look);
        std::erase_if(s.things, [](const SiteThing& t) { return t.kind == SiteThing::Raider; });
        for (SiteThing& t : s.things)
            if (t.kind == SiteThing::Crate) {
                t.item = int(Item::PartThruster);
                break;
            }
        found.push_back(std::move(s));
    }
    auto wanted = [&](uint64_t id) { return std::any_of(m_sites.begin(), m_sites.end(), [&](const Site& s) { return s.id == id; }); };
    for (Site& s : found) {
        if (wanted(s.id))
            continue;
        if (r.sites.insert(s.id).second)
            for (const Edit& e : s.edits) {
                r.edits.push_back(e);
                g.addEdit(e);
                m_solids->groundChanged(e.at, e.radius * 2.2f);
            }
        if (!s.spec.elements.empty()) {
            auto b = std::make_unique<Building>();
            b->id = s.id;
            b->at = s.at;
            b->axes = s.axes;
            b->spec = s.spec;
            if (const auto it = r.ruins.find(s.id); it != r.ruins.end())
                b->state = it->second;
            m_solids->add(std::move(b));
        }
        for (const SiteThing& t : s.things) {
            if (t.kind != SiteThing::Survivor && t.kind != SiteThing::Settler && t.kind != SiteThing::Trader && t.kind != SiteThing::Raider)
                continue;
            if (r.looted.count(t.id))
                continue;
            Person p;
            p.id = t.id;
            p.site = s.id;
            p.role = t.kind == SiteThing::Survivor ? Person::Survivor : (t.kind == SiteThing::Trader ? Person::Trader : (t.kind == SiteThing::Raider ? Person::Raider : Person::Settler));
            p.name = makeName(hashOf(t.id, 1), 1) + " " + makeName(hashOf(t.id, 2), 1);
            p.at = p.home = fromCentre(g.onGround(r.planet.center + s.at + s.axes * dvec3(t.at)));
            p.ahead = s.axes * dvec3(std::sin(t.yaw), 0, -std::cos(t.yaw));
            m_people.push_back(p);
        }
        m_sites.push_back(std::move(s));
    }
    if (m_flora)
        m_flora->forget();
    std::erase_if(m_sites, [&](const Site& s) { return glm::distance(s.at, here) > 6000; });
    std::erase_if(m_people, [&](const Person& p) { return glm::distance(p.at, here) > 6000; });
}

bool Game::settled() const
{
    for (const auto& g : m_globes)
        if (!g->settled())
            return false;
    return !m_flora || m_flora->settled();
}

// ---- Goods ----

int Game::held(const Bag& b) const
{
    int n = 0;
    for (const int k : b)
        n += k;
    return n;
}
bool Game::shipClose() const
{
    if (m_mode == Mode::OnFoot || m_mode == Mode::Eva)
        return glm::distance(m_at, m_shipAt) < double(type().length) * 0.6 + 14.0;
    return true;
}
int Game::have(Item i) const { return m_bag[size_t(i)] + (shipClose() ? m_hold[size_t(i)] : 0); }
bool Game::take(Item i, int n)
{
    if (have(i) < n)
        return false;
    const int a = std::min(n, m_bag[size_t(i)]);
    m_bag[size_t(i)] -= a;
    m_hold[size_t(i)] -= n - a;
    return true;
}
void Game::give(Item i, int n, bool quiet)
{
    const int room = std::max(0, 600 - held(m_bag));
    const int a = std::min(n, room);
    m_bag[size_t(i)] += a;
    if (a < n && shipClose())
        m_hold[size_t(i)] += std::min(n - a, std::max(0, holdSpace() - held(m_hold)));
    else if (a < n)
        say("Your pack is full.");
    if (!quiet)
        say("+" + std::to_string(n) + " " + itemName(i), 2.5f);
}
bool Game::craft(const Recipe& r)
{
    for (const auto& [i, n] : r.needs)
        if (n > 0 && have(i) < n) {
            m_sounds->flat("ui/error", 0.5f);
            return false;
        }
    for (const auto& [i, n] : r.needs)
        if (n > 0)
            take(i, n);
    give(r.makes, r.count);
    m_sounds->flat("gear/equip", 0.6f);
    return true;
}
void Game::refuel()
{
    // Best fuel first; carbon burns, badly.
    const float room = type().tank - m_ship.fuel;
    float left = room;
    for (const auto& [i, worth] : {std::pair{Item::Lumen, 5.0f}, std::pair{Item::Nectar, 3.0f}, std::pair{Item::Carbon, 0.6f}}) {
        const int n = std::min(have(i), int(std::ceil(left / worth)));
        if (n > 0 && left > 0.5f) {
            take(i, n);
            left = std::max(0.0f, left - float(n) * worth);
        }
    }
    m_ship.fuel = type().tank - left;
    if (room - left < 0.5f)
        say(room < 0.5f ? "The tank is full." : "Nothing to burn. Find nectar, lumen or carbon.");
    else {
        say("Refuelled " + std::to_string(int(room - left)) + " units.");
        m_sounds->flat("city/hydraulic", 0.7f);
    }
}
void Game::install(Item part)
{
    int* slot = nullptr;
    switch (part) {
    case Item::PartThruster: slot = &m_ship.thruster; break;
    case Item::PartPulse: slot = &m_ship.pulse; break;
    case Item::PartJump: slot = &m_ship.jump; break;
    case Item::PartGulf: slot = &m_ship.gulf; break;
    case Item::PartVeil: slot = &m_ship.veil; break;
    case Item::PartShield: slot = &m_ship.shieldPart; break;
    case Item::PartGun: slot = &m_ship.gun; break;
    case Item::PartScanner: slot = &m_ship.scanner; break;
    default: return;
    }
    if (*slot >= 3) {
        say("That is as good as it gets.");
        return;
    }
    if (!take(part, 1))
        return;
    ++*slot;
    say(std::string(itemName(part)) + (*slot == 1 ? " fitted." : " improved to mark " + std::to_string(*slot) + "."));
    m_sounds->flat("guns/slide_rack", 0.8f);
    m_sounds->flat("gear/equip", 0.8f);
}

// ---- One frame ----

void Game::spent(const char* what)
{
    const double now = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (what) {
        float& v = m_spent[what];
        v += (float(now - m_mark) - v) * 0.05f;
    }
    m_mark = now;
}

void Game::frame(float dt)
{
    m_wall += dt;
    dt = std::min(dt, 0.05f);
    m_ui = std::max(0.5f, float(m_window.framebufferSize().y) / 1080.0f);
    m_screen = glm::vec2(m_window.framebufferSize()) / m_ui;
    m_click = m_window.rawPressed(redline::input::mouse(redline::MouseButton::Left));
    m_prompt.clear();
    m_beaming = false;
    const bool still = m_panel != Panel::None;
    m_window.setCursorCaptured(!still);
    using K = redline::Key;
    auto toggle = [&](K k, Panel p) {
        if (m_window.wasKeyPressed(k) && m_mode != Mode::Dead) {
            m_panel = m_panel == p ? Panel::None : p;
            m_page = 0;
            m_sounds->flat(m_panel == Panel::None ? "ui/back" : "ui/confirm", 0.4f);
        }
    };
    if (m_panel != Panel::None && m_window.wasKeyPressed(K::E)) { // what opened it closes it
        m_panel = Panel::None;
        m_window.eat(K::E);
        m_sounds->flat("ui/back", 0.4f);
    }
    if (m_window.wasKeyPressed(K::Escape)) {
        m_panel = m_panel == Panel::None ? Panel::Pause : Panel::None;
        m_sounds->flat("ui/back", 0.4f);
    }
    toggle(K::Tab, Panel::Bag);
    toggle(K::J, Panel::Catalogue);
    toggle(K::M, Panel::Map);
    toggle(K::F1, Panel::Help);
    const bool paused = m_panel == Panel::Pause || m_panel == Panel::Help;
    spent(nullptr);
    if (!paused) {
        m_time += dt;
        if (m_warp >= 0) {
            const float before = m_warp;
            m_warp += dt;
            if (before < 2.6f && m_warp >= 2.6f)
                jump(m_warpTo, -1); // arrive
            if (m_warp > 4.6f)
                m_warp = -1;
        }
        m_shipCool = std::max(0.0f, m_shipCool - dt);
        switch (m_mode) {
        case Mode::OnFoot: onFoot(dt); break;
        case Mode::Aboard: aboard(dt); break;
        case Mode::Flying: fly(dt, !still); break;
        case Mode::Station: inStation(dt); break;
        case Mode::Eva: eva(dt); break;
        case Mode::Dead:
            m_deadFor += dt;
            if (m_deadFor > 4)
                respawn();
            break;
        }
        if (m_mode != Mode::Flying)
            fly(dt, false);
        spent("you");
        anchor();
        nearPlanet();
        spent("land");
        shipTroubles(dt);
        moods(dt);
        folk(dt);
        crafts(dt);
        asteroids(dt);
        bolts(dt);
        puffs(dt);
        bases(dt);
        spent("others");
        if (m_solids) {
            const bool walking = m_mode == Mode::OnFoot;
            if (walking)
                m_solids->around(m_frame.toLocal(m_at), *m_flora, record(m_near).gone);
            else
                m_solids->wakeBuildings(m_frame.toLocal(m_shipAt), false);
            m_solids->step(dt);
            for (const FallNote& n : m_solids->takeNotes()) {
                const dvec3 at = world().center + n.at;
                if (n.kind == FallNote::Smash) {
                    addPuffs(Puff::Dust, at, 2 + int(n.size * 3), n.size * 0.8f, 2.0f, 2.2f, 0.35f);
                    sound(n.size > 0.7f ? "collapse/masonry" : "collapse/debris_brick", at, std::min(1.0f, 0.4f + n.size * 0.4f));
                    m_fauna->rockfall(at, n.size + 1.2f, 70.0f * n.size);
                    if (walking && glm::distance(at, m_at + upHere()) < n.size + 0.9)
                        hurt(14.0f * n.size, "falling rock");
                } else if (n.kind == FallNote::Fall) {
                    addPuffs(Puff::Dust, at, 10, n.size * 0.9f, 4.0f, 4.5f, 0.45f);
                    sound("collapse/rubble_slide", at, 1.2f);
                    m_fauna->rockfall(at, n.size * 1.6f + 2.0f, 260.0f);
                    if (walking && glm::distance(at, m_at + upHere() * 2.0) < n.size * 1.1 + 1.0)
                        hurt(45, "a cave-in");
                    m_shake = std::max(m_shake, 0.4f);
                } else
                    sound(n.kind == FallNote::Creak ? "collapse/creak" : "collapse/snap", at, 0.7f);
            }
        }
        if (m_time - m_lastSave > 120 && m_options.script.empty()) {
            m_lastSave = m_time;
            saveNow();
        }
    }
    spent("solids");
    m_hurtFlash = std::max(0.0f, m_hurtFlash - dt * 1.6f);
    m_shake = std::max(0.0f, m_shake - dt * 0.9f);
    m_fade += std::clamp(m_fadeTo - m_fade, -dt * 1.6f, dt * 3.0f);
    for (auto& m : m_messages)
        m.second -= dt;
    std::erase_if(m_messages, [](const auto& m) { return m.second <= 0; });
    draw(dt);
    spent("draw list");
    hud(dt);
    menus();
    sounds(dt);
    spent("screens");
    m_renderer.render({}, m_instances, m_camera, m_env, m_window.framebufferSize());
    spent("renderer");
    m_window.next();
    m_frameMs = m_renderer.stats().gpuFrameMs;
}

void Game::say(const std::string& s, float seconds)
{
    m_messages.push_back({s, seconds});
    if (m_messages.size() > 6)
        m_messages.erase(m_messages.begin());
}

// ---- On foot ----

void Game::look(float dt)
{
    (void)dt;
    const glm::vec2 d = m_panel == Panel::None ? m_window.mouseDelta() : glm::vec2(0);
    m_yaw += d.x * 0.0021f;
    m_pitch = std::clamp(m_pitch - d.y * 0.0021f, -1.5f, 1.5f);
}

void Game::hurt(float damage, const char* why)
{
    if (m_mode == Mode::Dead || damage <= 0)
        return;
    const float soaked = std::min(m_shield, damage * 0.8f);
    m_shield -= soaked;
    m_health -= damage - soaked;
    if (damage > 1.5f) {
        m_hurtFlash = std::min(1.0f, m_hurtFlash + damage * 0.03f);
        m_sounds->flat("guns/impact_flesh", std::min(0.8f, damage * 0.03f));
    }
    if (m_health <= 0) {
        say(std::string("Killed by ") + why + ".", 8);
        die();
    }
}

void Game::die()
{
    m_mode = Mode::Dead;
    m_deadFor = 0;
    m_fadeTo = 1;
    m_panel = Panel::None;
}

void Game::respawn()
{
    // Back where you last slept; what was in your pack stays where you fell... in the ship, which finds you.
    m_health = m_shield = m_guard = 100;
    m_fadeTo = 0;
    if (!(m_wakeSystem == m_system.at) || m_wakePlanet < 0) {
        // Too far from any bed: the ship's own cot.
        m_mode = Mode::Aboard;
        m_inside = type().inside.entry;
        m_ship.hull = std::max(m_ship.hull, type().hull * 0.3f);
        m_ship.fires.clear();
        say("You come round in your own cot, patched up badly.");
        return;
    }
    leavePlanet();
    const Planet& p = m_system.planets[size_t(m_wakePlanet)];
    m_at = m_globes[size_t(m_wakePlanet)]->onGround(p.center + m_wakePlace, 0.3);
    m_mode = Mode::OnFoot;
    m_velocity = vec3(0);
    m_ship.hull = std::max(m_ship.hull, type().hull * 0.3f);
    if (m_landing != Landing::Landed) {
        const glm::dmat3 a = axesFor(p.up(m_at), m_headAhead);
        m_shipAt = m_globes[size_t(m_wakePlanet)]->onGround(m_at + a[0] * double(type().width + 6), type().legs);
        m_shipAxes = a;
        m_shipVelocity = dvec3(0);
        m_landing = Landing::Landed;
    }
    anchor(true);
    nearPlanet();
    say("You wake up. Somebody carried you here.");
}

void Game::onFoot(float dt)
{
    if (!m_solids)
        return;
    look(dt);
    using K = redline::Key;
    const Planet& p = world();
    const dvec3 up = p.up(m_at);
    // The heading rides round the planet with you.
    m_headAhead = glm::normalize(m_headAhead - up * glm::dot(m_headAhead, up));
    const bool free = m_panel == Panel::None;
    auto down = [&](K k) { return free && m_window.isKeyDown(k); };
    const vec3 lup = m_frame.dirToLocal(up);
    const vec3 ahead0 = glm::normalize(m_frame.dirToLocal(m_headAhead));
    const vec3 fwd = glm::normalize(glm::mat3(glm::rotate(glm::mat4(1.0f), -m_yaw, lup)) * ahead0), side = glm::normalize(glm::cross(fwd, lup));
    vec3 want = fwd * float(down(K::W) - down(K::S)) + side * float(down(K::D) - down(K::A));
    if (glm::length(want) > 0.01f)
        want = glm::normalize(want);
    auto& walker = m_solids->walker();
    const bool swimming = p.sea == 1 && glm::length(fromCentre(m_at)) < p.radius - 1.1;
    const bool grounded = walker.onGround();
    const bool run = down(K::LeftShift);
    want *= swimming ? 2.4f : (run ? 7.2f : 3.9f);
    vec3 v = m_velocity;
    const float vy = v.y;
    const float grip = grounded ? 12.0f : (swimming ? 4.0f : 2.2f);
    v += (want - vec3(v.x, 0, v.z)) * std::min(1.0f, dt * grip);
    v.y = vy;
    if (swimming) {
        v.y += ((down(K::Space) ? 2.2f : (down(K::LeftControl) ? -2.2f : 0.35f)) - v.y) * std::min(1.0f, dt * 3.0f);
        m_airborne = 0;
    } else {
        v.y -= p.gravity * dt;
        if (grounded && v.y < 0)
            v.y = -0.5f;
        if (grounded && free && m_window.wasKeyPressed(K::Space)) {
            v.y = 4.6f;
            sound("steps/grass_run", m_at, 0.4f);
        } else if (down(K::Space) && !grounded && m_jet > 0) {
            v.y += (p.gravity + 9.0f) * dt * (v.y < 6.0f ? 1.0f : 0.4f);
            v += fwd * dt * 5.0f;
            m_jet = std::max(0.0f, m_jet - dt * 0.42f * std::max(0.6f, p.gravity / 9.8f));
            if (m_rng.chance(dt * 40))
                addPuffs(Puff::Fire, m_at + up * 0.9 - m_frame.dirToWorld(fwd) * 0.25, 1, 0.12f, 1.0f, 0.25f, 0.8f);
            m_sounds->loop("fire/jet_fire_1", 0.35f, 1.3f);
        }
    }
    if (grounded && !down(K::Space))
        m_jet = std::min(1.0f, m_jet + dt * 0.6f);
    walker.update(dt, v);
    const vec3 after = walker.velocity();
    // Landing hard hurts.
    if (walker.onGround()) {
        if (m_airborne > 0.25f && m_velocity.y < -11.0f)
            hurt((-m_velocity.y - 11.0f) * 6.0f, "the ground");
        if (m_airborne > 0.2f)
            sound("steps/gravel_walk", m_at, 0.6f);
        m_airborne = 0;
    } else
        m_airborne += dt;
    m_velocity = walker.onGround() ? vec3(v.x, std::min(v.y, after.y), v.z) : vec3(after.x, std::min(v.y, after.y + 0.5f), after.z);
    if (v.y > 0)
        m_velocity.y = std::min(v.y, after.y + 0.01f);
    const dvec3 before = m_at;
    m_at = m_frame.toWorld(walker.position());
    // Never through the floor of the world.
    if (const double g = p.radius + double(m_globes[size_t(m_near)]->heightAt(m_at)); glm::length(fromCentre(m_at)) < g - 1.5) {
        m_at = p.center + p.up(m_at) * (g + 0.1);
        walker.teleport(m_frame.toLocal(m_at));
        m_velocity.y = 0;
    }
    if (grounded) {
        const double moved = glm::distance(before, m_at);
        m_step += moved;
        m_bob += float(moved);
        if (m_step > (run ? 2.3 : 1.45)) {
            m_step = 0;
            const Biome b = Biome(p.biome);
            const char* g = b == Biome::Lush || b == Biome::Fungal || b == Biome::Toxic ? "steps/grass" : (b == Biome::Frozen ? "steps/snow" : (b == Biome::Desert ? "steps/sand" : "steps/gravel"));
            if (m_solids->buildingAt(fromCentre(m_at), 0.0f))
                g = "steps/concrete";
            sound((std::string(g) + (run ? "_run" : "_walk")).c_str(), m_at, 0.45f);
        }
    }
    // What the place does to you.
    const bool sheltered = shipClose() && glm::distance(m_at, m_shipAt) < 6;
    const float storm = m_sky.stormAmount;
    bool roof = false;
    if (const Building* b = m_solids->buildingAt(fromCentre(m_at), 0.0f); b && b->structure) {
        const vec3 l = m_frame.toLocal(m_at) + vec3(0, 1.9f, 0);
        roof = m_solids->ray(l, l + vec3(0, 9, 0)).hit;
    }
    const float bad = (p.hazard * (1.0f + 2.0f * storm) + storm * 0.35f) * (sheltered || roof ? 0.0f : 1.0f) + (p.sea == 2 && glm::length(fromCentre(m_at)) < p.radius + 0.6 ? 12.0f : 0.0f);
    m_guard = std::clamp(m_guard - (bad > 0.12f ? bad * 1.5f * dt : -14.0f * dt), 0.0f, 100.0f);
    if (m_guard <= 0)
        hurt(bad * 5.0f * dt, p.hazardKind == 2 ? "the cold" : (p.hazardKind == 3 ? "poisoned air" : (p.hazardKind == 4 ? "radiation" : "the heat")));
    if (m_hurtFlash <= 0)
        m_shield = std::min(100.0f, m_shield + dt * 5.0f);
    m_health = std::min(100.0f, m_health + dt * 0.4f);
    if (free) {
        for (int i = 0; i < int(Tool::Count); ++i)
            if (m_window.wasKeyPressed(K(int(K::Num1) + i)) && !m_buildMode) {
                if (m_owned[i]) {
                    m_tool = Tool(i);
                    m_sounds->flat("gear/equip", 0.4f);
                } else
                    say(std::string("You do not own a ") + toolInfo(Tool(i)).name + ". Stations and settlers sell them.");
            }
        if (!m_buildMode && std::abs(m_window.scrollDelta()) > 0.1f)
            for (int k = 0; k < int(Tool::Count); ++k) {
                m_tool = Tool((int(m_tool) + (m_window.scrollDelta() > 0 ? int(Tool::Count) - 1 : 1)) % int(Tool::Count));
                if (m_owned[int(m_tool)])
                    break;
            }
        if (m_window.wasKeyPressed(K::B)) {
            m_buildMode = !m_buildMode;
            m_sounds->flat("ui/confirm", 0.4f);
        }
        if (m_window.wasKeyPressed(K::T)) {
            m_torch = !m_torch;
            m_sounds->flat("gear/switch", 0.5f);
        }
        if (m_window.wasKeyPressed(K::H)) {
            if (m_health > 99)
                say("You feel fine.");
            else if (take(Item::Medkit, 1)) {
                m_health = std::min(100.0f, m_health + 60);
                m_sounds->flat("gear/velcro", 0.8f);
            } else
                say("No medkits.");
        }
        m_buildMode ? building(dt) : tools(dt);
        scan(dt);
        useNearby();
    }
}

void Game::useNearby()
{
    if (m_mode != Mode::OnFoot)
        return;
    const bool e = m_window.wasKeyPressed(redline::Key::E);
    const PlanetRecord& r = record(m_near);
    const dvec3 here = fromCentre(m_at);
    // The ship
    const dvec3 ramp = m_shipAt + m_shipAxes * (dvec3(type().ramp) - dvec3(0, double(type().legs), 0));
    if (m_landing == Landing::Landed && (glm::distance(m_at, ramp) < 3.2 + double(type().width) * 0.06 || (type().length < 24 && glm::distance(m_at, m_shipAt) < double(type().length) * 0.5 + 3.5))) {
        m_prompt = "E  Board the " + type().name + " \"" + m_ship.name + "\"";
        if (e) {
            m_mode = Mode::Aboard;
            m_inside = type().inside.entry;
            m_yaw = type().inside.entryYaw;
            m_pitch = 0;
            m_fade = 0.9f;
            m_buildMode = false;
            m_sounds->flat("city/bus_door", 0.6f);
            return;
        }
    }
    for (Person& p : m_people)
        if (p.dead < 0 && p.role != Person::Raider && !p.angry && glm::distance(p.at, here) < 2.6) {
            m_prompt = "E  Talk to " + p.name;
            if (e)
                talkTo(p);
            return;
        }
    for (const Site& s : m_sites) {
        if (glm::distance(s.at, here) > 60)
            continue;
        for (const SiteThing& t : s.things) {
            const dvec3 at = fromCentre(m_globes[size_t(m_near)]->onGround(world().center + s.at + s.axes * dvec3(t.at)));
            if (glm::distance(at, here) > 2.4 || r.looted.count(t.id))
                continue;
            if (t.kind == SiteThing::Log) {
                m_prompt = "E  Play the recorder";
                if (e) {
                    m_readTitle = s.name;
                    m_readText = s.log + "\n\nCause: " + s.cause + ".  " + s.who + ".";
                    m_panel = Panel::Read;
                    m_sounds->flat("gear/beep_1", 0.6f);
                    if (record(m_near).looted.insert(hashOf(t.id, 1)).second)
                        m_credits += 60;
                }
                return;
            }
            if (t.kind == SiteThing::Crate || t.kind == SiteThing::Relic) {
                m_prompt = std::string("E  Take ") + itemName(Item(t.item)) + (t.amount > 1 ? " x" + std::to_string(t.amount) : "");
                if (e) {
                    record(m_near).looted.insert(t.id);
                    give(Item(t.item), t.amount);
                    sound("doors/open", m_at, 0.5f);
                    if (t.item >= int(Item::PartThruster))
                        say("A ship part. Fit it at your ship's engine (inside, or the Ship page of your pack).", 8);
                }
                return;
            }
            if (t.kind == SiteThing::Stone) {
                m_prompt = "E  Touch the stone";
                if (e) {
                    record(m_near).looted.insert(t.id);
                    m_credits += 150;
                    m_ping = 0;
                    say("It hums. For a moment you know where everything is.", 7);
                    m_pinged.clear();
                    for (const Site& q : m_sites)
                        m_pinged.push_back({siteName(q.kind), world().center + q.at, {0.7f, 0.5f, 1.0f}});
                    m_sounds->flat("power/hum", 0.8f, 0.6f);
                }
                return;
            }
        }
    }
    // Things in your bases
    for (BaseRecord& b : record(m_near).bases)
        for (PlacedPiece& p : b.pieces) {
            const Piece k = Piece(p.piece);
            if (pieceInfo(k).structure || glm::distance(b.at + b.axes * dvec3(p.at), here) > (k == Piece::Pad ? 9.0 : 2.4))
                continue;
            switch (k) {
            case Piece::Storage: m_prompt = "E  Open storage"; if (e) m_panel = Panel::Bag; return;
            case Piece::Refiner: m_prompt = "E  Refine"; if (e) m_panel = Panel::Craft; return;
            case Piece::Workbench: m_prompt = "E  Workbench"; if (e) m_panel = Panel::Craft; return;
            case Piece::Bed:
                m_prompt = "E  Sleep";
                if (e) {
                    m_wakePlanet = m_near;
                    m_wakePlace = here;
                    m_wakeSystem = m_system.at;
                    const dvec3 up = world().up(m_at);
                    for (int i = 0; i < 400 && (i == 0 || glm::dot(m_system.toStar(m_time), up) < 0.35 || glm::dot(m_system.toStar(m_time + 5), up) < glm::dot(m_system.toStar(m_time), up)); ++i)
                        m_time += 5;
                    m_health = 100;
                    m_fade = 1;
                    say("Morning. You will wake here if the worst happens.");
                    saveNow();
                }
                return;
            case Piece::Planter:
                m_prompt = p.timer > 180 ? "E  Harvest nectar" : "Growing: " + std::to_string(int(p.timer / 1.8f)) + "%";
                if (e && p.timer > 180) {
                    p.timer = 0;
                    give(Item::Nectar, 14);
                    sound("gear/dig_soil", m_at, 0.5f);
                }
                return;
            default: break;
            }
        }
    // Plants worth picking by hand
    for (const Spot& s : m_flora->near(m_at, 2.4, r.gone)) {
        const Species& k = m_flora->species()[size_t(s.species)];
        if (k.item < 0 || (k.growth != Growth::Pod && k.growth != Growth::Flower))
            continue;
        m_prompt = "E  Pick " + k.name + " (" + itemName(Item(k.item)) + ")";
        if (e) {
            record(m_near).gone.insert(s.id);
            give(Item(k.item), k.amount);
            sound("steps/leaves_walk", m_at, 0.7f);
        }
        return;
    }
}

// ---- Tools ----

void Game::blast(const dvec3& at, float kg, bool mine)
{
    // The bang
    addPuffs(Puff::Fire, at, 9, 0.9f * std::cbrt(kg) + 0.4f, 7.0f, 0.55f, 0.95f);
    addPuffs(Puff::Smoke, at, 8, 1.3f * std::cbrt(kg) + 0.5f, 3.5f, 3.6f, 0.5f);
    addPuffs(Puff::Spark, at, 14, 0.05f, 16.0f, 0.9f, 1.0f);
    sound("fire/explosion", at, 1.6f);
    const double away = glm::distance(at, m_mode == Mode::OnFoot || m_mode == Mode::Eva ? m_at : m_shipAt);
    m_shake = std::max(m_shake, float(std::min(0.9, 9.0 * std::cbrt(double(kg)) / (away + 4.0))));
    for (Craft& c : m_crafts)
        if (const double d = glm::distance(c.at, at); d < 14.0 * std::cbrt(double(kg)))
            c.hull -= kg * 40.0f;
    if (m_near < 0)
        return;
    const dvec3 c = fromCentre(at);
    PlanetRecord& r = record(m_near);
    Globe& g = *m_globes[size_t(m_near)];
    m_solids->blast(c, kg);
    // A crater, if it went off on the ground: D = 0.8 W^(1/3) metres in soil, a quarter as deep. Drawn wider: a game's hands are clumsy.
    const double over = glm::length(c) - world().radius - double(g.heightAt(at));
    const float wide = 0.4f * std::cbrt(kg) * 2.6f;
    if (over < wide && over > -2) {
        const Edit e{Edit::Crater, g.onGround(at) - world().center, wide, wide * 0.5f};
        r.edits.push_back(e);
        g.addEdit(e);
        m_solids->groundChanged(e.at, wide * 2.2f);
        addPuffs(Puff::Dust, at, 8, wide * 0.8f, 5.0f, 3.0f, 0.5f);
    }
    for (const Spot& s : m_flora->near(at, 3.2 * std::cbrt(double(kg)) + 0.6, r.gone)) {
        const Species& k = m_flora->species()[size_t(s.species)];
        r.gone.insert(s.id);
        if (mine && k.item >= 0 && glm::distance(m_at, at) < 25)
            give(Item(k.item), std::max(1, k.amount / 2));
    }
    m_fauna->rockfall(at, 6.5f * std::cbrt(kg), 160.0f * std::cbrt(kg));
    m_fauna->scare(at, 160);
    for (Person& p : m_people)
        if (const double d = glm::distance(p.at + world().up(at), c); d < 6.0 * std::cbrt(double(kg))) {
            p.health -= float(120.0 * (1.0 - d / (6.0 * std::cbrt(double(kg)))));
            if (mine && p.role != Person::Raider) {
                p.angry = true;
                m_reach[2] = std::max(-1.0f, m_reach[2] - 0.4f);
            }
        }
    if (m_mode == Mode::OnFoot)
        if (const double d = glm::distance(at, m_at + upHere() * 0.9), reach = 6.0 * std::cbrt(double(kg)); d < reach) {
            hurt(float(95.0 * std::pow(1.0 - d / reach, 1.5)), "a blast");
            m_velocity += m_frame.dirToLocal(glm::normalize(m_at + upHere() * 1.2 - at)) * float(9.0 * (1.0 - d / reach));
        }
}

void Game::tools(float dt)
{
    m_cool = std::max(0.0f, m_cool - dt);
    m_kick = std::max(0.0f, m_kick - dt * 6.0f);
    m_heat = std::max(0.0f, m_heat - dt * 0.35f);
    const bool fire = m_window.isMouseDown(redline::MouseButton::Left), press = m_window.wasMousePressed(redline::MouseButton::Left), alt = m_window.wasMousePressed(redline::MouseButton::Right);
    const vec3 eye = m_frame.toLocal(m_eye), dir = m_ahead;
    const dvec3 wdir = m_frame.dirToWorld(dir);
    if (m_tool == Tool::Cutter) {
        const bool dig = m_window.isMouseDown(redline::MouseButton::Right);
        if ((!fire && !dig) || m_heat > 0.98f)
            return;
        m_heat = std::min(1.0f, m_heat + dt * 0.5f);
        m_beaming = true;
        m_sounds->loop("power/hum", 0.5f, 1.7f);
        m_sounds->loop("engines/electric", 0.25f, 1.5f);
        double reach = 24;
        dvec3 to = m_eye + wdir * reach;
        // Creatures first, then plants and stones, then whatever is solid.
        const auto hit = m_solids ? m_solids->ray(eye, eye + dir * float(reach)) : redline::physics::RayHit{};
        if (hit.hit) {
            reach *= double(hit.fraction);
            to = m_eye + wdir * reach;
        }
        double d = reach;
        if (const int a = m_fauna ? m_fauna->hit(m_eye, wdir, reach, &d) : -1; a >= 0) {
            m_fauna->hurt(size_t(a), 34 * dt, m_eye);
            to = m_eye + wdir * d;
        } else if (m_flora && fire) {
            PlanetRecord& r = record(m_near);
            const Spot* best = nullptr;
            double close = 1e9;
            const std::vector<Spot> near = m_flora->near(to, 7.0, r.gone);
            for (const Spot& s : near) {
                const Species& k = m_flora->species()[size_t(s.species)];
                if (k.item < 0)
                    continue;
                // Nearest the beam, anywhere up its height.
                const dvec3 foot = world().center + s.at, top = foot + s.axes[1] * double(k.height * s.scale * 0.8f);
                double off = 1e9;
                for (int i = 0; i <= 5; ++i) {
                    const dvec3 q = glm::mix(foot, top, double(i) / 5.0) - m_eye;
                    const double along = std::clamp(glm::dot(q, wdir), 0.0, 24.0);
                    off = std::min(off, glm::length(q - wdir * along));
                }
                const double wide = std::max(0.45, double(k.solid * s.scale) * 1.5);
                if (off < wide && off < close) {
                    close = off;
                    best = &s;
                }
            }
            if (best) {
                const Species& k = m_flora->species()[size_t(best->species)];
                static uint64_t what = 0;
                static float done = 0;
                if (what != best->id) {
                    what = best->id;
                    done = 0;
                }
                done += dt * 26.0f / (4.0f + float(k.amount) * 1.5f);
                m_scanName = k.name;
                m_prompt = std::string(itemName(Item(k.item))) + "  " + std::to_string(int(std::min(done, 1.0f) * 100)) + "%";
                if (done >= 1) {
                    done = 0;
                    r.gone.insert(best->id);
                    give(Item(k.item), int(float(k.amount) * best->scale + 0.5f));
                    addPuffs(k.plant ? Puff::Dust : Puff::Spark, world().center + best->at + best->axes[1] * 0.6, 8, 0.25f, 3, 0.9f);
                    sound(k.plant ? "collapse/snap" : "collapse/debris_brick", world().center + best->at, 0.8f);
                }
            } else if (hit.hit)
                m_solids->shot(fromCentre(to), dir, 900.0f * dt);
        }
        if (dig && hit.hit && m_cool <= 0 && m_near >= 0) { // move the ground itself
            Globe& g = *m_globes[size_t(m_near)];
            if (std::abs(glm::length(fromCentre(to)) - world().radius - double(g.heightAt(to))) < 0.7) {
                m_cool = 0.22f;
                const Edit e{Edit::Dig, fromCentre(g.onGround(to)), 1.7f, 0.55f};
                record(m_near).edits.push_back(e);
                g.addEdit(e);
                m_solids->groundChanged(e.at, 3.8f);
                addPuffs(Puff::Dust, to, 3, 0.5f, 1.5f, 1.2f, 0.4f);
                sound("gear/dig_soil", to, 0.6f);
                if (m_rng.chance(0.25f))
                    give(m_rng.chance(0.5f) ? Item::Silica : Item::Iron, 1, true);
            } else
                m_solids->shot(fromCentre(to), dir, 60000.0f * dt);
        }
        for (Rock& k : m_rocks) { // an asteroid, on a spacewalk
            const dvec3 o = k.at - m_eye;
            const double t = glm::dot(o, wdir);
            if (t > 0 && t < 60 && glm::length(o - wdir * t) < double(k.radius)) {
                k.health -= 30 * dt;
                to = m_eye + wdir * std::max(1.0, t - double(k.radius));
            }
        }
        m_beamTo = to;
        if (m_rng.chance(dt * 30))
            addPuffs(Puff::Spark, to, 2, 0.035f, 4, 0.5f, 1);
        return;
    }
    const ToolInfo& k = toolInfo(m_tool);
    if (m_tool == Tool::Charge && alt && !m_charges.empty()) {
        m_sounds->flat("gear/detonator", 0.8f);
        const auto all = std::exchange(m_charges, {});
        for (const Charge& c : all)
            blast(c.at, sandbox::destruction::kStickyKg * 1.6f, true);
        return;
    }
    if (m_cool > 0 || !(m_tool == Tool::Bolt ? fire : press))
        return;
    if (k.item >= 0 && !take(Item(k.item), 1)) {
        m_sounds->flat("guns/dry_click", 0.7f);
        say("No blasting charges. Make some from carbon and nectar.");
        m_cool = 0.4f;
        return;
    }
    m_cool = k.interval;
    m_kick = 1;
    const vec3 side = glm::normalize(glm::cross(dir, vec3(m_camera.view[0][1], m_camera.view[1][1], m_camera.view[2][1])));
    const dvec3 muzzle = m_eye + m_frame.dirToWorld(side * 0.16f - vec3(0, 0.12f, 0)) + wdir * 0.6;
    if (m_tool == Tool::Charge) {
        const auto hit = m_solids->ray(eye, eye + dir * 4.0f);
        m_charges.push_back({m_eye + wdir * double(4.0f * (hit.hit ? hit.fraction : 0.6f)) - wdir * 0.08});
        m_sounds->flat("guns/sticky_slap", 0.8f);
        say("Charge set. Right button to fire them all.", 3);
        return;
    }
    if (m_tool == Tool::Bolt) {
        Bolt b;
        b.at = muzzle;
        b.velocity = glm::normalize(m_eye + wdir * 80.0 - muzzle) * 420.0;
        b.damage = k.damage;
        m_bolts.push_back(b);
        sound("guns/rifle", muzzle, 0.75f, 1.25f);
    } else if (m_tool == Tool::Scatter) {
        for (int i = 0; i < 9; ++i) {
            Bolt b;
            b.at = muzzle;
            b.velocity = glm::normalize(wdir + dvec3(m_rng.range(-1, 1), m_rng.range(-1, 1), m_rng.range(-1, 1)) * 0.05) * 260.0;
            b.damage = k.damage;
            b.life = 0.35f;
            b.size = 0.05f;
            m_bolts.push_back(b);
        }
        sound("guns/shotgun", muzzle, 1.0f);
    } else {
        Bolt b;
        b.at = muzzle;
        b.velocity = wdir * 34.0 + upHere() * 3.0;
        b.blast = sandbox::destruction::kRocketKg;
        b.falls = true;
        b.life = 6;
        b.size = 0.14f;
        b.color = {0.4f, 0.9f, 0.4f};
        m_bolts.push_back(b);
        sound("guns/rocket_launch", muzzle, 0.8f, 1.3f);
    }
    if (m_fauna)
        m_fauna->scare(m_at, 70);
}

void Game::scan(float dt)
{
    using K = redline::Key;
    if (m_window.wasKeyPressed(K::C) && m_ping < 0) {
        // The sounder: what is worth walking to.
        m_ping = 0;
        m_pinged.clear();
        const double reach = 900.0 + 700.0 * m_ship.scanner;
        const dvec3 here = fromCentre(m_at);
        for (const Site& s : m_sites)
            if (glm::distance(s.at, here) < reach)
                m_pinged.push_back({siteName(s.kind), world().center + s.at, {1.0f, 0.75f, 0.3f}});
        int n = 0;
        for (const Spot& s : m_flora->near(m_at, 130, record(m_near).gone)) {
            const Species& k = m_flora->species()[size_t(s.species)];
            if ((k.growth == Growth::Ore || k.growth == Growth::Pod) && ++n < 10)
                m_pinged.push_back({itemName(Item(k.item)), world().center + s.at, k.growth == Growth::Pod ? vec3(1.0f, 0.85f, 0.3f) : vec3(0.4f, 0.85f, 1.0f)});
        }
        m_sounds->flat("gear/detector", 0.6f);
        if (m_pinged.empty())
            say("Nothing within reach of the sounder.");
    }
    if (m_ping >= 0) {
        m_ping += dt;
        if (m_ping > 25) {
            m_ping = -1;
            m_pinged.clear();
        }
    }
    if (!m_window.isKeyDown(K::F)) {
        m_scan = 0;
        m_scanName.clear();
        return;
    }
    // Hold F: what am I looking at?
    PlanetRecord& r = record(m_near);
    const dvec3 dir = m_frame.dirToWorld(m_ahead);
    std::string name, about;
    std::set<int>* list = nullptr;
    int index = -1;
    if (const int a = m_fauna->hit(m_eye, dir, 160); a >= 0) {
        index = m_fauna->animals()[size_t(a)].kind;
        const Beast& b = m_fauna->kinds()[size_t(index)];
        name = b.name;
        about = b.about;
        list = &r.fauna;
    } else {
        double close = 0.06;
        for (const Spot& s : m_flora->near(m_at, 60, r.gone)) {
            const Species& k = m_flora->species()[size_t(s.species)];
            const dvec3 o = world().center + s.at + s.axes[1] * double(k.height * s.scale * 0.45f) - m_eye;
            const double d = glm::length(o), off = std::acos(std::clamp(glm::dot(o / d, dir), -1.0, 1.0)) - std::atan(double(k.height * s.scale) * 0.4 / d);
            if (off < close) {
                close = off;
                index = s.species;
                name = k.name;
                about = k.plant ? k.about : std::string("Holds ") + itemName(Item(std::max(k.item, 0))) + ".";
                list = &r.flora;
            }
        }
    }
    if (index < 0) {
        m_scan = 0;
        m_scanName.clear();
        return;
    }
    if (name != m_scanName)
        m_scan = 0;
    m_scanName = name;
    m_scanAbout = about;
    m_scanKnown = list->count(index) > 0;
    if (!m_scanKnown) {
        m_scan += dt / 1.2f;
        if (m_scan >= 1) {
            list->insert(index);
            const int pay = list == &r.fauna ? 90 : 40;
            m_credits += pay;
            say("Catalogued " + name + ". " + std::to_string(pay) + " credits.");
            m_sounds->flat("ui/sting_rev", 0.4f);
            if (r.fauna.size() == m_fauna->kinds().size()) {
                m_credits += 500;
                say("Every animal on " + r.planet.name + " catalogued. 500 credits.");
            }
        }
    }
}

// ---- Bases ----

BaseRecord* Game::baseNear(const dvec3& at, double reach)
{
    if (m_near < 0)
        return nullptr;
    BaseRecord* best = nullptr;
    for (BaseRecord& b : record(m_near).bases)
        if (const double d = glm::distance(b.at, at); d < reach) {
            reach = d;
            best = &b;
        }
    return best;
}

bool Game::place(BaseRecord* base, Piece p, const dvec3& at, int turns)
{
    PlanetRecord& r = record(m_near);
    Globe& g = *m_globes[size_t(m_near)];
    const PieceInfo& info = pieceInfo(p);
    for (const auto& [i, n] : info.cost)
        if (n > 0 && have(i) < n) {
            say(std::string("You need ") + std::to_string(n) + " " + itemName(i) + ".");
            m_sounds->flat("ui/error", 0.5f);
            return false;
        }
    bool first = false;
    if (!base) { // the first piece says where the base is and which way it faces
        BaseRecord b;
        b.id = hashOf(r.planet.seed, 5000, int64_t(r.bases.size()), int64_t(m_time * 10));
        b.name = p == Piece::Beacon ? "Landmark " + makeName(b.id, 1) : makeName(b.id, 1) + " Base";
        b.at = fromCentre(g.onGround(world().center + at));
        b.axes = axesFor(glm::normalize(b.at), m_frame.dirToWorld(m_ahead));
        if (info.structure) {
            const Edit e{Edit::Level, b.at, 4.5f, float(glm::length(b.at) - r.planet.radius) - 0.02f};
            r.edits.push_back(e);
            g.addEdit(e);
            m_solids->groundChanged(e.at, e.radius * 2.2f);
        }
        r.bases.push_back(b);
        base = &r.bases.back();
        first = true;
        say(b.name + " founded.");
    }
    for (const auto& [i, n] : info.cost)
        if (n > 0)
            take(i, n);
    PlacedPiece q;
    q.piece = int(p);
    q.turns = turns;
    q.at = first ? vec3(0) : vec3(glm::transpose(base->axes) * (at - base->at)); // the first stands on the ground, not where you pointed
    if (info.structure) {
        if (p == Piece::Floor && std::abs(q.at.y) < 0.3f) { // level the ground under it
            const dvec3 c = base->at + base->axes * dvec3(q.at);
            const Edit e{Edit::Level, c, 3.6f, float(glm::length(c) - r.planet.radius) - 0.02f};
            r.edits.push_back(e);
            g.addEdit(e);
            m_solids->groundChanged(e.at, e.radius * 2.2f);
        }
        base->pieces.push_back(q);
        Building* b = nullptr;
        for (auto& s : m_solids->buildings())
            if (s->id == base->id)
                b = s.get();
        if (!b) {
            placeBase(*base);
        } else {
            addPiece(b->spec, p, q.at, turns, m_look);
            b->rebuildFrom();
            const auto& chunks = b->structure->chunks();
            if (!chunks.empty() && !chunks.back().attached)
                say("That needs a wall or a pillar to hold it up.");
        }
        for (const Spot& s : m_flora->near(world().center + at, 3.4, r.gone))
            r.gone.insert(s.id);
    } else
        base->pieces.push_back(q);
    m_flora->forget();
    sound("collapse/debris_wood", world().center + at, 0.6f);
    m_sounds->flat("guns/slide_rack", 0.5f);
    return true;
}

void Game::building(float dt)
{
    (void)dt;
    using K = redline::Key;
    if (const float s = m_window.scrollDelta(); std::abs(s) > 0.1f) {
        m_piece = Piece((int(m_piece) + (s > 0 ? int(Piece::Count) - 1 : 1)) % int(Piece::Count));
        m_sounds->flat("ui/move", 0.3f);
    }
    if (m_window.wasKeyPressed(K::R) || m_window.wasKeyPressed(K::Q))
        m_turns = (m_turns + 1) % 4;
    const vec3 eye = m_frame.toLocal(m_eye);
    const auto hit = m_solids->ray(eye, eye + m_ahead * 11.0f);
    dvec3 at = fromCentre(m_eye + m_frame.dirToWorld(m_ahead) * (11.0 * double(hit.hit ? hit.fraction : 0.55f)));
    const PieceInfo& info = pieceInfo(m_piece);
    BaseRecord* base = baseNear(at, info.structure ? 60 : 90);
    glm::dmat3 axes = base ? base->axes : axesFor(glm::normalize(at), m_frame.dirToWorld(m_ahead));
    if (base) {
        vec3 l = vec3(glm::transpose(base->axes) * (at - base->at));
        if (info.structure) { // onto the grid
            l.x = std::round(l.x / 4) * 4;
            l.z = std::round(l.z / 4) * 4;
            l.y = std::max(0.0f, std::round((l.y - (m_piece == Piece::Floor ? 0.0f : 0.4f)) / 3.25f) * 3.25f);
            if (m_piece == Piece::Roof && l.y >= 3.0f)
                l.y -= 3.25f;
        } else if (hit.hit)
            l.y = std::max(l.y, -20.0f);
        at = base->at + base->axes * dvec3(l);
    } else if (!hit.hit)
        at = fromCentre(m_globes[size_t(m_near)]->onGround(world().center + at));
    // The ghost
    redline::MeshInstance i;
    i.mesh = m_pieceMeshes[size_t(m_piece)].get();
    const glm::dmat3 turn = axes * glm::dmat3(glm::rotate(glm::dmat4(1.0), double(m_turns) * 1.5707963, dvec3(0, 1, 0)));
    i.rotation = m_frame.rotToLocal(turn);
    i.position = m_frame.toLocal(world().center + at);
    i.params = {0.35f, 0, 0, 32.0f + 256.0f};
    m_ghost = i;
    m_ghostOn = true;
    m_prompt = std::string(info.name) + "   left: build   R: turn   wheel: choose   X: remove   B: done";
    if (m_window.wasMousePressed(redline::MouseButton::Left))
        place(base, m_piece, at, m_turns);
    if (m_window.wasKeyPressed(K::X) && base) {
        // Take back the thing nearest the crosshair.
        int best = -1;
        double close = 2.6;
        for (size_t k = 0; k < base->pieces.size(); ++k)
            if (!pieceInfo(Piece(base->pieces[k].piece)).structure)
                if (const double d = glm::distance(base->at + base->axes * dvec3(base->pieces[k].at), at); d < close) {
                    close = d;
                    best = int(k);
                }
        if (best >= 0) {
            for (const auto& [it, n] : pieceInfo(Piece(base->pieces[size_t(best)].piece)).cost)
                if (n > 0)
                    give(it, n / 2 + 1, true);
            base->pieces.erase(base->pieces.begin() + best);
            m_sounds->flat("gear/velcro", 0.6f);
        } else if (hit.hit)
            m_solids->shot(fromCentre(m_eye + m_frame.dirToWorld(m_ahead) * (11.0 * double(hit.fraction))), m_ahead, 6.0e5f);
    }
}

// ---- Inside ----

void Game::aboard(float dt)
{
    look(dt);
    using K = redline::Key;
    const Interior& in = type().inside;
    const bool free = m_panel == Panel::None;
    auto down = [&](K k) { return free && m_window.isKeyDown(k); };
    const vec3 fwd(std::sin(m_yaw), 0, -std::cos(m_yaw)), side(-fwd.z, 0, fwd.x);
    vec3 want = fwd * float(down(K::W) - down(K::S)) + side * float(down(K::D) - down(K::A));
    if (glm::length(want) > 0.01f)
        want = glm::normalize(want) * (down(K::LeftShift) ? 5.6f : 3.0f);
    m_velocity += (want - m_velocity) * std::min(1.0f, dt * 10);
    const vec3 before = m_inside;
    m_inside = in.walk(m_inside, m_velocity * dt);
    m_step += double(glm::distance(before, m_inside));
    m_bob += glm::distance(before, m_inside);
    if (m_step > 1.5) {
        m_step = 0;
        m_sounds->flat("steps/concrete_walk", 0.25f);
    }
    m_guard = std::min(100.0f, m_guard + dt * 20);
    m_shield = std::min(100.0f, m_shield + dt * 8);
    m_health = std::min(100.0f, m_health + dt * 1.0f);
    // Fires and leaks to see to
    const bool hold = down(K::E);
    for (size_t i = 0; i < m_ship.fires.size(); ++i)
        if (glm::distance(vec3(m_ship.fires[i]), m_inside) < 2.3f) {
            m_prompt = "Hold E  Put out the fire";
            if (hold) {
                m_ship.fires[i].w -= dt * 0.7f;
                m_sounds->loop("fire/relief_valve_1", 0.5f, 1.2f);
                if (m_ship.fires[i].w <= 0)
                    m_ship.fires.erase(m_ship.fires.begin() + ptrdiff_t(i));
            }
            return;
        }
    for (size_t i = 0; i < m_ship.breaches.size(); ++i)
        if (glm::distance(vec3(m_ship.breaches[i]), m_inside) < 1.9f) {
            m_prompt = have(Item::Plate) > 0 ? "Hold E  Weld a plate over the breach" : "A breach. You need a hull plate (10 iron at the workbench).";
            if (hold && have(Item::Plate) > 0) {
                m_ship.breaches[i].w -= dt * 0.5f;
                m_sounds->loop("power/spark_1", 0.5f);
                if (m_ship.breaches[i].w <= 0) {
                    take(Item::Plate, 1);
                    m_ship.breaches.erase(m_ship.breaches.begin() + ptrdiff_t(i));
                    m_ship.hull = std::min(type().hull, m_ship.hull + type().hull * 0.2f);
                    say("Sealed.");
                }
            }
            return;
        }
    for (Person& c : m_crew)
        if (glm::distance(vec3(c.at), m_inside) < 1.7f) {
            m_prompt = "E  Talk to " + c.name;
            if (free && m_window.wasKeyPressed(K::E))
                talkTo(c);
            return;
        }
    const int s = in.stationNear(m_inside, fwd);
    if (s < 0 || !free)
        return;
    const Station& st = in.stations[size_t(s)];
    m_prompt = "E  " + st.label;
    if (st.use == Use::Engine && m_ship.engineHurt > 0.02f)
        m_prompt = "E  Repair the engine (1 circuit)";
    if (!m_window.wasKeyPressed(K::E))
        return;
    m_sounds->flat("gear/switch", 0.5f);
    switch (st.use) {
    case Use::Pilot:
        m_mode = Mode::Flying;
        m_yaw = m_pitch = 0;
        m_stick = {0, 0};
        if (m_landing == Landing::Landed)
            say(m_ship.thruster ? "G to take off." : "No thruster. The wreck to the north may have one.");
        break;
    case Use::Map: m_panel = Panel::Map; break;
    case Use::Storage: m_panel = Panel::Bag; break;
    case Use::Workbench: m_panel = Panel::Craft; break;
    case Use::Refiner: refuel(); break;
    case Use::Bed:
        m_health = 100;
        m_time += m_near >= 0 ? kDaySeconds * 0.35 : 60;
        m_fade = 1;
        if (m_landing == Landing::Landed && m_near >= 0) {
            m_wakePlanet = m_near;
            m_wakePlace = fromCentre(m_shipAt + m_shipAxes * dvec3(type().ramp));
            m_wakeSystem = m_system.at;
        }
        say("You sleep to the sound of the hull ticking.");
        saveNow();
        break;
    case Use::Engine:
        if (m_ship.engineHurt > 0.02f) {
            if (take(Item::Circuit, 1)) {
                m_ship.engineHurt = 0;
                say("The engine clears its throat and runs.");
            } else
                say("You need a circuit.");
        } else
            m_panel = Panel::Ship;
        break;
    case Use::Lift:
        m_inside = in.stations[size_t(st.arg)].at;
        m_fade = 0.7f;
        break;
    case Use::Missions: m_panel = Panel::Catalogue; break;
    case Use::Hatch:
        if (m_landing == Landing::Landed && m_near >= 0) {
            m_mode = Mode::OnFoot;
            const dvec3 out = m_shipAt + m_shipAxes * dvec3(type().ramp);
            m_at = m_globes[size_t(m_near)]->onGround(out, 0.15);
            m_headAhead = m_shipAxes * dvec3(-1, 0, 0);
            m_yaw = 0;
            m_velocity = vec3(0);
            m_fade = 0.9f;
            anchor(true);
            m_sounds->flat("city/bus_door", 0.6f);
        } else if (m_landing == Landing::Docked)
            dock();
        else
            say("Not until you are on the ground.");
        break;
    case Use::Airlock:
        if (m_landing == Landing::Air && (m_near < 0 || world().altitude(m_shipAt) > 12000)) {
            m_mode = Mode::Eva;
            m_shipVelocity = dvec3(0);
            m_throttle = 0;
            m_auto = m_pulse = false;
            m_at = m_shipAt + m_shipAxes * dvec3(double(type().width) * 0.4 + 4, 1, 0);
            m_velocity = vec3(0);
            m_headAhead = m_shipAxes * dvec3(1, 0, 0);
            m_yaw = m_pitch = 0;
            m_fade = 1;
            m_frame.axes = m_shipAxes;
            anchor(true);
            m_sounds->flat("fire/relief_valve_2", 0.7f);
            say("Outside. W, A, S, D, Space and Ctrl to drift. E by the hull to come back in.", 7);
        } else
            say("The airlock only opens in open space.");
        break;
    default: break;
    }
}

void Game::inStation(float dt)
{
    look(dt);
    using K = redline::Key;
    const bool free = m_panel == Panel::None;
    auto down = [&](K k) { return free && m_window.isKeyDown(k); };
    const vec3 fwd(std::sin(m_yaw), 0, -std::cos(m_yaw)), side(-fwd.z, 0, fwd.x);
    vec3 want = fwd * float(down(K::W) - down(K::S)) + side * float(down(K::D) - down(K::A));
    if (glm::length(want) > 0.01f)
        want = glm::normalize(want) * (down(K::LeftShift) ? 6.0f : 3.2f);
    m_velocity += (want - m_velocity) * std::min(1.0f, dt * 10);
    const vec3 before = m_inside;
    m_inside = m_hall.walk(m_inside, m_velocity * dt);
    m_step += double(glm::distance(before, m_inside));
    m_bob += glm::distance(before, m_inside);
    if (m_step > 1.5) {
        m_step = 0;
        m_sounds->flat("steps/concrete_walk", 0.3f);
    }
    m_health = std::min(100.0f, m_health + dt * 4);
    m_shield = m_guard = 100;
    const int s = m_hall.stationNear(m_inside, fwd);
    if (s < 0 || !free)
        return;
    const Station& st = m_hall.stations[size_t(s)];
    m_prompt = "E  " + st.label;
    if (!m_window.wasKeyPressed(K::E))
        return;
    m_sounds->flat("gear/switch", 0.5f);
    switch (st.use) {
    case Use::Trader: m_panel = Panel::Trade; m_page = st.label == "Trade goods" ? 0 : 1; break;
    case Use::Shipyard: m_panel = Panel::Yard; break;
    case Use::Missions: m_panel = Panel::Catalogue; break;
    case Use::Map: m_panel = Panel::Map; break;
    case Use::Workbench: m_panel = Panel::Craft; break;
    case Use::Refiner: refuel(); break;
    case Use::Bed: m_health = 100; m_fade = 1; saveNow(); say("Clean sheets. You had forgotten."); break;
    case Use::Hatch: undock(); break;
    default: break;
    }
}

void Game::eva(float dt)
{
    look(dt);
    using K = redline::Key;
    const bool free = m_panel == Panel::None;
    auto down = [&](K k) { return free && m_window.isKeyDown(k); };
    const vec3 a = m_ahead, up(0, 1, 0), side = glm::normalize(glm::cross(a, up) + vec3(1e-4f, 0, 0));
    const vec3 push = a * float(down(K::W) - down(K::S)) + side * float(down(K::D) - down(K::A)) + up * float(down(K::Space) - down(K::LeftControl));
    m_velocity += push * dt * 7.0f;
    m_velocity *= std::exp(-dt * 0.35f);
    if (glm::length(push) > 0.1f)
        m_sounds->loop("fire/relief_valve_1", 0.2f, 0.8f, 900);
    m_at += m_frame.dirToWorld(m_velocity) * double(dt);
    if (free)
        tools(dt);
    const vec3 l = vec3(glm::transpose(m_shipAxes) * (m_at - m_shipAt));
    if (std::abs(l.x) < type().width * 0.5f + 4 && std::abs(l.y) < type().height + 5 && std::abs(l.z) < type().length * 0.5f + 5) {
        m_prompt = "E  Back through the airlock";
        if (free && m_window.wasKeyPressed(K::E)) {
            m_mode = Mode::Aboard;
            m_inside = type().inside.entry;
            for (const Station& s : type().inside.stations)
                if (s.use == Use::Airlock)
                    m_inside = s.at;
            m_yaw = 0;
            m_pitch = 0;
            m_fade = 1;
            m_velocity = vec3(0);
            m_sounds->flat("fire/relief_valve_2", 0.7f);
        }
    }
}

} // namespace farwake
