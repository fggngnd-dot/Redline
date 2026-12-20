#include "vehicles/ArmoredTruck.h"

#include <redline/Log.h>
#include <redline/Textures.h>

#include <glm/gtc/matrix_transform.hpp>

#include <cstring>
#include <fstream>
#include <map>
#include <mutex>

namespace sandbox::vehicles {

using namespace armored;
using redline::MeshData;
using redline::Vertex;

namespace {

const char* kSlug = "internationale-strongbox";

template <typename T>
bool readPod(std::istream& f, T& v)
{
    return bool(f.read(reinterpret_cast<char*>(&v), sizeof v));
}

// One mesh of an RLCARPK2 pack (tools/trucks/build_armored_truck.py write_pack, the same
// layout tools/cars/build_car.py writes): name, counts, a zlib block of arrays.
bool readPackMesh(std::istream& f, std::string& name, MeshData& m)
{
    uint32_t nameLen = 0, vcount = 0, icount = 0, packed = 0;
    if (!readPod(f, nameLen) || nameLen > 256)
        return false;
    name.resize(nameLen);
    if (!f.read(name.data(), nameLen) || !readPod(f, vcount) || !readPod(f, icount) || !readPod(f, packed) ||
        vcount > 4000000u || icount > 12000000u || packed > 400000000u)
        return false;
    std::vector<char> zipped(packed);
    if (!f.read(zipped.data(), std::streamsize(packed)))
        return false;
    const size_t want = size_t(vcount) * 34u + size_t(icount) * 4u;
    std::vector<uint8_t> raw;
    if (!redline::inflateZlib(zipped.data(), zipped.size(), want, raw) || raw.size() != want)
        return false;
    const uint8_t* at = raw.data();
    auto take = [&](void* dst, size_t bytes) {
        std::memcpy(dst, at, bytes);
        at += bytes;
    };
    std::vector<float> pos(size_t(vcount) * 3u), uv(size_t(vcount) * 2u);
    std::vector<int16_t> nrm(size_t(vcount) * 3u);
    std::vector<uint16_t> col(size_t(vcount) * 3u), mat(vcount);
    take(pos.data(), pos.size() * 4u);
    take(nrm.data(), nrm.size() * 2u);
    take(col.data(), col.size() * 2u);
    take(mat.data(), mat.size() * 2u);
    take(uv.data(), uv.size() * 4u);
    m.indices.resize(icount);
    take(m.indices.data(), size_t(icount) * 4u);
    m.vertices.resize(vcount);
    for (size_t i = 0; i < vcount; ++i) {
        Vertex& v = m.vertices[i];
        v.position = {pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2]};
        const glm::vec3 n{float(nrm[i * 3]) / 32767.0f, float(nrm[i * 3 + 1]) / 32767.0f, float(nrm[i * 3 + 2]) / 32767.0f};
        v.normal = glm::length(n) > 1e-6f ? glm::normalize(n) : glm::vec3(0.0f, 1.0f, 0.0f);
        v.color = {float(col[i * 3]) / 65535.0f, float(col[i * 3 + 1]) / 65535.0f, float(col[i * 3 + 2]) / 65535.0f};
        v.material = float(mat[i]);
        v.uv = {uv[i * 2], uv[i * 2 + 1]};
        v.layer = -1.0f;
        m.bounds.include(v.position);
    }
    for (uint32_t i : m.indices)
        if (i >= vcount)
            return false;
    return true;
}

// The whole pack, read once.
const std::map<std::string, MeshData>& pack()
{
    static std::map<std::string, MeshData> meshes;
    static std::once_flag once;
    std::call_once(once, [] {
        const std::string path = redline::assetPath(std::string("cars/") + kSlug + "/" + kSlug + ".carpack");
        std::ifstream f(path, std::ios::binary);
        char magic[8];
        uint32_t count = 0;
        if (!f || !f.read(magic, 8) || std::memcmp(magic, "RLCARPK2", 8) != 0 || !readPod(f, count) || count > 32) {
            redline::log::warn("Armored truck: no pack at " + path + " (the lofted stand-in is used)");
            return;
        }
        for (uint32_t k = 0; k < count; ++k) {
            std::string name;
            MeshData m;
            if (!readPackMesh(f, name, m)) {
                redline::log::warn("Armored truck: " + path + " is cut short");
                meshes.clear();
                return;
            }
            meshes.emplace(name, std::move(m));
        }
    });
    return meshes;
}

const MeshData* part(const char* name)
{
    const auto& p = pack();
    auto it = p.find(name);
    return it == p.end() || it->second.indices.empty() ? nullptr : &it->second;
}

using Box = std::pair<glm::vec3, glm::vec3>;
Box span(glm::vec3 lo, glm::vec3 hi) { return {(lo + hi) * 0.5f, (hi - lo) * 0.5f}; }

} // namespace

const ArmoredParts& armoredParts()
{
    static ArmoredParts parts;
    static std::once_flag once;
    std::call_once(once, [] {
        const char* names[2][3] = {{"door_l", "door_l_glass", "door_l_far"}, {"door_r", "door_r_glass", "door_r_far"}};
        bool ok = true;
        for (int s = 0; s < 2; ++s) {
            const MeshData* d = part(names[s][0]);
            const MeshData* g = part(names[s][1]);
            const MeshData* f = part(names[s][2]);
            if (!d || !f) {
                ok = false;
                continue;
            }
            parts.door[s] = *d;
            parts.doorFar[s] = *f;
            if (g)
                parts.doorGlass[s] = *g;
        }
        parts.loaded = ok;
    });
    return parts;
}

glm::mat4 armoredDoorFrame(int side, float angle)
{
    // door_l hangs on the +x side and opens by turning negative about +y (its free edge
    // swings out backward, round past straight back, and folds flat along the left side);
    // door_r mirrors it.
    const float sx = side == 0 ? 1.0f : -1.0f;
    const glm::vec3 hinge{sx * kHingeX, kDoorBottom, kHingeZ};
    const glm::vec3 pin{sx * kPinX, kDoorBottom, kPinZ};
    glm::mat4 m(1.0f);
    m = glm::translate(m, pin);
    m = glm::rotate(m, -sx * angle, glm::vec3(0, 1, 0));
    m = glm::translate(m, hinge - pin);
    return m;
}

std::vector<std::pair<glm::vec3, glm::vec3>> armoredBodyBoxes(ArmoredDoors doors)
{
    std::vector<Box> b;
    const float wall = 0.09f, outer = kHoldHalfX + wall;
    // The hold's shell.
    b.push_back(span({-outer, kHoldFloor - 0.10f, kHoldRear - 0.03f}, {outer, kHoldFloor, kHoldFront + 0.06f}));        // floor
    b.push_back(span({-outer, kHoldRoof, kHoldRear - 0.03f}, {outer, kHoldRoof + 0.12f, kHoldFront + 0.06f}));          // roof
    for (float s : {1.0f, -1.0f}) {
        const float x0 = s * kHoldHalfX, x1 = s * outer;
        b.push_back(span({std::min(x0, x1), kHoldFloor, kHoldRear - 0.03f}, {std::max(x0, x1), kHoldRoof, kHoldFront}));   // walls
        // the wheel well inside, and (left only) the shelving's three shelves
        const float w0 = s * kWellX, w1 = s * kHoldHalfX;
        b.push_back(span({std::min(w0, w1), kHoldFloor, kWellZ0}, {std::max(w0, w1), kWellTop, kWellZ1}));
    }
    for (float top : kShelfTops)
        b.push_back(span({kShelfIn, top - 0.024f, kShelfZ0}, {kHoldHalfX, top, kShelfZ1}));
    b.push_back(span({kSafeX - 0.36f, kHoldFloor, kSafeZ - 0.30f}, {kSafeX + 0.36f, kHoldFloor + 0.90f, kSafeZ + 0.30f})); // the coin vault
    b.push_back(span({-outer, kHoldFloor, kHoldFront}, {outer, kHoldRoof + 0.12f, kHoldFront + 0.10f}));                  // front wall
    // Under the hold: the frame rails, fuel tank and battery boxes, as one block between the wheels.
    b.push_back(span({-0.95f, 0.42f, kHoldRear}, {0.95f, kHoldFloor - 0.10f, kHoldFront}));
    // The rear bumper and its step.
    b.push_back(span({-1.40f, 0.48f, -4.0f}, {1.40f, 0.78f, kHoldRear - 0.03f}));
    // The cab and the hood: a box each (the cab's roof at 2.85 m, the hood falling to the bumper).
    b.push_back(span({-1.24f, 0.45f, kHoldFront + 0.10f}, {1.24f, 2.85f, 2.45f}));
    b.push_back(span({-1.12f, 0.45f, 2.45f}, {1.12f, 1.85f, 3.85f}));
    b.push_back(span({-1.35f, 0.42f, 3.85f}, {1.35f, 0.95f, 4.18f}));
    if (doors == ArmoredDoors::Shut) {
        b.push_back(span({-outer, kDoorBottom, kHingeZ - 0.07f}, {outer, kDoorTop, kHingeZ - 0.01f}));
    } else if (doors == ArmoredDoors::Open) {
        // Folded back flat against each side: the leaf's box where armoredDoorFrame puts it.
        for (int side = 0; side < 2; ++side) {
            const float sx = side == 0 ? 1.0f : -1.0f;
            const glm::mat4 m = armoredDoorFrame(side, kOpenAngle);
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (float x : {0.0f, -sx * kDoorWidth})
                for (float y : {0.0f, kDoorTop - kDoorBottom})
                    for (float z : {-0.06f, 0.04f}) {
                        const glm::vec3 p = glm::vec3(m * glm::vec4(x, y, z, 1.0f));
                        lo = glm::min(lo, p);
                        hi = glm::max(hi, p);
                    }
            b.push_back(span(lo, hi));
        }
    }
    return b;
}

bool insideArmoredHold(const glm::vec3& p, float margin)
{
    return std::abs(p.x) < kHoldHalfX - margin && p.y > kHoldFloor - 0.05f && p.y < kHoldRoof - margin &&
           p.z > kHoldRear + margin && p.z < kHoldFront - margin;
}

bool applyArmoredTruck(const CarDesign& d, CarModelData& out)
{
    (void)d;
    const MeshData* body = part("body");
    const MeshData* mid = part("mid");
    const MeshData* glass = part("glass");
    const MeshData* wheel = part("wheel");
    const MeshData* wheelFar = part("wheel_far");
    if (!body || !mid || !wheel || !wheelFar)
        return false;
    out.body = *body;
    // The far body: the mid detail (the far LOD in the pack is for a long way off; this
    // game draws the near body only within ~30 m, and a truck this size is seen far).
    out.bodyFar = *mid;
    out.glass = glass ? *glass : MeshData{};
    out.wheel = *wheel;
    out.wheelFar = *wheelFar;
    // Run-flat inserts (every cash truck has them): a shot-out tyre stays on its insert, so no
    // flat or bare-rim meshes; the physics still loses grip on it.
    out.wheelRim = {};
    out.wheelRimFar = {};
    out.tyreFlat = {};
    out.tyreFlatFar = {};
    out.caliper = {};
    // The hollow body, doors shut.
    out.physics.hullPoints.clear();
    out.physics.bodyBoxes = armoredBodyBoxes(ArmoredDoors::Shut);
    // vvslov's truck: front axle 2.62 m, rear -1.93 m from the middle; 1.10 m wheels.
    out.physics.wheelbase = 4.55f;
    out.physics.axleCenter = 0.345f;
    out.physics.frontTrack = 2.16f;
    out.physics.rearTrack = 2.40f;
    out.physics.wheelRadius = 0.55f;
    out.physics.wheelWidth = 0.39f;
    out.physics.rimRadius = 0.33f;
    out.halfExtents = {1.49f, 1.78f, 4.20f};
    out.center = {0.0f, 1.78f, -0.07f};
    out.driverSeat = {0.55f, 1.42f, 1.43f};
    out.driverDoor = {1.24f + 0.55f, 0.0f, 1.62f};
    out.exhausts = {{-1.05f, 0.45f, 0.30f}}; // a side pipe under the cab, ahead of the hold
    out.hasLightBar = false;
    return true;
}

} // namespace sandbox::vehicles
