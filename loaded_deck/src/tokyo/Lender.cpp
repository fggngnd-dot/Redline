#include "Lender.h"

#include "../Look.h"
#include "Signs.h"
#include "Wall.h"

#include <redline/Log.h>

namespace deck::tokyo {

namespace {
constexpr glm::vec2 kStreet{-781.0f, 667.0f}; // "lender_street" in the timetable
constexpr float kProud = 0.16f;               // how far his front stands off the wall
}

Lender::Lender(City& city)
{
    float best = 1e9f;
    for (Lot& l : city.lots) {
        if (l.height <= 0.0f || l.kind == 2 || glm::distance(l.middle, kStreet) > 90.0f)
            continue;
        for (size_t i = 0; i < l.points.size(); ++i) {
            const Frame f = wallOf(l, i);
            if (l.street[i] <= 0.0f || f.length < 4.4f)
                continue;
            const glm::vec3 p = f.at(f.length * 0.5f, kPave, 0.0f);
            const float d = glm::distance(glm::vec2(p.x, p.z), kStreet);
            if (d < best && city.pavement({p.x + f.n.x * 1.2f, p.z + f.n.z * 1.2f})) {
                best = d;
                m_door = p;
                m_right = f.t;
                m_out = f.n;
            }
        }
    }
    if (best > 1e8f)
        redline::log::error("The lender has no house");
}

void Lender::clearFront(City& city) const
{
    for (float x : {-3.0f, 0.0f, 3.0f})
        for (float z : {-3.0f, 0.0f, 3.0f})
            if (auto* c = city.cellFor({m_door.x + x, m_door.z + z})) {
                std::erase_if(c->sets, [&](const City::Set& s) { return glm::distance(s.at, m_door) < 3.2f; });
                std::erase_if(c->blocks, [&](const City::Block& b) { return glm::distance(b.at, glm::vec2(m_door.x, m_door.z)) < 3.0f; });
            }
}

void Lender::build()
{
    const Look& l = look();
    const Skin wood = cloth(l.darkWood, {0.30f, 0.22f, 0.17f}), pale = cloth(l.darkWood, {0.62f, 0.50f, 0.36f}), stone = cloth(l.plaster, {0.32f, 0.32f, 0.31f}),
               red{{0.62f, 0.09f, 0.05f}, redline::Material::Plain, -1};
    Geo g, lit;
    // x along the wall, z out of it. A timber front with a lattice, a sliding door and a curtain over it.
    g.block({-2.1f, 0, -0.05f}, {2.1f, 0.42f, kProud}, 0.01f, stone);
    g.block({-2.1f, 2.72f, -0.05f}, {2.1f, 3.05f, kProud + 0.04f}, 0.01f, wood);
    for (float x : {-2.1f, -0.62f, 0.62f, 1.98f})
        g.block({x, 0, -0.05f}, {x + 0.12f, 2.75f, kProud + 0.03f}, 0.008f, wood);
    lit.face({-2.0f, 0.42f, 0.02f}, {-0.6f, 0.42f, 0.02f}, {-0.6f, 2.72f, 0.02f}, {-2.0f, 2.72f, 0.02f}, glow({0.30f, 0.185f, 0.085f}));
    lit.face({0.7f, 0.42f, 0.02f}, {2.0f, 0.42f, 0.02f}, {2.0f, 2.72f, 0.02f}, {0.7f, 2.72f, 0.02f}, glow({0.30f, 0.185f, 0.085f}));
    for (float s : {-1.98f, 0.76f})
        for (int k = 0; k < 20; ++k)
            g.block({s + 0.064f * float(k), 0.42f, 0.05f}, {s + 0.064f * float(k) + 0.026f, 2.72f, 0.09f}, 0.003f, pale);
    g.block({-0.50f, 0, 0.0f}, {0.62f, 2.72f, 0.05f}, 0.005f, pale); // the door
    lit.face({-0.40f, 1.0f, 0.056f}, {0.52f, 1.0f, 0.056f}, {0.52f, 2.1f, 0.056f}, {-0.40f, 2.1f, 0.056f}, glow({0.24f, 0.15f, 0.07f}));
    for (float x : {-0.42f, -0.12f, 0.18f, 0.48f})
        g.block({x, 0.95f, 0.05f}, {x + 0.03f, 2.15f, 0.075f}, 0.003f, pale);
    for (int k = 0; k < 3; ++k) // the split curtain
        g.block({-0.46f + 0.36f * float(k), 1.92f, 0.13f}, {-0.12f + 0.36f * float(k), 2.62f, 0.14f}, 0.003f, cloth(l.wool, {0.10f, 0.10f, 0.22f}));
    for (float x : {-1.0f, 1.12f}) { // lanterns
        lit.turned({x, 1.86f, 0.42f}, {{0.09f, 0}, {0.17f, 0.10f}, {0.19f, 0.26f}, {0.17f, 0.42f}, {0.09f, 0.52f}}, glow({2.0f, 0.42f, 0.16f}), 28);
        g.turned({x, 1.82f, 0.42f}, {{0.0f, 0}, {0.095f, 0}, {0.095f, 0.05f}, {0, 0.05f}}, wood, 20);
        g.turned({x, 2.37f, 0.42f}, {{0.0f, 0}, {0.095f, 0}, {0.095f, 0.05f}, {0, 0.05f}}, wood, 20);
        g.bar({{x, 2.42f, 0.42f}, {x, 2.85f, 0.42f}, {x, 2.85f, 0.1f}}, 0.012f, finish::gunmetal(), 6);
    }
    g.block({-0.7f, 0.0f, 0.18f}, {0.8f, 0.06f, 0.62f}, 0.01f, stone);
    redline::MeshData tubes;
    if (const SignEntry* e = findSign("asayake_shoji")) {
        const glm::mat4 side(glm::vec4(0, 0, 1, 0), glm::vec4(0, 1, 0, 0), glm::vec4(-1, 0, 0, 0), glm::vec4(2.45f, 3.2f + e->size.y * 0.5f, e->size.x * 0.5f + 0.2f, 1));
        addSignBody(g, *e, side);
        for (const redline::neon::Sign& s : placeSign(*e, 9, side)) {
            redline::neon::buildMesh(s, tubes);
            for (const auto& t : redline::neon::tubeLights(s, 2))
                m_glow.push_back(t);
        }
    }
    m_front = std::make_unique<redline::Mesh>(g.data());
    m_lit = std::make_unique<redline::Mesh>(lit.data());
    if (!tubes.indices.empty())
        m_tubes = std::make_unique<redline::Mesh>(tubes);
}

bool Lender::atDoor(const glm::vec3& feet) const
{
    const glm::vec3 d = feet - m_door;
    return std::abs(glm::dot(d, m_right)) < 1.3f && std::abs(glm::dot(d, m_out)) < 1.8f && std::abs(d.y) < 1.5f;
}

void Lender::draw(const People& people, const glm::vec3& eye, float seconds, float nightLights, std::vector<redline::MeshInstance>& out,
                  std::vector<redline::LocalLight>& lights, std::vector<glm::vec4>& bones) const
{
    if (glm::distance(eye, m_door) > 160.0f)
        return;
    Stage s;
    s.turn = glm::mat3(m_right, glm::vec3(0, 1, 0), m_out);
    s.at = m_door;
    s.out = &out;
    s.lights = &lights;
    s.bones = &bones;
    s.put(m_front.get(), glm::vec3(0.0f));
    s.put(m_lit.get(), glm::vec3(0.0f));
    s.put(m_tubes.get(), glm::vec3(0.0f), glm::mat3(1.0f), {1, 0, 0, 0});
    for (const auto& t : m_glow)
        s.strip(t.centre - t.half, t.centre + t.half, t.color * 0.35f, std::min(t.radius, 9.0f));
    for (float x : {-1.0f, 1.12f})
        s.lamp({x, 2.1f, 0.75f}, glm::vec3(1.0f, 0.32f, 0.12f) * (2.2f + 0.8f * nightLights), 4.0f);
    Person p;
    p.dress = Dress::Salaryman;
    p.stance = Stance::Move;
    p.at = {-2.45f, 0, 0.95f}; // his man, clear of anyone at the door
    p.yaw = 0.55f;
    p.seed = 5309;
    people.draw(s, p, eye, seconds);
}

} // namespace deck::tokyo
