#include "CityView.h"

#include "../Simulation.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <unordered_map>

namespace sandbox::city {

using redline::Material;
using redline::Mesh;
using redline::MeshBuilder;
using redline::MeshData;
using redline::MeshInstance;

namespace {

constexpr float kPi = 3.14159265f;

std::unique_ptr<Mesh> upload(const MeshData& d) { return std::make_unique<Mesh>(d); }

glm::mat3 yawMat(float yaw) { return glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0))); }
glm::mat3 pitchMat(float a) { return glm::mat3_cast(glm::angleAxis(a, glm::vec3(1, 0, 0))); }

// A 95-gallon wheeled cart: origin on the ground under its middle, +Z its front
// (the lid opens away from the handle), handle and wheels at the back (-Z).
MeshData buildCart(const glm::vec3& colour, bool open)
{
    MeshBuilder mb;
    const glm::vec3 dark = colour * 0.7f, axle{0.05f, 0.05f, 0.055f};
    const float hw = 0.34f, hd = 0.37f, h = 1.0f;
    // The tub: a little narrower at the bottom (two boxes stacked).
    mb.box({-hw + 0.04f, 0.10f, -hd + 0.05f}, {hw - 0.04f, 0.45f, hd - 0.04f}, colour, Material::Plain);
    mb.box({-hw, 0.45f, -hd}, {hw, h, hd}, colour, Material::Plain);
    // A rim round the top and ribs down the front.
    mb.box({-hw - 0.015f, h - 0.06f, -hd - 0.015f}, {hw + 0.015f, h, hd + 0.015f}, dark, Material::Plain);
    for (float x : {-0.18f, 0.0f, 0.18f})
        mb.box({x - 0.02f, 0.2f, hd - 0.02f}, {x + 0.02f, h - 0.08f, hd + 0.01f}, dark, Material::Plain);
    // Handle bar across the back, the axle and wheels under it.
    mb.box({-hw + 0.02f, h - 0.02f, -hd - 0.09f}, {hw - 0.02f, h + 0.03f, -hd - 0.03f}, dark, Material::Plain);
    mb.box({-hw, 0.10f, -hd - 0.06f}, {hw, 0.15f, -hd + 0.02f}, axle, Material::Plain);
    for (float sx : {-1.0f, 1.0f})
        mb.ellipsoid({sx * (hw + 0.02f), 0.13f, -hd + 0.0f}, {0.045f, 0.13f, 0.13f}, axle, Material::Plain, 14, 8);
    // The lid, hinged at the back: shut, or left hanging open a little after the truck.
    MeshBuilder lid;
    lid.box({-hw - 0.02f, 0.0f, 0.0f}, {hw + 0.02f, 0.05f, 2.0f * hd + 0.04f}, colour * 0.9f, Material::Plain);
    lid.box({-0.08f, -0.02f, 2.0f * hd + 0.02f}, {0.08f, 0.05f, 2.0f * hd + 0.06f}, dark, Material::Plain); // its lip
    const glm::mat3 lift = open ? pitchMat(-0.42f) : glm::mat3(1.0f);
    mb.append(lid.data(), lift, glm::vec3(0.0f, h, -hd - 0.02f));
    return mb.data();
}

} // namespace

CityView::CityView()
{
    const glm::vec3 colours[3] = {{0.035f, 0.036f, 0.04f}, {0.11f, 0.11f, 0.12f}, {0.06f, 0.17f, 0.09f}};
    for (int c = 0; c < 3; ++c)
        for (int o = 0; o < 2; ++o)
            m_cart[c][o] = upload(buildCart(colours[c], o == 1));
    {
        // A temporary "no parking" sign: orange card on a thin post, zip-tied to it.
        MeshBuilder mb;
        const glm::vec3 orange{0.98f, 0.42f, 0.04f}, white{0.95f, 0.95f, 0.93f}, metal{0.35f, 0.36f, 0.38f};
        mb.box({-0.025f, 0.0f, -0.025f}, {0.025f, 2.05f, 0.025f}, metal, Material::Metal);
        mb.box({-0.17f, 1.45f, 0.028f}, {0.17f, 1.95f, 0.034f}, orange, Material::Plain);
        mb.box({-0.15f, 1.80f, 0.034f}, {0.15f, 1.88f, 0.037f}, white, Material::Plain); // NO PARKING
        mb.box({-0.15f, 1.52f, 0.034f}, {0.15f, 1.56f, 0.037f}, white, Material::Plain); // TOW ZONE
        for (float y : {1.62f, 1.68f, 1.74f})
            mb.box({-0.12f, y, 0.034f}, {0.12f, y + 0.02f, 0.036f}, {0.08f, 0.05f, 0.03f}, Material::Plain); // the small print
        m_sign = upload(mb.data());
    }
    {
        // A ticket under the wiper.
        MeshBuilder mb;
        mb.box({-0.06f, 0.0f, -0.09f}, {0.06f, 0.004f, 0.09f}, {0.98f, 0.55f, 0.12f}, Material::Plain);
        mb.box({-0.055f, 0.004f, -0.08f}, {0.055f, 0.006f, -0.02f}, {0.95f, 0.95f, 0.92f}, Material::Plain);
        m_ticket = upload(mb.data());
    }
    {
        // A gutter broom: a disc of steel bristles.
        MeshBuilder mb;
        mb.cylinder({0.0f, 0.0f, 0.0f}, 0.46f, 0.07f, {0.28f, 0.27f, 0.25f}, Material::Plain, 18);
        mb.cylinder({0.0f, 0.07f, 0.0f}, 0.16f, 0.12f, {0.05f, 0.05f, 0.05f}, Material::Plain, 10);
        for (int k = 0; k < 6; ++k) {
            const float a = float(k) * kPi / 3.0f;
            mb.box({std::cos(a) * 0.3f - 0.03f, 0.065f, std::sin(a) * 0.3f - 0.03f},
                   {std::cos(a) * 0.3f + 0.03f, 0.075f, std::sin(a) * 0.3f + 0.03f}, {0.12f, 0.11f, 0.10f}, Material::Plain);
        }
        m_broom = upload(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.5f, 0.5f, 0.5f}, {0.62f, 0.58f, 0.50f}, Material::Plain, 12, 8);
        m_dust = upload(mb.data());
    }
    {
        // A 28-inch traffic cone: orange, two white reflective collars, a square black base.
        MeshBuilder mb;
        const glm::vec3 orange{0.98f, 0.36f, 0.03f}, white{0.94f, 0.94f, 0.92f}, black{0.04f, 0.04f, 0.045f};
        mb.box({-0.19f, 0.0f, -0.19f}, {0.19f, 0.035f, 0.19f}, black, Material::Plain);
        const int rings = 7;
        for (int i = 0; i < rings; ++i) {
            const float y0 = 0.035f + float(i) * 0.09f, y1 = y0 + 0.09f;
            const float r = 0.14f - float(i) * 0.016f;
            const bool collar = i == 3 || i == 5;
            mb.cylinder({0.0f, y0, 0.0f}, r, y1 - y0, collar ? white : orange, Material::Plain, 14);
        }
        m_cone = upload(mb.data());
    }
    {
        // A pothole: a ragged dark hollow with loose stones round its lip (unit radius; scaled).
        MeshBuilder mb;
        mb.cylinder({0.0f, 0.0f, 0.0f}, 1.0f, 0.006f, {0.025f, 0.024f, 0.023f}, Material::Plain, 11);
        mb.cylinder({0.12f, 0.006f, -0.05f}, 0.62f, 0.002f, {0.012f, 0.012f, 0.012f}, Material::Plain, 9);
        for (int k = 0; k < 9; ++k) {
            const float a = float(k) * 0.7f + 0.3f, r = 1.05f + 0.12f * std::sin(float(k) * 2.3f);
            mb.box({std::cos(a) * r - 0.05f, 0.0f, std::sin(a) * r - 0.04f}, {std::cos(a) * r + 0.05f, 0.012f, std::sin(a) * r + 0.04f},
                   {0.22f, 0.21f, 0.2f}, Material::Plain);
        }
        m_hole = upload(mb.data());
    }
    {
        // A patch: a square of newer, blacker asphalt, a little proud of the road (unit half size).
        MeshBuilder mb;
        mb.box({-1.0f, 0.0f, -1.0f}, {1.0f, 0.006f, 1.0f}, {0.035f, 0.035f, 0.037f}, Material::Plain);
        m_patch = upload(mb.data());
        // Hot patch being raked in: a heap, steaming black (scaled by how much is in).
        MeshBuilder fill;
        fill.ellipsoid({0.0f, 0.0f, 0.0f}, {1.0f, 0.06f, 1.0f}, {0.03f, 0.03f, 0.03f}, Material::Plain, 12, 6);
        m_fill = upload(fill.data());
    }
    {
        // The arrow board's lamps: a row of amber lights pointing left (drawn lit, flashing).
        MeshBuilder mb;
        const glm::vec3 amber{1.0f, 0.55f, 0.08f};
        for (int i = 0; i < 6; ++i)
            mb.box({-0.75f + float(i) * 0.22f, -0.03f, 0.0f}, {-0.69f + float(i) * 0.22f, 0.03f, 0.02f}, amber, Material::Emissive);
        for (int i = 1; i < 3; ++i) {
            mb.box({-0.75f + float(i) * 0.12f, float(i) * 0.1f - 0.03f, 0.0f}, {-0.69f + float(i) * 0.12f, float(i) * 0.1f + 0.03f, 0.02f},
                   amber, Material::Emissive);
            mb.box({-0.75f + float(i) * 0.12f, -float(i) * 0.1f - 0.03f, 0.0f},
                   {-0.69f + float(i) * 0.12f, -float(i) * 0.1f + 0.03f, 0.02f}, amber, Material::Emissive);
        }
        m_arrow = upload(mb.data());
    }
    {
        // A catch pole: an aluminium pole with a cable loop at the end (along +Y, 0..1, scaled).
        MeshBuilder mb;
        mb.cylinder({0.0f, 0.0f, 0.0f}, 0.016f, 1.0f, {0.72f, 0.73f, 0.75f}, Material::Metal, 8);
        m_pole = upload(mb.data());
    }
    {
        // The line truck's turret: a white housing that turns on the pedestal (origin at its base).
        MeshBuilder mb;
        const glm::vec3 white{0.94f, 0.94f, 0.93f}, dark{0.12f, 0.12f, 0.13f};
        mb.box({-0.42f, 0.0f, -0.42f}, {0.42f, 0.45f, 0.42f}, white, Material::Paint);
        mb.box({-0.30f, 0.45f, -0.20f}, {0.30f, 0.75f, 0.30f}, white, Material::Paint);
        mb.box({-0.32f, 0.30f, 0.30f}, {0.32f, 0.70f, 0.38f}, dark, Material::Plain); // the boom's hinge pins
        m_turret = upload(mb.data());
        // Booms: unit length along +Z. The lower is steel, painted white; the upper is the
        // insulating fibreglass section (it reaches the live wires), with a yellow band.
        MeshBuilder lower;
        lower.box({-0.15f, -0.17f, 0.0f}, {0.15f, 0.17f, 1.0f}, white, Material::Paint);
        m_boomLower = upload(lower.data());
        MeshBuilder upper;
        upper.box({-0.11f, -0.13f, 0.0f}, {0.11f, 0.13f, 1.0f}, {0.88f, 0.88f, 0.86f}, Material::Plain);
        upper.box({-0.115f, -0.135f, 0.42f}, {0.115f, 0.135f, 0.5f}, {0.95f, 0.75f, 0.08f}, Material::Plain);
        m_boomUpper = upload(upper.data());
        // The bucket: a fibreglass basket (origin: the middle of its floor; +Z the way the boom faces).
        MeshBuilder bucket;
        const glm::vec3 glass{0.93f, 0.92f, 0.86f};
        bucket.box({-0.36f, 0.0f, -0.36f}, {0.36f, 1.05f, 0.36f}, glass, Material::Plain);
        bucket.box({-0.39f, 0.98f, -0.39f}, {0.39f, 1.08f, 0.39f}, dark, Material::Plain); // its rim
        bucket.box({-0.12f, 1.0f, -0.48f}, {0.12f, 1.3f, -0.36f}, dark, Material::Plain);   // the control head
        m_bucket = upload(bucket.data());
        // An outrigger: a steel leg (unit height, scaled) and its pad.
        MeshBuilder leg;
        leg.box({-0.09f, 0.0f, -0.09f}, {0.09f, 1.0f, 0.09f}, {0.08f, 0.08f, 0.09f}, Material::Metal);
        m_outrigger = upload(leg.data());
    }
    {
        // A Norway rat: brown-grey, a blunt nose, round ears, a long bare pinkish tail (+Z its front).
        MeshBuilder mb;
        const glm::vec3 fur{0.24f, 0.20f, 0.16f}, belly{0.36f, 0.32f, 0.27f}, tail{0.55f, 0.42f, 0.40f};
        mb.ellipsoid({0.0f, 0.055f, 0.0f}, {0.045f, 0.045f, 0.1f}, fur, Material::Plain, 10, 6);
        mb.ellipsoid({0.0f, 0.042f, 0.01f}, {0.038f, 0.03f, 0.08f}, belly, Material::Plain, 8, 5);
        mb.ellipsoid({0.0f, 0.06f, 0.11f}, {0.026f, 0.026f, 0.045f}, fur, Material::Plain, 8, 5);
        for (float sx : {-1.0f, 1.0f})
            mb.ellipsoid({sx * 0.02f, 0.088f, 0.095f}, {0.011f, 0.013f, 0.004f}, tail, Material::Plain, 6, 4);
        mb.box({-0.006f, 0.04f, -0.29f}, {0.006f, 0.05f, -0.09f}, tail, Material::Plain);
        m_rat = upload(mb.data());
        // A burrow: a dark hole in the dirt with the spoil kicked out of it.
        MeshBuilder hole;
        hole.cylinder({0.0f, 0.0f, 0.0f}, 0.17f, 0.012f, {0.22f, 0.17f, 0.12f}, Material::Plain, 10);
        hole.cylinder({0.0f, 0.012f, 0.0f}, 0.06f, 0.003f, {0.015f, 0.012f, 0.01f}, Material::Plain, 10);
        m_burrow = upload(hole.data());
        // Stamped shut, a few blue-green bait pellets spilled beside it.
        MeshBuilder bait;
        bait.cylinder({0.0f, 0.0f, 0.0f}, 0.15f, 0.015f, {0.3f, 0.23f, 0.16f}, Material::Plain, 10);
        for (int k = 0; k < 5; ++k) {
            const float a = float(k) * 1.3f;
            bait.box({std::cos(a) * 0.2f - 0.012f, 0.0f, std::sin(a) * 0.2f - 0.008f}, {std::cos(a) * 0.2f + 0.012f, 0.012f, std::sin(a) * 0.2f + 0.008f},
                     {0.15f, 0.45f, 0.42f}, Material::Plain);
        }
        m_bait = upload(bait.data());
    }
}

CityView::~CityView() = default;

void CityView::draw(const Simulation& sim, float blend, const glm::vec3& viewPos, float time, std::vector<MeshInstance>& out)
{
    const World& w = sim.world();
    const CityServices& cs = sim.city();
    if (!cs.enabled)
        return;
    const glm::vec2 eye{viewPos.x, viewPos.z};
    auto ground = [&](glm::vec2 p) { return w.groundHeight(p) < -50.0f ? 0.0f : w.settings().kerbHeight; };

    // Carts: out at the kerb on collection day (lids up once emptied), beside the house the rest of the week.
    const int bx0 = w.blockX(eye.x - cartDistance), bx1 = w.blockX(eye.x + cartDistance);
    const int bz0 = w.blockZ(eye.y - cartDistance), bz1 = w.blockZ(eye.y + cartDistance);
    for (int bz = bz0; bz <= bz1; ++bz)
        for (int bx = bx0; bx <= bx1; ++bx) {
            if (w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            const glm::vec2 mid = w.blockMin(bx, bz) + glm::vec2(w.settings().blockSize * 0.5f);
            if (glm::length(mid - eye) > cartDistance + w.settings().blockSize)
                continue;
            for (const CartSpot& c : cs.carts(w, bx, bz)) {
                const CartLive* live = cs.cartLive(c.id);
                const bool emptied = cs.cartEmptied(w, c);
                const Mesh* mesh = m_cart[c.lid][emptied ? 1 : 0].get();
                if (live) {
                    glm::vec3 base(live->position.x, ground(live->position), live->position.y);
                    if (live->tip > 0.001f) {
                        // Hooked on the tipper by its handle edge and swung up and over into the hopper.
                        const glm::mat3 r = yawMat(live->tipYaw + kPi) * pitchMat(-2.55f * live->tip);
                        const glm::vec3 pivotLocal(0.0f, 1.0f, -0.42f);
                        const glm::mat3 r0 = yawMat(live->tipYaw + kPi);
                        const float k = std::clamp(live->tip * 1.4f, 0.0f, 1.0f);
                        const glm::vec3 pivot = glm::mix(base + r0 * pivotLocal, live->tipAt, k * k * (3.0f - 2.0f * k));
                        out.push_back({m_cart[c.lid][1].get(), r, pivot - r * pivotLocal});
                        continue;
                    }
                    // Tipped back on its wheels and rolled along.
                    const glm::mat3 r = yawMat(live->yaw) * (live->wheeling ? pitchMat(-0.42f) : glm::mat3(1.0f));
                    // (Tilting about the axle: lift the base so the wheels stay on the ground.)
                    const glm::vec3 axle(0.0f, 0.13f, -0.37f);
                    out.push_back({mesh, r, base + yawMat(live->yaw) * axle - r * axle});
                    continue;
                }
                const bool out_ = cs.cartOut(w, c);
                const glm::vec2 at = out_ ? c.kerb : c.home;
                if (glm::length(at - eye) > cartDistance)
                    continue;
                const float skew = emptied ? 0.35f * std::sin(float(c.id % 97u)) : 0.0f; // put back any old how
                out.push_back({mesh, yawMat(c.yaw + skew + (out_ ? 0.0f : kPi * 0.5f)), glm::vec3(at.x, ground(at), at.y)});
            }
        }

    // Orange signs along the sides of the street swept today or tomorrow.
    for (int bz = w.blockZ(eye.y - signDistance); bz <= w.blockZ(eye.y + signDistance); ++bz)
        for (int bx = w.blockX(eye.x - signDistance); bx <= w.blockX(eye.x + signDistance); ++bx) {
            if (w.blockKind(bx, bz) != BlockKind::Urban)
                continue;
            for (int side = 0; side < 4; ++side) {
                const Face f{bx, bz, side};
                if (!sweepToday(w, f, cs.clock()) && !sweepTomorrow(w, f, cs.clock()))
                    continue;
                if (weekday(cs.clock()) >= 5 && !sweepTomorrow(w, f, cs.clock()))
                    continue;
                const FaceGeometry g = faceGeometry(w, f);
                if (!g.street || glm::length((g.from + g.to) * 0.5f - eye) > signDistance)
                    continue;
                const float yaw = std::atan2(g.out.x, g.out.y);
                for (float a = 7.0f; a < g.length() - 4.0f; a += 19.0f) {
                    const glm::vec2 p = g.kerb(a, 0.35f);
                    out.push_back({m_sign.get(), yawMat(yaw + kPi * 0.5f), glm::vec3(p.x, ground(p), p.y)});
                }
            }
        }

    // Tickets under wipers.
    for (const auto& car : sim.cars().cars()) {
        if (!cs.ticketed(car->id))
            continue;
        const glm::vec3 pos = glm::mix(car->previous.position, car->current.position, blend);
        if (glm::length(pos - viewPos) > 60.0f)
            continue;
        const CarDesign& d = carCatalogue()[size_t(car->model)];
        const glm::quat rot = glm::slerp(car->previous.rotation, car->current.rotation, blend);
        const glm::vec3 local(-0.35f, d.cowlHeight + 0.03f, d.length * 0.5f - d.windshieldBase - 0.08f);
        out.push_back({m_ticket.get(), glm::mat3_cast(rot) * pitchMat(-0.5f), pos + rot * local});
    }

    // Potholes: open ones (some with a crew's hot patch going in), filled ones as patches.
    for (int bz = w.blockZ(eye.y - potholeDistance); bz <= w.blockZ(eye.y + potholeDistance); ++bz)
        for (int bx = w.blockX(eye.x - potholeDistance); bx <= w.blockX(eye.x + potholeDistance); ++bx)
            for (const Pothole& h : cs.potholes(w, bx, bz)) {
                if (glm::length(h.at - eye) > potholeDistance)
                    continue;
                const float y = std::max(0.0f, w.groundHeight(h.at)) + 0.004f;
                const FaceGeometry g = faceGeometry(w, h.face);
                const float yaw = std::atan2(g.drive.x, g.drive.y);
                float fill = 0.0f;
                for (const auto& c : cs.crews())
                    if (c->kind == CrewKind::Pothole && c->pothole == h.id)
                        fill = c->patch;
                if (cs.potholeOpen(w, h) && fill < 1.0f) {
                    out.push_back({m_hole.get(), yawMat(yaw + float(h.id % 7u)) * glm::mat3(glm::vec3(h.radius, 1.0f, 0.0f),
                                                                                         glm::vec3(0.0f, 1.0f, 0.0f),
                                                                                         glm::vec3(0.0f, 0.0f, h.radius * 0.8f)),
                                   glm::vec3(h.at.x, y, h.at.y)});
                    if (fill > 0.0f)
                        out.push_back({m_fill.get(), yawMat(yaw) * glm::mat3(glm::vec3(h.radius * 0.95f, 0.0f, 0.0f),
                                                                             glm::vec3(0.0f, fill, 0.0f),
                                                                             glm::vec3(0.0f, 0.0f, h.radius * 0.8f)),
                                       glm::vec3(h.at.x, y, h.at.y)});
                } else {
                    // Cut square and filled.
                    const float half = h.radius + 0.2f;
                    out.push_back({m_patch.get(), yawMat(yaw) * glm::mat3(half), glm::vec3(h.at.x, y - 0.002f, h.at.y)});
                }
            }

    // Road crews' cones and arrow boards; animal control's catch pole.
    for (const auto& c : cs.crews()) {
        if (c->kind == CrewKind::Pothole) {
            for (int i = 0; i < c->conesOut && i < int(c->coneSpots.size()); ++i) {
                const glm::vec2 p = c->coneSpots[size_t(i)];
                if (glm::length(p - eye) > 150.0f)
                    continue;
                out.push_back({m_cone.get(), yawMat(float(i) * 0.9f), glm::vec3(p.x, std::max(0.0f, w.groundHeight(p)), p.y)});
            }
            if (c->phase != Crew::Phase::Working || std::fmod(time, 1.0f) > 0.6f)
                continue;
            for (const auto& ag : sim.traffic().agents()) {
                if (ag->id != c->agent)
                    continue;
                glm::vec3 pos = glm::mix(ag->previousPosition, ag->position, blend);
                glm::quat rot = glm::angleAxis(ag->yaw, glm::vec3(0, 1, 0));
                if (ag->car) {
                    pos = glm::mix(ag->car->previous.position, ag->car->current.position, blend);
                    rot = glm::slerp(ag->car->previous.rotation, ag->car->current.rotation, blend);
                }
                // On the back of the board behind the cab (CarModels: RoadCrew kit), facing back down the road.
                const CarDesign& d = carCatalogue()[size_t(ag->model)];
                const float z = d.length * 0.5f - d.backlightBase - 0.2f - 0.13f;
                out.push_back({m_arrow.get(), glm::mat3_cast(rot) * yawMat(kPi), pos + rot * glm::vec3(0.0f, 2.75f, z)});
            }
        }
        if (c->kind == CrewKind::AnimalControl && c->dogOwner && !c->people.empty()) {
            const Pedestrian* owner = sim.pedestrians().find(c->dogOwner);
            const Pedestrian* officer = sim.pedestrians().find(c->people.front());
            if (!owner || !officer || !owner->dog || owner->dogHandler != officer->id)
                continue;
            const glm::vec3 from = officer->position + glm::vec3(0.0f, 0.95f, 0.0f);
            const glm::vec3 to = owner->dogPos + glm::vec3(0.0f, 0.45f, 0.0f);
            const glm::vec3 d = to - from;
            const float len = glm::length(d);
            if (len < 0.1f)
                continue;
            const glm::vec3 up = d / len;
            const glm::vec3 side = std::abs(up.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::normalize(glm::cross(up, glm::vec3(0, 1, 0)));
            const glm::vec3 fwd = glm::cross(side, up);
            out.push_back({m_pole.get(), glm::mat3(side, up * len, fwd), from});
        }
    }

    // ComEdy line trucks: the turret, booms and bucket (wherever the truck is, crew or not), the
    // outriggers down on the road, the cones.
    {
        const BoomShape shape;
        for (const auto& ag : sim.traffic().agents()) {
            if (ag->model < 0 || carCatalogue()[size_t(ag->model)].livery != Livery::Utility)
                continue;
            glm::vec3 pos = glm::mix(ag->previousPosition, ag->position, blend);
            glm::quat rot = glm::angleAxis(ag->yaw, glm::vec3(0, 1, 0));
            if (ag->car) {
                pos = glm::mix(ag->car->previous.position, ag->car->current.position, blend);
                rot = glm::slerp(ag->car->previous.rotation, ag->car->current.rotation, blend);
            }
            if (glm::length(pos - viewPos) > 220.0f)
                continue;
            BoomPose pose = boomStowed();
            float legs = 0.0f;
            for (const auto& c : cs.crews())
                if (c->kind == CrewKind::LineCrew && c->agent == ag->id) {
                    pose = c->boom;
                    legs = c->outriggers;
                }
            const glm::mat3 r = glm::mat3_cast(rot);
            auto at = [&](const glm::vec3& local) { return pos + rot * local; };
            const glm::vec3 t = boomTurret(shape);
            out.push_back({m_turret.get(), r * yawMat(pose.yaw), at(t - glm::vec3(0.0f, 0.55f, 0.0f))});
            glm::vec3 knuckle, tip;
            boomJoints(shape, pose, knuckle, tip);
            auto segment = [&](const Mesh* m, glm::vec3 a, glm::vec3 b) {
                const glm::vec3 d = b - a;
                const float len = glm::length(d);
                if (len < 1e-3f)
                    return;
                const glm::vec3 dir = d / len;
                glm::vec3 side = glm::cross(glm::vec3(0, 1, 0), dir);
                side = glm::length(side) < 1e-3f ? glm::vec3(1, 0, 0) : glm::normalize(side);
                const glm::vec3 up = glm::cross(dir, side);
                out.push_back({m, r * glm::mat3(side, up, dir * len), at(a)});
            };
            segment(m_boomLower.get(), t, knuckle);
            segment(m_boomUpper.get(), knuckle, tip);
            // The bucket hangs level beside the tip, on a short arm.
            const glm::vec3 floor = boomBucketFloor(shape, pose);
            segment(m_boomUpper.get(), tip, tip + boomSide(pose) * (shape.bucketSide - 0.36f));
            out.push_back({m_bucket.get(), r * yawMat(pose.yaw), at(floor)});
            // Outriggers: legs out of the housing under the back, down onto pads on the road.
            if (legs > 0.0f) {
                const CarDesign& d = carCatalogue()[size_t(ag->model)];
                const float zBack = -d.length * 0.5f + 0.55f, hw = d.width * 0.5f;
                for (float sx : {-1.0f, 1.0f}) {
                    const float x = sx * (hw + 0.25f + 0.35f * legs);
                    const float top = 0.6f, bottom = 0.6f - 0.6f * legs + 0.02f;
                    out.push_back({m_outrigger.get(), r * glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, top - bottom, 0), glm::vec3(0, 0, 1)),
                                   at({x, bottom, zBack})});
                }
            }
        }
        for (const auto& c : cs.crews())
            if (c->kind == CrewKind::LineCrew)
                for (int i = 0; i < c->conesOut && i < int(c->coneSpots.size()); ++i) {
                    const glm::vec2 p = c->coneSpots[size_t(i)];
                    if (glm::length(p - eye) < 150.0f)
                        out.push_back({m_cone.get(), yawMat(float(i) * 0.9f), glm::vec3(p.x, std::max(0.0f, w.groundHeight(p)), p.y)});
                }
    }

    // Rats, their burrows, and the baiter's bait.
    {
        const float burrowDistance = 45.0f;
        for (int bz = w.blockZ(eye.y - burrowDistance); bz <= w.blockZ(eye.y + burrowDistance); ++bz)
            for (int bx = w.blockX(eye.x - burrowDistance); bx <= w.blockX(eye.x + burrowDistance); ++bx)
                for (const glm::vec2& b : cs.ratBurrows(w, bx, bz)) {
                    if (glm::length(b - eye) > burrowDistance)
                        continue;
                    const float y = std::max(0.0f, w.groundHeight(b)) + 0.003f;
                    out.push_back({cs.burrowBaited(b) ? m_bait.get() : m_burrow.get(), yawMat(b.x * 1.7f), glm::vec3(b.x, y, b.y)});
                }
        for (const Rat& rt : cs.rats()) {
            if (rt.state == Rat::State::Hidden || glm::length(rt.position - eye) > 40.0f)
                continue;
            // Running: a quick bounding bob.
            const float bob = rt.speed > 0.2f ? 0.012f * std::abs(std::sin(rt.stride)) : 0.0f;
            const float y = std::max(0.0f, w.groundHeight(rt.position)) + bob;
            out.push_back({m_rat.get(), yawMat(rt.yaw), glm::vec3(rt.position.x, y, rt.position.y)});
        }
    }

    // Street sweepers: brooms spinning, dust off the gutter while they work.
    for (const auto& c : cs.crews()) {
        if (c->kind != CrewKind::Sweeper || !c->agent)
            continue;
        const TrafficAgent* a = nullptr;
        for (const auto& ag : sim.traffic().agents())
            if (ag->id == c->agent)
                a = ag.get();
        if (!a)
            continue;
        glm::vec3 pos;
        glm::quat rot;
        if (a->car) {
            pos = glm::mix(a->car->previous.position, a->car->current.position, blend);
            rot = glm::slerp(a->car->previous.rotation, a->car->current.rotation, blend);
        } else {
            pos = glm::mix(a->previousPosition, a->position, blend);
            rot = glm::angleAxis(a->yaw, glm::vec3(0, 1, 0));
        }
        if (glm::length(pos - viewPos) > 160.0f)
            continue;
        const CarDesign& d = carCatalogue()[size_t(a->model)];
        const glm::mat3 r = glm::mat3_cast(rot);
        const bool brushing = c->phase == Crew::Phase::Working;
        for (float sx : {-1.0f, 1.0f}) {
            const glm::vec3 hub = pos + rot * glm::vec3(sx * (d.width * 0.5f + 0.05f), 0.05f, d.length * 0.5f + 0.05f);
            const float spin = brushing ? time * 9.0f * sx : 0.0f;
            out.push_back({m_broom.get(), r * yawMat(spin), hub + glm::vec3(0.0f, brushing ? 0.0f : 0.25f, 0.0f)});
        }
        if (brushing && a->speed > 0.3f) {
            // A thin haze of grit kicked up at the kerb side (the truck's right: -X in its frame).
            for (int i = 0; i < 6; ++i) {
                const float life = 2.2f, age = std::fmod(time + float(i) * life / 6.0f, life) / life;
                const glm::vec3 at = pos + rot * glm::vec3(-d.width * 0.5f - 0.2f - age * 0.8f, 0.2f + age * 1.4f,
                                                           d.length * 0.5f - age * 3.5f);
                const float size = 0.5f + age * 1.6f;
                out.push_back({m_dust.get(), glm::mat3(size), at, glm::vec4(0.28f * (1.0f - age), 0.0f, 0.0f, 288.0f)});
            }
        }
    }
}

std::vector<CityView::Towed> CityView::towedCars(const Simulation& sim, float blend) const
{
    std::vector<Towed> out;
    for (const auto& c : sim.city().crews()) {
        if (c->kind != CrewKind::Tow || !c->loaded || c->towModel < 0)
            continue;
        for (const auto& a : sim.traffic().agents()) {
            if (a->id != c->agent)
                continue;
            glm::vec3 pos;
            glm::quat rot;
            if (a->car) {
                pos = glm::mix(a->car->previous.position, a->car->current.position, blend);
                rot = glm::slerp(a->car->previous.rotation, a->car->current.rotation, blend);
            } else {
                pos = glm::mix(a->previousPosition, a->position, blend);
                rot = glm::angleAxis(a->yaw, glm::vec3(0, 1, 0));
            }
            // On the deck behind the headboard (the deck is 1.38 m up; the truck's origin is at the road).
            const CarDesign& truck = carCatalogue()[size_t(a->model)];
            const CarDesign& d = carCatalogue()[size_t(c->towModel)];
            const float deckMid = 0.5f * (truck.length * 0.5f - truck.backlightBase - 0.2f) + 0.5f * (-truck.length * 0.5f);
            Towed t;
            t.model = c->towModel;
            t.paint = c->towPaint;
            t.rotation = rot;
            t.position = pos + rot * glm::vec3(0.0f, 1.40f, deckMid + std::max(0.0f, (truck.length * 0.6f - d.length) * 0.15f));
            out.push_back(t);
        }
    }
    return out;
}

} // namespace sandbox::city

namespace sandbox::city {

void CityView::drawHud(redline::OverlayCanvas& hud, glm::ivec2 size, float time, bool hidden) const
{
    const float age = time - m_noticeTime;
    if (hidden || m_notice.empty() || age < 0.0f || age > 6.0f)
        return;
    const float s = float(size.y) / 1080.0f;
    const float alpha = std::clamp(age * 3.0f, 0.0f, 1.0f) * std::clamp(6.0f - age, 0.0f, 1.0f);
    const float px = 28.0f * s;
    const float w = hud.textWidth(m_notice, px) + 48.0f * s;
    const glm::vec2 at{float(size.x) * 0.5f, 150.0f * s};
    hud.rect({at.x - w * 0.5f, at.y - 34.0f * s}, {w, 46.0f * s}, redline::Rgba::black(0.5f * alpha));
    hud.shadowedText(m_notice, at, px, redline::Rgba{1.0f, 0.78f, 0.3f, alpha}, redline::TextAlign::Center);
}

} // namespace sandbox::city
