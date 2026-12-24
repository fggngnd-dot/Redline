#include "water/BoatMeshes.h"

#include "water/Boats.h"
#include "MeshPack.h"

#include <redline/Textures.h>

#include <cctype>
#include <mutex>
#include <vector>
#include <sstream>

#include <redline/MeshBuilder.h>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

// Water milestone 3: every boat in the roster built in code from its own hull
// numbers (the drawn hull is exactly the one the physics floats, sub-hulls and
// all), painted in bands at the waterline it really floats at, then given its
// own deck, cabin, seats, rails, gear and drive: outboard, jet nozzle, rudder
// or a paddle.

namespace sandbox::water {

using redline::LoftRing;
using redline::Material;
using redline::MeshBuilder;

namespace {

// Four corners, wound so the face looks toward `outward`.
void face(MeshBuilder& mb, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, const glm::vec3& colour, Material m,
          const glm::vec3& outward)
{
    const glm::vec3 n = glm::cross(b - a, c - a) + glm::cross(c - a, d - a);
    if (glm::dot(n, n) < 1e-12f)
        return;
    if (glm::dot(n, outward) < 0.0f)
        std::swap(b, d);
    mb.quad(a, b, c, d, colour, m);
}

// A round tube from a to b.
void tube(MeshBuilder& mb, const glm::vec3& a, const glm::vec3& b, float r, const glm::vec3& colour, Material m, int seg = 10)
{
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-4f)
        return;
    const size_t first = mb.vertexCount();
    mb.cylinder(glm::vec3(0.0f), r, len, colour, m, seg, false, false);
    const glm::vec3 dir = d / len;
    const float c = glm::clamp(dir.y, -1.0f, 1.0f);
    glm::vec3 axis = glm::cross(glm::vec3(0, 1, 0), dir);
    const float al = glm::length(axis);
    const glm::quat q = al < 1e-6f ? (c > 0.0f ? glm::quat(1, 0, 0, 0) : glm::angleAxis(glm::pi<float>(), glm::vec3(1, 0, 0)))
                                   : glm::angleAxis(std::acos(c), axis / al);
    mb.transformFrom(first, glm::mat3_cast(q), a);
}

// A polyline of tubes (rails, tube collars), with a ball at each joint when `joints`.
void tubePath(MeshBuilder& mb, const std::vector<glm::vec3>& pts, float r, const glm::vec3& colour, Material m, int seg = 8,
              bool joints = false)
{
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        tube(mb, pts[i], pts[i + 1], r, colour, m, seg);
        if (joints)
            mb.ellipsoid(pts[i + 1], glm::vec3(r), colour, m, seg, std::max(seg / 2, 4));
    }
}

// A ring (wheel, life ring, tyre fender) round `centre`, in the plane of u and v.
void ring(MeshBuilder& mb, const glm::vec3& centre, const glm::vec3& u, const glm::vec3& v, float radius, float thickness,
          const glm::vec3& colour, Material m, int n = 16)
{
    for (int k = 0; k < n; ++k) {
        const float a0 = glm::two_pi<float>() * float(k) / float(n), a1 = glm::two_pi<float>() * float(k + 1) / float(n);
        tube(mb, centre + (u * std::cos(a0) + v * std::sin(a0)) * radius, centre + (u * std::cos(a1) + v * std::sin(a1)) * radius,
             thickness, colour, m, 6);
    }
}

// A box with a band of windows round its sides (cabins, wheelhouses).
void cabin(MeshBuilder& mb, const glm::vec3& lo, const glm::vec3& hi, const glm::vec3& colour, float winLo, float winHi,
           bool frontWindows, bool backWindows, Material m = Material::Paint)
{
    mb.box(lo, hi, colour, m, true);
    const glm::vec3 glass(0.18f, 0.22f, 0.25f);
    const float e = 0.012f, inset = 0.12f;
    const float y0 = lo.y + winLo, y1 = lo.y + winHi;
    for (float side : {-1.0f, 1.0f}) {
        const float x = side > 0.0f ? hi.x + e : lo.x - e;
        face(mb, {x, y0, lo.z + inset}, {x, y0, hi.z - inset}, {x, y1, hi.z - inset}, {x, y1, lo.z + inset}, glass, Material::CarGlass,
             {side, 0, 0});
    }
    if (frontWindows)
        face(mb, {lo.x + inset, y0, hi.z + e}, {hi.x - inset, y0, hi.z + e}, {hi.x - inset, y1, hi.z + e}, {lo.x + inset, y1, hi.z + e},
             glass, Material::CarGlass, {0, 0, 1});
    if (backWindows)
        face(mb, {lo.x + inset, y0, lo.z - e}, {hi.x - inset, y0, lo.z - e}, {hi.x - inset, y1, lo.z - e}, {lo.x + inset, y1, lo.z - e},
             glass, Material::CarGlass, {0, 0, -1});
}

const glm::vec3 kSteel(0.78f, 0.79f, 0.80f), kRubber(0.07f, 0.07f, 0.075f), kNavy(0.08f, 0.12f, 0.22f);
const glm::vec3 kUpholstery(0.90f, 0.89f, 0.84f), kBlack(0.05f, 0.05f, 0.055f), kGrey(0.18f, 0.18f, 0.2f);
const glm::vec3 kTeak(0.42f, 0.27f, 0.14f), kAlu(0.66f, 0.68f, 0.69f), kWhite(0.93f, 0.93f, 0.91f);

// Where the boat floats at rest on flat water: the height (hull frame) at which it
// pushes aside its own weight of water.
float restWaterline(const BoatDesign& d, const HullModel& hull)
{
    FlatWater flat;
    HydroMemory memory;
    HullPose pose;
    pose.centreOfMass = d.centreOfMass;
    const float want = d.mass / 1000.0f;
    float lo = -0.5f, hi = hull.depth + 1.5f;
    for (int i = 0; i < 40; ++i) {
        const float mid = 0.5f * (lo + hi);
        flat.level = mid;
        memory.wetArea.clear();
        const HydroForces f = hullForces(hull, pose, flat, d.tuning, memory, 0.0f);
        (f.displaced < want ? lo : hi) = mid;
    }
    return 0.5f * (lo + hi);
}

// Builds one boat.
class Builder {
public:
    Builder(const BoatDesign& d, const HullModel& hull) : d(d), hull(hull), single(hull)
    {
        waterline = restWaterline(d, hull);
        const int n = std::max(d.hull.hulls, 1);
        for (int i = 0; i < n; ++i)
            offsets.push_back((float(i) - 0.5f * float(n - 1)) * d.hull.hullSpacing);
    }

    const BoatDesign& d;
    const HullModel& hull;
    const HullModel& single; // station() describes one sub-hull
    float waterline = 0.0f;
    std::vector<float> offsets;
    MeshBuilder mb, eb;
    glm::vec3 pivot{0.0f};

    HullModel::Station st(float t) const { return single.station(t); }
    float tAt(float z) const { return std::clamp((z + d.hull.length * 0.5f) / d.hull.length, 0.0f, 1.0f); }
    static float inner(const HullModel::Station& s, float y, float liner)
    {
        return std::max(HullModel::halfWidthAt(s, y) - liner, 0.0f);
    }

    // --- The outside of each sub-hull, painted in bands: antifouling (or bare hull) below the
    // waterline, a boot stripe, topsides above ---
    void skin(bool bareMetal, float stripeHeight)
    {
        const float top = d.hull.depth + d.hull.sheerRise + 0.01f;
        const float stripeLo = waterline + 0.03f, stripeHi = stripeLo + stripeHeight;
        std::vector<float> levels;
        for (int k = 0; k <= 12; ++k)
            levels.push_back(-0.2f + (top + 0.2f) * float(k) / 12.0f);
        levels.push_back(stripeLo);
        levels.push_back(stripeHi);
        levels.push_back(9e3f);
        std::sort(levels.begin(), levels.end());
        const Material topM = bareMetal ? Material::Metal : Material::Paint;
        auto band = [&](float y, Material& m) {
            if (y < stripeLo - 1e-3f) {
                m = bareMetal ? Material::Metal : Material::Plain;
                return d.bottomColour;
            }
            m = topM;
            return y < stripeHi - 1e-3f ? d.stripeColour : d.hullColour;
        };
        const int stations = std::max(32, int(d.hull.length * 3.0f));
        struct Ring { std::vector<glm::vec3> pts; HullModel::Station s; };
        std::vector<Ring> rings(size_t(stations + 1));
        for (int i = 0; i <= stations; ++i) {
            Ring& r = rings[size_t(i)];
            r.s = st(float(i) / float(stations));
            for (float lv : levels) {
                const float y = std::clamp(lv, r.s.keelY, r.s.sheerY);
                r.pts.push_back({HullModel::halfWidthAt(r.s, y), y, r.s.z});
            }
        }
        for (float off : offsets) {
            const glm::vec3 o(off, 0.0f, 0.0f);
            for (int i = 0; i < stations; ++i)
                for (size_t j = 0; j + 1 < levels.size(); ++j) {
                    Material m;
                    const glm::vec3 colour = band(levels[j], m);
                    for (float side : {-1.0f, 1.0f}) {
                        const glm::vec3 s(side, 1.0f, 1.0f);
                        const glm::vec3 a = rings[size_t(i)].pts[j] * s, b = rings[size_t(i)].pts[j + 1] * s;
                        const glm::vec3 c = rings[size_t(i + 1)].pts[j + 1] * s, e = rings[size_t(i + 1)].pts[j] * s;
                        const glm::vec3 mid = (a + b + c + e) * 0.25f;
                        const float centreY = (rings[size_t(i)].s.keelY + rings[size_t(i)].s.sheerY) * 0.5f;
                        face(mb, a + o, b + o, c + o, e + o, colour, m,
                             glm::vec3(mid.x, mid.y - centreY, 0.0f) + glm::vec3(side * 0.01f, 0, 0));
                    }
                }
            // The transom.
            const Ring& r = rings[0];
            for (size_t j = 0; j + 1 < levels.size(); ++j) {
                Material m;
                const glm::vec3 colour = band(levels[j], m);
                const glm::vec3 a = r.pts[j], b = r.pts[j + 1];
                face(mb, a * glm::vec3(-1, 1, 1) + o, a + o, b + o, b * glm::vec3(-1, 1, 1) + o, colour, m, {0, 0, -1});
            }
        }
    }

    float soleAt(const HullModel::Station& s, float soleY) const
    {
        return std::min(std::max(soleY, s.keelY + 0.22f * d.hull.depth), s.sheerY - 0.04f);
    }

    // --- An open cockpit from t0 to t1: liner walls, gunwale cap, rub rail and sole ---
    void openCockpit(float t0, float t1, float soleY, float liner, const glm::vec3& linerColour, const glm::vec3& capColour,
                     Material capM, bool rubRail, const glm::vec3& soleColour)
    {
        const int n = std::max(8, int(d.hull.length * (t1 - t0) * 4.0f));
        for (int i = 0; i < n; ++i) {
            const HullModel::Station s0 = st(t0 + (t1 - t0) * float(i) / float(n)), s1 = st(t0 + (t1 - t0) * float(i + 1) / float(n));
            const float d0 = soleAt(s0, soleY), d1 = soleAt(s1, soleY);
            for (float side : {-1.0f, 1.0f}) {
                const glm::vec3 a(side * inner(s0, d0, liner), d0, s0.z), b(side * inner(s0, s0.sheerY, liner), s0.sheerY, s0.z);
                const glm::vec3 c(side * inner(s1, s1.sheerY, liner), s1.sheerY, s1.z), e(side * inner(s1, d1, liner), d1, s1.z);
                face(mb, a, b, c, e, linerColour, capM, {-side, 0, 0});
                const glm::vec3 o0(side * s0.sheer, s0.sheerY, s0.z), o1(side * s1.sheer, s1.sheerY, s1.z);
                face(mb, b, o0, o1, c, capColour, capM, {0, 1, 0});
                if (rubRail) {
                    const glm::vec3 r0 = o0 + glm::vec3(side * 0.025f, -0.02f, 0.0f), r1 = o1 + glm::vec3(side * 0.025f, -0.02f, 0.0f);
                    face(mb, r0 + glm::vec3(0, -0.07f, 0), r0, r1, r1 + glm::vec3(0, -0.07f, 0), kRubber, Material::Plain, {side, 0, 0});
                    face(mb, o0, r0, r1, o1, kRubber, Material::Plain, {0, 1, 0});
                }
            }
            face(mb, {-inner(s0, d0, liner), d0, s0.z}, {inner(s0, d0, liner), d0, s0.z}, {inner(s1, d1, liner), d1, s1.z},
                 {-inner(s1, d1, liner), d1, s1.z}, soleColour, Material::Plain, {0, 1, 0});
        }
        // The ends: the transom's inside (or a bulkhead) and the cap over it.
        auto bulkhead = [&](float t, float dir) {
            const HullModel::Station s = st(t);
            const float z = s.z + dir * (t <= 0.0f ? liner : 0.0f), dd = soleAt(s, soleY);
            face(mb, {-inner(s, dd, liner), dd, z}, {inner(s, dd, liner), dd, z}, {inner(s, s.sheerY, liner), s.sheerY, z},
                 {-inner(s, s.sheerY, liner), s.sheerY, z}, linerColour * 0.97f, capM, {0, 0, dir});
            if (t <= 0.0f)
                face(mb, {-s.sheer, s.sheerY, s.z}, {s.sheer, s.sheerY, s.z}, {inner(s, s.sheerY, liner), s.sheerY, z},
                     {-inner(s, s.sheerY, liner), s.sheerY, z}, capColour, capM, {0, 1, 0});
        };
        bulkhead(t0, 1.0f);
        if (t1 < 0.999f)
            bulkhead(t1, -1.0f);
    }

    // --- A closed deck over the hull at the gunwale from t0 to t1 (`raise` lifts it) ---
    void closedDeck(float t0, float t1, const glm::vec3& colour, float raise = 0.0f, Material m = Material::Paint)
    {
        const int n = std::max(8, int(d.hull.length * (t1 - t0) * 4.0f));
        for (int i = 0; i < n; ++i) {
            const HullModel::Station s0 = st(t0 + (t1 - t0) * float(i) / float(n)), s1 = st(t0 + (t1 - t0) * float(i + 1) / float(n));
            const float y0 = s0.sheerY + raise, y1 = s1.sheerY + raise;
            face(mb, {-s0.sheer, y0, s0.z}, {s0.sheer, y0, s0.z}, {s1.sheer, y1, s1.z}, {-s1.sheer, y1, s1.z}, colour, m, {0, 1, 0});
            if (raise > 0.0f)
                for (float side : {-1.0f, 1.0f})
                    face(mb, {side * s0.sheer, s0.sheerY, s0.z}, {side * s0.sheer, y0, s0.z}, {side * s1.sheer, y1, s1.z},
                         {side * s1.sheer, s1.sheerY, s1.z}, d.hullColour, Material::Paint, {side, 0, 0});
        }
        if (t0 <= 0.0f && raise > 0.0f) {
            const HullModel::Station s = st(0.0f);
            face(mb, {-s.sheer, s.sheerY, s.z}, {s.sheer, s.sheerY, s.z}, {s.sheer, s.sheerY + raise, s.z}, {-s.sheer, s.sheerY + raise, s.z},
                 d.hullColour, Material::Paint, {0, 0, -1});
        }
    }

    // --- Rails on stanchions along the gunwale from t0 to t1, joined across the bow if it reaches it ---
    void rail(float t0, float t1, float height, float inset, int posts = 10, float r = 0.016f)
    {
        std::vector<glm::vec3> port, stbd;
        for (int i = 0; i <= posts; ++i) {
            const float t = t0 + (t1 - t0) * float(i) / float(posts);
            const HullModel::Station s = st(t);
            const float x = std::max(inner(s, s.sheerY, inset), 0.04f);
            port.push_back({x, s.sheerY + height, s.z});
            stbd.push_back({-x, s.sheerY + height, s.z});
            if (i % 3 == 0 || i == posts)
                for (float sx : {1.0f, -1.0f})
                    tube(mb, {sx * x, s.sheerY, s.z}, {sx * x, s.sheerY + height, s.z}, r * 0.85f, kSteel, Material::Metal, 8);
        }
        tubePath(mb, port, r, kSteel, Material::Metal);
        tubePath(mb, stbd, r, kSteel, Material::Metal);
        if (t1 > 0.9f)
            tube(mb, port.back(), stbd.back(), r, kSteel, Material::Metal, 8);
    }

    // Red to port (+X), green to starboard, on the bow; a white all-round light on a pole aft.
    void navLights(float t = 0.93f, float y = 0.0f, float poleHeight = 1.0f)
    {
        const HullModel::Station s = st(t);
        const float top = s.sheerY + y;
        mb.box({0.06f, top, s.z - 0.06f}, {0.14f, top + 0.06f, s.z + 0.06f}, {1.0f, 0.1f, 0.08f}, Material::Emissive, true);
        mb.box({-0.14f, top, s.z - 0.06f}, {-0.06f, top + 0.06f, s.z + 0.06f}, {0.1f, 1.0f, 0.3f}, Material::Emissive, true);
        if (poleHeight > 0.0f) {
            const HullModel::Station a = st(0.03f);
            const glm::vec3 base(-a.sheer * 0.6f, a.sheerY, a.z + 0.15f);
            tube(mb, base, base + glm::vec3(0, poleHeight, 0), 0.015f, kSteel, Material::Metal, 6);
            mb.ellipsoid(base + glm::vec3(0, poleHeight + 0.03f, 0), glm::vec3(0.04f), {1.0f, 0.97f, 0.9f}, Material::Emissive, 8, 6);
        }
    }

    void cleats(std::initializer_list<float> ts, float size = 1.0f)
    {
        for (float t : ts)
            for (float sx : {1.0f, -1.0f}) {
                const HullModel::Station c = st(t);
                const float x = sx * (c.sheer - 0.06f * size);
                mb.box({x - 0.025f * size, c.sheerY, c.z - 0.1f * size}, {x + 0.025f * size, c.sheerY + 0.05f * size, c.z + 0.1f * size},
                       kSteel, Material::Metal, true);
            }
    }

    // A seat: base box and a back, facing forward (+Z) unless `back` < 0.
    void seat(const glm::vec3& at, float w, float depth, float backH, const glm::vec3& colour, float facing = 1.0f)
    {
        mb.box({at.x - w * 0.5f, at.y, at.z - depth * 0.5f}, {at.x + w * 0.5f, at.y + 0.14f, at.z + depth * 0.5f}, colour, Material::Plain,
               true);
        if (backH > 0.0f) {
            const float zb = at.z - facing * depth * 0.5f;
            mb.box({at.x - w * 0.5f, at.y + 0.1f, std::min(zb, zb + facing * 0.12f)},
                   {at.x + w * 0.5f, at.y + 0.1f + backH, std::max(zb, zb + facing * 0.12f)}, colour, Material::Plain, true);
        }
    }

    // A console with a dash, a wheel and a little windscreen, the helmsman standing or sitting behind it (-Z).
    void console(float x, float z0, float z1, float w, float y0, float height, const glm::vec3& colour, bool screen = true)
    {
        mb.box({x - w, y0, z0}, {x + w, y0 + height, z1}, colour, Material::Paint, true);
        face(mb, {x - w + 0.04f, y0 + height, z0}, {x + w - 0.04f, y0 + height, z0}, {x + w - 0.04f, y0 + height + 0.1f, z0 + 0.3f},
             {x - w + 0.04f, y0 + height + 0.1f, z0 + 0.3f}, glm::vec3(0.05f), Material::Plain, {0, 1, -1});
        mb.box({x - w, y0 + height, z0 + 0.3f}, {x + w, y0 + height + 0.12f, z1}, colour, Material::Paint, true);
        if (screen) {
            const glm::vec3 g(0.55f, 0.62f, 0.66f);
            const float yb = y0 + height + 0.12f;
            for (float o : {0.0f, -0.01f})
                face(mb, {x - w - 0.02f, yb, z1 - 0.05f + o}, {x + w + 0.02f, yb, z1 - 0.05f + o}, {x + w - 0.05f, yb + 0.4f, z1 - 0.32f + o},
                     {x - w + 0.05f, yb + 0.4f, z1 - 0.32f + o}, g, Material::CarGlass, {0, 0.5f, o < 0.0f ? -1.0f : 1.0f});
            tube(mb, {x - w + 0.05f, yb + 0.41f, z1 - 0.32f}, {x + w - 0.05f, yb + 0.41f, z1 - 0.32f}, 0.012f, kSteel, Material::Metal, 6);
        }
        wheel({x, y0 + height + 0.05f, z0 + 0.1f}, 0.18f);
        // Throttle on the driver's right (-X).
        tube(mb, {x - w + 0.12f, y0 + height + 0.08f, z0 + 0.18f}, {x - w + 0.12f, y0 + height + 0.28f, z0 + 0.1f}, 0.012f, kSteel,
             Material::Metal, 6);
    }

    void wheel(const glm::vec3& hub, float r)
    {
        const glm::vec3 axis = glm::normalize(glm::vec3(0.0f, 0.55f, -1.0f));
        const glm::vec3 u(1, 0, 0), v = glm::normalize(glm::cross(axis, u));
        ring(mb, hub, u, v, r, 0.014f, glm::vec3(0.06f), Material::Plain, 18);
        for (int k = 0; k < 3; ++k) {
            const float a = glm::two_pi<float>() * float(k) / 3.0f + 0.5f;
            tube(mb, hub, hub + (u * std::cos(a) + v * std::sin(a)) * r, 0.01f, kSteel, Material::Metal, 6);
        }
        tube(mb, hub, hub + axis * 0.1f, 0.03f, glm::vec3(0.05f), Material::Plain, 8);
    }

    // A canvas or hard top on four legs.
    void top(float x0, float x1, float z0, float z1, float yLegs, float yTop, const glm::vec3& colour, bool canvas)
    {
        for (float x : {x0 + 0.05f, x1 - 0.05f})
            for (float z : {z0 + 0.1f, z1 - 0.1f})
                tube(mb, {x, yLegs, z}, {x, yTop, z}, 0.022f, kSteel, Material::Metal, 8);
        if (canvas) {
            mb.box({x0, yTop, z0}, {x1, yTop + 0.05f, z1}, colour, Material::Plain, false);
            tube(mb, {x0, yTop, z0}, {x1, yTop, z0}, 0.02f, kSteel, Material::Metal, 6);
            tube(mb, {x0, yTop, z1}, {x1, yTop, z1}, 0.02f, kSteel, Material::Metal, 6);
        } else {
            mb.box({x0, yTop, z0}, {x1, yTop + 0.09f, z1}, colour, Material::Paint, false);
            mb.box({x0 - 0.01f, yTop - 0.03f, z0 - 0.01f}, {x1 + 0.01f, yTop, z1 + 0.01f}, kNavy, Material::Plain, false);
        }
    }

    // A ring buoy hung flat against a wall facing `side`.
    void lifeRing(const glm::vec3& at, const glm::vec3& normal)
    {
        const glm::vec3 u = glm::normalize(glm::cross(normal, glm::vec3(0, 1, 0))), v(0, 1, 0);
        ring(mb, at, u, v, 0.28f, 0.07f, {0.95f, 0.38f, 0.08f}, Material::Plain, 12);
    }

    // --- Drives (the engine mesh turns about `pivot` with the helm) ---

    // An outboard hung on the transom at `mount` (the bracket), its prop at the design's propeller + xOff.
    void outboard(const glm::vec3& mount, float size, const glm::vec3& colour, float xOff = 0.0f, bool tiller = false)
    {
        const glm::vec3 base = mount + glm::vec3(xOff, 0.0f, 0.0f) - pivot;
        const glm::vec3 cowl = base + glm::vec3(0.0f, 0.45f, -0.3f) * size;
        eb.ellipsoid(cowl, glm::vec3(0.32f, 0.42f, 0.42f) * size, colour, Material::Paint, 18, 12);
        eb.box(cowl + glm::vec3(-0.3f, -0.18f, -0.38f) * size, cowl + glm::vec3(0.3f, -0.05f, 0.32f) * size, kBlack, Material::Plain, false);
        const glm::vec3 prop = glm::vec3(xOff + d.propeller.x, d.propeller.y, d.propeller.z) - pivot;
        // Midsection down to the gearcase, and the transom bracket.
        eb.box({prop.x - 0.12f * size, prop.y + 0.25f * size, cowl.z - 0.2f * size}, {prop.x + 0.12f * size, cowl.y - 0.2f * size, cowl.z + 0.18f * size},
               kBlack, Material::Plain, false);
        eb.box(base + glm::vec3(-0.18f, -0.35f, -0.08f) * size, base + glm::vec3(0.18f, 0.1f, 0.1f) * size, kGrey, Material::Plain, false);
        std::vector<LoftRing> torpedo;
        for (int k = 0; k <= 8; ++k) {
            const float u = float(k) / 8.0f;
            const float rr = 0.085f * size * std::sin(glm::pi<float>() * (0.08f + 0.84f * u));
            torpedo.push_back({prop + glm::vec3(0.0f, 0.0f, (-0.05f + 0.5f * u) * size), rr, rr, kGrey});
        }
        eb.loft(torpedo, {1, 0, 0}, {0, 1, 0}, 14, Material::Plain, true, true);
        eb.box(prop + glm::vec3(-0.015f, -0.28f, 0.05f) * size, prop + glm::vec3(0.015f, -0.05f, 0.4f) * size, kGrey, Material::Plain, false);
        eb.box(prop + glm::vec3(-0.2f, 0.2f, -0.05f) * size, prop + glm::vec3(0.2f, 0.23f, 0.45f) * size, kGrey, Material::Plain, false);
        propeller(eb, prop + glm::vec3(0.0f, 0.0f, -0.1f * size), 0.2f * size, 3);
        if (tiller) {
            const glm::vec3 a = cowl + glm::vec3(0.0f, -0.1f, 0.3f) * size;
            tube(eb, a, a + glm::vec3(0.0f, 0.12f, 0.7f), 0.025f, kBlack, Material::Plain, 8);
        }
    }

    static void propeller(MeshBuilder& b, const glm::vec3& hub, float r, int blades)
    {
        for (int k = 0; k < blades; ++k) {
            const float a = glm::two_pi<float>() * float(k) / float(blades);
            const size_t first = b.vertexCount();
            b.box({-0.15f * r, 0.1f * r, -0.06f * r}, {0.15f * r, r, 0.06f * r}, kSteel, Material::Metal, false);
            const glm::mat3 rot = glm::mat3_cast(glm::angleAxis(a, glm::vec3(0, 0, 1)) * glm::angleAxis(0.5f, glm::vec3(0, 1, 0)));
            b.transformFrom(first, rot, hub);
        }
    }

    // An inboard: shaft, strut and prop fixed under the hull; the rudder (engine mesh) turns.
    void shaftAndRudder(float propR, float rudderSpan, float rudderChord)
    {
        const glm::vec3 p = d.propeller;
        const HullModel::Station s = st(tAt(p.z + d.hull.length * 0.18f));
        const glm::vec3 inHull(p.x, s.keelY + 0.1f, p.z + d.hull.length * 0.18f);
        tube(mb, inHull, p, propR * 0.12f, kSteel, Material::Metal, 10);
        tube(mb, p + glm::vec3(0, 0, 0.4f * propR), {p.x, st(tAt(p.z)).keelY + 0.2f, p.z + 0.4f * propR}, propR * 0.08f, kGrey, Material::Plain, 6);
        propeller(mb, p, propR, 4);
        // Rudder stock comes down through the hull; the blade hangs aft of it.
        pivot = d.rudder;
        const HullModel::Station r = st(tAt(d.rudder.z));
        tube(eb, glm::vec3(0.0f, r.keelY + 0.3f - pivot.y, 0.0f), glm::vec3(0.0f, rudderSpan * 0.5f, 0.0f), propR * 0.07f, kGrey, Material::Plain, 6);
        eb.box({-0.03f * rudderChord, -rudderSpan * 0.5f, -rudderChord * 0.8f}, {0.03f * rudderChord, rudderSpan * 0.5f, rudderChord * 0.2f},
               kGrey, Material::Plain, false);
    }

    MeshBuilder& hullBuilder() { return mb; }
};

// --- The roster ---

void bigShoulders(Builder& b)
{
    const BoatDesign& d = b.d;
    MeshBuilder& mb = b.mb;
    b.skin(false, 0.13f);
    b.openCockpit(0.0f, 1.0f, d.deckY, 0.07f, d.hullColour * 0.97f, d.hullColour, Material::Paint, true, d.deckColour);
    const float y0 = d.deckY;
    // Console narrow enough for walkways either side (as the collision blocks in Boats.cpp).
    b.console(0.0f, -0.15f, 0.85f, 0.45f, y0, 0.98f, d.hullColour);
    // Leaning post with a bolster seat, the cooler built into its front.
    mb.box({-0.5f, y0, -1.25f}, {0.5f, y0 + 0.5f, -0.87f}, d.hullColour, Material::Paint, true);
    mb.box({-0.3f, y0 + 0.04f, -0.87f}, {0.3f, y0 + 0.42f, -0.85f}, {0.85f, 0.18f, 0.12f}, Material::Plain, true);
    mb.box({-0.52f, y0 + 0.5f, -1.27f}, {0.52f, y0 + 0.62f, -0.85f}, kUpholstery, Material::Plain, true);
    mb.box({-0.52f, y0 + 0.62f, -1.27f}, {0.52f, y0 + 1.0f, -1.13f}, kUpholstery, Material::Plain, true);
    // T-top and rod holders.
    b.top(-0.85f, 0.85f, -0.8f, 1.1f, y0 + 1.0f, y0 + 2.12f, d.hullColour, false);
    for (int k = 0; k < 4; ++k) {
        const float x = -0.6f + 0.4f * float(k);
        tube(mb, {x, y0 + 2.21f, -0.75f}, {x * 1.1f, y0 + 2.37f, -0.9f}, 0.02f, kSteel, Material::Metal, 6);
    }
    // Forward seat in front of the console.
    mb.box({-0.45f, y0, 0.9f}, {0.45f, y0 + 0.45f, 1.45f}, d.hullColour, Material::Paint, true);
    mb.box({-0.47f, y0 + 0.45f, 0.88f}, {0.47f, y0 + 0.55f, 1.47f}, kUpholstery, Material::Plain, true);
    b.rail(0.55f, 0.97f, 0.62f, 0.02f);
    b.navLights();
    b.cleats({0.9f, 0.08f});
    const HullModel::Station s0 = b.st(0.0f);
    b.pivot = {0.0f, s0.sheerY - 0.15f, s0.z - 0.12f};
    b.outboard(b.pivot, 1.0f, d.hullColour);
}

void waveWeasel(Builder& b)
{
    const BoatDesign& d = b.d;
    MeshBuilder& mb = b.mb;
    b.skin(false, 0.06f);
    b.closedDeck(0.0f, 1.0f, d.hullColour);
    const HullModel::Station mid = b.st(0.45f);
    const float deckY = mid.sheerY;
    // Footwells: dark mats either side of the saddle.
    for (float side : {-1.0f, 1.0f})
        mb.box({side > 0 ? 0.2f : -0.52f, deckY, -1.3f}, {side > 0 ? 0.52f : -0.2f, deckY + 0.015f, 0.25f}, glm::vec3(0.08f),
               Material::Plain, true);
    // The saddle, the hood over the engine, the handlebar.
    mb.ellipsoid({0.0f, deckY + 0.08f, -0.45f}, {0.24f, 0.14f, 0.8f}, glm::vec3(0.07f), Material::Plain, 18, 10);
    mb.ellipsoid({0.0f, deckY + 0.06f, -0.4f}, {0.3f, 0.1f, 0.85f}, d.stripeColour, Material::Paint, 18, 10);
    mb.ellipsoid({0.0f, deckY + 0.02f, 0.75f}, {0.48f, 0.22f, 0.8f}, d.hullColour, Material::Paint, 20, 12);
    mb.ellipsoid({0.0f, deckY + 0.1f, 0.85f}, {0.3f, 0.16f, 0.45f}, d.stripeColour, Material::Paint, 16, 10);
    const glm::vec3 col(0.0f, deckY + 0.18f, 0.42f), bar(0.0f, deckY + 0.42f, 0.3f);
    tube(mb, col, bar, 0.04f, kBlack, Material::Plain, 8);
    tube(mb, bar + glm::vec3(-0.34f, 0, 0), bar + glm::vec3(0.34f, 0, 0), 0.018f, kSteel, Material::Metal, 8);
    for (float sx : {-1.0f, 1.0f})
        tube(mb, bar + glm::vec3(sx * 0.22f, 0, 0), bar + glm::vec3(sx * 0.36f, 0, 0), 0.026f, kBlack, Material::Plain, 8);
    mb.box({-0.08f, deckY + 0.36f, 0.33f}, {0.08f, deckY + 0.46f, 0.4f}, kBlack, Material::Plain, true); // gauges
    // Boarding step on the stern.
    const HullModel::Station s0 = b.st(0.0f);
    mb.box({-0.35f, s0.sheerY - 0.2f, s0.z - 0.12f}, {0.35f, s0.sheerY - 0.17f, s0.z}, kBlack, Material::Plain, false);
    // The steerable jet nozzle, out through the transom low down.
    b.pivot = {0.0f, b.waterline - 0.05f, s0.z + 0.05f};
    std::vector<LoftRing> nozzle = {{{0, 0, 0}, 0.09f, 0.09f, kGrey}, {{0, 0, -0.18f}, 0.075f, 0.075f, kGrey},
                                    {{0, 0, -0.3f}, 0.06f, 0.06f, kGrey}};
    b.eb.loft(nozzle, {1, 0, 0}, {0, 1, 0}, 14, Material::Metal, true, true);
}

void muskrat(Builder& b)
{
    const BoatDesign& d = b.d;
    MeshBuilder& mb = b.mb;
    b.skin(true, 0.0f);
    b.openCockpit(0.0f, 1.0f, d.deckY, 0.025f, d.hullColour * 0.92f, d.hullColour, Material::Metal, false, d.hullColour * 0.85f);
    // Three bench seats (thwarts) across the boat, and their buoyancy boxes.
    for (float t : {0.1f, 0.5f, 0.82f}) {
        const HullModel::Station s = b.st(t);
        const float y = s.sheerY - 0.14f, w = Builder::inner(s, y, 0.025f);
        mb.box({-w, y, s.z - 0.15f}, {w, y + 0.03f, s.z + 0.15f}, d.hullColour, Material::Metal, false);
        if (t < 0.2f)
            mb.box({-w, b.soleAt(s, d.deckY), s.z - 0.15f}, {w, y, s.z + 0.15f}, d.hullColour * 0.95f,
                   Material::Metal, true);
    }
    // Ribs along the floor.
    for (int k = 1; k < 9; ++k) {
        const HullModel::Station s = b.st(float(k) / 10.0f);
        const float y = b.soleAt(s, d.deckY), w = Builder::inner(s, y, 0.025f);
        mb.box({-w, y, s.z - 0.02f}, {w, y + 0.02f, s.z + 0.02f}, d.hullColour * 0.9f, Material::Metal, false);
    }
    // A tackle box and a fuel tank by the motor.
    const HullModel::Station s0 = b.st(0.0f);
    mb.box({0.25f, b.soleAt(s0, d.deckY), s0.z + 0.1f}, {0.6f, b.soleAt(s0, d.deckY) + 0.25f, s0.z + 0.45f}, {0.75f, 0.1f, 0.08f},
           Material::Plain, true);
    mb.box({-0.4f, b.soleAt(b.st(0.6f), d.deckY), b.st(0.6f).z}, {-0.1f, b.soleAt(b.st(0.6f), d.deckY) + 0.17f, b.st(0.6f).z + 0.4f},
           {0.1f, 0.35f, 0.2f}, Material::Plain, true);
    b.pivot = {0.0f, s0.sheerY - 0.08f, s0.z - 0.08f};
    b.outboard(b.pivot, 0.5f, glm::vec3(0.08f), 0.0f, true);
}

void paddleDuck(Builder& b)
{
    const BoatDesign& d = b.d;
    MeshBuilder& mb = b.mb;
    b.skin(false, 0.0f);
    const glm::vec3 wood(0.55f, 0.36f, 0.18f), cane(0.72f, 0.6f, 0.38f);
    b.openCockpit(0.05f, 0.95f, d.deckY, 0.012f, d.hullColour * 0.9f, wood, Material::Plain, false, d.hullColour * 0.85f);
    b.closedDeck(0.0f, 0.05f, wood);
    b.closedDeck(0.95f, 1.0f, wood);
    // Seats, the yoke amidships and thin ribs.
    for (float t : {0.14f, 0.8f}) {
        const HullModel::Station s = b.st(t);
        const float y = s.sheerY - 0.1f, w = Builder::inner(s, y, 0.012f);
        mb.box({-w, y, s.z - 0.17f}, {w, y + 0.025f, s.z + 0.17f}, cane, Material::Plain, false);
    }
    const HullModel::Station m = b.st(0.5f);
    mb.box({-m.sheer, m.sheerY - 0.03f, m.z - 0.05f}, {m.sheer, m.sheerY, m.z + 0.05f}, wood, Material::Plain, false);
    // The paddle, swung by the helm (a steering stroke on the right side).
    b.pivot = d.helmSeat + glm::vec3(-0.32f, 0.55f, 0.1f);
    tube(b.eb, {0, 0, 0}, {-0.1f, -1.15f, -0.25f}, 0.017f, wood, Material::Plain, 8);
    b.eb.box({-0.11f, -1.6f, -0.32f}, {-0.09f, -1.1f, -0.16f}, wood, Material::Plain, false);
    tube(b.eb, {-0.0f, 0.0f, -0.06f}, {0.0f, 0.0f, 0.06f}, 0.02f, wood, Material::Plain, 6);
}

void largemouth(Builder& b)
{
    const BoatDesign& d = b.d;
    MeshBuilder& mb = b.mb;
    b.skin(false, 0.1f);
    const glm::vec3 carpet(0.18f, 0.2f, 0.26f);
    b.openCockpit(0.13f, 0.58f, d.deckY, 0.06f, d.hullColour * 0.95f, d.hullColour, Material::Paint, true, carpet);
    // Casting decks fore and aft, flush with the gunwale, carpeted.
    b.closedDeck(0.58f, 1.0f, carpet, -0.06f, Material::Plain);
    b.closedDeck(0.0f, 0.13f, carpet, -0.06f, Material::Plain);
    const float y0 = d.deckY;
    // Side consoles: the helm to starboard (-X), the passenger's to port.
    b.console(-0.62f, 0.05f, 0.65f, 0.3f, y0, 0.62f, d.hullColour);
    mb.box({0.32f, y0, 0.05f}, {0.92f, y0 + 0.62f, 0.65f}, d.hullColour, Material::Paint, true);
    for (float x : {-0.45f, 0.5f})
        b.seat({x, y0 + 0.22f, -0.6f}, 0.5f, 0.45f, 0.42f, {0.85f, 0.85f, 0.85f});
    for (float x : {-0.45f, 0.5f})
        mb.box({x - 0.15f, y0, -0.75f}, {x + 0.15f, y0 + 0.22f, -0.45f}, glm::vec3(0.12f), Material::Plain, true);
    // Pedestal seat on the front deck, the trolling motor on the bow.
    const HullModel::Station f = b.st(0.8f), bow = b.st(0.96f);
    tube(mb, {0, f.sheerY - 0.06f, f.z}, {0, f.sheerY + 0.45f, f.z}, 0.035f, kSteel, Material::Metal, 8);
    b.seat({0.0f, f.sheerY + 0.45f, f.z}, 0.42f, 0.4f, 0.3f, {0.85f, 0.85f, 0.85f});
    const glm::vec3 tm(0.12f, bow.sheerY, bow.z - 0.1f);
    mb.box(tm - glm::vec3(0.12f, 0.0f, 0.25f), tm + glm::vec3(0.12f, 0.1f, 0.1f), kBlack, Material::Plain, true);
    tube(mb, tm, tm + glm::vec3(0.0f, -(bow.sheerY - b.waterline) - 0.5f, 0.15f), 0.02f, kBlack, Material::Plain, 6);
    mb.ellipsoid(tm + glm::vec3(0.0f, -(bow.sheerY - b.waterline) - 0.5f, 0.15f), {0.06f, 0.06f, 0.16f}, kBlack, Material::Plain, 10, 6);
    b.navLights(0.95f, -0.06f, 0.0f);
    b.cleats({0.92f, 0.06f});
    const HullModel::Station s0 = b.st(0.0f);
    b.pivot = {0.0f, s0.sheerY - 0.12f, s0.z - 0.12f};
    b.outboard(b.pivot, 0.95f, glm::vec3(0.07f));
}

void lazySusan(Builder& b)
{
    const BoatDesign& d = b.d;
    MeshBuilder& mb = b.mb;
    b.skin(true, 0.0f);
    const float L = d.hull.length, half = overallBeam(d.hull) * 0.5f + 0.05f;
    const float z0 = -L * 0.5f + 0.1f, z1 = L * 0.5f - 0.5f, y = d.deckY;
    const glm::vec3 vinyl(0.55f, 0.5f, 0.42f), fence(0.92f, 0.92f, 0.9f), cushion(0.92f, 0.9f, 0.84f), accent(0.15f, 0.35f, 0.55f);
    // The deck and its skirt over the tubes.
    mb.box({-half, y - 0.18f, z0}, {half, y, z1}, glm::vec3(0.12f), Material::Plain, false);
    mb.quadXZ(-half, z0, half, z1, y + 0.005f, vinyl, Material::Plain);
    // Fence panels, open at the bow and stern gates.
    const float fh = 0.85f, gate = 0.45f;
    auto panel = [&](glm::vec3 a, glm::vec3 c) {
        mb.box(glm::min(a, c) + glm::vec3(0, y, 0), glm::max(a, c) + glm::vec3(0, y + fh, 0), fence, Material::Paint, true);
        mb.box(glm::min(a, c) + glm::vec3(0, y + 0.3f, 0) - glm::vec3(0.005f), glm::max(a, c) + glm::vec3(0, y + 0.45f, 0) + glm::vec3(0.005f),
               accent, Material::Paint, true);
    };
    for (float sx : {-1.0f, 1.0f}) {
        panel({sx * (half - 0.03f), 0, z0 + 0.6f}, {sx * (half - 0.01f), 0, z1 - 0.15f});
        panel({sx * gate, 0, z1 - 0.17f}, {sx * (half - 0.01f), 0, z1 - 0.15f});
        panel({sx * gate, 0, z0 + 0.58f}, {sx * (half - 0.01f), 0, z0 + 0.6f});
    }
    tube(mb, {half, y + fh, z0 + 0.6f}, {half, y + fh, z1 - 0.15f}, 0.025f, kSteel, Material::Metal, 8);
    tube(mb, {-half, y + fh, z0 + 0.6f}, {-half, y + fh, z1 - 0.15f}, 0.025f, kSteel, Material::Metal, 8);
    // Couches: a U at the bow, an L aft; the helm console to starboard.
    auto couch = [&](float x0, float x1, float za, float zb, bool backAtLowZ) {
        mb.box({x0, y, za}, {x1, y + 0.42f, zb}, cushion, Material::Plain, true);
        if (backAtLowZ)
            mb.box({x0, y + 0.42f, za}, {x1, y + 0.82f, za + 0.15f}, cushion, Material::Plain, true);
        else
            mb.box({x0, y + 0.42f, zb - 0.15f}, {x1, y + 0.82f, zb}, cushion, Material::Plain, true);
    };
    couch(-half + 0.05f, -gate - 0.02f, z1 - 0.75f, z1 - 0.2f, false);
    couch(gate + 0.02f, half - 0.05f, z1 - 0.75f, z1 - 0.2f, false);
    for (float sx : {-1.0f, 1.0f}) {
        mb.box({sx > 0 ? half - 0.6f : -half + 0.05f, y, z1 - 2.0f}, {sx > 0 ? half - 0.05f : -half + 0.6f, y + 0.42f, z1 - 0.75f}, cushion,
               Material::Plain, true);
        mb.box({sx > 0 ? half - 0.2f : -half + 0.05f, y + 0.42f, z1 - 2.0f}, {sx > 0 ? half - 0.05f : -half + 0.2f, y + 0.82f, z1 - 0.75f},
               cushion, Material::Plain, true);
    }
    couch(0.1f, half - 0.05f, z0 + 0.65f, z0 + 1.2f, true);
    mb.box({half - 0.6f, y, z0 + 1.2f}, {half - 0.05f, y + 0.42f, z0 + 2.6f}, cushion, Material::Plain, true);
    b.console(-0.75f, 0.95f, 1.55f, 0.33f, y, 0.72f, fence);
    b.seat({-0.6f, y + 0.25f, 0.62f}, 0.5f, 0.45f, 0.5f, cushion);
    mb.box({-0.75f, y, 0.5f}, {-0.45f, y + 0.25f, 0.75f}, glm::vec3(0.12f), Material::Plain, true);
    // A table post and the bimini.
    tube(mb, {0.4f, y, z1 - 1.4f}, {0.4f, y + 0.6f, z1 - 1.4f}, 0.03f, kSteel, Material::Metal, 8);
    mb.cylinder({0.4f, y + 0.6f, z1 - 1.4f}, 0.3f, 0.03f, fence, Material::Plain, 16);
    b.top(-half + 0.1f, half - 0.1f, -1.4f, 1.6f, y + fh, y + 2.0f, accent, true);
    // Nav lights on the bow fence, the motor on the middle tube's transom.
    mb.box({0.4f, y + fh, z1 - 0.2f}, {0.5f, y + fh + 0.06f, z1 - 0.1f}, {1.0f, 0.1f, 0.08f}, Material::Emissive, true);
    mb.box({-0.5f, y + fh, z1 - 0.2f}, {-0.4f, y + fh + 0.06f, z1 - 0.1f}, {0.1f, 1.0f, 0.3f}, Material::Emissive, true);
    b.pivot = {0.0f, y - 0.2f, z0 - 0.15f};
    b.outboard(b.pivot, 0.85f, glm::vec3(0.07f));
}

void marineUnitRib(Builder& b)
{
    const BoatDesign& d = b.d;
    MeshBuilder& mb = b.mb;
    b.skin(false, 0.0f);
    b.openCockpit(0.0f, 1.0f, d.deckY, 0.06f, glm::vec3(0.3f), glm::vec3(0.22f), Material::Plain, false, glm::vec3(0.2f));
    // The inflatable collar round the gunwale: grey, with a blue band.
    std::vector<glm::vec3> path;
    const float r = 0.27f;
    path.push_back({0.0f, 0.0f, 0.0f});
    for (int i = 0; i <= 24; ++i) {
        const float t = std::min(float(i) / 24.0f, 0.985f);
        const HullModel::Station s = b.st(t);
        path.push_back({s.sheer + r * 0.55f, s.sheerY + 0.05f, s.z + (i == 0 ? -0.45f : 0.0f)});
    }
    path.erase(path.begin());
    std::vector<glm::vec3> loop = path;
    const HullModel::Station tip = b.st(1.0f);
    loop.push_back({0.0f, tip.sheerY + 0.05f, tip.z + 0.12f});
    for (int i = int(path.size()) - 1; i >= 0; --i)
        loop.push_back(path[size_t(i)] * glm::vec3(-1, 1, 1));
    tubePath(mb, loop, r, {0.2f, 0.21f, 0.23f}, Material::Plain, 12, true);
    // The blue band along the collar's outside.
    for (float sx : {-1.0f, 1.0f})
        for (size_t i = 0; i + 1 < path.size(); ++i)
            tube(mb, path[i] * glm::vec3(sx, 1, 1) + glm::vec3(sx * r * 0.93f, 0, 0), path[i + 1] * glm::vec3(sx, 1, 1) + glm::vec3(sx * r * 0.93f, 0, 0),
                 0.07f, d.stripeColour, Material::Plain, 8);
    // Console, jockey seats, the light arch.
    const float y0 = d.deckY;
    b.console(0.0f, 0.15f, 0.9f, 0.5f, y0, 1.0f, glm::vec3(0.3f));
    for (float z : {-0.25f, -1.05f}) {
        mb.box({-0.45f, y0, z - 0.3f}, {0.45f, y0 + 0.55f, z + 0.3f}, glm::vec3(0.25f), Material::Plain, true);
        mb.box({-0.47f, y0 + 0.55f, z - 0.32f}, {0.47f, y0 + 0.72f, z + 0.32f}, glm::vec3(0.08f), Material::Plain, true);
        tube(mb, {-0.4f, y0 + 0.95f, z + 0.25f}, {0.4f, y0 + 0.95f, z + 0.25f}, 0.018f, kSteel, Material::Metal, 6);
    }
    const float archY = y0 + 2.2f;
    for (float sx : {-1.0f, 1.0f}) {
        tube(mb, {sx * 0.95f, y0, -1.55f}, {sx * 0.7f, archY, -1.2f}, 0.035f, kSteel, Material::Metal, 10);
        tube(mb, {sx * 0.95f, y0, -0.3f}, {sx * 0.7f, archY, -1.0f}, 0.03f, kSteel, Material::Metal, 10);
    }
    mb.box({-0.75f, archY, -1.35f}, {0.75f, archY + 0.06f, -0.85f}, glm::vec3(0.25f), Material::Plain, false);
    mb.box({-0.55f, archY + 0.06f, -1.15f}, {-0.02f, archY + 0.16f, -1.0f}, {0.15f, 0.35f, 1.0f}, Material::Emissive, true);
    mb.box({0.02f, archY + 0.06f, -1.15f}, {0.55f, archY + 0.16f, -1.0f}, {1.0f, 0.12f, 0.1f}, Material::Emissive, true);
    mb.ellipsoid({0.0f, archY + 0.25f, -1.25f}, {0.28f, 0.1f, 0.28f}, kWhite, Material::Plain, 14, 8); // radar
    // Tow post, an anchor locker lid and the searchlight on the console.
    tube(mb, {0.0f, y0, -2.6f}, {0.0f, y0 + 1.1f, -2.6f}, 0.04f, kSteel, Material::Metal, 8);
    mb.ellipsoid({-0.3f, y0 + 1.35f, 0.75f}, glm::vec3(0.09f), kSteel, Material::Metal, 10, 8);
    b.navLights(0.97f, 0.3f, 0.0f);
    const HullModel::Station s0 = b.st(0.0f);
    b.pivot = {0.0f, s0.sheerY - 0.15f, s0.z - 0.12f};
    b.outboard(b.pivot, 1.15f, glm::vec3(0.06f));
}

void lightning(Builder& b)
{
    const BoatDesign& d = b.d;
    MeshBuilder& mb = b.mb;
    b.skin(false, 0.12f);
    // The bridge deck over both hulls: tunnel roof below, a sleek deck on top with the cockpit sunk in.
    const float sp = d.hull.hullSpacing * 0.5f, raise = 0.06f;
    const float cockZ0 = -1.6f, cockZ1 = 0.55f, cockX = 0.95f, cockY = d.deckY - 0.2f;
    const int n = 48;
    for (int i = 0; i < n; ++i) {
        const float ta = float(i) / float(n) * 0.97f, tb = float(i + 1) / float(n) * 0.97f;
        const HullModel::Station s0 = b.st(ta), s1 = b.st(tb);
        const float out0 = sp + s0.sheer, out1 = sp + s1.sheer;
        const float y0 = s0.sheerY + raise, y1 = s1.sheerY + raise;
        // The bow of the bridge deck stops short so the tunnel opens ahead.
        if (ta < 0.9f) {
            const float in0 = sp - s0.sheer * 0.95f, in1 = sp - s1.sheer * 0.95f;
            face(mb, {-in0, s0.sheerY - 0.12f, s0.z}, {in0, s0.sheerY - 0.12f, s0.z}, {in1, s1.sheerY - 0.12f, s1.z},
                 {-in1, s1.sheerY - 0.12f, s1.z}, glm::vec3(0.1f), Material::Plain, {0, -1, 0});
            const bool cockpit = s0.z >= cockZ0 && s1.z <= cockZ1;
            if (cockpit) {
                for (float side : {-1.0f, 1.0f}) {
                    face(mb, {side * cockX, y0, s0.z}, {side * out0, y0, s0.z}, {side * out1, y1, s1.z}, {side * cockX, y1, s1.z},
                         d.hullColour, Material::Paint, {0, 1, 0});
                    face(mb, {side * cockX, cockY, s0.z}, {side * cockX, y0, s0.z}, {side * cockX, y1, s1.z}, {side * cockX, cockY, s1.z},
                         glm::vec3(0.12f), Material::Plain, {-side, 0, 0});
                }
                face(mb, {-cockX, cockY, s0.z}, {cockX, cockY, s0.z}, {cockX, cockY, s1.z}, {-cockX, cockY, s1.z}, glm::vec3(0.1f),
                     Material::Plain, {0, 1, 0});
            } else {
                const bool stripe = ta > 0.55f && ta < 0.85f;
                face(mb, {-out0, y0, s0.z}, {out0, y0, s0.z}, {out1, y1, s1.z}, {-out1, y1, s1.z}, stripe ? d.stripeColour : d.hullColour,
                     Material::Paint, {0, 1, 0});
            }
        } else {
            for (float side : {-1.0f, 1.0f})
                face(mb, {side * (sp - s0.sheer), y0, s0.z}, {side * out0, y0, s0.z}, {side * out1, y1, s1.z}, {side * (sp - s1.sheer), y1, s1.z},
                     d.hullColour, Material::Paint, {0, 1, 0});
        }
        for (float side : {-1.0f, 1.0f})
            face(mb, {side * out0, s0.sheerY, s0.z}, {side * out0, y0, s0.z}, {side * out1, y1, s1.z}, {side * out1, s1.sheerY, s1.z},
                 d.stripeColour, Material::Paint, {side, 0, 0});
    }
    // Cockpit walls fore and aft, the bolster seats and a dark canopy over them.
    face(mb, {-cockX, cockY, cockZ0}, {cockX, cockY, cockZ0}, {cockX, b.st(b.tAt(cockZ0)).sheerY + raise, cockZ0},
         {-cockX, b.st(b.tAt(cockZ0)).sheerY + raise, cockZ0}, glm::vec3(0.12f), Material::Plain, {0, 0, 1});
    face(mb, {-cockX, cockY, cockZ1}, {cockX, cockY, cockZ1}, {cockX, b.st(b.tAt(cockZ1)).sheerY + raise, cockZ1},
         {-cockX, b.st(b.tAt(cockZ1)).sheerY + raise, cockZ1}, glm::vec3(0.12f), Material::Plain, {0, 0, -1});
    for (float x : {-0.5f, 0.5f})
        b.seat({x, cockY, -0.65f}, 0.55f, 0.55f, 0.65f, glm::vec3(0.1f));
    b.wheel({-0.5f, cockY + 0.75f, 0.2f}, 0.17f);
    const float deckMid = b.st(b.tAt(-0.5f)).sheerY + raise;
    mb.ellipsoid({0.0f, deckMid + 0.05f, -0.45f}, {1.05f, 0.5f, 1.55f}, glm::vec3(0.1f, 0.12f, 0.14f), Material::CarGlass, 24, 12);
    // Engine hatch aft.
    mb.box({-1.2f, b.st(0.05f).sheerY + raise, -5.6f}, {1.2f, b.st(0.05f).sheerY + raise + 0.12f, -3.0f}, d.hullColour, Material::Paint, true);
    b.navLights(0.9f, raise, 0.0f);
    // Twin big outboards between the hulls' sterns.
    const HullModel::Station s0 = b.st(0.0f);
    b.pivot = {0.0f, s0.sheerY - 0.1f, s0.z - 0.15f};
    b.outboard(b.pivot, 1.3f, glm::vec3(0.06f), -0.55f);
    b.outboard(b.pivot, 1.3f, glm::vec3(0.06f), 0.55f);
}

void goldCoast(Builder& b)
{
    const BoatDesign& d = b.d;
    MeshBuilder& mb = b.mb;
    b.skin(false, 0.18f);
    const float tCock = 0.28f, tHelm = 0.56f;
    b.openCockpit(0.0f, tCock, d.deckY + 0.5f, 0.1f, d.hullColour * 0.97f, d.hullColour, Material::Paint, true, kTeak);
    b.closedDeck(tCock, 1.0f, d.hullColour);
    const HullModel::Station sc = b.st(tCock), sh = b.st(tHelm);
    // Helm deck: seats, the dash and a sweeping windscreen under a hardtop.
    const float hy = sc.sheerY;
    b.seat({-0.6f, hy + 0.3f, -0.1f}, 0.6f, 0.55f, 0.55f, kUpholstery);
    b.seat({0.6f, hy + 0.3f, -0.1f}, 0.6f, 0.55f, 0.55f, kUpholstery);
    mb.box({-1.6f, hy, -0.4f}, {1.6f, hy + 0.3f, 0.2f}, d.hullColour, Material::Paint, true);
    mb.box({-1.6f, hy, 0.6f}, {1.6f, hy + 0.85f, 1.3f}, d.hullColour, Material::Paint, true);
    face(mb, {-1.55f, hy + 0.85f, 0.6f}, {1.55f, hy + 0.85f, 0.6f}, {1.55f, hy + 0.95f, 0.9f}, {-1.55f, hy + 0.95f, 0.9f}, glm::vec3(0.05f),
         Material::Plain, {0, 1, -1});
    b.wheel({-0.6f, hy + 0.95f, 0.62f}, 0.2f);
    const glm::vec3 glass(0.25f, 0.3f, 0.33f);
    face(mb, {-1.75f, hy + 0.85f, 1.35f}, {1.75f, hy + 0.85f, 1.35f}, {1.6f, hy + 1.6f, 0.9f}, {-1.6f, hy + 1.6f, 0.9f}, glass,
         Material::CarGlass, {0, 0.6f, 1});
    b.top(-1.65f, 1.65f, -2.6f, 1.0f, hy, hy + 2.05f, d.hullColour, false);
    // The cabin trunk forward with oval portlights, and a hatch.
    const float trunkY = sh.sheerY;
    mb.box({-1.45f, hy, 1.3f}, {1.45f, trunkY + 0.35f, 4.4f}, d.hullColour, Material::Paint, true);
    for (float sx : {-1.0f, 1.0f})
        for (float z : {2.0f, 2.9f, 3.8f})
            mb.ellipsoid({sx * 1.46f, trunkY + 0.12f, z}, {0.02f, 0.08f, 0.22f}, glass, Material::CarGlass, 12, 6);
    mb.box({-0.35f, trunkY + 0.35f, 3.4f}, {0.35f, trunkY + 0.4f, 4.0f}, glass, Material::CarGlass, true);
    // Cockpit: a U settee at the stern and the swim platform.
    const HullModel::Station s0 = b.st(0.0f);
    const float cy = b.soleAt(s0, d.deckY + 0.5f);
    mb.box({-1.7f, cy, s0.z + 0.15f}, {1.7f, cy + 0.42f, s0.z + 0.75f}, kUpholstery, Material::Plain, true);
    mb.box({-1.7f, cy + 0.42f, s0.z + 0.15f}, {1.7f, cy + 0.8f, s0.z + 0.3f}, kUpholstery, Material::Plain, true);
    mb.box({-1.9f, b.waterline + 0.2f, s0.z - 0.8f}, {1.9f, b.waterline + 0.28f, s0.z}, kTeak, Material::Plain, false);
    for (float sx : {-1.6f, 1.6f})
        tube(mb, {sx, b.waterline + 0.28f, s0.z - 0.7f}, {sx, b.waterline + 1.1f, s0.z - 0.7f}, 0.015f, kSteel, Material::Metal, 6);
    b.rail(tHelm, 0.97f, 0.6f, 0.05f);
    b.navLights(0.95f, 0.0f, 0.0f);
    mb.ellipsoid({0.0f, hy + 2.2f, -0.8f}, {0.35f, 0.12f, 0.35f}, kWhite, Material::Plain, 14, 8);
    b.cleats({0.93f, 0.05f, 0.5f}, 1.5f);
    b.shaftAndRudder(0.32f, 0.7f, 0.5f);
}

void waterTaxi(Builder& b)
{
    const BoatDesign& d = b.d;
    MeshBuilder& mb = b.mb;
    b.skin(false, 0.2f);
    b.closedDeck(0.0f, 1.0f, glm::vec3(0.35f), 0.0f, Material::Plain);
    const HullModel::Station m = b.st(0.45f), wh = b.st(b.tAt(4.2f));
    const float dy = m.sheerY, w = m.sheer - 0.35f;
    // The main cabin with its long window band, the wheelhouse front, and a roof deck.
    cabin(mb, {-w, dy, -4.6f}, {w, dy + 2.0f, 4.4f}, d.hullColour, 0.95f, 1.75f, true, true);
    mb.box({-w - 0.05f, dy + 0.75f, -4.65f}, {w + 0.05f, dy + 0.9f, 4.45f}, d.stripeColour, Material::Paint, true);
    const float ry = dy + 2.0f;
    mb.box({-w - 0.1f, ry, -4.7f}, {w + 0.1f, ry + 0.08f, 4.5f}, kWhite, Material::Paint, false);
    for (float sx : {-1.0f, 1.0f})
        tube(mb, {sx * w, ry + 0.95f, -4.5f}, {sx * w, ry + 0.95f, 3.5f}, 0.025f, kSteel, Material::Metal, 8);
    for (float z = -4.5f; z <= 3.6f; z += 1.0f)
        for (float sx : {-1.0f, 1.0f})
            tube(mb, {sx * w, ry, z}, {sx * w, ry + 0.95f, z}, 0.02f, kSteel, Material::Metal, 6);
    for (float z = -3.8f; z <= 2.8f; z += 1.1f)
        for (float sx : {-1.0f, 1.0f})
            b.seat({sx * 0.8f, ry + 0.3f, z}, 1.1f, 0.45f, 0.4f, {0.2f, 0.22f, 0.25f});
    // Stairs to the roof at the stern, a mast with lights over the wheelhouse.
    for (int k = 0; k < 6; ++k)
        mb.box({w - 0.6f, dy + 0.33f * float(k), -5.2f + 0.1f * float(k)}, {w, dy + 0.33f * float(k) + 0.05f, -4.9f + 0.1f * float(k)},
               kSteel, Material::Metal, false);
    tube(mb, {0.0f, ry, 3.9f}, {0.0f, ry + 1.4f, 3.9f}, 0.04f, kSteel, Material::Metal, 8);
    mb.ellipsoid({0.0f, ry + 1.45f, 3.9f}, glm::vec3(0.06f), {1.0f, 0.97f, 0.9f}, Material::Emissive, 8, 6);
    mb.box({-0.25f, ry + 1.0f, 3.85f}, {0.25f, ry + 1.06f, 3.95f}, kSteel, Material::Metal, false);
    for (float sx : {-1.0f, 1.0f})
        b.lifeRing({sx * (w + 0.02f), dy + 1.4f, -3.3f}, {sx, 0, 0});
    // Fenders along the rub rail, bollards on the foredeck and stern.
    for (float t = 0.1f; t < 0.85f; t += 0.12f)
        for (float sx : {-1.0f, 1.0f}) {
            const HullModel::Station s = b.st(t);
            mb.ellipsoid({sx * (s.sheer + 0.1f), s.sheerY - 0.45f, s.z}, {0.1f, 0.3f, 0.1f}, kWhite, Material::Plain, 10, 6);
        }
    for (float z : {5.2f, -5.8f})
        for (float sx : {-1.0f, 1.0f}) {
            const HullModel::Station s = b.st(b.tAt(z));
            mb.cylinder({sx * (s.sheer - 0.35f), s.sheerY, z}, 0.1f, 0.3f, kBlack, Material::Plain, 10);
        }
    (void)wh;
    b.navLights(0.96f, 0.0f, 0.0f);
    b.shaftAndRudder(0.38f, 0.75f, 0.55f);
}

void oreDog(Builder& b)
{
    const BoatDesign& d = b.d;
    MeshBuilder& mb = b.mb;
    b.skin(false, 0.35f);
    const glm::vec3 deckPaint(0.35f, 0.15f, 0.12f), house(0.88f, 0.85f, 0.76f), red(0.7f, 0.1f, 0.06f);
    b.openCockpit(0.0f, 1.0f, d.deckY, 0.22f, d.hullColour, d.hullColour, Material::Paint, false, deckPaint);
    const float y = d.deckY;
    // Deckhouse, wheelhouse with windows all round, the stack.
    cabin(mb, {-2.6f, y, -3.0f}, {2.6f, y + 2.6f, 4.0f}, house, 1.2f, 1.6f, false, false);
    for (float sx : {-1.0f, 1.0f})
        for (float z : {-2.0f, -0.5f, 1.0f, 2.5f})
            mb.ellipsoid({sx * 2.61f, y + 1.6f, z}, {0.02f, 0.22f, 0.22f}, glm::vec3(0.12f), Material::CarGlass, 10, 6);
    const float wy = y + 2.6f;
    cabin(mb, {-2.2f, wy, 0.5f}, {2.2f, wy + 2.5f, 3.6f}, house, 1.25f, 2.25f, true, true);
    mb.box({-2.45f, wy + 2.5f, 0.3f}, {2.45f, wy + 2.62f, 3.9f}, kWhite, Material::Paint, false);
    mb.box({-2.0f, wy, 0.4f}, {2.0f, wy + 0.1f, 0.5f}, kSteel, Material::Metal, false);
    mb.box({-0.65f, wy, -2.6f}, {0.65f, wy + 3.4f, -1.0f}, red, Material::Paint, true);
    mb.box({-0.67f, wy + 3.0f, -2.62f}, {0.67f, wy + 3.42f, -0.98f}, kBlack, Material::Plain, true);
    // Mast with towing lights, radar.
    const glm::vec3 mast(0.0f, wy + 2.62f, 2.6f);
    tube(mb, mast, mast + glm::vec3(0, 3.0f, 0), 0.08f, house, Material::Paint, 10);
    tube(mb, mast + glm::vec3(-1.0f, 2.2f, 0), mast + glm::vec3(1.0f, 2.2f, 0), 0.05f, house, Material::Paint, 8);
    for (int k = 0; k < 3; ++k)
        mb.ellipsoid(mast + glm::vec3(0, 2.5f + 0.28f * float(k), 0.1f), glm::vec3(0.08f), {1.0f, 0.95f, 0.85f}, Material::Emissive, 8, 6);
    mb.box(mast + glm::vec3(-0.9f, 1.4f, -0.1f), mast + glm::vec3(0.9f, 1.5f, 0.1f), kBlack, Material::Plain, false);
    // H-bitt and tow winch aft, big bitts forward.
    for (float sx : {-0.9f, 0.9f})
        mb.cylinder({sx, y, -6.0f}, 0.22f, 1.1f, kBlack, Material::Plain, 12);
    tube(mb, {-1.1f, y + 0.85f, -6.0f}, {1.1f, y + 0.85f, -6.0f}, 0.13f, kBlack, Material::Plain, 10);
    {
        const size_t first = mb.vertexCount();
        mb.cylinder({0, 0, 0}, 0.7f, 2.4f, red, Material::Paint, 18);
        mb.transformFrom(first, glm::mat3_cast(glm::angleAxis(glm::half_pi<float>(), glm::vec3(0, 0, 1))), {1.2f, y + 0.8f, -4.2f});
    }
    for (float sx : {-1.0f, 1.0f})
        mb.cylinder({sx * 1.5f, y, 6.8f}, 0.25f, 0.8f, kBlack, Material::Plain, 12);
    // Tyre fenders hung down the sides, the bow pudding and stern fender.
    for (float t = 0.1f; t < 0.9f; t += 0.08f)
        for (float sx : {-1.0f, 1.0f}) {
            const HullModel::Station s = b.st(t);
            const float yy = s.sheerY - 0.7f;
            ring(mb, {sx * (HullModel::halfWidthAt(s, yy) + 0.15f), yy, s.z}, {0, 0, 1}, {0, 1, 0}, 0.38f, 0.14f, kRubber, Material::Plain,
                 12);
        }
    const HullModel::Station bow = b.st(1.0f), s0 = b.st(0.0f);
    std::vector<LoftRing> pudding;
    for (int k = -6; k <= 6; ++k) {
        const float a = float(k) / 6.0f * 1.1f;
        pudding.push_back({{std::sin(a) * 1.4f, bow.sheerY - 0.6f, bow.z - 1.4f + std::cos(a) * 1.4f + 0.2f}, 0.45f, 0.45f, kRubber});
    }
    b.mb.loft(pudding, {0, 1, 0}, {1, 0, 0}, 12, Material::Plain, true, true);
    tube(mb, {-s0.sheer + 0.3f, s0.sheerY - 0.6f, s0.z - 0.3f}, {s0.sheer - 0.3f, s0.sheerY - 0.6f, s0.z - 0.3f}, 0.4f, kRubber,
         Material::Plain, 12);
    for (float sx : {-1.0f, 1.0f})
        b.lifeRing({sx * 2.62f, y + 1.0f, 3.3f}, {sx, 0, 0});
    b.navLights(0.97f, 0.0f, 0.0f);
    b.shaftAndRudder(1.0f, 1.8f, 1.4f);
}

void brannigan(Builder& b)
{
    const BoatDesign& d = b.d;
    MeshBuilder& mb = b.mb;
    b.skin(false, 0.35f);
    const glm::vec3 deckPaint(0.38f, 0.4f, 0.42f), upper(0.94f, 0.94f, 0.92f), red = d.hullColour, brass(0.75f, 0.58f, 0.25f);
    b.openCockpit(0.0f, 1.0f, d.deckY, 0.22f, upper, upper, Material::Paint, false, deckPaint);
    const float y = d.deckY;
    // Long deckhouse, the wheelhouse on top, a stripe between.
    cabin(mb, {-3.0f, y, -6.0f}, {3.0f, y + 3.4f, 8.0f}, upper, 1.6f, 2.5f, true, false);
    mb.box({-3.03f, y + 0.4f, -6.03f}, {3.03f, y + 0.7f, 8.03f}, red, Material::Paint, true);
    const float wy = y + 3.4f;
    cabin(mb, {-2.6f, wy, 3.2f}, {2.6f, wy + 2.8f, 7.2f}, upper, 1.4f, 2.5f, true, true);
    mb.box({-2.9f, wy + 2.8f, 2.9f}, {2.9f, wy + 2.92f, 7.6f}, red, Material::Paint, false);
    for (float sx : {-1.0f, 1.0f})
        tube(mb, {sx * 2.95f, wy + 1.0f, -6.0f}, {sx * 2.95f, wy + 1.0f, 3.0f}, 0.03f, kSteel, Material::Metal, 8);
    // Water monitors (deck guns): on the wheelhouse roof, the foredeck and atop a tower aft.
    auto monitor = [&](const glm::vec3& at, float size, float yaw, float pitch) {
        mb.cylinder(at, 0.25f * size, 0.5f * size, red, Material::Paint, 14);
        const glm::vec3 base = at + glm::vec3(0, 0.55f * size, 0);
        const glm::vec3 dir(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch));
        mb.ellipsoid(base, glm::vec3(0.22f * size), brass, Material::Metal, 12, 8);
        tube(mb, base, base + dir * 1.4f * size, 0.1f * size, brass, Material::Metal, 12);
        tube(mb, base + dir * 1.4f * size, base + dir * 1.7f * size, 0.06f * size, brass, Material::Metal, 10);
    };
    monitor({0.0f, wy + 2.92f, 5.5f}, 1.2f, 0.0f, 0.25f);
    const HullModel::Station fore = b.st(b.tAt(10.5f));
    monitor({1.2f, b.soleAt(fore, y), 10.5f}, 1.0f, 0.3f, 0.2f);
    monitor({-1.2f, b.soleAt(fore, y), 10.5f}, 1.0f, -0.3f, 0.2f);
    // The tower: four legs braced, a platform and its big monitor.
    const float tz = -3.5f, th = 11.0f;
    for (float sx : {-0.8f, 0.8f})
        for (float dz : {-0.8f, 0.8f})
            tube(mb, {sx, wy, tz + dz}, {sx * 0.6f, y + th, tz + dz * 0.6f}, 0.09f, red, Material::Paint, 8);
    for (float h = wy + 1.5f; h < y + th - 0.5f; h += 1.6f) {
        const float k = 1.0f - 0.4f * (h - wy) / (y + th - wy);
        tube(mb, {-0.8f * k, h, tz - 0.8f * k}, {0.8f * k, h, tz - 0.8f * k}, 0.05f, red, Material::Paint, 6);
        tube(mb, {-0.8f * k, h, tz + 0.8f * k}, {0.8f * k, h, tz + 0.8f * k}, 0.05f, red, Material::Paint, 6);
        tube(mb, {-0.8f * k, h, tz - 0.8f * k}, {-0.8f * k, h, tz + 0.8f * k}, 0.05f, red, Material::Paint, 6);
        tube(mb, {0.8f * k, h, tz - 0.8f * k}, {0.8f * k, h, tz + 0.8f * k}, 0.05f, red, Material::Paint, 6);
    }
    mb.box({-0.9f, y + th, tz - 0.9f}, {0.9f, y + th + 0.12f, tz + 0.9f}, kGrey, Material::Plain, false);
    monitor({0.0f, y + th + 0.12f, tz}, 1.3f, 0.0f, 0.3f);
    // Mast and searchlight on the wheelhouse, hose reels and twin stacks aft.
    tube(mb, {0.0f, wy + 2.92f, 3.6f}, {0.0f, wy + 6.0f, 3.6f}, 0.08f, upper, Material::Paint, 10);
    mb.ellipsoid({0.0f, wy + 6.05f, 3.6f}, glm::vec3(0.1f), {1.0f, 0.95f, 0.85f}, Material::Emissive, 8, 6);
    mb.cylinder({1.6f, wy + 2.92f, 6.8f}, 0.22f, 0.3f, kGrey, Material::Plain, 12);
    for (float sx : {-1.0f, 1.0f}) {
        mb.box({sx * 1.2f - 0.45f, y + 3.4f, -5.6f}, {sx * 1.2f + 0.45f, y + 6.2f, -4.6f}, red, Material::Paint, true);
        mb.box({sx * 1.2f - 0.47f, y + 5.9f, -5.62f}, {sx * 1.2f + 0.47f, y + 6.22f, -4.58f}, kBlack, Material::Plain, true);
        for (float z : {-8.5f, -10.0f}) {
            const size_t first = mb.vertexCount();
            mb.cylinder({0, 0, 0}, 0.5f, 0.6f, red, Material::Paint, 16);
            mb.transformFrom(first, glm::mat3_cast(glm::angleAxis(glm::half_pi<float>(), glm::vec3(0, 0, 1))), {sx * 1.8f, y + 0.6f, z});
        }
        b.lifeRing({sx * 3.02f, y + 1.3f, 6.5f}, {sx, 0, 0});
    }
    for (float t = 0.12f; t < 0.9f; t += 0.07f)
        for (float sx : {-1.0f, 1.0f}) {
            const HullModel::Station s = b.st(t);
            mb.ellipsoid({sx * (s.sheer + 0.15f), s.sheerY - 0.6f, s.z}, {0.15f, 0.45f, 0.15f}, kWhite, Material::Plain, 10, 6);
        }
    b.navLights(0.97f, 0.0f, 0.0f);
    b.shaftAndRudder(1.0f, 1.8f, 1.4f);
}

} // namespace

BoatMeshes boatMeshes(int model)
{
    const BoatDesign& d = boatCatalogue()[size_t(model)];
    Builder b(d, boatHull(model));
    switch (BoatModel(model)) {
    case BoatModel::WaveWeasel:
    case BoatModel::Wavecrest3:
    case BoatModel::StandUp: waveWeasel(b); break;
    case BoatModel::Muskrat14: muskrat(b); break;
    case BoatModel::PaddleDuck: paddleDuck(b); break;
    case BoatModel::Largemouth20: largemouth(b); break;
    case BoatModel::LazySusan22: lazySusan(b); break;
    case BoatModel::BigShoulders25: bigShoulders(b); break;
    case BoatModel::MarineUnitRib: marineUnitRib(b); break;
    case BoatModel::Lightning39: lightning(b); break;
    case BoatModel::GoldCoast42: goldCoast(b); break;
    case BoatModel::WaterTaxi: waterTaxi(b); break;
    case BoatModel::OreDog: oreDog(b); break;
    case BoatModel::Brannigan: brannigan(b); break;
    default: bigShoulders(b); break;
    }
    BoatMeshes out;
    out.hull = std::move(b.mb.data());
    out.engine = std::move(b.eb.data());
    out.enginePivot = b.pivot;
    out.waterline = b.waterline;
    // The Blender-built model, if this boat has one.
    const std::string slug = boatSlug(model);
    for (auto& [name, mesh] : meshpack::readMeshPack(redline::assetPath("boats/" + slug + "/" + slug + ".boatpack"), "RLBOATP1")) {
        if (mesh.empty())
            continue;
        if (name == "hull")
            out.hull = std::move(mesh);
        else if (name == "engine")
            out.engine = std::move(mesh);
    }
    return out;
}

std::string boatSlug(int model)
{
    std::string slug;
    for (char c : boatCatalogue()[size_t(model)].name) {
        if (std::isalnum(static_cast<unsigned char>(c)))
            slug += char(std::tolower(static_cast<unsigned char>(c)));
        else if (!slug.empty() && slug.back() != '-')
            slug += '-';
    }
    while (!slug.empty() && slug.back() == '-')
        slug.pop_back();
    return slug;
}

std::string boatDesignJson(int model)
{
    const BoatDesign& d = boatCatalogue()[size_t(model)];
    Builder b(d, boatHull(model));
    BoatMeshes code = boatMeshes(model);
    std::ostringstream o;
    o.precision(5);
    o << std::fixed;
    auto v3 = [&](const glm::vec3& v) { o << "[" << v.x << ", " << v.y << ", " << v.z << "]"; };
    o << "{\n  \"name\": \"" << d.name << "\",\n  \"slug\": \"" << boatSlug(model) << "\",\n  \"model\": " << model << ",\n";
    o << "  \"length\": " << d.hull.length << ", \"beam\": " << d.hull.beam << ", \"depth\": " << d.hull.depth
      << ", \"sheerRise\": " << d.hull.sheerRise << ",\n";
    o << "  \"hulls\": " << std::max(d.hull.hulls, 1) << ", \"hullSpacing\": " << d.hull.hullSpacing << ",\n";
    o << "  \"deckY\": " << d.deckY << ", \"liner\": " << d.liner << ", \"cockpit\": [" << d.cockpitAft << ", " << d.cockpitFore
      << "],\n";
    o << "  \"waterline\": " << b.waterline << ",\n";
    o << "  \"hullColour\": "; v3(d.hullColour); o << ", \"stripeColour\": "; v3(d.stripeColour);
    o << ", \"bottomColour\": "; v3(d.bottomColour); o << ", \"deckColour\": "; v3(d.deckColour); o << ",\n";
    o << "  \"helmSeat\": "; v3(d.helmSeat); o << ", \"standAtHelm\": "; v3(d.standAtHelm); o << ",\n";
    o << "  \"propeller\": "; v3(d.propeller); o << ", \"enginePivot\": "; v3(code.enginePivot); o << ",\n";
    o << "  \"blocks\": [";
    for (size_t i = 0; i < d.blocks.size(); ++i) {
        o << (i ? ", " : "") << "[";
        v3(d.blocks[i].lo);
        o << ", ";
        v3(d.blocks[i].hi);
        o << "]";
    }
    o << "],\n";
    // Stations: z, chine, sheer (half-widths), keelY, chineY, sheerY, sole height.
    o << "  \"stations\": [\n";
    const int n = 200;
    for (int i = 0; i <= n; ++i) {
        const float t = float(i) / float(n);
        const HullModel::Station s = b.st(t);
        o << "    [" << t << ", " << s.z << ", " << s.chine << ", " << s.sheer << ", " << s.keelY << ", " << s.chineY << ", " << s.sheerY
          << ", " << b.soleAt(s, d.deckY) << "]" << (i < n ? ",\n" : "\n");
    }
    o << "  ]\n}\n";
    return o.str();
}

float boatRestWaterline(int model)
{
    // Solving for the waterline runs the hull sums dozens of times: boat traffic asked for it
    // for every boat on every step (~1 ms a step headless, 5-8 ms a frame on vvslov's PC as
    // "boats before"). It never changes for a model, so it's worked out once.
    static std::mutex lock;
    static std::vector<float> drafts;
    std::lock_guard<std::mutex> hold(lock);
    if (drafts.size() <= size_t(model))
        drafts.resize(size_t(model) + 1, -1.0f);
    float& d = drafts[size_t(model)];
    if (d < 0.0f)
        d = restWaterline(boatCatalogue()[size_t(model)], boatHull(model));
    return d;
}

} // namespace sandbox::water
