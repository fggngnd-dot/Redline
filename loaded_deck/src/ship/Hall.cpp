#include "Hall.h"

#include "../Core.h"
#include "Cabin.h"

#include <redline/MeshBuilder.h>

namespace deck {
using namespace hall;
using redline::Material;

namespace hall {
const std::vector<Spot>& spots()
{
    static const std::vector<Spot> all = [] {
        std::vector<Spot> s;
        s.push_back({Thing::Roulette, {0.4f, 0, -1.2f}, 0.0f, {1.45f, 1, 0.75f}});
        s.push_back({Thing::Craps, {-4.6f, 0, 4.2f}, kPi * 0.5f, {1.9f, 1, 0.8f}});
        s.push_back({Thing::Blackjack, {5.0f, 0, 1.2f}, -kPi * 0.5f, {1.0f, 1, 0.62f}});
        s.push_back({Thing::Blackjack, {5.0f, 0, 5.8f}, -kPi * 0.5f, {1.0f, 1, 0.62f}});
        for (int island = 0; island < 2; ++island) // machines back to back
            for (int k = 0; k < 5; ++k)
                for (int side = 0; side < 2; ++side)
                    s.push_back({Thing::Slot, {(island ? 2.8f : -2.8f) + (float(k) - 2.0f) * 0.62f, 0, 12.6f + (side ? 0.27f : -0.27f)}, side ? 0.0f : kPi, {0.27f, 1, 0.27f}});
        s.push_back({Thing::Pusher, {-9.9f, 0, 12.0f}, kPi * 0.5f, {0.56f, 1, 0.5f}});
        s.push_back({Thing::Bar, {-2.45f, 0, -16.9f}, 0.0f, {2.45f, 1, 0.42f}});
        s.push_back({Thing::Bar, {2.45f, 0, -16.9f}, 0.0f, {2.45f, 1, 0.42f}});
        s.push_back({Thing::Cashier, {-6.6f, 0, 19.5f}, kPi, {2.0f, 1, 0.5f}});
        s.push_back({Thing::CrewDoor, {8.0f, 0, 19.9f}, kPi, {0.6f, 1, 0.1f}});
        s.push_back({Thing::Gangway, {0.0f, 0, 19.9f}, kPi, {1.2f, 1, 0.1f}});
        s.push_back({Thing::DeckDoor, {11.0f, 0, 0.0f}, -kPi * 0.5f, {0.45f, 1, 0.1f}}); // from the hall
        s.push_back({Thing::DeckDoor, {11.55f, 0, 0.0f}, kPi * 0.5f, {0.45f, 1, 0.1f}}); // and from the deck
        s.push_back({Thing::Pool, {12.72f, -0.05f, 3.0f}, 0.0f, {0.66f, 1, 1.16f}});
        s.push_back({Thing::CabinDoor, cabin::kHallDoor, 0.0f, {0.45f, 1, 0.1f}});
        s.push_back({Thing::CabinDoor, cabin::kCabinDoor, kPi, {0.45f, 1, 0.1f}});
        s.push_back({Thing::Stud, cabin::kTable, 0.0f, {cabin::kTableR, 1, cabin::kTableR}});
        return s;
    }();
    return all;
}
} // namespace hall

namespace {
constexpr glm::vec3 kWarm{1.0f, 0.74f, 0.46f};
constexpr glm::vec3 kHooks[] = {{0.0f, kCoffer - 0.45f, 0.0f},  {0.0f, kCoffer - 0.60f, -5.0f}, {0.0f, kCoffer - 0.60f, 5.0f}, {-4.4f, kCeiling, 14.6f},
                                {4.4f, kCeiling, 14.6f}, {-3.4f, kCeiling, -12.4f}, {3.4f, kCeiling, -12.4f}};
} // namespace

Hall::Hall(const Kit& kit) : m_kit(kit)
{
    for (const redline::MeshData& d : buildHallShell(kit))
        m_room.push_back(std::make_unique<redline::Mesh>(d));
    m_panes = std::make_unique<redline::Mesh>(buildHallPanes());
    // The club's name over the bar.
    using namespace redline::neon;
    Sign sign;
    float w = 0.0f;
    const auto name = strokeText("The Fathom Club", Lettering::Script, 0.42f, &w);
    sign.onHour = sign.offHour = 0.0f; // always lit
    addTubes(sign, name, Gas::Neon, 0, glm::translate(glm::mat4(1.0f), {-w * 0.5f, 3.42f, -kHalfZ + 0.62f}));
    addTubes(sign, border({w + 0.7f, 0.80f}, 0.38f), Gas::Turquoise, 0, glm::translate(glm::mat4(1.0f), {0.0f, 3.60f, -kHalfZ + 0.58f}));
    redline::MeshData tubes;
    buildMesh(sign, tubes);
    m_neon = std::make_unique<redline::Mesh>(tubes);
    m_neonLights = tubeLights(sign, 3);
}

void Hall::step(float dt, const glm::vec3& g)
{
    // Pendulums about 1.2 m long, lightly damped: they swing past where they
    // will hang, and never quite stop while she rolls.
    const glm::vec2 hang{std::atan2(g.x, -g.y), std::atan2(g.z, -g.y)};
    const float h = dt * 0.25f;
    for (int i = 0; i < 4; ++i) {
        m_swingRate += (kG / 1.2f * (hang - m_swing) - 0.35f * m_swingRate) * h;
        m_swing += m_swingRate * h;
    }
}

void Hall::draw(const Stage& s, float seconds) const
{
    for (const auto& m : m_room)
        s.put(m.get(), glm::vec3(0.0f));
    s.put(m_neon.get(), glm::vec3(0.0f), glm::mat3(1.0f), {1.0f, 0, 0, 0}); // x: how lit the tubes are
    s.put(m_panes.get(), glm::vec3(0.0f), glm::mat3(1.0f), {0, 0, 0, 32.0f});
    for (const auto& t : m_neonLights)
        s.strip(t.centre - t.half, t.centre + t.half, t.color, t.radius);
    const glm::mat3 swing(glm::rotate(glm::mat4(1.0f), m_swing.x, glm::vec3(0, 0, 1)) * glm::rotate(glm::mat4(1.0f), -m_swing.y, glm::vec3(1, 0, 0)));
    int i = 0;
    for (const glm::vec3& h : kHooks) {
        putKit(s, m_kit, "chandelier", h, swing);
        const float dip = 1.0f - 0.03f * std::sin(seconds * 7.3f + float(i++)); // the ship's own current
        s.lamp(h + swing * glm::vec3(0, -0.85f, 0), kWarm * 9.0f * dip, 11.0f);
    }
    // The cove's glow, in four strokes round the oval.
    const glm::vec2 c = kCofferHalf * 0.86f;
    const glm::vec3 pink = glm::vec3(1.0f, 0.30f, 0.24f) * 2.2f;
    constexpr float y = kCeiling + 0.55f;
    for (float side : {-1.0f, 1.0f}) {
        s.strip({side * c.x, y, -c.y * 0.6f}, {side * c.x, y, c.y * 0.6f}, pink, 6.0f);
        s.strip({-c.x * 0.5f, y, side * c.y}, {c.x * 0.5f, y, side * c.y}, pink, 6.0f);
        for (float z = -17.0f; z <= 17.5f; z += 3.4f)
            s.spot({side * 9.0f, kCeiling - 0.05f, z}, {0, -1, 0}, kWarm * 11.0f, 6.0f, 0.75f, 0.30f);
        for (float z = -18.0f; z <= 18.1f; z += 6.0f)
            s.lamp({side * (kHalfX + 1.6f), 3.3f, z}, kWarm * 2.2f, 6.0f);
    }
    for (const glm::vec3& p : kHallColumns)
        s.lamp(p + glm::vec3(p.x > 0 ? -0.5f : 0.5f, 3.65f, 0), kWarm * 0.9f, 3.0f);
    for (float x : {-3.4f, 0.0f, 3.4f}) // along the bar's shelves
        s.lamp({x, 2.75f, -kHalfZ + 0.75f}, glm::vec3(0.45f, 0.95f, 0.90f) * 1.6f, 4.0f);
    for (const Spot& p : spots()) {
        if (p.thing == Thing::Bar) {
            putKit(s, m_kit, "bar_counter", p.at, yawed(p.yaw));
            for (int k = 0; k < 4; ++k)
                putKit(s, m_kit, "bar_stool", p.at + glm::vec3(-1.8f + 1.2f * float(k), 0, 0.85f), yawed(0.4f * float((k * 7) % 5) - 0.8f));
        } else if (p.thing == Thing::Cashier)
            s.lamp(p.at + glm::vec3(0, 2.4f, 0.1f), kWarm * 3.0f, 3.5f);
        else if (p.thing == Thing::Roulette || p.thing == Thing::Craps || p.thing == Thing::Blackjack)
            s.spot(p.at + glm::vec3(0, 3.6f, 0), {0, -1, 0}, glm::vec3(1.0f, 0.86f, 0.66f) * 26.0f, 5.5f, 0.62f, 0.34f);
    }
}

redline::MeshData Hall::solid()
{
    redline::MeshBuilder b;
    auto box = [&](const glm::vec3& lo, const glm::vec3& hi) { b.box(lo, hi, glm::vec3(1.0f), Material::Plain); };
    constexpr float X = kHalfX, Z = kHalfZ;
    box({-X - 1, -1, -Z - 1}, {X + 0.1f, 0, Z + 1});
    box({-X - 1, 0, -Z - 1}, {-X, 5, Z + 1});
    box({X, 0, -Z - 2}, {X + 0.55f, 5, Z + 2});
    box({X, -1, -Z - 2}, {X + 2.95f, -0.05f, Z + 2}); // the promenade, its rail and its ends
    box({X + 2.86f, -0.05f, -Z - 2}, {X + 3.2f, 5, Z + 2});
    for (float s : {-1.0f, 1.0f})
        box({X, -0.05f, s * (Z + 1.0f) - 0.2f}, {X + 3, 5, s * (Z + 1.0f) + 0.2f});
    box({-X, 0, -Z - 1}, {X, 5, -Z});
    box({-X, 0, Z}, {X, 5, Z + 1});
    box({-5.2f, 0, -Z}, {5.2f, 1.5f, -Z + 0.6f});
    for (const glm::vec3& c : kHallColumns)
        box(c + glm::vec3(-0.34f, 0, -0.34f), c + glm::vec3(0.34f, 4, 0.34f));
    for (const Spot& s : spots()) {
        if (s.thing == Thing::CrewDoor || s.thing == Thing::Gangway || s.thing == Thing::DeckDoor || s.thing == Thing::CabinDoor || s.thing == Thing::Stud)
            continue;
        const glm::vec3 h = std::abs(std::sin(s.yaw)) > 0.7f ? glm::vec3(s.half.z, 1.2f, s.half.x) : glm::vec3(s.half.x, 1.2f, s.half.z);
        box(s.at - glm::vec3(h.x, 0, h.z), s.at + h);
    }
    return std::move(b.data());
}

} // namespace deck
