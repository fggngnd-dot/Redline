#include "Landmarks.h"

#include <string_view>
#include <redline/Log.h>
#include <redline/Model.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>

#include <glm/gtc/matrix_transform.hpp>

namespace deck::tokyo {

namespace {
struct Site {
    const char* name;
    glm::vec2 at;
    float yaw;             // degrees; the front looks along (sin, cos)
    float up;              // the ground it stands on
    glm::vec2 lo, hi;      // the plan, own axes: nothing else is built here
    float closeUp;         // metres: the full model inside this
    float height;
};
// From tokyo_landmarks.json. The temple keeps its yard open in front, the theatres a forecourt.
constexpr Site kSites[] = {{"tower", {-1771.0f, 1437.9f}, -31.7f, kPave, {-47, -47}, {47, 47}, 420.0f, 333.0f},
                           {"clock_store", {-0.5f, -9.7f}, 0.0f, kPave, {-21.6f, -21.4f}, {21.6f, 15.6f}, 130.0f, 45.0f},
                           {"glass_cylinder", {-35.0f, 41.6f}, 140.0f, kPave, {-6.6f, -8.6f}, {6.6f, 6.6f}, 120.0f, 48.0f},
                           {"round_theatre", {-186.0f, -212.0f}, 60.0f, kPave, {-23, -31}, {23, 50}, 130.0f, 34.0f},
                           {"kabuki_theatre", {272.0f, 194.0f}, -53.0f, kPave, {-31, -30}, {31, 50}, 140.0f, 23.0f},
                           {"tsukiji_temple", {654.9f, 561.3f}, -135.7f, kPave, {-43.5f, -34}, {43.5f, 92}, 150.0f, 34.0f},
                           {"lift_bridge", {892.2f, 1030.8f}, -53.1f, 0.05f, {-125, -13}, {125, 13}, 180.0f, 15.0f}};

glm::mat3 turned(float degrees) { return glm::mat3(glm::rotate(glm::mat4(1.0f), radians(degrees), glm::vec3(0, 1, 0))); }
glm::vec3 placed(const Site& s) { return {s.at.x, s.up, s.at.y}; }

bool inside(const std::vector<glm::vec2>& poly, glm::vec2 p)
{
    bool in = false;
    for (size_t a = 0, b = poly.size() - 1; a < poly.size(); b = a++)
        if ((poly[a].y > p.y) != (poly[b].y > p.y) && p.x < (poly[b].x - poly[a].x) * (p.y - poly[a].y) / (poly[b].y - poly[a].y) + poly[a].x)
            in = !in;
    return in;
}
} // namespace

void Landmarks::clearGround(City& city)
{
    for (const Site& s : kSites) {
        const glm::mat3 back = glm::transpose(turned(s.yaw));
        const int gone = city.clear([&](const Lot& l) {
            if (glm::distance(l.middle, s.at) > 260.0f)
                return false;
            for (size_t i = 0; i < l.points.size(); ++i) { // its walls cross the plan
                const glm::vec2 a = l.points[i], b = l.points[(i + 1) % l.points.size()];
                const int n = 1 + int(glm::distance(a, b) / 1.5f);
                for (int k = 0; k < n; ++k) {
                    const glm::vec2 p = glm::mix(a, b, float(k) / float(n)) - s.at;
                    const glm::vec3 q = back * glm::vec3(p.x, 0, p.y);
                    if (q.x > s.lo.x + 0.4f && q.x < s.hi.x - 0.4f && q.z > s.lo.y + 0.4f && q.z < s.hi.y - 0.4f)
                        return true;
                }
            }
            return inside(l.points, s.at);
        });
        redline::log::info(std::string(s.name) + ": " + std::to_string(gone) + " buildings make way");
    }
    // The map's two roads over the lifting bridge are wider than the bridge: 8.4 m
    // each way between its kerbs, or cars run through the girders.
    for (const Site& s : kSites) {
        if (std::string_view(s.name) != "lift_bridge")
            continue;
        const glm::mat3 turn = turned(s.yaw);
        for (Road& r : city.roads) {
            int on = 0;
            for (glm::vec2& p : r.points) {
                glm::vec3 q = glm::transpose(turn) * glm::vec3(p.x - s.at.x, 0, p.y - s.at.y);
                if (std::abs(q.x) > 126.0f || std::abs(q.z) > 6.0f)
                    continue;
                q.z = q.z > 0.0f ? 4.2f : -4.2f;
                const glm::vec3 w = turn * q;
                p = s.at + glm::vec2(w.x, w.z);
                ++on;
            }
            if (on > 1 && r.bridge)
                r.width = 8.4f;
        }
    }
}

bool Landmarks::grounds(glm::vec2 p)
{
    for (const Site& s : kSites) {
        const glm::vec3 q = glm::transpose(turned(s.yaw)) * glm::vec3(p.x - s.at.x, 0, p.y - s.at.y);
        if (q.x > s.lo.x - 1.0f && q.x < s.hi.x + 1.0f && q.z > s.lo.y - 1.0f && q.z < s.hi.y + 1.0f)
            return true;
    }
    return false;
}

bool Landmarks::load(redline::TextureLibrary& lib)
{
    std::vector<std::string> names;
    std::vector<redline::MeshData> parts;
    std::string error;
    if (!redline::loadGltfParts(redline::assetPath("deck/models/tokyo_landmarks.gltf"), lib, names, parts, {}, &error)) {
        redline::log::error("tokyo_landmarks.gltf: " + error);
        return false;
    }
    m_things.resize(std::size(kSites));
    for (size_t i = 0; i < names.size(); ++i) {
        const std::string& n = names[i];
        const std::string whole = n.substr(0, n.find('.')), rest = n.size() > whole.size() ? n.substr(whole.size() + 1) : "";
        for (size_t k = 0; k < std::size(kSites); ++k) {
            const bool far = whole == std::string(kSites[k].name) + "_far";
            if ((!far && whole != kSites[k].name) || rest == "bulbs")
                continue;
            Part p;
            p.data = std::move(parts[i]);
            if (rest == "lit")
                for (redline::Vertex& v : p.data.vertices) {
                    v.material = float(redline::Material::Sign);
                    v.color *= 0.45f;
                }
            if (rest == "glass") {
                const bool clear = whole == "glass_cylinder";
                p.flags = clear ? 32.0f : 0.0f;
                for (redline::Vertex& v : p.data.vertices)
                    v.material = float(clear ? redline::Material::Glass : redline::Material::CarGlass);
            }
            Thing& t = m_things[k];
            (rest == "hand_hour" ? t.hour : rest == "hand_minute" ? t.minute : (far ? t.far : t.near).emplace_back()) = std::move(p);
            break;
        }
    }
    return true;
}

void Landmarks::upload(redline::physics::PhysicsWorld& physics)
{
    for (size_t k = 0; k < m_things.size(); ++k) {
        Thing& t = m_things[k];
        const glm::mat3 turn = turned(kSites[k].yaw);
        JPH::TriangleList tris;
        for (Part& p : t.far) // the far model is what you walk into
            for (size_t i = 0; i + 2 < p.data.indices.size(); i += 3) {
                JPH::Float3 v[3];
                for (size_t c = 0; c < 3; ++c) {
                    const glm::vec3 q = turn * (p.data.vertices[p.data.indices[i + c]].position + p.data.origin) + placed(kSites[k]);
                    v[c] = JPH::Float3(q.x, q.y, q.z);
                }
                tris.push_back(JPH::Triangle(v[0], v[1], v[2]));
            }
        if (!tris.empty())
            physics.addStatic(JPH::MeshShapeSettings(tris).Create().Get(), glm::vec3(0.0f));
        for (std::vector<Part>* set : {&t.near, &t.far})
            for (Part& p : *set)
                p.mesh = std::make_unique<redline::Mesh>(p.data);
        for (Part* p : {&t.hour, &t.minute})
            if (!p->data.indices.empty())
                p->mesh = std::make_unique<redline::Mesh>(p->data);
    }
}

void Landmarks::draw(const glm::vec3& eye, float hour, float seconds, float nightLights, std::vector<redline::MeshInstance>& out, std::vector<redline::LocalLight>& lights) const
{
    for (size_t k = 0; k < m_things.size(); ++k) {
        const Site& s = kSites[k];
        const glm::mat3 turn = turned(s.yaw);
        const glm::vec3 at = placed(s);
        const float far = glm::distance(glm::vec2(eye.x, eye.z), s.at);
        const bool near = far < s.closeUp;
        auto put = [&](const Part& p, const glm::vec3& where, const glm::mat3& r, float level = 1.0f) {
            redline::MeshInstance i;
            i.mesh = p.mesh.get();
            i.rotation = turn * r;
            i.position = at + turn * where;
            i.params = {level, 0, 0, p.flags};
            out.push_back(i);
        };
        for (const Part& p : near ? m_things[k].near : m_things[k].far)
            put(p, {}, glm::mat3(1.0f));
        if (near && m_things[k].hour.mesh) { // the clock tells the right time, on all four sides
            const glm::vec3 dial{1.85f, 35.75f, 9.76f}, middle{1.85f, 35.75f, 6.6f};
            const float h = std::fmod(hour, 12.0f) / 12.0f * kTau, m = std::fmod(hour, 1.0f) * kTau;
            for (int side = 0; side < 4; ++side) {
                const glm::mat3 round = turned(90.0f * float(side));
                for (const auto& [part, angle] : {std::pair{&m_things[k].hour, h}, std::pair{&m_things[k].minute, m}}) {
                    const glm::mat3 hand = round * glm::mat3(glm::rotate(glm::mat4(1.0f), -angle, glm::vec3(0, 0, 1)));
                    put(*part, middle + round * (dial - middle) - hand * dial, hand);
                }
            }
        }
        if (nightLights < 0.02f || far > 900.0f)
            continue;
        auto flood = [&](const glm::vec3& p, const glm::vec3& to, const glm::vec3& color, float radius) {
            redline::LocalLight l;
            l.position = at + turn * p;
            l.direction = turn * glm::normalize(to - p);
            l.color = color * nightLights;
            l.radius = radius;
            l.cosOuter = 0.62f;
            l.cosInner = 0.90f;
            lights.push_back(l);
        };
        const glm::vec3 warm{1.0f, 0.78f, 0.50f}, cool{0.86f, 0.93f, 1.0f};
        const std::string name = s.name;
        if (name == "clock_store")
            for (float x : {-3.0f, 6.7f})
                flood({x, 28.6f, 13.0f}, {1.85f, 40.0f, 7.0f}, warm * 40.0f, 24.0f);
        else if (name == "tower") // working lamps at the feet; the rest of her is dark
            for (float x : {-42.6f, 42.6f})
                for (float z : {-42.6f, 42.6f})
                    flood({x * 1.12f, 0.6f, z * 1.12f}, {x * 0.75f, 34.0f, z * 0.75f}, warm * 70.0f, 60.0f);
        else if (name == "kabuki_theatre")
            for (float x : {-22.0f, -8.0f, 8.0f, 22.0f})
                flood({x, 1.0f, 36.0f}, {x * 0.8f, 14.0f, 24.0f}, warm * 34.0f, 34.0f);
        else if (name == "tsukiji_temple")
            for (float x : {-30.0f, -10.0f, 10.0f, 30.0f})
                flood({x, 0.6f, 40.0f}, {x * 0.7f, 18.0f, 10.0f}, cool * 34.0f, 48.0f);
        else if (name == "round_theatre")
            for (float x : {-16.0f, 0.0f, 16.0f})
                flood({x, 7.0f, 40.0f}, {x * 0.9f, 22.0f, 26.0f}, warm * 30.0f, 34.0f);
        else if (name == "lift_bridge")
            for (float x : {-90.0f, -55.0f, 55.0f, 90.0f})
                for (float z : {-9.0f, 9.0f})
                    flood({x, 0.6f, z}, {x, 10.0f, z * 1.5f}, warm * 16.0f, 24.0f);
    }
    (void)seconds;
}

} // namespace deck::tokyo
