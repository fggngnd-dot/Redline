// Drawing the TV news (city/NewsCrews.cpp): live trucks' telescoping masts and
// their microwave dishes, the satellite truck's fold-up dish, the camera on its
// tripod, and the news helicopter.

#include "CityView.h"

#include "../Simulation.h"
#include "../services/HelicopterModel.h"
#include "../services/HeliWreckView.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>

namespace sandbox::city {

using redline::Material;
using redline::Mesh;
using redline::MeshBuilder;
using redline::MeshData;
using redline::MeshInstance;

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kMastHeight = 12.8f; // as NewsCrews.cpp
constexpr int kSections = 7;  // (a real 42 ft mast has 6-8)
constexpr float kSection = 2.2f; // each overlaps the next by a little at full height

std::unique_ptr<Mesh> upload(const MeshData& d) { return std::make_unique<Mesh>(d); }
glm::mat3 yawMat(float yaw) { return glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0))); }
float smooth(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// The stations' helicopter colours: paint, trim, stripe.
void heliColours(int station, glm::vec3& paint, glm::vec3& trim, glm::vec3& stripe)
{
    switch (station) {
    case 0: paint = {0.9f, 0.9f, 0.9f}; trim = {0.04f, 0.09f, 0.28f}; stripe = {0.8f, 0.06f, 0.06f}; break;
    case 1: paint = {0.9f, 0.9f, 0.9f}; trim = {0.05f, 0.24f, 0.62f}; stripe = {0.8f, 0.06f, 0.06f}; break;
    case 2: paint = {0.9f, 0.9f, 0.9f}; trim = {0.12f, 0.12f, 0.13f}; stripe = {0.92f, 0.7f, 0.12f}; break;
    default: paint = {0.03f, 0.03f, 0.035f}; trim = {0.6f, 0.05f, 0.05f}; stripe = {0.92f, 0.92f, 0.92f}; break;
    }
}

} // namespace

void CityView::buildNewsMeshes()
{
    const glm::vec3 alloy{0.72f, 0.73f, 0.75f}, dark{0.05f, 0.05f, 0.055f}, white{0.93f, 0.93f, 0.92f};
    // The mast's sections, widest at the bottom, each kSection long, nested inside the one below.
    for (int i = 0; i < kSections; ++i) {
        MeshBuilder mb;
        const float r = 0.15f - float(i) * 0.014f;
        mb.cylinder({0.0f, kSection * 0.5f, 0.0f}, r, kSection, alloy, Material::Metal, 14);
        mb.cylinder({0.0f, kSection - 0.04f, 0.0f}, r + 0.015f, 0.08f, dark, Material::Metal, 14); // the collar at its top
        m_mast[size_t(i)] = upload(mb.data());
    }
    {
        // The head on top: the pan-and-tilt unit, the microwave dish (a drum with its radome
        // facing +Z), a small camera beside it looking the same way, the aircraft warning lamp.
        MeshBuilder mb;
        mb.box({-0.17f, 0.0f, -0.17f}, {0.17f, 0.3f, 0.17f}, dark, Material::Plain);
        mb.box({-0.05f, 0.3f, -0.05f}, {0.05f, 0.45f, 0.05f}, alloy, Material::Metal);
        mb.loft({{{0.0f, 0.68f, -0.15f}, 0.34f, 0.34f, white}, {{0.0f, 0.68f, 0.12f}, 0.36f, 0.36f, white}}, glm::vec3(1, 0, 0),
                glm::vec3(0, 1, 0), 20, Material::Plain);
        mb.ellipsoid({0.0f, 0.68f, 0.12f}, {0.35f, 0.35f, 0.04f}, {0.2f, 0.21f, 0.22f}, Material::Plain, 20, 8);
        mb.box({0.42f, 0.5f, -0.1f}, {0.56f, 0.64f, 0.18f}, dark, Material::Plain);
        mb.ellipsoid({0.49f, 0.57f, 0.19f}, {0.04f, 0.04f, 0.01f}, {0.05f, 0.08f, 0.12f}, Material::CarGlass, 8, 6);
        mb.box({0.36f, 0.5f, -0.02f}, {0.42f, 0.56f, 0.04f}, alloy, Material::Metal);
        m_mastHead = upload(mb.data());
    }
    {
        // The satellite dish (1.8 m), face along +Z, its bottom edge at the origin (the hinge):
        // the reflector, its ribbed back, the feed arm and the LNB out in front.
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.9f, 0.0f}, {0.9f, 0.9f, 0.08f}, white, Material::Plain, 28, 10);
        mb.ellipsoid({0.0f, 0.9f, -0.06f}, {0.6f, 0.6f, 0.06f}, {0.6f, 0.6f, 0.62f}, Material::Metal, 20, 8);
        for (float s : {-1.0f, 1.0f}) {
            const glm::vec3 a{s * 0.55f, 0.35f, 0.04f}, b{0.0f, 1.25f, 0.8f};
            mb.loft({{a, 0.018f, 0.018f, alloy}, {b, 0.018f, 0.018f, alloy}}, glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), 6, Material::Metal);
        }
        mb.loft({{{0.0f, 0.1f, 0.05f}, 0.02f, 0.02f, alloy}, {{0.0f, 1.25f, 0.8f}, 0.02f, 0.02f, alloy}}, glm::vec3(1, 0, 0),
                glm::vec3(0, 1, 0), 6, Material::Metal);
        mb.box({-0.07f, 1.18f, 0.78f}, {0.07f, 1.32f, 0.98f}, dark, Material::Plain);
        m_satDish = upload(mb.data());
    }
    {
        // A tripod (sticks) with its fluid head: origin on the ground, the camera plate 1.4 m up.
        MeshBuilder mb;
        for (int i = 0; i < 3; ++i) {
            const float a = float(i) * 2.0943951f + 0.5f;
            const glm::vec3 foot{std::sin(a) * 0.55f, 0.0f, std::cos(a) * 0.55f};
            mb.loft({{foot, 0.018f, 0.018f, dark}, {{0.0f, 1.32f, 0.0f}, 0.022f, 0.022f, dark}}, glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), 6,
                    Material::Plain);
            mb.loft({{foot * 0.45f + glm::vec3(0, 0.45f, 0), 0.008f, 0.008f, alloy}, {{0.0f, 0.55f, 0.0f}, 0.008f, 0.008f, alloy}},
                    glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), 4, Material::Metal); // the spreader
        }
        mb.cylinder({0.0f, 1.36f, 0.0f}, 0.07f, 0.1f, dark, Material::Plain, 12);
        mb.loft({{{0.0f, 1.38f, -0.05f}, 0.012f, 0.012f, dark}, {{0.15f, 1.3f, -0.55f}, 0.012f, 0.012f, dark}}, glm::vec3(1, 0, 0),
                glm::vec3(0, 1, 0), 6, Material::Plain); // the pan bar
        m_tripod = upload(mb.data());
    }
    {
        // The camera sitting on the tripod's plate (the same camera the photographer carries).
        MeshBuilder mb;
        const glm::vec3 grey{0.16f, 0.16f, 0.17f};
        mb.box({-0.065f, 0.0f, -0.2f}, {0.065f, 0.2f, 0.16f}, grey, Material::Plain);
        mb.box({-0.07f, 0.02f, -0.31f}, {0.07f, 0.18f, -0.2f}, dark, Material::Plain);
        mb.loft({{{0.0f, 0.1f, 0.16f}, 0.05f, 0.05f, dark}, {{0.0f, 0.1f, 0.36f}, 0.045f, 0.045f, dark}, {{0.0f, 0.1f, 0.42f}, 0.065f, 0.055f, dark}},
                glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), 12, Material::Plain);
        mb.box({0.065f, 0.14f, 0.08f}, {0.1f, 0.19f, 0.2f}, dark, Material::Plain);
        mb.box({-0.014f, 0.2f, -0.12f}, {0.014f, 0.26f, 0.1f}, dark, Material::Plain);
        mb.box({-0.03f, 0.26f, 0.1f}, {0.03f, 0.3f, 0.14f}, {0.2f, 0.2f, 0.2f}, Material::Plain);
        m_tripodCamera = upload(mb.data());
        MeshBuilder lit;
        lit.box({-0.028f, 0.265f, 0.141f}, {0.028f, 0.295f, 0.143f}, {1.0f, 0.95f, 0.85f}, Material::Emissive);
        m_cameraLight = upload(lit.data());
    }
    for (int s = 0; s < 4; ++s) {
        glm::vec3 paint, trim, stripe;
        heliColours(s, paint, trim, stripe);
        m_newsHeli[size_t(s)] = upload(heli::newsBody(paint, trim, stripe));
    }
    m_newsRotor = upload(heli::mainRotor());
    m_newsTail = upload(heli::tailRotor());
    m_newsRed = upload(heli::lamp({1.0f, 0.05f, 0.03f}));
    m_newsGreen = upload(heli::lamp({0.05f, 1.0f, 0.2f}));
    m_newsWhite = upload(heli::lamp({1.0f, 0.97f, 0.9f}));
}

void CityView::drawNews(const Simulation& sim, float blend, const glm::vec3& viewPos, float time, std::vector<MeshInstance>& out)
{
    const World& w = sim.world();
    const CityServices& cs = sim.city();
    const PedestrianSystem& people = sim.pedestrians();
    const glm::vec2 eye{viewPos.x, viewPos.z};
    for (const auto& c : cs.crews()) {
        if (c->kind != CrewKind::News)
            continue;
        const TrafficAgent* a = c->agent ? sim.traffic().findAgent(c->agent) : nullptr;
        if (a && a->model >= 0) {
            glm::vec3 pos;
            glm::quat rot;
            if (a->car) {
                pos = glm::mix(a->car->previous.position, a->car->current.position, blend);
                rot = glm::slerp(a->car->previous.rotation, a->car->current.rotation, blend);
            } else {
                pos = glm::mix(a->previousPosition, a->position, blend);
                rot = glm::angleAxis(a->yaw, glm::vec3(0, 1, 0));
            }
            if (glm::length(pos - viewPos) < 400.0f) {
                const CarDesign& d = carCatalogue()[size_t(a->model)];
                const float half = d.length * 0.5f, roof = d.roofHeight;
                const glm::mat3 r = glm::mat3_cast(rot);
                const float truckYaw = a->yaw;
                const float up = smooth(c->mast);
                if (c->satellite) {
                    // Folded flat face-down over the roof, swung round and tipped up to the arc.
                    const float el = glm::mix(-0.5f * kPi, 0.66f, up);
                    const float az = truckYaw + std::remainder(c->dishYaw - truckYaw, 2.0f * kPi) * smooth(c->mast * 1.5f);
                    // (Stowed it lies along the truck, its top toward the cab.)
                    const glm::mat3 dish = yawMat(az) * glm::mat3_cast(glm::angleAxis(-el, glm::vec3(1, 0, 0)));
                    const glm::vec3 hinge = pos + rot * glm::vec3(0.0f, roof + 0.3f, -half + 0.62f);
                    out.push_back({m_satDish.get(), dish, hinge});
                } else {
                    // The mast: each section slides out of the one below; the head on top.
                    const glm::vec3 base = pos + rot * glm::vec3(0.0f, roof + 0.05f, half - 2.75f - 0.65f);
                    const glm::vec3 upV = r * glm::vec3(0, 1, 0);
                    const float ext = up * kMastHeight;
                    for (int i = 0; i < kSections; ++i) {
                        // Each section's share of the height (the base section stays put, its top at the roof).
                        const float bottom = -kSection + 0.1f + ext * float(i) / float(kSections - 1);
                        out.push_back({m_mast[size_t(i)].get(), r, base + upV * bottom});
                    }
                    const glm::vec3 top = base + upV * (ext + 0.1f);
                    // The dish turns to the receive site as it comes up (pan), level once it's there.
                    const float pan = truckYaw + std::remainder(c->dishYaw - truckYaw, 2.0f * kPi) * smooth((c->mast - 0.3f) / 0.7f);
                    out.push_back({m_mastHead.get(), yawMat(pan), top});
                    // A red warning lamp blinking on the head while it's up.
                    if (c->mast > 0.2f && std::fmod(time, 1.5f) < 0.75f)
                        out.push_back({m_newsRed.get(), glm::mat3(0.05f), top + glm::vec3(0.0f, 1.08f, 0.0f)});
                }
            }
        }
        // The camera up on its sticks, aimed at the reporter's mark.
        if (c->tripod && glm::length(c->cameraSpot - eye) < 150.0f) {
            const float ground = people.groundHeight(w, c->cameraSpot);
            const glm::vec3 at{c->cameraSpot.x, ground, c->cameraSpot.y};
            const glm::vec2 d = c->reporterSpot - c->cameraSpot;
            const float yaw = std::atan2(d.x, d.y);
            out.push_back({m_tripod.get(), yawMat(yaw), at});
            out.push_back({m_tripodCamera.get(), yawMat(yaw), at + glm::vec3(0.0f, 1.41f, 0.0f)});
            if (c->liveTime >= 0.0f) // the light's on while they're live (and the tally lamp)
                out.push_back({m_cameraLight.get(), yawMat(yaw), at + glm::vec3(0.0f, 1.41f, 0.0f)});
        }
    }

    // ---- The helicopter ----
    const NewsChopper& h = cs.newsChopper();
    m_wreckView.drawDebris(cs.newsChopperDebris(), viewPos, out);
    if (h.phase == NewsChopper::Phase::Away)
        return;
    const glm::vec3 pos = glm::mix(h.previousPosition, h.position, blend);
    if (glm::length(pos - viewPos) > 2600.0f)
        return;
    const float yaw = h.previousYaw + std::remainder(h.yaw - h.previousYaw, 2.0f * kPi) * blend;
    const glm::mat3 r = yawMat(yaw) * glm::mat3_cast(glm::angleAxis(h.pitch, glm::vec3(1, 0, 0)) * glm::angleAxis(h.roll, glm::vec3(0, 0, 1)));
    out.push_back({m_newsHeli[size_t(h.station) % 4].get(), r, pos, heli::WreckView::bodyParams(h.hurt, time)});
    // (Shot up: whichever blades are still on, stopped once it's down; HeliDamage.h.)
    const float rotor = h.hurt.wrecked ? 0.0f : 1.0f;
    const float turn = heli::rotorTurn(time, rotor), tail = std::fmod(time * 210.0f * rotor, 2.0f * kPi);
    out.push_back({h.hurt.blades == 7u ? m_newsRotor.get() : m_wreckView.rotor(h.hurt.blades),
                   r * glm::mat3_cast(glm::angleAxis(-turn, glm::vec3(0, 1, 0))), pos + r * heli::kHub});
    if (h.hurt.tailOn)
        out.push_back({m_newsTail.get(), r * glm::mat3_cast(glm::angleAxis(tail, glm::vec3(1, 0, 0))), pos + r * heli::kTail});
    m_wreckView.drawFire(h.hurt, pos, r, sim.world().groundHeight({pos.x, pos.z}), time, glm::vec3(0.0f), viewPos, out, nullptr);
    if (!h.hurt.flying())
        return;
    out.push_back({m_newsRed.get(), glm::mat3(0.045f), pos + r * glm::vec3(1.1f, 0.45f, -5.15f)});
    out.push_back({m_newsGreen.get(), glm::mat3(0.045f), pos + r * glm::vec3(-1.1f, 0.45f, -5.15f)});
    if (std::fmod(time + 0.4f, 1.2f) < 0.07f)
        out.push_back({m_newsWhite.get(), glm::mat3(0.09f), pos + r * glm::vec3(0.0f, 1.58f, -7.35f)});
}

} // namespace sandbox::city
