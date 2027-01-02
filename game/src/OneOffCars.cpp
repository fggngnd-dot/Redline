#include "OneOffCars.h"
#include "vehicles/DoorCuts.h"

#include <functional>

#include <redline/Textures.h>
#include <redline/Log.h>
#include <redline/Profiler.h>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "../../engine/third_party/stb_image.h" // stbi_zlib_decode (built into the engine with stb_image)

namespace sandbox {

using redline::Material;
using redline::MeshData;
using redline::Vertex;

void addOneOffCars(std::vector<CarDesign>& list)
{
    using redline::physics::DriveLayout;
    const size_t first = list.size();
#include "OneOffCars.inc"
    for (size_t i = first; i < list.size(); ++i)
        list[i].vehicleClass = VehicleClass::Collection; // all of them on The Collection's own dev menu list
}

std::string vehicleAssetPath(const std::string& rel)
{
    const std::string downloaded = redline::assetPath("vehicles/" + rel);
    return redline::fileExists(downloaded) ? downloaded : redline::assetPath("cars/" + rel);
}

std::string oneOffPackPath(const std::string& slug, bool near)
{
    return vehicleAssetPath(slug + "/" + slug + (near ? ".near.carpack" : ".carpack"));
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

// Cabin trim: a plain inside vertex (uv.y -1) whose uv.x carries a trim code (CarTrim, Surfaces.h) takes that scan's
// texture layer; the lit shaders lay it on in the car's own frame. Without the scans (tests, a missing download) it
// stays an untextured plain surface, as before.
int g_trimLayers[8] = {-1, -1, -1, -1, -1, -1, -1, -1}; // (setCarTrimLayers: Surfaces.cpp, once the scans are in)

void giveTrim(MeshData& m)
{
    for (Vertex& v : m.vertices) {
        if (v.material != 0.0f || std::abs(v.uv.y + 1.0f) > 2e-3f)
            continue;
        const int code = int(std::lround(v.uv.x));
        if (code >= 1 && code < 8 && std::abs(v.uv.x - float(code)) < 2e-3f && g_trimLayers[code] >= 0)
            v.layer = float(g_trimLayers[code]);
    }
}

} // namespace

void setCarTrimLayers(const int (&layers)[8])
{
    for (int i = 0; i < 8; ++i)
        g_trimLayers[i] = layers[i];
}

size_t markCarInside(std::vector<std::pair<std::string, MeshData>>& meshes, const CarInsideRule& rule)
{
    const MeshData* body = nullptr;
    for (const auto& [name, m] : meshes)
        if (name == "body")
            body = &m;
    if (!body || body->vertices.empty())
        return 0;
    // A pack marked already (convert.py, recab.py) keeps its marks, and the rule below still runs on what it left
    // unmarked: recab marks only the cabin it trims, and with no guess for the rest, the chrome lettering on a dash
    // and a truck's fuel tank under the cab took road grime as if they were outside. (The rule marks only; it
    // never takes a mark off and counts only the marks it adds, so a fully marked convert.py pack comes out the same.)
    // the body's outline: its widest point in 40 slices from tail to nose
    float z0 = 1e9f, z1 = -1e9f;
    for (const Vertex& v : body->vertices) {
        z0 = std::min(z0, v.position.z);
        z1 = std::max(z1, v.position.z);
    }
    constexpr int kBins = 40;
    const float step = std::max(z1 - z0, 1e-3f) / float(kBins);
    float ext[kBins] = {};
    const auto bin = [&](float z) { return std::clamp(int((z - z0) / step), 0, kBins - 1); };
    for (const Vertex& v : body->vertices) {
        float& e = ext[bin(v.position.z)];
        e = std::max(e, std::abs(v.position.x));
    }
    const float kSill = 0.30f, kMargin = 0.05f;
    const bool arches = rule.frontAxleZ != 0.0f || rule.rearAxleZ != 0.0f;
    const auto nearArch = [&](const glm::vec3& p, float wide) {
        if (!arches)
            return false;
        const struct { float z, r, half; } axles[2] = {{rule.frontAxleZ, rule.frontRadius, rule.frontHalfTrack},
                                                       {rule.rearAxleZ, rule.rearRadius, rule.rearHalfTrack}};
        for (const auto& a : axles) {
            const float dy = p.y - a.r, dz = p.z - a.z;
            // (convert.py: within the tyre's circle plus 12 cm, and out toward the side: wheel x less 30 cm; with
            // no track known, the wheel's centre is taken as 15 cm inside the body's widest line)
            const float wheelX = a.half > 0.1f ? a.half : wide - 0.15f;
            if (dy * dy + dz * dz < (a.r + 0.12f) * (a.r + 0.12f) && std::abs(p.x) > wheelX - 0.30f)
                return true;
        }
        return false;
    };
    size_t n = 0;
    for (auto& [name, m] : meshes) {
        if (name.rfind("wheel_", 0) == 0 || name.rfind("brake_", 0) == 0 || name.rfind("glass", 0) == 0)
            continue;
        for (Vertex& v : m.vertices) {
            const glm::vec3& p = v.position;
            const float wide = ext[bin(p.z)];
            const bool plainOrMetal = v.material == 0.0f || v.material == 12.0f;
            const bool inside = p.y > kSill && std::abs(p.x) < wide - kMargin && p.z > z0 + 0.15f && p.z < z1 - 0.15f && !nearArch(p, wide);
            const bool within = std::abs(p.x) < wide + 0.02f && p.z > z0 - 0.02f && p.z < z1 + 0.02f;
            const float side = (p.x < 0.0f ? -1.0f : 1.0f) * v.normal.x;
            const bool inner = within && (plainOrMetal || v.material == 11.0f) &&
                               ((v.normal.y < -0.4f && p.y > 0.6f) || (side < -0.5f && p.y > kSill));
            const bool already = std::abs(v.uv.y + 1.0f) < 2e-3f;
            if (((inside && plainOrMetal) || inner) && v.uv.y > -1.5f && !already) { // (-2: a cabin clear coat, kept)
                v.uv.y = -1.0f;
                ++n;
            }
        }
    }
    return n;
}

std::vector<std::pair<std::string, MeshData>> readOneOffPack(const std::string& path, CarInsideRule rule)
{
    std::vector<std::pair<std::string, MeshData>> out;
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return out;
    char magic[8];
    uint32_t count = 0;
    if (!f.read(magic, 8) || std::memcmp(magic, "RLCARPK3", 8) != 0 || !readPod(f, count) || count > 512) { // (a ladder truck with all its lockers: 216)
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
    if (rule.on)
        markCarInside(out, rule);
    for (auto& e : out)
        giveTrim(e.second);
    return out;
}

// Everything loadOneOffModel sets but the meshes (seats, exhausts, flags), for a car whose meshes come later.
static void oneOffFrame(const CarDesign& d, CarModelData& out)
{
    out.rearWheelRadius = d.rearWheelRadius;
    out.modelled = out.oneOff = true;
    const glm::vec3 h = d.driverHips;
    out.driverSeat = h;
    out.driverDoor.z = h.z + 0.15f;
    out.seats = {h, {-h.x, h.y, h.z}};
    if (d.hasRearSeat)
        for (float x : {h.x, -h.x})
            out.seats.push_back({x, h.y + 0.01f, d.rearSeatZ});
    out.exhausts = d.tailpipes;
    // A light car from before the crash-test era (a 1970s hatch, a kei truck) had thin-gauge crumple zones. The built-in
    // structure never builds a car weaker than a 900 kg one (CarStructure: strength floor 0.6), so without this an
    // 800 kg Collection car folds less than a family saloon.
    if (d.physics.mass < 900.0f && d.year < 2000)
        out.crumpleStrength *= 0.6f;
}

bool lazyOneOffModel(const CarDesign& d, CarModelData& out)
{
    if (!redline::fileExists(oneOffPackPath(d.slug, false)))
        return false;
    oneOffFrame(d, out);
    out.lazyPack = true;
    return true;
}

// The packs' mid and far bodies (tools/cars/newset/convert.py opaque()) carry the windows as solid near-black plain
// faces, sRGB (0.02, 0.022, 0.025): they gave the far car its shadow, but from 14 m out every window went black and
// then snapped clear up close (vvslov's 12-26 playtest). The mid body is drawn with the see-through glass in front of
// it, so its solid copy goes: the cabin shows through as it does nearer. The far body has no glass drawn with it, so
// its windows become the game's own car glass, drawn solid (dark, mirror-like: sky and street in it), not matte
// black. The far body's corners were merged (convert.py thinned_far), so its windows no longer carry their own
// colour: they're the dark plain faces lying on the near glass.
static bool solidGlassColour(const Vertex& v)
{
    return v.material == float(Material::Plain) && std::abs(v.color.r * 255.0f - 5.0f) < 0.5f &&
           std::abs(v.color.g * 255.0f - 6.0f) < 0.5f && std::abs(v.color.b * 255.0f - 6.0f) < 0.5f;
}

static void dropSolidGlass(MeshData& m)
{
    std::vector<uint32_t> keep;
    keep.reserve(m.indices.size());
    for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        const uint32_t a = m.indices[t], b = m.indices[t + 1], c = m.indices[t + 2];
        if (solidGlassColour(m.vertices[a]) && solidGlassColour(m.vertices[b]) && solidGlassColour(m.vertices[c]))
            continue;
        keep.insert(keep.end(), {a, b, c});
    }
    m.indices = std::move(keep);
}

static void glassyFarWindows(MeshData& far, const MeshData& glass)
{
    if (glass.vertices.empty() || far.vertices.empty())
        return;
    // Points over the near glass every 4 cm, in a 5 cm grid: a far corner within 5 cm of one lies on a window.
    constexpr float cell = 0.05f;
    auto key = [](const glm::vec3& p) {
        const glm::ivec3 k = glm::ivec3(glm::floor(p / cell));
        return (uint64_t(uint32_t(k.x + 1048576)) << 42) ^ (uint64_t(uint32_t(k.y + 1048576)) << 21) ^ uint64_t(uint32_t(k.z + 1048576));
    };
    // Each cell keeps the near glass's own (smooth) normal there too: the far body's few window triangles fan out
    // from one corner, and with their own normals the sky's reflection showed as a starburst across the glass.
    std::vector<std::pair<uint64_t, glm::vec3>> on;
    for (size_t t = 0; t + 2 < glass.indices.size(); t += 3) {
        const Vertex& va = glass.vertices[glass.indices[t]];
        const Vertex& vb = glass.vertices[glass.indices[t + 1]];
        const Vertex& vc = glass.vertices[glass.indices[t + 2]];
        const glm::vec3 a = va.position, b = vb.position, c = vc.position;
        const int n = std::clamp(int(std::max(glm::length(b - a), glm::length(c - a)) / 0.04f) + 1, 1, 200);
        for (int i = 0; i <= n; ++i)
            for (int j = 0; i + j <= n; ++j) {
                const float u = float(i) / float(n), w = float(j) / float(n);
                on.push_back({key(a + (b - a) * u + (c - a) * w), va.normal * (1.0f - u - w) + vb.normal * u + vc.normal * w});
            }
    }
    std::sort(on.begin(), on.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    {
        // One entry per cell, its normals summed.
        size_t o = 0;
        for (size_t i = 0; i < on.size(); ++i) {
            if (o > 0 && on[o - 1].first == on[i].first)
                on[o - 1].second += on[i].second;
            else
                on[o++] = on[i];
        }
        on.resize(o);
    }
    auto nearGlass = [&](const glm::vec3& p, glm::vec3& normal) {
        const glm::ivec3 k = glm::ivec3(glm::floor(p / cell));
        glm::vec3 sum(0.0f);
        bool found = false;
        for (int x = -1; x <= 1; ++x)
            for (int y = -1; y <= 1; ++y)
                for (int z = -1; z <= 1; ++z) {
                    const uint64_t want = key((glm::vec3(k + glm::ivec3(x, y, z)) + 0.5f) * cell);
                    const auto it = std::lower_bound(on.begin(), on.end(), want, [](const auto& e, uint64_t v) { return e.first < v; });
                    if (it != on.end() && it->first == want) {
                        sum += it->second;
                        found = true;
                    }
                }
        if (found && glm::dot(sum, sum) > 1e-12f)
            normal = glm::normalize(sum);
        return found;
    };
    for (Vertex& v : far.vertices) {
        glm::vec3 normal = v.normal;
        if (v.material == float(Material::Plain) && std::max({v.color.r, v.color.g, v.color.b}) < 13.0f / 255.0f && nearGlass(v.position, normal)) {
            v.material = float(Material::CarGlass);
            v.uv = glm::vec2(0.0f);
            v.normal = normal;
        }
    }
}

static void clearSolidGlass(CarModelData& m)
{
    dropSolidGlass(m.bodyMid);
    glassyFarWindows(m.bodyFar, m.glass);
    for (auto& lp : m.lightPieces) {
        if (lp.level == 2)
            dropSolidGlass(lp.mesh);
        else if (lp.level == 3)
            glassyFarWindows(lp.mesh, m.glass);
    }
}

bool loadOneOffModel(const CarDesign& d, CarModelData& out)
{
    MeshData body, glass, mid, far, wheel, wheelRear, wheelFar, wheelRearFar, brake, brakeRear;
    for (auto& [name, m] : readOneOffPack(oneOffPackPath(d.slug, false))) {
        MeshData* to = name == "body" ? &body : name == "glass" ? &glass : name == "far" ? &far : name == "mid" ? &mid : name == "wheel_front" ? &wheel
                       : name == "wheel_rear" ? &wheelRear : name == "wheel_front_far" ? &wheelFar : name == "wheel_rear_far" ? &wheelRearFar
                       : name == "brake_front" ? &brake : name == "brake_rear" ? &brakeRear : nullptr;
        if (to)
            *to = std::move(m);
        else if (name.size() > 4 && name[0] == 'l' && name[1] == 'p' && name[3] == ':' && name[2] >= '1' && name[2] <= '3')
            // A heavy truck's work piece, cut out of the light bodies (tools/cars/newset/heavy.py) so it can move.
            out.lightPieces.push_back({name.substr(4), -1, name[2] - '0', std::move(m)});
    }
    if (body.empty() || far.empty() || wheel.empty() || wheelRear.empty() || wheelFar.empty() || wheelRearFar.empty())
        return false;
    out.body = std::move(body);
    out.glass = std::move(glass);
    out.bodyFar = std::move(far);
    out.bodyMid = std::move(mid); // (the handed-over cars carry one: LOD2)
    out.wheel = std::move(wheel);
    out.wheelFar = std::move(wheelFar);
    out.wheelRear = std::move(wheelRear);
    out.wheelRearFar = std::move(wheelRearFar);
    out.caliper = std::move(brake);
    out.caliperRear = std::move(brakeRear);
    clearSolidGlass(out);
    // Who sits where: the modelled seats, not the everyday cabin's.
    oneOffFrame(d, out);
    return true;
}

// How far a handed-over car's piece is turned (degrees about its axis) for this pose.
static float tableAt(const std::vector<glm::vec2>& t, float x)
{
    if (t.empty())
        return 0.0f;
    if (x <= t.front().x)
        return t.front().y;
    for (size_t i = 1; i < t.size(); ++i)
        if (x <= t[i].x) {
            const float k = (x - t[i - 1].x) / std::max(t[i].x - t[i - 1].x, 1e-6f);
            return t[i - 1].y + (t[i].y - t[i - 1].y) * k;
        }
    return t.back().y;
}

// Where a steam engine's motion is in its turn: its table at the engine's angle (the crankshaft spins with it).
static float crankShare(const PiecePart& q, const OneOffPose& pose)
{
    float turn = std::fmod(pose.engineTurn, 360.0f) / 360.0f;
    if (turn < 0.0f)
        turn += 1.0f;
    return tableAt(q.table, turn);
}

float pieceAngle(const CarModelData& data, const PiecePart& q, const OneOffPose& pose)
{
    auto wiperSweep = [&]() {
        // The arm and blade follow the sweep of the wiper they ride on (its pivot's degrees).
        for (const PiecePart& w : data.parts)
            if (w.driver == PieceDriver::Wiper)
                return w.degrees * std::clamp(pose.wiper, 0.0f, 1.0f);
        return 0.0f;
    };
    // A lid's or job piece's share of its travel for its control: straight, or by its table (lock rods first).
    auto share = [&](float v) { return q.table.empty() ? v : tableAt(q.table, v); };
    switch (q.driver) {
    case PieceDriver::Door: return q.degrees * share(std::clamp(pose.doors[size_t(q.which & 3)], 0.0f, 1.0f));
    case PieceDriver::Hood: return q.degrees * share(std::clamp(pose.hood, 0.0f, 1.0f));
    case PieceDriver::Trunk: return q.degrees * share(std::clamp(pose.trunk, 0.0f, 1.0f));
    case PieceDriver::Work: {
        // (A fifth wheel rocks both ways: its control runs -1..1.)
        const float v = std::clamp(q.which >= 0 && q.which < 8 ? pose.work[size_t(q.which)] : 0.0f, -1.0f, 1.0f);
        // (A machine's lever runs -1..1 through its own table: the boom down to up, not the same both ways.)
        if (!q.table.empty() && q.table.front().x < 0.0f)
            return q.degrees * tableAt(q.table, v);
        return q.degrees * (v < 0.0f ? -share(-v) : share(v));
    }
    case PieceDriver::Use:
        return q.degrees * share(pose.use && q.which >= 0 && size_t(q.which) < pose.use->size() ? std::clamp((*pose.use)[size_t(q.which)], 0.0f, 1.0f) : 0.0f);
    case PieceDriver::Spin:
        return std::fmod(q.which == 1 ? pose.driveTurn : q.which == 2 ? pose.wheelTurn : pose.engineTurn, 360.0f);
    case PieceDriver::Crank: return q.degrees * crankShare(q, pose);
    case PieceDriver::Beam: {
        // A trailing arm: its pair of wheels risen d metres at its reach r turns it atan(d / r).
        const size_t a = size_t(q.which & 2);
        const float d = 0.5f * (pose.travel[a] + pose.travel[a + 1]);
        const float r = std::max(std::abs(q.reach), 0.05f);
        const float deg = glm::degrees(std::atan2(d, r)) * (q.reach >= 0.0f ? 1.0f : -1.0f);
        return std::clamp(deg, -std::max(q.degrees, 1.0f) * 2.5f, std::max(q.degrees, 1.0f) * 2.5f);
    }
    // Lock to lock: the road wheels' angle over their lock, times the steering wheel's turns.
    case PieceDriver::Steer: return -q.degrees * glm::degrees(pose.steer) / std::max(data.steerLockDegrees, 5.0f);
    case PieceDriver::Needle: return q.degrees * std::clamp(pose.needles[size_t(q.which & 1)], 0.0f, 1.0f);
    // Pedals hang from their pivots: a foot pushes the pad forward, away from the seat.
    case PieceDriver::Pedal: return -q.degrees * std::clamp(pose.pedals[size_t(q.which & 1)], 0.0f, 1.0f);
    // The lever pulls back from Park through Reverse and Neutral to Drive.
    case PieceDriver::Gear: return -q.degrees * std::clamp(pose.gear, 0.0f, 1.0f);
    case PieceDriver::Flap: return q.degrees * std::clamp(pose.flap, 0.0f, 1.0f);
    case PieceDriver::Spoiler: return q.degrees * std::clamp(pose.spoiler, 0.0f, 1.0f);
    case PieceDriver::PopUp: return q.degrees * std::clamp(pose.popup, 0.0f, 1.0f);
    case PieceDriver::Wiper: return q.degrees * std::clamp(pose.wiper, 0.0f, 1.0f);
    case PieceDriver::WiperHinge:
    case PieceDriver::WiperClip: return tableAt(q.table, wiperSweep());
    case PieceDriver::Arm: {
        // The arm swings with its wheel: risen d metres at the end of a reach r turns it atan(d / r).
        const float d = pose.travel[size_t(q.which & 3)];
        const float r = std::max(std::abs(q.reach), 0.05f);
        const float a = glm::degrees(std::atan2(d, r)) * (q.reach >= 0.0f ? 1.0f : -1.0f);
        return std::clamp(a, -std::max(q.degrees, 1.0f) * 2.5f, std::max(q.degrees, 1.0f) * 2.5f);
    }
    default: return 0.0f;
    }
}

// How far along its travel a sliding piece is (0..1; a drag link -1..1 with the steering).
static float slideShare(const CarModelData& data, const PiecePart& q, const OneOffPose& pose)
{
    auto share = [&](float v) { return q.table.empty() ? v : tableAt(q.table, v); };
    switch (q.driver) {
    case PieceDriver::SteerSlide: return std::clamp(glm::degrees(pose.steer) / std::max(data.steerLockDegrees, 5.0f), -1.0f, 1.0f);
    case PieceDriver::Crank: return crankShare(q, pose);
    // (A machine's lever runs -1..1 about the file's rest: its table, which starts below 0, says where to.)
    case PieceDriver::Work: {
        const float v = q.which >= 0 && q.which < 8 ? pose.work[size_t(q.which)] : 0.0f;
        return share(std::clamp(v, !q.table.empty() && q.table.front().x < 0.0f ? -1.0f : 0.0f, 1.0f));
    }
    case PieceDriver::Door: return share(std::clamp(pose.doors[size_t(q.which & 3)], 0.0f, 1.0f));
    case PieceDriver::Use:
        return share(pose.use && q.which >= 0 && size_t(q.which) < pose.use->size() ? std::clamp((*pose.use)[size_t(q.which)], 0.0f, 1.0f) : 0.0f);
    case PieceDriver::Hood: return share(std::clamp(pose.hood, 0.0f, 1.0f));
    case PieceDriver::Trunk: return share(std::clamp(pose.trunk, 0.0f, 1.0f));
    // A fork's slider (a trike's): up its stanchions as its wheel rises, the wheel's rise over the slide's own.
    case PieceDriver::Arm:
        return std::clamp(pose.travel[size_t(q.which & 3)] / std::max(q.slide * std::max(q.axis.y, 0.3f), 1e-3f), -0.6f, 1.2f);
    default: return 0.0f;
    }
}

// The point share s (0..1) of the way along a track, by distance (a sliding door's: out, then back).
static glm::vec3 pathAt(const std::vector<glm::vec3>& path, float s)
{
    float total = 0.0f;
    for (size_t i = 1; i < path.size(); ++i)
        total += glm::length(path[i] - path[i - 1]);
    float left = std::clamp(s, 0.0f, 1.0f) * total;
    for (size_t i = 1; i < path.size(); ++i) {
        const float len = glm::length(path[i] - path[i - 1]);
        if (left <= len && len > 1e-6f)
            return glm::mix(path[i - 1], path[i], left / len);
        left -= len;
    }
    return path.back();
}

void posePieces(const CarModelData& data, const OneOffPose& pose, std::vector<glm::mat3>& partTurn, std::vector<glm::vec3>& partShift)
{
    const size_t n = data.parts.size();
    partTurn.assign(n, glm::mat3(1.0f));
    partShift.assign(n, glm::vec3(0.0f));
    std::vector<char> done(n, 0);
    std::function<void(size_t)> place = [&](size_t i) {
        if (done[i])
            return;
        done[i] = 1;
        const PiecePart& q = data.parts[i];
        glm::mat3 parentTurn(1.0f);
        glm::vec3 parentShift(0.0f);
        if (q.parent >= 0 && size_t(q.parent) < n && size_t(q.parent) != i) {
            place(size_t(q.parent));
            parentTurn = partTurn[size_t(q.parent)];
            parentShift = partShift[size_t(q.parent)];
        }
        glm::mat3 turn(1.0f);
        glm::vec3 shift(0.0f);
        const float deg = pieceAngle(data, q, pose);
        if (q.driver == PieceDriver::Aim && q.which >= 0 && size_t(q.which) < n) {
            // A ram's barrel or rod: from its own pin (carried by its parent) to its partner's pin (carried by the
            // partner's parent), turned the least way from how that line ran at rest. (Not the partner itself:
            // the two aim at each other.)
            const PiecePart& o = data.parts[size_t(q.which)];
            glm::mat3 otherTurn(1.0f);
            glm::vec3 otherShift(0.0f);
            if (o.parent >= 0 && size_t(o.parent) < n && size_t(o.parent) != i && size_t(o.parent) != size_t(q.which)) {
                place(size_t(o.parent));
                otherTurn = partTurn[size_t(o.parent)];
                otherShift = partShift[size_t(o.parent)];
            }
            const glm::vec3 self = parentTurn * q.pivot + parentShift, other = otherTurn * o.pivot + otherShift;
            const glm::vec3 now = glm::transpose(parentTurn) * (other - self), rest = o.pivot - q.pivot;
            if (glm::length(now) > 1e-4f && glm::length(rest) > 1e-4f)
            {
                const glm::vec3 a = glm::normalize(rest), b = glm::normalize(now);
                const float d = glm::dot(a, b);
                if (d > -0.9999f)
                    turn = glm::mat3_cast(glm::normalize(glm::quat(1.0f + d, glm::cross(a, b))));
            }
        } else if (q.driver == PieceDriver::Level) {
            // The car's up, seen from its parent's frame, flattened across its axis: turned back to it.
            const glm::vec3 ax = glm::normalize(q.axis);
            glm::vec3 up = glm::transpose(parentTurn) * glm::vec3(0.0f, 1.0f, 0.0f);
            up -= ax * glm::dot(up, ax);
            glm::vec3 rest = glm::vec3(0.0f, 1.0f, 0.0f) - ax * ax.y;
            if (glm::length(up) > 1e-4f && glm::length(rest) > 1e-4f) {
                up = glm::normalize(up);
                rest = glm::normalize(rest);
                const float a = std::atan2(glm::dot(glm::cross(rest, up), ax), glm::dot(rest, up));
                turn = glm::mat3_cast(glm::angleAxis(a, ax));
            }
        } else if (!q.track.empty()) {
            // Along its track: the rows are equal steps of its control (with its table, if it has one).
            const float f = std::clamp(slideShare(data, q, pose), 0.0f, 1.0f) * float(q.track.size() - 1);
            const size_t a = std::min(size_t(f), q.track.size() - 1), b = std::min(a + 1, q.track.size() - 1);
            const glm::vec4 row = glm::mix(q.track[a], q.track[b], f - float(a));
            shift = glm::vec3(row);
            turn = glm::mat3_cast(glm::angleAxis(glm::radians(row.w), glm::vec3(1.0f, 0.0f, 0.0f)));
        } else if (q.driver == PieceDriver::Window) {
            const float open = std::clamp(pose.windows[size_t(q.which & 3)], 0.0f, 1.0f);
            if (q.run.size() >= 2) {
                // Down the door's channel (windowRun): the glass's bottom edge point to the row's place, turned with
                // the channel about the car's length.
                const float f = open * float(q.run.size() - 1);
                const size_t a = std::min(size_t(f), q.run.size() - 1), b = std::min(a + 1, q.run.size() - 1);
                const glm::vec3 row = glm::mix(q.run[a], q.run[b], f - float(a));
                turn = glm::mat3_cast(glm::angleAxis(row.z, glm::vec3(0.0f, 0.0f, 1.0f)));
                const glm::vec3 from(q.runFrom, q.pivot.z), to(row.x, row.y, q.pivot.z);
                shift = (to - turn * from) - (q.pivot - turn * q.pivot);
            } else {
                shift = q.axis * (q.slide * open);
            }
        } else if (q.driver == PieceDriver::Axle) {
            // A beam axle: up with its wheels' mean, tipped by their difference.
            const size_t a = size_t(q.which), b = a + 1;
            const float track = std::max(data.physics.frontTrack, 0.5f);
            shift = glm::vec3(0.0f, 0.5f * (pose.travel[a] + pose.travel[b]), 0.0f);
            const float roll = std::atan2(pose.travel[a] - pose.travel[b], track) * (q.axis.z >= 0.0f ? 1.0f : -1.0f);
            turn = glm::mat3_cast(glm::angleAxis(roll, q.axis));
        } else if (q.slide > 0.0f && q.driver != PieceDriver::Fixed) {
            // A piece that slides instead of turning: a drag link with the steering, landing legs, ram stages.
            const float s = slideShare(data, q, pose);
            shift = q.path.size() >= 2 ? pathAt(q.path, s) : q.axis * (q.slide * s);
        } else if (std::abs(deg) > 1e-4f) {
            turn = glm::mat3_cast(glm::angleAxis(glm::radians(deg), q.axis));
            // A door that swings up eases out sideways off the body over the first 18% of its travel.
            if (q.driver == PieceDriver::Door && q.ease != 0.0f)
                shift = glm::vec3(q.ease * std::min(1.0f, std::clamp(pose.doors[size_t(q.which & 3)], 0.0f, 1.0f) / 0.18f), 0.0f, 0.0f);
        }
        // Stretched along its own line before it turns (a tarp paying off its roll, the load heaped in the body).
        if (!q.stretch.empty() && q.stretchControl >= 0 && q.stretchControl < 8) {
            const float s = tableAt(q.stretch, std::clamp(pose.work[size_t(q.stretchControl)], 0.0f, 1.0f));
            const glm::mat3 grow = glm::mat3(1.0f) + (s - 1.0f) * glm::outerProduct(q.stretchDir, q.stretchDir);
            // (v -> pivot + turn * (grow * (v - centre) + centre - pivot): the extra move keeps the centre put.)
            shift += turn * ((glm::mat3(1.0f) - grow) * (q.stretchCentre - q.pivot));
            turn = turn * grow;
        }
        // In the car's frame: turn about the pivot (where the parent has carried it), then the parent's move.
        partTurn[i] = parentTurn * turn;
        partShift[i] = parentTurn * (q.pivot - turn * q.pivot + shift) + parentShift;
    };
    for (size_t i = 0; i < n; ++i)
        place(i);
}

// --- The full-detail cars, streamed ---

// A car's own engine bay, cut out of its full body: every triangle of the fixed body that lies under the shut hood
// (a 5 cm map of the hood's underside height), down to about a metre below it. A wreck whose hood has sprung open
// or torn off shows this instead of the generic stand-in (DamageView: the coordinator's 12-28 note, after the PC
// check found the stand-in's flat black radiator box). Empty when the pack has no separate hood.
static MeshData cutBay(const std::vector<std::pair<std::string, MeshData>>& pack)
{
    const MeshData* hood = nullptr;
    const MeshData* body = nullptr;
    for (const auto& [name, m] : pack) {
        if (name == "hood" && !m.empty())
            hood = &m;
        else if (name == "body")
            body = &m;
    }
    MeshData out;
    if (!hood || !body || body->indices.empty())
        return out;
    constexpr float kCell = 0.05f;
    glm::vec2 lo(1e9f), hi(-1e9f);
    float hoodLow = 1e9f;
    for (const Vertex& v : hood->vertices) {
        const glm::vec3 q = v.position + hood->origin;
        lo = glm::min(lo, glm::vec2(q.x, q.z));
        hi = glm::max(hi, glm::vec2(q.x, q.z));
        hoodLow = std::min(hoodLow, q.y);
    }
    const int nx = int((hi.x - lo.x) / kCell) + 1, nz = int((hi.y - lo.y) / kCell) + 1;
    if (nx <= 0 || nz <= 0 || nx > 400 || nz > 400)
        return out;
    std::vector<float> under(size_t(nx) * size_t(nz), 1e9f);
    for (const Vertex& v : hood->vertices) {
        const glm::vec3 q = v.position + hood->origin;
        const int i = std::clamp(int((q.x - lo.x) / kCell), 0, nx - 1), j = std::clamp(int((q.z - lo.y) / kCell), 0, nz - 1);
        under[size_t(i) * size_t(nz) + size_t(j)] = std::min(under[size_t(i) * size_t(nz) + size_t(j)], q.y);
    }
    auto hoodAbove = [&](float x, float z) {
        // (The nearest cells too: a hood's mesh is sparse where it is flat.)
        const int i0 = int((x - lo.x) / kCell), j0 = int((z - lo.y) / kCell);
        float y = 1e9f;
        for (int di = -2; di <= 2; ++di)
            for (int dj = -2; dj <= 2; ++dj) {
                const int i = i0 + di, j = j0 + dj;
                if (i >= 0 && j >= 0 && i < nx && j < nz)
                    y = std::min(y, under[size_t(i) * size_t(nz) + size_t(j)]);
            }
        return y;
    };
    std::vector<int32_t> remap(body->vertices.size(), -1);
    out.origin = body->origin;
    for (size_t t = 0; t + 2 < body->indices.size(); t += 3) {
        const Vertex& a = body->vertices[body->indices[t]];
        const Vertex& b = body->vertices[body->indices[t + 1]];
        const Vertex& c = body->vertices[body->indices[t + 2]];
        // Only the machinery: no painted sheet (the shell, the inner fenders and the bay's own painted walls are
        // drawn by the bent body already; cut out rigid they poked through it as a nest of jagged shards round
        // the engine once a cook-off had bulged the shell: car damage PC checks 8 and 9), no glass, and no big
        // panel-sized triangles whatever their material.
        const int mat = int(a.material + 0.5f);
        if (mat == int(redline::Material::Paint) || mat == int(redline::Material::CarGlass))
            continue;
        const float edge = std::max({glm::length(b.position - a.position), glm::length(c.position - b.position), glm::length(a.position - c.position)});
        if (edge > 0.35f)
            continue;
        const glm::vec3 m = (a.position + b.position + c.position) / 3.0f + body->origin;
        const float inset = 0.05f; // not the fender tops and shut lines round the hood's edge
        bool inside = true;
        for (const Vertex* v : {&a, &b, &c}) { // every corner, not just the middle: no triangle half out of the bay
            const glm::vec3 q = v->position + body->origin;
            inside = inside && q.x > lo.x + inset && q.x < hi.x - inset && q.z > lo.y + inset && q.z < hi.y - inset;
        }
        if (!inside)
            continue;
        const float top = hoodAbove(m.x, m.z);
        if (top > 1e8f || m.y > top - 0.012f || m.y < hoodLow - 0.7f)
            continue;
        for (size_t k = 0; k < 3; ++k) {
            const uint32_t o = body->indices[t + k];
            if (remap[o] < 0) {
                remap[o] = int32_t(out.vertices.size());
                out.vertices.push_back(body->vertices[o]);
            }
            out.indices.push_back(uint32_t(remap[o]));
        }
    }
    return out;
}

static std::vector<std::pair<std::string, MeshData>> readOneOffPackWithBay(const std::string& path, const CarInsideRule& inside,
                                                                           const DoorCutSource* cut)
{
    auto pack = readOneOffPack(path, inside);
    if (cut) // (on the pack as read, before the grime is laid on)
        makeDoorCut(*cut, pack);
    MeshData bay = cutBay(pack);
    if (!bay.indices.empty())
        pack.emplace_back("__bay", std::move(bay));
    return pack;
}

const redline::Mesh* OneOffDetail::bay(int model, const CarModelData& data, float dist)
{
    if (!data.oneOff || data.nearPack.empty() || dist > kLoadPieces)
        return nullptr;
    const auto [want, first] = m_wanted.try_emplace(model, Wanted{&data, dist});
    if (!first)
        want->second.dist = std::min(want->second.dist, dist);
    const auto it = m_cars.find(model);
    if (it == m_cars.end() || !it->second.ready)
        return nullptr;
    it->second.used = m_now;
    return it->second.bay.get();
}

OneOffDetail::~OneOffDetail()
{
    stopLoader(); // (reads not started yet are dropped: their futures say so)
    for (auto& [model, e] : m_cars)
        if (e.loading.valid())
            e.loading.wait();
}

// The inside-mark rule for a car's full pack: its axles and tyre sizes (the arches keep their dirt).
static CarInsideRule insideRule(const CarModelData& data)
{
    CarInsideRule r;
    r.on = !data.seats.empty();
    r.frontAxleZ = data.shape.frontAxleZ;
    r.rearAxleZ = data.shape.rearAxleZ;
    float wr = 0.0f;
    for (const Vertex& v : data.wheel.vertices)
        wr = std::max(wr, std::abs(v.position.y));
    r.frontRadius = wr > 0.1f ? wr : 0.34f;
    r.rearRadius = data.rearWheelRadius > 0.1f ? data.rearWheelRadius : r.frontRadius;
    r.frontHalfTrack = 0.5f * data.physics.frontTrack;
    r.rearHalfTrack = 0.5f * (data.physics.rearTrack > 0.1f ? data.physics.rearTrack : data.physics.frontTrack);
    return r;
}

std::future<OneOffDetail::ReadyPack> OneOffDetail::startRead(const CarModelData& data, std::shared_ptr<const DoorCutSource> cut)
{
    Job job;
    job.cut = std::move(cut);
    job.path = data.nearPack;
    job.shape = data.shape; // (copies: the model's data can change on the main thread meanwhile)
    job.wheelRadius = data.physics.wheelRadius;
    job.inside = insideRule(data);
    job.baked = data.bakedGrime;
    job.walkIn = data.walk != nullptr;
    std::future<ReadyPack> f = job.done.get_future();
    {
        std::lock_guard lock(m_jobLock);
        m_jobs.push_back(std::move(job));
    }
    if (!m_loader.joinable())
        m_loader = std::thread([this] {
            for (;;) {
                Job j;
                {
                    std::unique_lock lock(m_jobLock);
                    m_jobWake.wait(lock, [this] { return m_stopLoader || !m_jobs.empty(); });
                    if (m_stopLoader)
                        return;
                    j = std::move(m_jobs.front());
                    m_jobs.pop_front();
                }
                try {
                    j.done.set_value(readAndPrepare(j.path, j.shape, j.wheelRadius, j.inside, j.cut.get(), j.baked, j.walkIn));
                } catch (...) {
                    j.done.set_exception(std::current_exception());
                }
            }
        });
    m_jobWake.notify_one();
    return f;
}

void OneOffDetail::stopLoader()
{
    {
        std::lock_guard lock(m_jobLock);
        m_stopLoader = true;
        m_jobs.clear(); // (their promises go: the futures hold a broken promise, ready at once)
    }
    m_jobWake.notify_all();
    if (m_loader.joinable())
        m_loader.join();
}

OneOffDetail::ReadyPack OneOffDetail::readAndPrepare(const std::string& path, const CarShape& shape, float wheelRadius,
                                                     const CarInsideRule& inside, const DoorCutSource* cut, bool baked, bool walkIn)
{
    // (On a loading thread: the grime and lamp sides, and the packing into upload memory, were the main thread's.)
    ReadyPack out;
    auto pack = readOneOffPackWithBay(path, inside, cut); // (its engine bay cut out as "__bay": DamageView draws it on a wreck)
    for (auto& [name, m] : pack) {
        Ready r;
        r.name = std::move(name);
        r.mesh = std::move(m);
        const bool wheel = r.name == "wheel_front" || r.name == "wheel_rear" || r.name == "brake_front" || r.name == "brake_rear";
        if (!wheel && !startsWith(r.name, "glass")) {
            addGrime(r.mesh, shape, wheelRadius, baked); // (baked: a worn machine's own dirt kept, packWorn)
            markLampSides(r.mesh);
        }
        if (walkIn && !startsWith(r.name, "glass") && r.name != "__bay")
            tonePaleCabin(r.mesh, shape);
        if (!r.mesh.indices.empty() && r.name != "__bay") // (the bay is made into a mesh as it is: upload())
            r.prepared = redline::prepareMeshUpload(r.mesh);
        out.push_back(std::move(r));
    }
    return out;
}

// A side window's run down its door (PiecePart::run), from the glass's and the door's shapes at rest. Across the car,
// in a slice through the middle of the pane: the glass's bottom edge, the line its lower part leans on, and the door
// below (its outer skin and inner face every centimetre down). The pane turns onto the door cavity's line and runs down it.
// The travel takes the whole pane in, 3 cm past its highest point, but not past the bottom of the skin that was found.
static void windowRun(const PiecePart& q, const std::vector<std::pair<glm::vec3, glm::vec3>>& glass,
                      const std::vector<std::pair<glm::vec3, glm::vec3>>* door)
{
    q.runMeasured = true;
    if (glass.size() < 12)
        return;
    float z0 = 1e9f, z1 = -1e9f, xs = 0.0f, top = -1e9f;
    for (const auto& [p, n] : glass) {
        top = std::max(top, p.y);
        z0 = std::min(z0, p.z);
        z1 = std::max(z1, p.z);
        xs += p.x;
    }
    const float side = xs >= 0.0f ? 1.0f : -1.0f, zm = 0.5f * (z0 + z1), half = std::max(0.06f, 0.08f * (z1 - z0));
    // The pane's outer face in the slice, as (u, y): u = x outward (+ on either side of the car).
    std::vector<glm::vec2> face;
    for (const auto& [p, n] : glass)
        if (std::abs(p.z - zm) <= half && n.x * side > 0.2f)
            face.emplace_back(p.x * side, p.y);
    if (face.size() < 6)
        return;
    float yb = 1e9f, yt = -1e9f;
    for (const glm::vec2& f : face) {
        yb = std::min(yb, f.y);
        yt = std::max(yt, f.y);
    }
    const float height = yt - yb;
    if (height < 0.08f)
        return;
    glm::vec2 edge(0.0f);
    int ne = 0;
    for (const glm::vec2& f : face)
        if (f.y < yb + 0.01f) {
            edge += f;
            ++ne;
        }
    edge /= float(ne);
    // (All the way in: the pane's highest point, anywhere along it, 3 cm under where its bottom edge started.)
    float travel = top - edge.y + 0.03f;
    // The door below the edge, per centimetre: its outer skin (outermost point) and its inner face (innermost).
    constexpr float kStep = 0.01f;
    const int bins = int((travel + 0.06f) / kStep) + 1;
    std::vector<float> skin(size_t(bins), -1e9f), card(size_t(bins), 1e9f);
    if (door)
        for (const auto& [p, n] : *door) {
            if (std::abs(p.z - zm) > half)
                continue;
            const int k = int(std::floor((edge.y + 0.02f - p.y) / kStep));
            if (k < 0 || k >= bins)
                continue;
            if (n.x * side >= 0.5f)
                skin[size_t(k)] = std::max(skin[size_t(k)], p.x * side);
            // (The door's inner face, towards the cabin: not the armrest or pull handle standing further in.)
            if (n.x * side <= -0.3f && p.x * side > edge.x - 0.12f)
                card[size_t(k)] = std::min(card[size_t(k)], p.x * side);
        }
    // (Gaps filled from their neighbours; where the skin runs out, the travel stops.)
    int last = -1, found = 0;
    for (int k = 0; k < bins; ++k)
        if (skin[size_t(k)] > -1e8f) {
            if (last >= 0)
                for (int j = last + 1; j < k; ++j)
                    skin[size_t(j)] = glm::mix(skin[size_t(last)], skin[size_t(k)], float(j - last) / float(k - last));
            last = k;
            ++found;
        }
    { // (Smoothed: the outermost within 2 cm either way, so a handle recess or a crease doesn't dent it.)
        std::vector<float> wide = skin;
        for (int k = 0; k <= last; ++k)
            for (int j = std::max(0, k - 2); j <= std::min(last, k + 2); ++j)
                wide[size_t(k)] = std::max(wide[size_t(k)], skin[size_t(j)]);
        skin = std::move(wide);
    }
    std::vector<glm::vec3> rows;
    constexpr int kRows = 9;
    q.runFrom = glm::vec2(edge.x * side, edge.y);
    const bool skinned = door && found >= 8 && last >= 6;
    if (skinned)
        travel = std::min(travel, float(last) * kStep - 0.03f);
    // The door's cavity below the belt: the middle between its outer skin and its inner face, as a line (least
    // squares over the travel). The pane turns about its bottom edge (the belt slot) until it lies along that line,
    // over the first third of the travel, and slides down it: so a pane leaning in at the top (most are) goes into
    // the door and not out behind the door card into the cabin, which is what a plain drop did.
    double my = 0, mu = 0, myy = 0, myu = 0, n = 0;
    if (skinned)
        for (int k = 3; k <= last && float(k) * kStep <= travel + 0.02f; ++k)
            if (card[size_t(k)] < 1e8f && card[size_t(k)] < skin[size_t(k)] - 0.01f) {
                const double y = edge.y + 0.02f - (float(k) + 0.5f) * kStep, u = 0.5 * (card[size_t(k)] + skin[size_t(k)]);
                my += y; mu += u; myy += y * y; myu += y * u; n += 1;
            }
    auto slopeOf = [](double n, double my, double mu, double myy, double myu) {
        const double vy = n > 0 ? myy / n - (my / n) * (my / n) : 0.0;
        return vy > 1e-8 ? std::clamp(float((myu / n - (my / n) * (mu / n)) / vy), -0.8f, 0.8f) : 0.0f; // du/dy
    };
    // The pane's own lean, over its lower third.
    double gy = 0, gu = 0, gyy = 0, gyu = 0, gn = 0;
    const float lower = yb + std::max(0.35f * height, 0.06f);
    for (const glm::vec2& f : face)
        if (f.y <= lower) {
            gy += f.y; gu += f.x; gyy += f.y * f.y; gyu += f.y * f.x; gn += 1;
        }
    const float paneLean = slopeOf(gn, gy, gu, gyy, gyu);
    const float cavityLean = n >= 6 ? slopeOf(n, my, mu, myy, myu) : paneLean;
    // (Downward directions (du/dy taken going down is -lean); the turn takes the first onto the second.)
    const float turnBy = std::clamp(std::atan2(-1.0f, -cavityLean) - std::atan2(-1.0f, -paneLean), -0.5f, 0.5f);
    const glm::vec2 down = glm::normalize(glm::vec2(-cavityLean, -1.0f));
    // (And over the same first third the edge moves across onto the cavity's middle line, clear of the inner face.)
    const bool cavity = n >= 6;
    const float midY = cavity ? float(my / n) : 0.0f, midU = cavity ? float(mu / n) : 0.0f;
    for (int i = 0; i < kRows; ++i) {
        const float f = float(i) / float(kRows - 1);
        const float t = std::clamp(f / 0.33f, 0.0f, 1.0f), ease = t * t * (3.0f - 2.0f * t);
        glm::vec2 at = edge + down * (travel * f);
        if (cavity) {
            const float across = std::clamp(midU + cavityLean * (at.y - midY) - at.x, -0.04f, 0.04f);
            at.x += across * ease;
        }
        rows.emplace_back(at.x * side, at.y, turnBy * ease * side);
    }
    q.run = std::move(rows);
}

void OneOffDetail::upload(Entry& e, const CarModelData& data, bool all)
{
    static const char* const kDoors[4] = {"door_front_left", "door_front_right", "door_rear_left", "door_rear_right"};
    redline::MeshKind kind("cars: full detail (cabins, bays, doors)");
    const auto start = std::chrono::steady_clock::now();
    bool any = false;
    while (!e.waiting.empty()) {
        // (One piece at least, then until kUploadMs is spent: a car's 35 pieces, 56 MB, came onto the card in one
        // 100 ms frame on vvslov's PC.)
        if (!all && any && std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() > kUploadMs)
            break;
        any = true;
        ++e.uploadPieces;
        Ready r = std::move(e.waiting.back());
        e.waiting.pop_back();
        const std::string& name = r.name;
        redline::MeshData& m = r.mesh;
        e.bytes += m.vertices.size() * sizeof(redline::Vertex) + m.indices.size() * sizeof(uint32_t);
        if (name == "__bay") { // (cutBay: drawn only for a wreck, by DamageView)
            e.bay = std::make_unique<redline::Mesh>(m);
            continue;
        }
        if (name == "wheel_front" || name == "wheel_rear" || name == "brake_front" || name == "brake_rear") {
            (startsWith(name, "wheel") ? e.wheel : e.brake)[name.back() == 'r' ? 1 : 0] = std::make_unique<redline::Mesh>(m, std::move(r.prepared));
            continue;
        }
        Piece p;
        p.glass = startsWith(name, "glass");
        std::string part = p.glass && name.size() > 6 ? name.substr(6) : name;
        if (!data.parts.empty()) {
            // A handed-over car: each piece moves as its .parts line says (the body and the rest stay put).
            for (size_t k = 0; k < data.parts.size(); ++k)
                if (data.parts[k].name == part)
                    p.part = int(k);
            // (Side windows' glass and the doors they run in: kept for windowRun.)
            if (startsWith(name, "glass_window") || startsWith(name, "door_")) {
                auto& keep = e.shapes[name];
                keep.reserve(m.vertices.size());
                for (const redline::Vertex& v : m.vertices)
                    keep.emplace_back(v.position, v.normal);
            }
            p.mesh = std::make_unique<redline::Mesh>(m, std::move(r.prepared));
            e.pieces.push_back(std::move(p));
            continue;
        }
        // A two-door car's doors are just "door_left" and "door_right".
        for (int k = 0; k < 4; ++k)
            if (part == kDoors[k])
                p.door = k;
        if (part == "door_left" || part == "door_right")
            p.door = part == "door_left" ? 0 : 1;
        p.door = part == "hood" ? 4 : part == "trunk" ? 5 : part == "steering" ? 6 : p.door;
        const bool right = p.door >= 0 && p.door < 4 && (p.door & 1) != 0;
        std::string hinge = part;
        if (p.door >= 0 && p.door < 4)
            hinge = part.substr(0, part.rfind('_'));
        bool found = p.door < 0;
        for (const PieceHinge& h : data.hinges)
            if (h.piece == hinge) {
                // Hinges are measured on the left; the right side is its mirror image.
                p.pivot = right ? glm::vec3(-h.pivot.x, h.pivot.y, h.pivot.z) : h.pivot;
                p.axis = glm::normalize(right ? glm::vec3(h.axis.x, -h.axis.y, -h.axis.z) : h.axis);
                p.degrees = h.degrees;
                p.slide = right ? glm::vec3(-h.slide.x, h.slide.y, h.slide.z) : h.slide;
                found = true;
            }
        if (!found)
            p.door = -1;
        p.mesh = std::make_unique<redline::Mesh>(m, std::move(r.prepared));
        e.pieces.push_back(std::move(p));
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    ++e.uploadFrames;
    e.uploadMs += ms;
    e.slowestUploadMs = std::max(e.slowestUploadMs, ms);
    if (e.waiting.empty()) {
        // Every side window's run down its door, once the glass and the door are both in.
        for (const PiecePart& q : data.parts) {
            if (q.driver != PieceDriver::Window || q.runMeasured)
                continue;
            const auto g = e.shapes.find("glass_" + q.name);
            if (g == e.shapes.end())
                continue;
            const std::vector<std::pair<glm::vec3, glm::vec3>>* door = nullptr;
            if (q.parent >= 0 && size_t(q.parent) < data.parts.size())
                if (const auto d = e.shapes.find(data.parts[size_t(q.parent)].name); d != e.shapes.end())
                    door = &d->second;
            windowRun(q, g->second, door);
        }
        e.shapes.clear();
        e.ready = !e.pieces.empty();
        char line[512];
        std::snprintf(line, sizeof line, "Full-detail car on the card: %s, %d pieces, %.0f MB, over %d frames (%.1f ms in all, slowest frame %.1f ms)",
                      data.nearPack.c_str(), e.uploadPieces, double(e.bytes) / (1024.0 * 1024.0), e.uploadFrames, e.uploadMs,
                      e.slowestUploadMs);
        redline::log::info(line);
    }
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
    // And only as many as fit the card's budget for them, nearest first (the car you're in or beside is the
    // nearest, so it always gets its cabin): a cabin at the detail raise's level is ~65 MB, so ten different
    // ones in a busy street would be ~650 MB. A car not loaded yet counts at its pack's size on disk times 13.
    size_t budget = 0, keep = 0;
    for (const auto& [dist, model] : near) {
        const auto b = m_bytes.find(model);
        size_t cost = b != m_bytes.end() ? b->second : 0;
        if (cost == 0) {
            std::error_code ec;
            const auto onDisk = std::filesystem::file_size(m_wanted[model].data->nearPack, ec);
            cost = ec ? size_t(30) << 20 : size_t(onDisk) * 13;
            m_bytes[model] = cost;
        }
        if (keep > 0 && budget + cost > kBudgetBytes)
            break;
        budget += cost;
        ++keep;
    }
    near.resize(keep);
    auto chosen = [&](int model) { return std::any_of(near.begin(), near.end(), [&](const auto& n) { return n.second == model; }); };
    // Room is short when the nearest want more cars than may be held, or more memory than the budget left by
    // the ones held that aren't wanted now.
    size_t others = 0;
    for (const auto& [model, e] : m_cars)
        if (!chosen(model))
            others += e.bytes;
    const bool full = m_cars.size() + size_t(std::count_if(near.begin(), near.end(), [&](const auto& n) { return !m_cars.count(n.second); })) > kMost ||
                      others + budget > kBudgetBytes;
    bool uploaded = false;
    for (auto it = m_cars.begin(); it != m_cars.end();) {
        Entry& e = it->second;
        if (e.loading.valid() && e.loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            redline::profile::Scope got("full detail: taken from the loader");
            try {
                e.waiting = e.loading.get();
            } catch (...) {
                e.waiting.clear(); // (only when the loader stopped: counts as a failed read)
            }
            e.failed = e.waiting.empty();
        }
        if (!e.waiting.empty() && !uploaded) {
            redline::profile::Scope pieces("full detail: pieces onto the card");
            upload(e, *m_data[it->first], false);
            uploaded = true;
            if (e.waiting.empty())
                m_bytes[it->first] = e.bytes; // its real size from now on
        }
        // Nobody near it for kIdleSeconds: give the memory back (a clock that jumped back counts as away, too).
        if (!e.loading.valid() && !chosen(it->first) && !e.failed && std::abs(now - e.used) > kIdleSeconds) {
            redline::profile::Scope gone("full detail: let go");
            it = m_cars.erase(it);
        } else
            ++it;
    }
    // Nearer ones need the room: the held ones not wanted now go, the longest unused first, only as many as it takes.
    if (full) {
        std::vector<std::pair<double, int>> idle;
        for (const auto& [model, e] : m_cars)
            if (!e.loading.valid() && !chosen(model))
                idle.push_back({e.failed ? -1e30 : e.used, model});
        std::sort(idle.begin(), idle.end());
        for (const auto& [used, model] : idle) {
            size_t held = 0, missing = 0;
            for (const auto& [m, e] : m_cars)
                if (!chosen(m))
                    held += e.bytes;
            for (const auto& n : near)
                missing += m_cars.count(n.second) ? 0 : 1;
            if (m_cars.size() + missing <= kMost && held + budget <= kBudgetBytes)
                break;
            redline::profile::Scope gone("full detail: let go");
            m_cars.erase(model);
        }
    }
    redline::profile::Scope starting("full detail: reads started");
    // (12-28 on vvslov's PC this step took ~100 ms whenever a car had just gone on the card, with no timer inside
    // it naming why: each part is timed and a slow one is written to the log.)
    using SteadyClock = std::chrono::steady_clock;
    const auto ms = [](SteadyClock::time_point a, SteadyClock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
    const auto t0 = SteadyClock::now();
    double tFind = 0.0, tInsert = 0.0, tQueue = 0.0, tNow = 0.0;
    int started = 0, looked = 0;
    // Start reading the ones still missing, nearest first, two at a time.
    size_t busy = size_t(std::count_if(m_cars.begin(), m_cars.end(), [](const auto& c) { return c.second.loading.valid(); }));
    const auto t1 = SteadyClock::now();
    for (const auto& [dist, model] : near) {
        ++looked;
        const auto a = SteadyClock::now();
        if (m_cars.count(model) || m_cars.size() >= kMost) {
            tFind += ms(a, SteadyClock::now());
            continue;
        }
        const CarModelData* data = m_wanted[model].data;
        tFind += ms(a, SteadyClock::now());
        if (!waitForLoads && busy >= 2)
            break;
        const auto b = SteadyClock::now();
        Entry& e = m_cars[model];
        e.used = now;
        m_data[model] = data;
        // While its full pack is in hand, match its light bodies' triangles to its real doors, hood and trunk
        // (DoorCuts.h), once per light copy.
        const std::shared_ptr<const DoorCut> had = doorCut(model);
        const bool cut = doorCutWanted(*data) && (!had || had->packVersion != data->packVersion);
        std::shared_ptr<const DoorCutSource> source = cut ? std::make_shared<const DoorCutSource>(doorCutSource(model, *data)) : nullptr;
        const auto c = SteadyClock::now();
        tInsert += ms(b, c);
        if (waitForLoads) {
            e.waiting = readAndPrepare(data->nearPack, data->shape, data->physics.wheelRadius, insideRule(*data), source.get(),
                                       data->bakedGrime, data->walk != nullptr);
            e.failed = e.waiting.empty();
            upload(e, *data, true);
            m_bytes[model] = e.bytes;
            tNow += ms(c, SteadyClock::now());
        } else {
            redline::profile::Scope queued("full detail: read queued");
            e.loading = startRead(*data, std::move(source));
            ++busy;
            tQueue += ms(c, SteadyClock::now());
        }
        ++started;
    }
    const auto t2 = SteadyClock::now();
    m_wanted.clear();
    const auto t3 = SteadyClock::now();
    if (ms(t0, t3) > 20.0) {
        char line[320];
        std::snprintf(line, sizeof line,
                      "Full-detail reads slow to start: %.1f ms (counting %.1f, looking up %.1f, adding %.1f, queueing %.1f, read here %.1f, "
                      "loop %.1f, clearing %.1f; %d looked at, %d started, %zu held, waitForLoads %d)",
                      ms(t0, t3), ms(t0, t1), tFind, tInsert, tQueue, tNow, ms(t1, t2), ms(t2, t3), looked, started, m_cars.size(), int(waitForLoads));
        redline::log::info(line);
    }
}

bool OneOffDetail::draw(int model, const CarModelData& data, float dist, const glm::vec3& pos, const glm::mat3& rot, const glm::vec4& params, const OneOffPose& pose,
                        const redline::Mesh* shadow, std::vector<redline::MeshInstance>& out)
{
    const bool pieces = !data.parts.empty();
    if (!data.oneOff || data.nearPack.empty() || dist > (pieces ? kLoadPieces : kLoad))
        return false;
    const auto [want, first] = m_wanted.try_emplace(model, Wanted{&data, dist});
    if (!first)
        want->second.dist = std::min(want->second.dist, dist);
    const auto it = m_cars.find(model);
    if (it == m_cars.end())
        return false;
    Entry& e = it->second;
    e.used = m_now;
    // With a door, the hood or the trunk open, the full car shows as far as it is held (the light body's own
    // panels would be cut out and swung instead: at the 9 m line a door jumped between the two).
    const bool opening = std::any_of(pose.doors.begin(), pose.doors.end(), [](float d) { return d > 0.0f; }) || pose.hood > 0.0f || pose.trunk > 0.0f;
    if (!e.ready || dist > (pieces ? (opening ? kLoadPieces : kShowPieces) : kShow))
        return false;
    const glm::vec4 glassParams(0.0f, 0.0f, 0.0f, 32.0f);
    bool shadowed = false;
    // A handed-over car's pieces: each one's place, its parents' turns first.
    std::vector<glm::mat3> partTurn;
    std::vector<glm::vec3> partShift;
    if (!data.parts.empty())
        posePieces(data, pose, partTurn, partShift);
    for (int pass = 0; pass < 2; ++pass) // the solid pieces, then the glass
        for (const Piece& p : e.pieces) {
            if (p.glass != (pass == 1))
                continue;
            glm::mat3 r = rot;
            glm::vec3 at = pos;
            if (p.part >= 0 && size_t(p.part) < partTurn.size()) {
                r = rot * partTurn[size_t(p.part)];
                at = pos + rot * partShift[size_t(p.part)];
            }
            const float open = p.door < 0 ? 0.0f : p.door < 4 ? pose.doors[size_t(p.door)] : p.door == 4 ? pose.hood : p.door == 5 ? pose.trunk : 0.0f;
            // The steering wheel turns ~14 times as far as the road wheels.
            const float angle = p.door == 6 ? -pose.steer * 14.0f : glm::radians(p.degrees) * std::clamp(open, 0.0f, 1.0f);
            if (std::abs(angle) > 1e-4f) {
                const glm::mat3 turn = glm::mat3_cast(glm::angleAxis(angle, p.axis));
                r = rot * turn;
                at = pos + rot * (p.pivot - turn * p.pivot);
            }
            if (p.door >= 0 && p.door < 4 && glm::dot(p.slide, p.slide) > 0.0f) {
                // A sliding door: out off its seal over the first third, then back along its rails.
                const float t = std::clamp(open, 0.0f, 1.0f);
                at = pos + rot * (p.slide * glm::vec3(std::min(1.0f, t * 3.0f), 1.0f, std::max(0.0f, (t - 0.2f) / 0.8f)));
            }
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

size_t OneOffDetail::heldBytes() const
{
    size_t n = 0;
    for (const auto& [model, e] : m_cars)
        n += e.bytes;
    return n;
}

size_t OneOffDetail::loaded() const
{
    return size_t(std::count_if(m_cars.begin(), m_cars.end(), [](const auto& c) { return c.second.ready; }));
}

} // namespace sandbox
