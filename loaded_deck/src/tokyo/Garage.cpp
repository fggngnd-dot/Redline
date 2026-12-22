#include "Garage.h"

#include <redline/Log.h>
#include <redline/Model.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <tuple>

namespace deck {
using redline::Material;

// Sizes and pivots from assets/models/tokyo_vehicles.json.
const Garage::Spec& Garage::spec(Model m)
{
    static const std::vector<Spec> all = {
        {"taxi_small", "taxi", {1.577f, 1.566f, 3.981f}, {{"fl", {.603f, .302f, 1.19f}}, {"fr", {-.603f, .302f, 1.19f}}, {"rl", {.599f, .302f, -1.19f}}, {"rr", {-.599f, .302f, -1.19f}}},
         {-.31f, .88f, .28f}, {0, .5f, -.866f}, {{.508f, .62f, 1.867f}, {-.508f, .62f, 1.867f}}, {-.31f, .575f, -.03f}, 3, 970.0f},
        {"sedan_large", "saloon", {1.751f, 1.551f, 4.578f}, {{"fl", {.68f, .322f, 1.36f}}, {"fr", {-.68f, .322f, 1.36f}}, {"rl", {.69f, .322f, -1.33f}}, {"rr", {-.69f, .322f, -1.33f}}},
         {-.36f, .9f, .37f}, {0, .5f, -.866f}, {{.56f, .7f, 2.187f}, {-.56f, .7f, 2.187f}}, {-.36f, .585f, -.06f}, 3, 1330.0f},
        {"kei_van", "van", {1.525f, 1.52f, 2.977f}, {{"fl", {.545f, .245f, .83f}}, {"fr", {-.545f, .245f, .83f}}, {"rl", {.535f, .245f, -.84f}}, {"rr", {-.535f, .245f, -.84f}}},
         {-.29f, .92f, .88f}, {0, .7431f, -.6691f}, {{.405f, .56f, 1.427f}, {-.405f, .56f, 1.427f}}, {-.29f, .62f, .47f}, 2, 640.0f},
        {"three_wheel_truck", "three-wheeler", {1.99f, 1.93f, 5.025f}, {{"f", {0, .37f, 1.95f}}, {"rl", {.72f, .395f, -1.18f}}, {"rr", {-.72f, .395f, -1.18f}}},
         {-.36f, 1.19f, 1.83f}, {0, .6691f, -.7431f}, {{.455f, .865f, 2.397f}, {-.455f, .865f, 2.397f}}, {-.36f, .99f, 1.32f}, 2, 1450.0f},
        {"flatbed_truck", "lorry", {2.53f, 2.27f, 7.438f}, {{"fl", {.88f, .48f, 2.52f}}, {"fr", {-.88f, .48f, 2.52f}}, {"rl", {.86f, .48f, -1.78f}}, {"rr", {-.86f, .48f, -1.78f}}},
         {-.48f, 1.52f, 1.76f}, {0, .7431f, -.6691f}, {{.69f, 1.03f, 3.548f}, {-.69f, 1.03f, 3.548f}}, {-.48f, 1.27f, 1.34f}, 2, 4200.0f},
        {"city_bus", "bus", {2.82f, 3.035f, 10.369f}, {{"fl", {1.02f, .5f, 2.9f}}, {"fr", {-1.02f, .5f, 2.9f}}, {"rl", {.92f, .5f, -2.3f}}, {"rr", {-.92f, .5f, -2.3f}}},
         {-.62f, 1.52f, 4.46f}, {0, .9135f, -.4067f}, {{.8f, .8f, 5.046f}, {-.8f, .8f, 5.046f}}, {-.62f, 1.33f, 3.94f}, 2, 8000.0f},
        {"tram", "tram", {2.42f, 3.4f, 12.52f}, {{"f1", {0, .33f, 3.885f}}, {"f2", {0, .33f, 2.415f}}, {"r1", {0, .33f, -2.415f}}, {"r2", {0, .33f, -3.885f}}},
         {}, {}, {{0, .87f, 6.17f}}, {0, 1.76f, 5.2f}, 1, 16000.0f},
        {"scooter", "scooter", {.717f, 1.231f, 2.016f}, {{"f", {0, .212f, .665f}}, {"r", {0, .212f, -.635f}}},
         {0, .915f, .325f}, {0, .8964f, -.4432f}, {{0, .96f, .425f}}, {0, .82f, -.24f}, 2, 160.0f},
        {"harbour_launch", "launch", {3.341f, 4.052f, 13.639f}, {}, {-.38f, 1.16f, 2.61f}, {0, 0, -1}, {{0, 2.62f, 3.03f}}, {-.38f, 1.12f, 1.95f}, 2, 9000.0f},
    };
    return all[size_t(m)];
}

namespace {
// The same shape from a distance: corners within `cell` metres pulled together
// and the triangles that vanish left out. Every corner keeps its own paint.
redline::MeshData fromAfar(const redline::MeshData& in, float cell)
{
    std::map<std::tuple<int, int, int>, std::pair<glm::vec3, int>> boxes;
    auto box = [&](const glm::vec3& p) { return std::tuple{int(std::floor(p.x / cell)), int(std::floor(p.y / cell)), int(std::floor(p.z / cell))}; };
    for (const redline::Vertex& v : in.vertices) {
        auto& b = boxes[box(v.position)];
        b.first += v.position;
        ++b.second;
    }
    redline::MeshData out;
    out.origin = in.origin;
    std::vector<int> moved(in.vertices.size(), -1);
    for (size_t i = 0; i + 2 < in.indices.size(); i += 3) {
        const uint32_t* t = &in.indices[i];
        const auto a = box(in.vertices[t[0]].position), b = box(in.vertices[t[1]].position), c = box(in.vertices[t[2]].position);
        if (a == b || b == c || a == c)
            continue;
        for (int k = 0; k < 3; ++k) {
            int& m = moved[t[k]];
            if (m < 0) {
                m = int(out.vertices.size());
                redline::Vertex v = in.vertices[t[k]];
                const auto& mean = boxes[box(v.position)];
                v.position = mean.first / float(mean.second);
                out.vertices.push_back(v);
            }
            out.indices.push_back(uint32_t(m));
        }
    }
    return out;
}
void about(redline::MeshData& d, const glm::vec3& pivot)
{
    d.rebase(pivot);
    d.origin = glm::vec3(0.0f);
    d.bounds.min -= pivot; // these too, or it's taken for out of sight when it isn't
    d.bounds.max -= pivot;
}
} // namespace

bool Garage::load(redline::TextureLibrary& lib)
{
    std::vector<std::string> names;
    std::vector<redline::MeshData> parts;
    std::string error;
    if (!redline::loadGltfParts(redline::assetPath("deck/models/tokyo_vehicles.gltf"), lib, names, parts, {}, &error)) {
        redline::log::error("Vehicles: " + error);
        return false;
    }
    m_sets.resize(size_t(Model::Count));
    for (size_t m = 0; m < m_sets.size(); ++m) {
        const Spec& s = spec(Model(m));
        Set& set = m_sets[m];
        const std::string head = std::string(s.name) + "_";
        for (size_t i = 0; i < names.size(); ++i) {
            if (names[i].rfind(head, 0) != 0)
                continue;
            const std::string part = names[i].substr(head.size());
            redline::MeshData d = std::move(parts[i]);
            auto paint = [&](Material mat, float shade) {
                for (redline::Vertex& v : d.vertices) {
                    v.material = float(mat);
                    v.color *= shade;
                }
            };
            if (part.rfind("body", 0) == 0) {
                const int k = part.size() == 6 ? part[5] - 'a' : 0;
                set.farBody[k].data = fromAfar(d, 0.085f);
                set.body[k].data = std::move(d);
            } else if (part.rfind("wheel_", 0) == 0) {
                for (const auto& [which, at] : s.wheels)
                    if (part == std::string("wheel_") + which) {
                        Wheel w;
                        w.at = at;
                        w.steers = which[0] == 'f' && Model(m) != Model::Tram;
                        about(d, at);
                        w.radius = 0.0f;
                        for (const redline::Vertex& v : d.vertices)
                            w.radius = std::max(w.radius, v.position.y);
                        w.far.data = fromAfar(d, 0.075f);
                        w.near.data = std::move(d);
                        set.wheels.push_back(std::move(w));
                    }
            } else if (part == "glass") {
                paint(Material::Glass, 1.0f);
                set.glass.data = std::move(d);
            } else if (part == "lamps") {
                paint(Material::Lamp, 1.0f);
                set.lamps.data = std::move(d);
            } else if (part == "glow") {
                paint(Material::Sign, 0.5f);
                set.glow.data = std::move(d);
            } else if (part == "steering") {
                about(d, s.steering);
                set.steering.data = std::move(d);
            } else {
                set.extras.emplace_back();
                set.extras.back().data = std::move(d);
            }
        }
        if (set.body[0].data.empty() || set.wheels.size() != s.wheels.size()) {
            redline::log::error(std::string("Vehicles: parts missing from ") + s.name);
            return false;
        }
    }
    return true;
}

void Garage::upload()
{
    auto up = [](Part& p) {
        if (p.data.empty())
            return;
        p.mesh = std::make_unique<redline::Mesh>(p.data);
        p.data = {};
    };
    for (Set& s : m_sets) {
        for (int k = 0; k < 3; ++k) {
            up(s.body[k]);
            up(s.farBody[k]);
        }
        for (Part* p : {&s.glass, &s.lamps, &s.glow, &s.steering})
            up(*p);
        for (Part& p : s.extras)
            up(p);
        for (Wheel& w : s.wheels) {
            up(w.near);
            up(w.far);
        }
    }
}

void Garage::draw(Model m, const Motion& s, const glm::vec3& eye, float seconds, float nightLights, std::vector<redline::MeshInstance>& out,
                  std::vector<redline::LocalLight>& lights) const
{
    const Set& set = m_sets[size_t(m)];
    const Spec& sp = spec(m);
    const float d = glm::distance(eye, s.at);
    const bool near = d < 22.0f;
    float bits = (s.lamps ? 1.0f : 0.0f) + (s.braking ? 2.0f : 0.0f) + (s.reversing ? 4.0f : 0.0f);
    if (s.signal) {
        const bool lit = std::fmod(seconds + s.at.x * 0.013f, 0.72f) < 0.4f;
        bits += s.signal < 0 ? 1048576.0f + (lit ? 65536.0f : 0.0f) : 2097152.0f + (lit ? 131072.0f : 0.0f);
    }
    auto put = [&](const Part& p, const glm::vec3& at, const glm::mat3& r, float flags, const Part* shadow = nullptr) {
        if (!p.mesh)
            return;
        redline::MeshInstance i;
        i.mesh = p.mesh.get();
        i.rotation = s.turn * r;
        i.position = s.at + s.turn * at;
        i.params = {1.0f, 0, 0, flags};
        if (shadow && shadow->mesh) {
            i.shadowMesh = shadow->mesh.get();
            i.shadowMeshEverywhere = true;
        }
        out.push_back(i);
    };
    const glm::mat3 one(1.0f);
    const int k = set.body[s.scheme].mesh ? s.scheme : 0;
    put(near ? set.body[k] : set.farBody[k], {}, one, 0, &set.farBody[k]);
    put(set.lamps, {}, one, bits);
    if (d < 90.0f)
        put(set.glass, {}, one, 32.0f);
    put(set.glow, {}, one, 0);
    for (const Part& p : set.extras)
        put(p, {}, one, 0);
    if (near && set.steering.mesh)
        put(set.steering, sp.steering, glm::mat3_cast(glm::angleAxis(s.steer * (m == Model::Scooter ? 1.0f : 9.0f), sp.axis)), 0);
    if (d < 130.0f)
        for (const Wheel& w : set.wheels) {
            const glm::quat q = glm::angleAxis(w.steers ? s.steer : 0.0f, glm::vec3(0, 1, 0)) * glm::angleAxis(s.spin * 0.3f / std::max(w.radius, 0.1f), glm::vec3(1, 0, 0));
            put(near ? w.near : w.far, w.at, glm::mat3_cast(q), 0, &w.far);
        }
    if (s.lamps && nightLights > 0.02f && d < 110.0f) {
        redline::LocalLight l;
        glm::vec3 mid(0.0f);
        for (const glm::vec3& h : sp.heads)
            mid += h / float(sp.heads.size());
        l.position = s.at + s.turn * (mid + glm::vec3(0, 0, 0.1f));
        l.direction = s.turn * glm::normalize(glm::vec3(0.05f, -0.10f, 1.0f)); // dipped, to the near side
        l.color = glm::vec3(1.0f, 0.86f, 0.62f) * (m == Model::Launch ? 1.2f : m == Model::Scooter ? 9.0f : 20.0f);
        l.radius = 32.0f;
        l.cosOuter = std::cos(radians(30.0f));
        l.cosInner = std::cos(radians(9.0f));
        lights.push_back(l);
        if (d < 50.0f) {
            redline::LocalLight t;
            t.position = s.at + s.turn * glm::vec3(0, 0.75f, -sp.size.z * 0.5f - 0.25f);
            t.color = glm::vec3(1.0f, 0.06f, 0.03f) * (s.braking ? 1.8f : 0.5f);
            t.radius = 4.0f;
            lights.push_back(t);
        }
    }
}

redline::physics::VehicleSettings Garage::driving(Model m) const
{
    const Spec& s = spec(m);
    redline::physics::VehicleSettings v;
    const float w = s.size.x * 0.5f - 0.04f, h = s.size.y, l = s.size.z * 0.5f;
    for (float x : {-1.0f, 1.0f})
        for (float z : {-1.0f, 1.0f}) {
            v.hullPoints.push_back({x * w, 0.28f, z * l * 0.97f});
            v.hullPoints.push_back({x * w, h * 0.55f, z * l});
            v.hullPoints.push_back({x * w * 0.8f, h * 0.96f, z * l * 0.55f});
        }
    v.mass = s.mass + 70.0f;
    const bool trike = m == Model::ThreeWheeler, bike = m == Model::Scooter;
    const glm::vec3 front = s.wheels.front().second, rear = s.wheels.back().second;
    v.wheelbase = front.z - rear.z;
    v.axleCenter = (front.z + rear.z) * 0.5f;
    v.rearTrack = bike ? 0.5f : std::abs(rear.x) * 2.0f;
    v.frontTrack = trike ? 0.9f : bike ? 0.5f : std::abs(front.x) * 2.0f; // Jolt needs two wheels in front: close together, it still feels tippy
    v.wheelRadius = rear.y;
    v.wheelWidth = m == Model::Lorry || m == Model::Bus ? 0.24f : 0.15f;
    v.wheelMass = m == Model::Lorry || m == Model::Bus ? 90.0f : 12.0f;
    v.centerOfMassHeight = bike ? 0.25f : 0.30f * h + 0.08f;
    v.centerOfMassForward = 0.0f;
    v.suspensionTravel = 0.20f;
    v.frontSpringHz = 1.5f; // soft, upright cars on crossplies
    v.rearSpringHz = 1.6f;
    v.antiRollStiffness = s.mass * 9.0f;
    v.frontGrip = 0.86f;
    v.rearGrip = 0.88f;
    v.maxSteerDegrees = 36.0f;
    v.brakeTorque = s.mass * 1.15f;
    v.handbrakeTorque = s.mass * 1.9f;
    // Power as in the brochures of the day: 55 PS for the taxi, 90 for the saloon, 20 for the van.
    const float torque[] = {90.0f, 160.0f, 47.0f, 110.0f, 340.0f, 420.0f, 300.0f, 12.0f, 300.0f};
    v.engineTorque = torque[size_t(m)] * 1.25f;
    v.idleRpm = 700.0f;
    v.redlineRpm = m == Model::Lorry || m == Model::Bus ? 2800.0f : 5200.0f;
    v.shiftUpRpm = v.redlineRpm * 0.82f;
    v.shiftDownRpm = v.redlineRpm * 0.38f;
    v.shiftTime = 0.45f;
    v.gearRatios = {3.94f, 2.40f, 1.49f, 1.0f};
    v.reverseRatio = -4.2f;
    v.finalDrive = m == Model::KeiVan ? 7.4f : m == Model::Lorry || m == Model::Bus ? 6.1f : 4.6f;
    v.dragCoefficient = m <= Model::Sedan ? 0.45f : 0.65f;
    v.frontalArea = s.size.x * h * 0.85f;
    if (bike)
        v.maxPitchRollDegrees = 18.0f;
    return v;
}

} // namespace deck
