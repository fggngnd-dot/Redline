#include "OneOffCars.h"

#include <redline/Textures.h>
#include <redline/Log.h>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include "../../engine/third_party/stb_image.h" // stbi_zlib_decode (built into the engine with stb_image)

namespace sandbox {

using redline::Material;
using redline::MeshData;
using redline::Vertex;

void addOneOffCars(std::vector<CarDesign>& list)
{
    using redline::physics::DriveLayout;
#include "OneOffCars.inc"
}

void addCustomCars(std::vector<CarDesign>& list)
{
    using redline::physics::DriveLayout;
#include "CustomCars.inc"
}

void applyReworkedCars(std::vector<CarDesign>& list)
{
    for (CarDesign& d : list) {
#include "ReworkedCars.inc"
    }
}

std::string oneOffPackPath(const std::string& slug, bool near)
{
    return redline::assetPath("cars/" + slug + "/" + slug + (near ? ".near.carpack" : ".carpack"));
}

namespace {

template <class T> bool readPod(std::istream& f, T& v) { return bool(f.read(reinterpret_cast<char*>(&v), sizeof(T))); }

// One stream: byte planes (all the low bytes, then the next...) of differences from the value before.
template <class T> const uint8_t* unpack(const uint8_t* at, size_t n, std::vector<T>& out)
{
    out.resize(n);
    T sum = 0;
    for (size_t i = 0; i < n; ++i) {
        uint32_t d = 0;
        for (size_t b = 0; b < sizeof(T); ++b)
            d |= uint32_t(at[b * n + i]) << (8u * b);
        sum = T(sum + T(d));
        out[i] = sum;
    }
    return at + n * sizeof(T);
}

glm::vec3 fromOct(uint16_t a, uint16_t b)
{
    const float x = float(a) / 65535.0f * 2.0f - 1.0f, y = float(b) / 65535.0f * 2.0f - 1.0f;
    glm::vec3 n(x, y, 1.0f - std::abs(x) - std::abs(y));
    const float t = std::max(-n.z, 0.0f);
    n.x += n.x >= 0.0f ? -t : t;
    n.y += n.y >= 0.0f ? -t : t;
    return glm::normalize(n);
}

bool readMesh(std::istream& f, std::string& name, MeshData& m)
{
    uint32_t nameLen = 0, vcount = 0, icount = 0, packed = 0;
    glm::vec3 lo, size;
    if (!readPod(f, nameLen) || nameLen > 64)
        return false;
    name.assign(nameLen, '\0');
    if (!f.read(name.data(), std::streamsize(nameLen)) || !readPod(f, vcount) || !readPod(f, icount) || !readPod(f, lo) || !readPod(f, size) ||
        !readPod(f, packed) || vcount > 4000000u || icount > 12000000u || packed > 100000000u || icount % 3u != 0u)
        return false;
    std::vector<char> zipped(packed);
    if (!f.read(zipped.data(), std::streamsize(packed)))
        return false;
    const size_t n = vcount, want = n * 22u + size_t(icount) * 4u;
    int len = 0;
    char* raw = stbi_zlib_decode_malloc_guesssize(zipped.data(), int(packed), int(want), &len);
    if (!raw || size_t(len) != want) {
        std::free(raw);
        return false;
    }
    const uint8_t* at = reinterpret_cast<const uint8_t*>(raw);
    std::vector<uint16_t> p[3], o[2];
    std::vector<uint8_t> c[3], mat;
    std::vector<uint32_t> uv[2];
    for (auto& s : p) at = unpack(at, n, s);
    for (auto& s : o) at = unpack(at, n, s);
    for (auto& s : c) at = unpack(at, n, s);
    at = unpack(at, n, mat);
    for (auto& s : uv) at = unpack(at, n, s);
    unpack(at, size_t(icount), m.indices);
    std::free(raw);
    m.vertices.resize(n);
    for (size_t i = 0; i < n; ++i) {
        Vertex& v = m.vertices[i];
        v.position = lo + size * glm::vec3(p[0][i], p[1][i], p[2][i]) / 65535.0f;
        v.normal = fromOct(o[0][i], o[1][i]);
        v.color = glm::vec3(c[0][i], c[1][i], c[2][i]) / 255.0f;
        v.material = float(mat[i]);
        std::memcpy(&v.uv.x, &uv[0][i], 4);
        std::memcpy(&v.uv.y, &uv[1][i], 4);
        v.layer = -1.0f;
        m.bounds.include(v.position);
    }
    for (uint32_t i : m.indices)
        if (i >= vcount)
            return false;
    return true;
}

bool startsWith(const std::string& s, const char* with) { return s.rfind(with, 0) == 0; }

} // namespace

std::vector<std::pair<std::string, MeshData>> readOneOffPack(const std::string& path)
{
    std::vector<std::pair<std::string, MeshData>> out;
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return out;
    char magic[8];
    uint32_t count = 0;
    if (!f.read(magic, 8) || std::memcmp(magic, "RLCARPK3", 8) != 0 || !readPod(f, count) || count > 200) {
        redline::log::warn("Car pack " + path + " is not an RLCARPK3 pack");
        return out;
    }
    for (uint32_t k = 0; k < count; ++k) {
        std::pair<std::string, MeshData> e;
        if (!readMesh(f, e.first, e.second)) {
            redline::log::warn("Car pack " + path + " is cut short");
            return {};
        }
        out.push_back(std::move(e));
    }
    return out;
}

int boomPieceNamed(const std::string& name)
{
    static const char* const kNames[size_t(BoomPiece::Count)] = {"boom_turret", "boom_lower", "boom_upper", "boom_bucket", "boom_barrel",
                                                                 "boom_rod", "boom_ram_out", "boom_ram_in", "boom_legs_left", "boom_legs_right"};
    for (size_t k = 0; k < size_t(BoomPiece::Count); ++k)
        if (name == kNames[k])
            return int(k);
    return -1;
}

// The cabin and trunk are out of the weather: seats, dash and door cards get no mud and no rust, however
// neglected the paint is. (uv.y -1 on plain and metal surfaces says so to the shader; paint has its grime mask there.)
void shelterCabin(MeshData& m, const CarShape& sh)
{
    if (sh.sections.empty())
        return;
    const float back = sh.bed ? sh.backlightZ : sh.sections.front().z + 0.15f;
    for (redline::Vertex& v : m.vertices) {
        const int mat = int(v.material + 0.5f);
        const bool paint = mat == int(redline::Material::Paint);
        if (!paint && mat != int(redline::Material::Plain) && mat != int(redline::Material::Metal))
            continue;
        const glm::vec3 p = v.position + m.origin;
        if (p.z < back || p.z > sh.windshieldZ - 0.02f)
            continue;
        const CarSection s = sh.at(p.z);
        if (p.y < s.bottom + 0.12f || p.y > s.top - 0.05f)
            continue;
        const float up = glm::clamp((p.y - s.belt) / std::max(s.top - s.belt, 0.05f), 0.0f, 1.0f);
        const float inset = glm::mix(s.halfWidth, s.roofHalf, up) - std::abs(p.x);
        const float out = v.normal.x * (p.x < 0.0f ? -1.0f : 1.0f);
        if (inset > 0.14f || (inset > 0.02f && out < -0.2f)) // well inside, or the inner side of a door
            v.uv.y = paint ? 0.0f : -1.0f;
    }
}

namespace {

// The importer's .gear file: a line for each piece, then its poses.
std::vector<GearPiece> readGear(const std::string& path)
{
    static const char* const kControls[size_t(GearControl::Count)] = {"back", "left", "right", "gear", "wipers"};
    std::vector<GearPiece> out;
    std::vector<std::string> ons;
    std::ifstream in(path);
    GearPiece g;
    std::string control, on;
    size_t poses = 0;
    while (in >> g.piece >> on >> control >> g.far >> g.pivot.x >> g.pivot.y >> g.pivot.z >> g.spinAxis.x >> g.spinAxis.y >> g.spinAxis.z >> g.spin >> poses) {
        for (size_t k = 0; k < size_t(GearControl::Count); ++k)
            if (control == kControls[k])
                g.control = GearControl(k);
        g.at.resize(poses);
        g.turn.resize(poses);
        for (size_t k = 0; k < poses; ++k) {
            in >> g.at[k].x >> g.at[k].y >> g.at[k].z >> g.turn[k].x >> g.turn[k].y >> g.turn[k].z >> g.turn[k].w;
            g.turn[k] = glm::normalize(g.turn[k]);
        }
        if (!in || poses == 0)
            break;
        ons.push_back(on);
        out.push_back(g);
    }
    for (size_t k = 0; k < out.size(); ++k)
        for (size_t n = 0; n < out.size(); ++n)
            if (n != k && out[n].piece == ons[k])
                out[k].on = int(n);
    return out;
}

int gearNamed(const std::vector<GearPiece>& gear, const std::string& name)
{
    const std::string piece = name.rfind("glass_", 0) == 0 ? name.substr(6) : name;
    for (size_t k = 0; k < gear.size(); ++k)
        if (gear[k].piece == piece)
            return int(k);
    return -1;
}

} // namespace

bool gearShown(const GearPiece& g, const GearPose& pose)
{
    return g.piece != "gear_load" || (pose.load > 0.0f && pose.open[size_t(g.control)] < 0.8f);
}

BedMove gearMove(const std::vector<GearPiece>& gear, size_t piece, const GearPose& pose)
{
    const GearPiece& g = gear[piece];
    const float open = std::clamp(pose.open[size_t(g.control)], 0.0f, 1.0f), s = open * float(g.at.size() - 1);
    const size_t k = std::min(size_t(s), g.at.size() - 1), n = std::min(k + 1, g.at.size() - 1);
    glm::mat3 turn = glm::mat3_cast(glm::slerp(g.turn[k], g.turn[n], s - float(k)));
    const glm::vec3 at = glm::mix(g.at[k], g.at[n], s - float(k));
    // A loaded mixer's drum never stands still: slowly to keep the mix alive, fast the other way to pour it.
    const bool mixing = pose.load > 0.0f && (g.piece == "gear_drum" || g.piece.rfind("gear_roller", 0) == 0);
    const float spin = open > 0.0f ? g.spin : mixing ? g.spin * -0.25f : 0.0f;
    if (spin != 0.0f)
        turn = turn * glm::mat3_cast(glm::angleAxis(std::fmod(pose.time * spin, 1.0f) * glm::two_pi<float>(), glm::normalize(g.spinAxis)));
    BedMove m{turn, at - turn * g.pivot};
    if (g.on >= 0) {
        const BedMove under = gearMove(gear, size_t(g.on), pose);
        m = {under.turn * m.turn, under.turn * m.shift + under.shift};
    }
    return m;
}

bool loadOneOffModel(const CarDesign& d, CarModelData& out)
{
    const std::string light = oneOffPackPath(d.slug, false);
    out.gear = readGear(light.substr(0, light.size() - std::string(".carpack").size()) + ".gear");
    MeshData body, glass, mid, far, legs, wheel, wheelRear, wheelMid, wheelRearMid, wheelFar, wheelRearFar, brake, brakeRear;
    for (auto& [name, m] : readOneOffPack(oneOffPackPath(d.slug, false))) {
        MeshData* to = name == "body" ? &body : name == "glass" ? &glass : name == "mid" ? &mid : name == "far" ? &far : name == "legs" ? &legs : name == "wheel_front" ? &wheel
                       : name == "wheel_rear" ? &wheelRear : name == "wheel_front_far" ? &wheelFar : name == "wheel_rear_far" ? &wheelRearFar
                       : name == "wheel_front_mid" ? &wheelMid : name == "wheel_rear_mid" ? &wheelRearMid : name == "brake_front" ? &brake : name == "brake_rear" ? &brakeRear : nullptr;
        if (to)
            *to = std::move(m);
        else if (const int k = boomPieceNamed(name); k >= 0)
            out.boomPieces[size_t(k)] = std::move(m);
        else if (const int g = gearNamed(out.gear, name); g >= 0)
            out.gearPieces.push_back({g, startsWith(name, "glass"), std::move(m)});
        else if (startsWith(name, "lit_")) {
            CarModelData::LitLamp lamp;
            const size_t end = name.rfind('_');
            lamp.kind = name.substr(4, end - 4);
            lamp.right = name.substr(end) == "_right";
            lamp.gear = lamp.kind == "arm" ? gearNamed(out.gear, "gear_stop_arm") : lamp.kind == "arrow" ? gearNamed(out.gear, "gear_arrow_board") : -1;
            lamp.mesh = std::move(m);
            out.litLamps.push_back(std::move(lamp));
        } else if (name == "beacon_left" || name == "beacon_right")
            out.beacons[name == "beacon_right" ? 1 : 0] = std::move(m);
    }
    // (No rear wheel of its own: every wheel is the front's, as on a trailer.)
    if (body.empty() || far.empty() || wheel.empty() || wheelFar.empty() || wheelRear.empty() != wheelRearFar.empty())
        return false;
    out.body = std::move(body);
    out.glass = std::move(glass);
    out.bodyFar = std::move(far);
    out.bodyMid = std::move(mid);
    out.wheelMid = std::move(wheelMid);
    out.wheelRearMid = std::move(wheelRearMid);
    if (d.reworked) {
        // (Traffic puts many of these close together: the full car a little nearer than a one-off's.)
        out.fullDistance = 10.0f;
        out.bodyDistance = 20.0f;
        out.midDistance = 45.0f;
    }
    out.legs = std::move(legs);
    out.boom = d.boom;
    if (out.hasLightBar && !out.beacons[0].empty()) { // the street is lit from where the lamps are
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const MeshData& m : out.beacons)
            for (const redline::Vertex& v : m.vertices)
                if (v.position.y + m.origin.y > d.roofHeight - 0.1f)
                    lo = glm::min(lo, v.position + m.origin), hi = glm::max(hi, v.position + m.origin);
        if (hi.x > lo.x)
            out.lightBar = 0.5f * (lo + hi), out.lightBarHalfWidth = 0.5f * (hi.x - lo.x);
    }
    out.wheel = std::move(wheel);
    out.wheelFar = std::move(wheelFar);
    out.wheelRear = std::move(wheelRear);
    out.wheelRearFar = std::move(wheelRearFar);
    out.caliper = std::move(brake);
    out.caliperRear = std::move(brakeRear);
    out.rearWheelRadius = d.rearWheelRadius;
    out.modelled = out.oneOff = true;
    if (out.trailer)
        return true; // nobody sits in one, and it has no exhaust
    // Who sits where: the modelled seats, not the everyday cabin's.
    const glm::vec3 h = d.driverHips;
    out.driverSeat = h;
    out.driverDoor.z = h.z + 0.15f;
    out.seats = {h, {-h.x, h.y, h.z}};
    if (d.hasRearSeat)
        for (float x : {h.x, -h.x})
            out.seats.push_back({x, h.y + 0.01f, d.rearSeatZ});
    out.exhausts = d.tailpipes;
    return true;
}

// --- The full-detail cars, streamed ---

OneOffDetail::~OneOffDetail()
{
    for (auto& [model, e] : m_cars)
        if (e.loading.valid())
            e.loading.wait();
}

void OneOffDetail::upload(Entry& e, const CarModelData& data, bool all)
{
    static const char* const kDoors[4] = {"door_front_left", "door_front_right", "door_rear_left", "door_rear_right"};
    size_t vertices = 0;
    while (!e.waiting.empty() && (all || vertices < 150000u)) {
        auto [name, m] = std::move(e.waiting.back());
        e.waiting.pop_back();
        vertices += m.vertices.size();
        if (name == "wheel_front" || name == "wheel_rear" || name == "brake_front" || name == "brake_rear") {
            (startsWith(name, "wheel") ? e.wheel : e.brake)[name.back() == 'r' ? 1 : 0] = std::make_unique<redline::Mesh>(m);
            continue;
        }
        if (const int k = boomPieceNamed(name); k >= 0) {
            e.boom[size_t(k)] = std::make_unique<redline::Mesh>(m);
            continue;
        }
        Piece p;
        p.glass = startsWith(name, "glass");
        std::string part = p.glass && name.size() > 6 ? name.substr(6) : name;
        // A two-door car's doors are just "door_left" and "door_right".
        for (int k = 0; k < 4; ++k)
            if (part == kDoors[k])
                p.door = k;
        if (part == "door_left" || part == "door_right")
            p.door = part == "door_left" ? 0 : 1;
        p.door = part == "hood" ? 4 : part == "trunk" ? 5 : part == "steering" ? 6 : p.door;
        const bool right = p.door >= 0 && p.door < 4 && (p.door & 1) != 0;
        static const char* const kWork[size_t(WorkPart::Count)] = {"part_landing_legs", "part_landing_crank", "part_axle_front", "part_axle_rear", "part_axle_solid",
                                                                 "part_axle_solid_front", "part_bed_tilt", "part_bed_slide", "part_bed_ram", "part_bed_rod"};
        for (size_t k = 0; k < size_t(WorkPart::Count); ++k)
            if (part == kWork[k])
                p.work = WorkPart(k);
        p.gear = gearNamed(data.gear, name);
        std::string hinge = part;
        if (p.door >= 0 && p.door < 4)
            hinge = part.substr(0, part.rfind('_'));
        bool found = p.door < 0 && p.work == WorkPart::None;
        for (const PieceHinge& h : data.hinges)
            if (h.piece == hinge) {
                // Hinges are measured on the left; the right side is its mirror image.
                p.pivot = right ? glm::vec3(-h.pivot.x, h.pivot.y, h.pivot.z) : h.pivot;
                p.axis = glm::normalize(right ? glm::vec3(h.axis.x, -h.axis.y, -h.axis.z) : h.axis);
                p.degrees = h.degrees;
                p.slide = h.slide;
                found = true;
            }
        if (!found) {
            p.door = -1;
            p.work = WorkPart::None;
        }
        if (!p.glass) {
            addGrime(m, data.shape, data.physics.wheelRadius);
            shelterCabin(m, data.shape);
            markLampSides(m);
        }
        p.mesh = std::make_unique<redline::Mesh>(m);
        e.pieces.push_back(std::move(p));
    }
    if (e.waiting.empty())
        e.ready = !e.pieces.empty();
}

void OneOffDetail::beginFrame(double now)
{
    m_now = now;
    // The nearest few of the models seen near last frame.
    std::vector<std::pair<float, int>> near;
    for (const auto& [model, w] : m_wanted)
        near.push_back({w.dist, model});
    std::sort(near.begin(), near.end());
    if (near.size() > kMost)
        near.resize(kMost);
    auto chosen = [&](int model) { return std::any_of(near.begin(), near.end(), [&](const auto& n) { return n.second == model; }); };
    const bool full = m_cars.size() + size_t(std::count_if(near.begin(), near.end(), [&](const auto& n) { return !m_cars.count(n.second); })) > kMost;
    bool uploaded = false;
    for (auto it = m_cars.begin(); it != m_cars.end();) {
        Entry& e = it->second;
        if (e.loading.valid() && e.loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            e.waiting = e.loading.get();
            e.failed = e.waiting.empty();
        }
        if (!e.waiting.empty() && !uploaded) {
            upload(e, *m_data[it->first], false);
            uploaded = true;
        }
        // Nobody near it for 20 seconds, or nearer ones need the room: give the memory back (a clock that
        // jumped back counts as away, too).
        if (!e.loading.valid() && !chosen(it->first) && (full || (!e.failed && std::abs(now - e.used) > 20.0)))
            it = m_cars.erase(it);
        else
            ++it;
    }
    // Start reading the ones still missing, nearest first, two at a time.
    size_t busy = size_t(std::count_if(m_cars.begin(), m_cars.end(), [](const auto& c) { return c.second.loading.valid(); }));
    for (const auto& [dist, model] : near) {
        if (m_cars.count(model) || m_cars.size() >= kMost)
            continue;
        const CarModelData* data = m_wanted[model].data;
        if (!waitForLoads && busy >= 2)
            break;
        Entry& e = m_cars[model];
        e.used = now;
        m_data[model] = data;
        if (waitForLoads) {
            e.waiting = readOneOffPack(data->nearPack);
            e.failed = e.waiting.empty();
            upload(e, *data, true);
        } else {
            e.loading = std::async(std::launch::async, readOneOffPack, data->nearPack);
            ++busy;
        }
    }
    m_wanted.clear();
}

namespace {

const PieceHinge* hingeOf(const CarModelData& data, const char* piece)
{
    for (const PieceHinge& h : data.hinges)
        if (h.piece == piece)
            return &h;
    return nullptr;
}

// The bed slides back first, and tips as it nears the end of its travel.
float bedSlid(float bed) { return glm::smoothstep(0.0f, 0.65f, bed); }
float bedTipped(float bed) { return glm::smoothstep(0.35f, 1.0f, bed); }

BedMove about(const glm::vec3& pivot, const glm::mat3& turn) { return {turn, pivot - turn * pivot}; }

BedMove bedPieceMove(const CarModelData& data, WorkPart part, float bed)
{
    const PieceHinge* tilt = hingeOf(data, "part_bed_tilt");
    if (!tilt)
        return {};
    BedMove m = about(tilt->pivot, glm::mat3_cast(glm::angleAxis(glm::radians(tilt->degrees) * bedTipped(bed), glm::normalize(tilt->axis))));
    if (part == WorkPart::BedSlide) {
        if (const PieceHinge* slide = hingeOf(data, "part_bed_slide"))
            m.shift += m.turn * (glm::normalize(slide->axis) * (slide->slide * bedSlid(bed)));
        return m;
    }
    const PieceHinge *ram = hingeOf(data, "part_bed_ram"), *rod = hingeOf(data, "part_bed_rod");
    if (part == WorkPart::BedTilt || !ram || !rod)
        return m;
    // The lift rams: the barrel, pinned to the frame, and the rod, pinned to the bed, stay in one line.
    const glm::vec3 pin = m.turn * rod->pivot + m.shift, was = rod->pivot - ram->pivot, is = pin - ram->pivot;
    const float swing = std::atan2(is.z, is.y) - std::atan2(was.z, was.y); // about +X
    const glm::mat3 turn = glm::mat3_cast(glm::angleAxis(swing, glm::vec3(1, 0, 0)));
    if (part == WorkPart::BedRam)
        return about(ram->pivot, turn);
    return {turn, pin - turn * rod->pivot};
}

} // namespace

BedMove bedMove(const CarModelData& data, float bed) { return bed > 0.0f ? bedPieceMove(data, WorkPart::BedSlide, bed) : BedMove{}; }

bool OneOffDetail::draw(int model, const CarModelData& data, float dist, const glm::vec3& pos, const glm::mat3& rot, const glm::vec4& params, const OneOffPose& pose,
                        const redline::Mesh* shadow, std::vector<redline::MeshInstance>& out)
{
    if (!data.oneOff || data.nearPack.empty() || dist > kLoad)
        return false;
    const auto [want, first] = m_wanted.try_emplace(model, Wanted{&data, dist});
    if (!first)
        want->second.dist = std::min(want->second.dist, dist);
    const auto it = m_cars.find(model);
    if (it == m_cars.end())
        return false;
    Entry& e = it->second;
    e.used = m_now;
    if (!e.ready || dist > (pose.bed > 0.0f || pose.gear.any() ? kLoad : data.fullDistance)) // (the light model's bed and back doors don't move)
        return false;
    const glm::vec4 glassParams(0.0f, 0.0f, 0.0f, 32.0f);
    bool shadowed = false;
    for (int pass = 0; pass < 2; ++pass) // the solid pieces, then the glass
        for (const Piece& p : e.pieces) {
            if (p.glass != (pass == 1) || (p.gear >= 0 && !gearShown(data.gear[size_t(p.gear)], pose.gear)))
                continue;
            glm::mat3 r = rot;
            glm::vec3 at = pos;
            const float open = p.door < 0 ? 0.0f : p.door < 4 ? pose.doors[size_t(p.door)] : p.door == 4 ? pose.hood : p.door == 5 ? pose.trunk : 0.0f;
            // The steering wheel turns ~14 times as far as the road wheels.
            float angle = p.door == 6 ? -pose.steer * 14.0f : glm::radians(p.degrees) * std::clamp(open, 0.0f, 1.0f);
            if (p.work != WorkPart::None) {
                const float w = pose.work[size_t(p.work)];
                if (p.work == WorkPart::AxleFront || p.work == WorkPart::AxleRear)
                    angle = std::asin(std::clamp(w / std::max(p.slide, 0.1f), -0.5f, 0.5f)); // (slide: the trailing arm's length)
                else if (p.work == WorkPart::SolidAxle)
                    angle = pose.axleTilt;
                else if (p.work == WorkPart::SolidAxleFront)
                    angle = pose.frontAxleTilt;
                else if (p.work >= WorkPart::BedTilt)
                    ; // (below: they move together)
                else if (p.slide > 0.0f)
                    at += rot * (p.axis * (p.slide * w));
                else
                    angle = glm::radians(p.degrees) * w;
            }
            if (std::abs(angle) > 1e-4f) {
                const glm::mat3 turn = glm::mat3_cast(glm::angleAxis(angle, p.axis));
                r = rot * turn;
                at = pos + rot * (p.pivot - turn * p.pivot);
            }
            if (p.work >= WorkPart::BedTilt && pose.bed > 0.0f) {
                const BedMove m = bedPieceMove(data, p.work, pose.bed);
                r = rot * m.turn;
                at = pos + rot * m.shift;
            }
            if (p.gear >= 0) {
                const BedMove m = gearMove(data.gear, size_t(p.gear), pose.gear);
                r = rot * m.turn;
                at = pos + rot * m.shift;
            }
            if (p.work == WorkPart::SolidAxle || p.work == WorkPart::SolidAxleFront)
                at += rot * glm::vec3(0.0f, pose.work[size_t(p.work)], 0.0f);
            out.push_back({p.mesh.get(), r, at, p.glass ? glassParams : params});
            if (!p.glass) {
                // One light body casts the whole car's shadow (the pieces would cast 700k triangles into every cascade).
                if (shadowed)
                    out.back().fade = 1.0f; // (a copy fading in, fully in: drawn whole, casts nothing)
                out.back().shadowMesh = shadow;
                out.back().shadowMeshEverywhere = true;
                shadowed = true;
            }
        }
    return true;
}

OneOffDetail::Wheels OneOffDetail::wheels(int model) const
{
    Wheels w;
    const auto it = m_cars.find(model);
    if (it != m_cars.end() && it->second.ready)
        for (int k = 0; k < 2; ++k) {
            w.wheel[k] = it->second.wheel[k].get();
            w.brake[k] = it->second.brake[k].get();
        }
    return w;
}

const redline::Mesh* OneOffDetail::boomPiece(int model, BoomPiece piece) const
{
    const auto it = m_cars.find(model);
    return it != m_cars.end() && it->second.ready ? it->second.boom[size_t(piece)].get() : nullptr;
}

size_t OneOffDetail::loaded() const
{
    return size_t(std::count_if(m_cars.begin(), m_cars.end(), [](const auto& c) { return c.second.ready; }));
}

} // namespace sandbox
