#include "ServiceView.h"
#include <cstdlib>
#include "../fx/SmokeColumn.h"
#include "HelicopterModel.h"

#include "../Simulation.h"
#include "../combat/WeaponMeshes.h"
#include "../fx/EffectBudget.h"
#include "../fx/ExplosionFx.h"
#include "../fx/FireFlipbooks.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace sandbox {

using namespace redline;
using namespace redline::physics;

namespace {

constexpr float kPi = 3.14159265f;

std::unique_ptr<Mesh> upload(const MeshData& d) { return std::make_unique<Mesh>(d); }
// A flame mesh whose vertex colour says how far up the flame each point is (green 0 at the
// foot .. 1 at the tip; blue 1 marks it): the fire shader cools, dims and tears the tips.
void tipCoded(MeshData& d, float height)
{
    for (Vertex& v : d.vertices)
        v.color = glm::vec3(1.0f, std::pow(std::clamp(v.position.y / height, 0.0f, 1.0f), 1.0f / 2.2f), 1.0f);
}

float hash01(float x)
{
    const float s = std::sin(x * 12.9898f) * 43758.5453f;
    return s - std::floor(s);
}

glm::mat3 yawMat(float yaw) { return glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0))); }

} // namespace

glm::vec2 lightBarWash(float time, int unit, float darkness)
{
    // The same beat as the bar's lamps in ServiceView::draw: 1.6 cycles a
    // second, left half then right half, two flashes in each half.
    const float t = std::fmod(time * 1.6f + float(unit) * 0.37f, 1.0f);
    const float half = std::fmod(t * 2.0f, 1.0f);        // 0..1 through this side's half-beat
    // Rises and falls over the half-beat, peaking between its two flashes
    // (the lamps flash over 0..0.28 and 0.5..0.78 of it).
    const float swell = std::sin(3.14159265f * std::fmod(half + 0.1f, 1.0f));
    const float flicker = 0.5f + 0.5f * std::cos(6.2831853f * (half * 2.0f - 0.25f)); // the double flash, softened
    const float pulse = swell * swell * (0.8f + 0.2f * flicker);
    // By day a light bar hardly shows on a sunlit wall; after dark it's the whole street.
    const float strength = 0.1f + 0.9f * std::clamp(darkness, 0.0f, 1.0f);
    const float w = pulse * strength;
    return t < 0.5f ? glm::vec2(w, 0.0f) : glm::vec2(0.0f, w);
}

float beaconTurn(float time, int unit)
{
    // 45 turns a minute with two lamps: 90 flashes a minute from any one spot.
    return std::fmod(time * 0.75f + float(unit) * 0.37f, 1.0f) * 2.0f * kPi;
}

ServiceView::ServiceView()
{
    for (int k = 0; k < int(fx::FireSim::Count); ++k) {
        // A card standing on its foot (x -0.5..0.5, y 0..1, facing +z), cut into rows so a
        // wind lean bends it smoothly; uv 0..1 across one flipbook frame (v down).
        const int layer = fx::fireFlipbookLayer(fx::FireSim(k));
        if (layer < 0 || fx::FireSim(k) == fx::FireSim::Plume) // (the smoke column: fx/SmokeColumn)
            continue;
        MeshData d;
        constexpr int kRows = 8;
        for (int r = 0; r <= kRows; ++r) {
            const float y = float(r) / float(kRows);
            for (int c = 0; c < 2; ++c) {
                Vertex v{};
                v.position = glm::vec3(float(c) - 0.5f, y, 0.0f);
                v.normal = glm::vec3(0.0f, 0.0f, 1.0f);
                v.color = glm::vec3(1.0f);
                v.material = float(Material::Plain);
                v.uv = glm::vec2(float(c), 1.0f - y);
                v.layer = float(layer);
                d.vertices.push_back(v);
            }
        }
        // Bounds as deep as they are wide: it turns to face the camera and leans with the wind.
        d.bounds.include(glm::vec3(-0.5f, 0.0f, -0.5f));
        d.bounds.include(glm::vec3(0.5f, 1.0f, 0.5f));
        for (uint32_t r = 0; r < uint32_t(kRows); ++r) {
            const uint32_t a = r * 2;
            for (uint32_t idx : {a, a + 1, a + 3, a, a + 3, a + 2, a, a + 3, a + 1, a, a + 2, a + 3}) // both faces (mirrored cards)
                d.indices.push_back(idx);
        }
        m_fireCards[size_t(k)] = upload(d);
    }
    {
        MeshBuilder mb;
        // A tongue of flame: a stretched ellipsoid, drawn with the fire flag (see-through,
        // glowing, soft-edged, licking upward: fx::fireParams), not a solid yellow shape.
        mb.ellipsoid({0.0f, 0.5f, 0.0f}, {0.22f, 0.55f, 0.22f}, {1.0f, 0.42f, 0.08f}, Material::Plain, 12, 8);
        tipCoded(mb.data(), 1.05f);
        m_flame = upload(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.3f, 0.0f}, {0.16f, 0.32f, 0.16f}, {1.0f, 0.78f, 0.35f}, Material::Plain, 10, 8);
        tipCoded(mb.data(), 1.3f); // a core never reaches its flame's tip
        m_flameCore = upload(mb.data());
    }
    {
        // A sheet of flame: thin across, so turned this way and that the tongues read as
        // torn, layered fronts with see-through edges rather than solid rounded cones.
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.5f, 0.0f}, {0.24f, 0.55f, 0.13f}, {1.0f, 0.42f, 0.08f}, Material::Plain, 12, 8);
        tipCoded(mb.data(), 1.05f);
        m_flameSheet = upload(mb.data());
    }
    {
        MeshBuilder mb;
        // Burning fuel, tyres and plastics: near-black smoke.
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.5f, 0.42f, 0.5f}, {0.07f, 0.066f, 0.066f}, Material::Plain, 14, 10);
        m_smoke = upload(mb.data());
    }
    {
        // Higher up, and from a smoulder or once it's out: diluted to grey.
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.5f, 0.42f, 0.5f}, {0.36f, 0.355f, 0.35f}, Material::Plain, 14, 10);
        m_smokeGrey = upload(mb.data());
    }
    {
        // An ember: a glowing fleck carried up in the plume.
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.012f, 0.012f, 0.03f}, {1.0f, 0.5f, 0.15f}, Material::Emissive, 6, 4);
        m_ember = upload(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.05f, 0.05f, 0.12f}, {0.78f, 0.86f, 0.95f}, Material::Plain, 6, 4);
        m_drop = upload(mb.data());
    }
    {
        // A stretcher: alloy frame on folding legs and wheels, a navy mattress (along Z, 2 m long).
        MeshBuilder mb;
        const glm::vec3 alloy{0.72f, 0.73f, 0.75f}, navy{0.06f, 0.1f, 0.25f}, black{0.03f, 0.03f, 0.03f};
        mb.box({-0.3f, -0.04f, -1.0f}, {-0.27f, 0.0f, 1.0f}, alloy, Material::Metal);
        mb.box({0.27f, -0.04f, -1.0f}, {0.3f, 0.0f, 1.0f}, alloy, Material::Metal);
        mb.box({-0.29f, 0.0f, -0.98f}, {0.29f, 0.09f, 0.98f}, navy, Material::Plain);
        mb.box({-0.27f, 0.09f, 0.72f}, {0.27f, 0.16f, 0.96f}, {0.9f, 0.9f, 0.9f}, Material::Plain); // pillow
        for (float z : {-0.75f, 0.75f})
            for (float x : {-0.24f, 0.24f}) {
                mb.box({x - 0.02f, -0.8f, z - 0.02f}, {x + 0.02f, -0.04f, z + 0.02f}, alloy, Material::Metal);
                mb.box({x - 0.03f, -0.85f, z - 0.05f}, {x + 0.03f, -0.75f, z + 0.05f}, black, Material::Plain);
            }
        m_stretcher = upload(mb.data());
    }
    {
        // A black duffel bag, hanging by its handles from a hand at the origin: the bag along X, below.
        MeshBuilder mb;
        const glm::vec3 nylon{0.035f, 0.035f, 0.04f}, strap{0.02f, 0.02f, 0.02f}, zip{0.4f, 0.4f, 0.42f};
        mb.ellipsoid({0.0f, -0.3f, 0.0f}, {0.3f, 0.15f, 0.15f}, nylon, Material::Plain, 14, 10);
        mb.box({-0.27f, -0.36f, -0.135f}, {0.27f, -0.2f, 0.135f}, nylon, Material::Plain);
        mb.box({-0.24f, -0.155f, -0.012f}, {0.24f, -0.145f, 0.012f}, zip, Material::Metal);        // the zip
        mb.box({-0.13f, -0.16f, -0.02f}, {-0.1f, 0.0f, 0.02f}, strap, Material::Plain);            // handles
        mb.box({0.1f, -0.16f, -0.02f}, {0.13f, 0.0f, 0.02f}, strap, Material::Plain);
        mb.box({-0.13f, -0.02f, -0.02f}, {0.13f, 0.01f, 0.02f}, strap, Material::Plain);
        m_duffel = upload(mb.data());
    }
    {
        // One metre of spike strip (along Z): a hinged lattice of black struts, steel quills standing on it.
        MeshBuilder mb;
        const glm::vec3 strut{0.035f, 0.035f, 0.04f}, hinge{0.45f, 0.4f, 0.1f}, steel{0.7f, 0.71f, 0.73f};
        for (int cell = 0; cell < 4; ++cell) {
            const float z0 = float(cell) * 0.25f;
            for (float way : {-1.0f, 1.0f}) {
                // Two struts crossing in an X, 25 cm a cell.
                const glm::vec3 a{-0.14f * way, 0.012f, z0}, b{0.14f * way, 0.012f, z0 + 0.25f};
                const glm::vec3 d = glm::normalize(b - a);
                const glm::vec3 n = glm::vec3(d.z, 0.0f, -d.x) * 0.014f, up{0.0f, 0.012f, 0.0f};
                mb.quad(a - n + up, b - n + up, b + n + up, a + n + up, strut, Material::Metal);
                mb.quad(a + n + up, b + n + up, b + n - up, a + n - up, strut, Material::Metal);
                mb.quad(b - n + up, a - n + up, a - n - up, b - n - up, strut, Material::Metal);
            }
            for (float x : {-0.14f, 0.0f, 0.14f}) {
                const float z = x == 0.0f ? z0 + 0.125f : z0;
                mb.cylinder({x, 0.0f, z}, 0.017f, 0.03f, hinge, Material::Metal, 8);
                mb.loft({{{x, 0.03f, z}, 0.0055f, 0.0055f, steel}, {{x, 0.075f, z}, 0.0012f, 0.0012f, steel}}, {1, 0, 0}, {0, 0, 1}, 6, Material::Metal);
            }
        }
        m_spikes = upload(mb.data());
    }
    {
        const combat::WeaponModel pistol = combat::buildWeaponModel(combat::WeaponId::Pistol);
        m_pistol = upload(pistol.mesh);
        m_pistolMuzzle = pistol.muzzle;
        const combat::WeaponModel rifle = combat::buildWeaponModel(combat::WeaponId::Rifle);
        m_rifle = upload(rifle.mesh);
        m_rifleMuzzle = rifle.muzzle;
        m_flash = upload(combat::buildMuzzleFlashMesh(false));
    }
}

ServiceView::~ServiceView() = default;

namespace {
constexpr float kLampBlock = 0.35f; // m: a box bigger than this round a beacon is a row of lamps, not one

// A handed-over car's beacon lamps inside `b`, copied out a few millimetres in front of themselves and lit:
// the body's plain faces of the beacon's colour (convert.py makes lamp_beacon_* plain, in their own colour,
// dimmed). How many triangles it lit.
size_t beaconFaces(const redline::MeshData& body, const CarModelData::Beacon& b, MeshBuilder& mb, const glm::vec3& colour)
{
    constexpr size_t kMost = 6000; // triangles per box: a lamp row, not the body
    const glm::vec3 lo = b.lo - glm::vec3(0.01f), hi = b.hi + glm::vec3(0.01f);
    auto inside = [&](const glm::vec3& p) { return glm::all(glm::greaterThanEqual(p, lo)) && glm::all(glm::lessThanEqual(p, hi)); };
    auto lampColoured = [&](const glm::vec3& c) {
        return b.red ? c.r > 0.02f && c.r > 2.5f * c.g && c.r > 2.5f * c.b : c.b > 0.02f && c.b > 1.6f * c.r && c.b > 1.1f * c.g;
    };
    size_t lit = 0;
    for (size_t i = 0; i + 2 < body.indices.size() && lit < kMost; i += 3) {
        const Vertex* v[3] = {&body.vertices[body.indices[i]], &body.vertices[body.indices[i + 1]], &body.vertices[body.indices[i + 2]]};
        bool take = true;
        for (const Vertex* x : v)
            if (Material(int(x->material + 0.5f)) != Material::Plain || !inside(x->position + body.origin) || !lampColoured(x->color)) {
                take = false;
                break;
            }
        if (!take)
            continue;
        const auto base = uint32_t(mb.vertexCount());
        for (const Vertex* x : v)
            mb.vertex(Vertex{x->position + body.origin + x->normal * 0.003f, x->normal, colour, float(Material::Emissive), {0.0f, 0.0f}, -1.0f});
        mb.addTriangle(base, base + 1, base + 2);
        ++lit;
    }
    return lit;
}
} // namespace

const ServiceView::LightBar& ServiceView::lightBar(const Simulation& sim, int model)
{
    const CarModelData& md = sim.carModels()[size_t(model)];
    auto it = m_bars.find(model);
    if (it != m_bars.end()) {
        if (it->second.fromBody || it->second.packVersion == md.packVersion || md.body.vertices.empty())
            return it->second;
        m_bars.erase(it); // (its body has been read since: lit from its own lamps now)
    }
    const Livery livery = serviceOf(carCatalogue()[size_t(model)]);
    const glm::vec3 red{1.0f, 0.06f, 0.04f}, blue{0.08f, 0.25f, 1.0f}, amber{1.0f, 0.48f, 0.02f};
    // The city's trucks (city/): amber beacons both sides.
    const glm::vec3 left = cityLivery(livery) ? amber : red;
    const glm::vec3 right = cityLivery(livery) ? amber : livery == Livery::Police ? blue : red;
    bool fromBody = true;
    auto lens = [&](bool left, const glm::vec3& colour, bool on) {
        MeshBuilder mb;
        if (!md.beacons.empty()) {
            // A handed-over car's own beacons, lit while they flash; switched off, the car's own red and blue
            // lamps show (a sliver hidden inside them). Lit on the lamps' own faces: the pack gives one box round
            // all of a side's lamps (convert.py beacons_of), and a fire truck's row of LEDs down its flank made one
            // box the size of the whole side, a glowing slab over the body (vvslov's 12-29 playtest, 35:03).
            for (const auto& b : md.beacons) {
                if (b.red != left)
                    continue;
                const glm::vec3 c = 0.5f * (b.lo + b.hi);
                if (!on) {
                    mb.box(c - glm::vec3(0.002f), c + glm::vec3(0.002f), colour * 0.35f, Material::Plain);
                    continue;
                }
                // (A fire truck's cab lamps are on its tilting cab, one of its work pieces: searched as it stands.)
                size_t lit = beaconFaces(md.body, b, mb, colour);
                for (const auto& lp : md.lightPieces)
                    if (lp.level == 1)
                        lit += beaconFaces(lp.mesh, b, mb, colour);
                if (lit > 0)
                    continue;
                if (md.body.vertices.empty())
                    fromBody = false;
                // No lamp faces found (or the body isn't read yet): a block, but only one the size of a lamp.
                const glm::vec3 size = b.hi - b.lo;
                if (std::max({size.x, size.y, size.z}) <= kLampBlock) {
                    const glm::vec3 e = 0.5f * size + 0.006f;
                    mb.box(c - e, c + e, colour, Material::Emissive);
                }
            }
            return upload(mb.data());
        }
        const float hw = md.lightBarHalfWidth, y = md.lightBar.y, z = md.lightBar.z;
        // The car's +X is its left.
        const float x0 = left ? 0.04f : -hw, x1 = left ? hw : -0.04f;
        mb.box({x0, y - 0.04f, z - 0.13f}, {x1, y + 0.05f, z + 0.13f}, on ? colour : colour * 0.35f,
               on ? Material::Emissive : Material::Plain);
        return upload(mb.data());
    };
    LightBar bar;
    if (md.beacon) {
        // One red beacon: the glass lit through, and the two lamps back to back that turn inside it, seen as
        // two bright patches going round. (The unlit dome is the car model's own.) About the dome's axis.
        auto dome = [](float from, float to, float grow, const glm::vec3& colour, MeshBuilder& mb) {
            static const glm::vec2 kProfile[] = {{0.0890f, 0.046f}, {0.0890f, 0.105f}, {0.0815f, 0.141f}, {0.0635f, 0.167f}, {0.0350f, 0.1815f}, {0.0f, 0.1855f}};
            const int n = std::max(3, int((to - from) / 0.16f));
            for (size_t k = 0; k + 1 < std::size(kProfile); ++k)
                for (int i = 0; i < n; ++i) {
                    glm::vec3 p[4];
                    const auto base = uint32_t(mb.vertexCount());
                    for (int c = 0; c < 4; ++c) {
                        const glm::vec2 q = kProfile[k + size_t(c / 2)];
                        const float a = from + (to - from) * float(i + (c == 1 || c == 2 ? 1 : 0)) / float(n);
                        p[c] = {std::sin(a) * (q.x + grow), q.y, std::cos(a) * (q.x + grow)};
                        mb.vertex(Vertex{p[c], glm::normalize(glm::vec3(std::sin(a), 0.35f, std::cos(a))), colour, float(Material::Emissive), {0.0f, 0.0f}, -1.0f});
                    }
                    mb.addTriangle(base, base + 1, base + 2);
                    mb.addTriangle(base, base + 2, base + 3);
                }
        };
        MeshBuilder glass, beams;
        dome(0.0f, 2.0f * kPi, 0.0f, {0.34f, 0.010f, 0.006f}, glass);
        for (float side : {0.0f, kPi})
            dome(side - 0.42f, side + 0.42f, 0.002f, {1.0f, 0.10f, 0.05f}, beams);
        bar.leftOn = upload(glass.data());
        bar.rightOn = upload(beams.data());
        return m_bars.emplace(model, std::move(bar)).first->second;
    }
    bar.leftOn = lens(true, left, true);
    bar.leftOff = lens(true, left, false);
    bar.rightOn = lens(false, right, true);
    bar.rightOff = lens(false, right, false);
    bar.fromBody = fromBody;
    bar.packVersion = md.packVersion;
    return m_bars.emplace(model, std::move(bar)).first->second;
}

// Air One or Guard Six: the machine, its lights, and the searchlight.
void ServiceView::drawAir(const Simulation& sim, const AirUnit& a, float blend, const glm::vec3& viewPos, float time, std::vector<MeshInstance>& out,
                          std::vector<redline::LocalLight>* lights)
{
    const glm::vec3 pos = glm::mix(a.previousPosition, a.position, blend);
    if (!a.based || glm::length(pos - viewPos) > 1800.0f)
        return;
    if (!m_heli) {
        m_heli = upload(heli::body());
        m_heliRotor = upload(heli::mainRotor());
        m_heliTail = upload(heli::tailRotor());
        m_heliWhite = upload(heli::lamp({1.0f, 0.97f, 0.9f}));
        m_heliRed = upload(heli::lamp({1.0f, 0.05f, 0.03f}));
        m_heliGreen = upload(heli::lamp({0.05f, 1.0f, 0.2f}));
        m_armyHeli = upload(heli::body(true));
    }
    const float yaw = a.previousYaw + std::remainder(a.yaw - a.previousYaw, 2.0f * kPi) * blend;
    const glm::mat3 r = yawMat(yaw) * glm::mat3_cast(glm::angleAxis(a.pitch, glm::vec3(1, 0, 0)) * glm::angleAxis(a.roll, glm::vec3(0, 0, 1)));
    out.push_back({(a.army ? m_armyHeli : m_heli).get(), r, pos, heli::WreckView::bodyParams(a.hurt, time)});
    // The blades: 390 turns a minute, the tail's about five times that (whichever are still on: HeliDamage.h).
    const float spin = a.rotor * a.rotor;
    const float turn = heli::rotorTurn(time, a.rotor), tail = std::fmod(time * 210.0f * spin, 2.0f * kPi);
    out.push_back({a.hurt.blades == 7u ? m_heliRotor.get() : m_wreckView.rotor(a.hurt.blades),
                   r * glm::mat3_cast(glm::angleAxis(-turn, glm::vec3(0, 1, 0))), pos + r * heli::kHub});
    if (a.hurt.tailOn)
        out.push_back({m_heliTail.get(), r * glm::mat3_cast(glm::angleAxis(tail, glm::vec3(1, 0, 0))), pos + r * heli::kTail});
    m_wreckView.drawFire(a.hurt, pos, r, sim.world().groundHeight({pos.x, pos.z}), time, sim.weather().at(pos).wind, viewPos, out, lights);
    if (a.rotor <= 0.0f || !a.hurt.flying())
        return;
    // Red left, green right (+X is the pilot's left), and a white strobe on the fin.
    out.push_back({m_heliRed.get(), glm::mat3(0.045f), pos + r * glm::vec3(1.1f, 0.45f, -5.15f)});
    out.push_back({m_heliGreen.get(), glm::mat3(0.045f), pos + r * glm::vec3(-1.1f, 0.45f, -5.15f)});
    if (std::fmod(time, 1.1f) < 0.07f)
        out.push_back({m_heliWhite.get(), glm::mat3(0.09f), pos + r * glm::vec3(0.0f, 1.58f, -7.35f)});
    if (!a.lightOn)
        return;
    const glm::vec3 from = pos + r * heli::kSearchlight;
    glm::vec3 aim = glm::mix(a.previousLightAim, a.lightAim, blend);
    if (const redline::physics::RayHit hit = sim.physics().castRay(from, aim); hit.hit)
        aim = hit.point; // a roof in the way
    const float length = glm::length(aim - from);
    if (length < 2.0f)
        return;
    const glm::vec3 d = (aim - from) / length;
    out.push_back({m_heliWhite.get(), glm::mat3(0.13f), from});
    if (lights) {
        // The last stretch of the beam (lamps cast no shadows: from up there it would
        // shine through whatever it passes), wide enough to leave the same pool.
        const float back = std::min(length * 0.9f, 55.0f);
        redline::LocalLight beam;
        beam.position = aim - d * back;
        beam.direction = d;
        beam.radius = back + 25.0f;
        beam.color = glm::vec3(0.95f, 0.98f, 1.0f) * 42000.0f;
        const float half = std::atan(AirUnit::kLightRadius / back);
        beam.cosOuter = std::cos(half * 1.12f);
        beam.cosInner = std::cos(half * 0.8f);
        lights->push_back(beam);
    }
}

std::vector<BarredVehicle> barredVehicles(const Simulation& sim)
{
    std::vector<BarredVehicle> barred;
    for (const auto& a : sim.traffic().agents())
        if (a->unit && sim.carModels()[size_t(a->model)].hasLightBar)
            barred.push_back({a->model, uint32_t(a->unit), a->lightsOn, a.get(), a->car ? &*a->car : nullptr});
    for (const auto& c : sim.cars().cars())
        if (c->model >= 0 && sim.carModels()[size_t(c->model)].hasLightBar && (c->controls.emergencyLights() || c->controls.beacons()) &&
            std::none_of(barred.begin(), barred.end(), [&](const BarredVehicle& b) { return b.car == &*c; }))
            barred.push_back({c->model, uint32_t(c->id), true, nullptr, &*c});
    return barred;
}

void ServiceView::draw(const Simulation& sim, float blend, const glm::vec3& viewPos, float time,
                       std::vector<MeshInstance>& out, std::vector<redline::LocalLight>* lights)
{
    drawAir(sim, sim.services().air(), blend, viewPos, time, out, lights);
    drawAir(sim, sim.services().armyAir(), blend, viewPos, time, out, lights);
    m_wreckView.drawDebris(sim.services().airDebris(), viewPos, out);
    // Police dogs out of their cars.
    {
        using namespace wildlife;
        if (!m_dogSkeleton) {
            AnimalLook look;
            look.species = SpeciesId::Wolf;
            look.male = true;
            look.scale = 0.92f;                   // a working shepherd, a bit under a big wolf
            look.tint = glm::vec3(1.05f, 0.78f, 0.5f); // tan over the dark saddle
            look.seed = 9;
            m_dogSkeleton = std::make_unique<AnimalSkeleton>(look);
            m_dogSkin = buildAnimalMesh(*m_dogSkeleton, true);
        }
        std::map<uint32_t, bool> seen;
        for (const K9Dog& d : sim.services().dogs()) {
            if (d.state == K9Dog::State::InCar)
                continue;
            const glm::vec3 feet = glm::mix(d.previousPosition, d.position, blend);
            if (glm::length(feet - viewPos) > 150.0f)
                continue;
            AnimalMotion m;
            m.phase = d.phase;
            m.speed = d.speed;
            m.graze = d.nose * 0.55f; // nose to the ground, not grazing
            m.alert = d.state == K9Dog::State::Indicating ? 1.0f : 0.3f;
            m.tailUp = d.state == K9Dog::State::Tracking || d.state == K9Dog::State::Indicating ? 0.6f : 0.2f;
            m.lunge = d.state == K9Dog::State::Holding ? 0.5f + 0.5f * std::sin(time * 9.0f)
                      : d.bark > 0.0f                 ? 0.25f
                                                      : 0.0f;
            m.time = time;
            AnimalPose pose;
            animate(*m_dogSkeleton, m, pose);
            float yaw = d.previousYaw + std::remainder(d.yaw - d.previousYaw, 2.0f * kPi) * blend;
            AnimalBones bones;
            poseToWorld(*m_dogSkeleton, pose, feet, glm::angleAxis(yaw, glm::vec3(0, 1, 0)), bones);
            const glm::vec3 anchor = bones[Chest].position;
            m_dogBones.resize(AnimalBoneCount);
            for (int b = 0; b < AnimalBoneCount; ++b)
                m_dogBones[size_t(b)] = glm::translate(glm::mat4(1.0f), bones[size_t(b)].position - anchor) *
                                        glm::mat4_cast(bones[size_t(b)].rotation);
            redline::Bounds bounds;
            redline::skinVertices(m_dogSkin, m_dogBones, m_dogVertices, bounds);
            auto& mesh = m_dogMeshes[d.unit];
            if (!mesh)
                mesh = std::make_unique<redline::Mesh>(m_dogSkin.bindPose, redline::MeshUsage::Dynamic);
            mesh->updateVertices(m_dogVertices, bounds);
            out.push_back({mesh.get(), glm::mat3(1.0f), anchor});
            seen[d.unit] = true;
        }
        for (auto it = m_dogMeshes.begin(); it != m_dogMeshes.end();)
            it = seen.count(it->first) ? std::next(it) : m_dogMeshes.erase(it);
    }

    // Light bars on emergency vehicles.
    const std::vector<BarredVehicle> barred = barredVehicles(sim);
    for (const BarredVehicle& a : barred) {
        glm::vec3 pos;
        glm::quat rot;
        if (a.car) {
            pos = glm::mix(a.car->previous.position, a.car->current.position, blend);
            rot = glm::slerp(a.car->previous.rotation, a.car->current.rotation, blend);
        } else {
            pos = glm::mix(a.agent->previousPosition, a.agent->position, blend);
            rot = glm::angleAxis(a.agent->yaw, glm::vec3(0, 1, 0));
        }
        if (glm::length(pos - viewPos) > 600.0f)
            continue;
        const LightBar& bar = lightBar(sim, a.model);
        const glm::mat3 r = glm::mat3_cast(rot);
        if (sim.carModels()[size_t(a.model)].beacon) {
            if (!a.on)
                continue;
            const glm::vec3 foot = pos + r * sim.carModels()[size_t(a.model)].lightBar;
            const float turn = beaconTurn(time, a.beat);
            const glm::mat3 aim = r * yawMat(turn);
            out.push_back({bar.leftOn.get(), r, foot});
            out.push_back({bar.rightOn.get(), aim, foot});
            const float strength = (0.1f + 0.9f * std::clamp(darkness, 0.0f, 1.0f)) * policeLightStrength;
            if (lights && strength > 0.01f && glm::length(pos - viewPos) < 260.0f) {
                // Its two beams sweep the street: steady light that goes round, not a flash.
                for (float side : {1.0f, -1.0f}) {
                    redline::LocalLight glow;
                    glow.radius = kLightBarWashRadius;
                    glow.position = foot + glm::vec3(0.0f, 1.1f, 0.0f) + aim * glm::vec3(0.0f, 0.0f, side * 1.5f);
                    glow.color = glm::vec3(1.0f, 0.05f, 0.03f) * (0.4f * kLightBarWashPower * strength);
                    lights->push_back(glow);
                }
            }
            continue;
        }
        bool left = false, right = false;
        if (a.on) {
            // Alternating double flashes, each unit on its own beat.
            const float t = std::fmod(time * 1.6f + float(a.beat) * 0.37f, 1.0f);
            const bool flash = std::fmod(t * 4.0f, 1.0f) < 0.55f;
            left = t < 0.5f && flash;
            right = t >= 0.5f && flash;
        }
        for (const Mesh* m : {(left ? bar.leftOn : bar.leftOff).get(), (right ? bar.rightOn : bar.rightOff).get()})
            if (m)
                out.push_back({m, r, pos});
        if (lights && a.on && glm::length(pos - viewPos) < 260.0f) {
            // The flash washes the street, the walls and the cars around it.
            // vvslov 12-19: buildings "constantly flashing" and hard glare
            // around police cars. It used to switch fully on and off with the
            // lamps, at 60 (a street lamp is 26, steady), day and night, from
            // just 0.25 m above the bar. Now: eased in and out (lightBarWash),
            // so walls pulse red and blue instead of strobing; faint by day;
            // about a third as bright; and lit from 0.7 m above the bar so the
            // car's own roof, glass and bonnet aren't lit from a hand's width away.
            const CarModelData& md = sim.carModels()[size_t(a.model)];
            const bool police = serviceOf(carCatalogue()[size_t(a.model)]) == Livery::Police;
            const bool amber = cityLivery(carCatalogue()[size_t(a.model)].livery);
            const glm::vec3 red = amber ? glm::vec3(1.0f, 0.42f, 0.05f) : glm::vec3(1.0f, 0.05f, 0.03f), blue{0.06f, 0.22f, 1.0f};
            const glm::vec2 wash = lightBarWash(time, a.beat, darkness);
            for (int side = 0; side < 2; ++side) {
                const float w = side == 0 ? wash.x : wash.y;
                if (w * policeLightStrength <= 0.01f)
                    continue;
                redline::LocalLight glow;
                glow.radius = kLightBarWashRadius;
                glow.position = pos + r * (md.lightBar + glm::vec3(side == 0 ? md.lightBarHalfWidth * 0.5f : -md.lightBarHalfWidth * 0.5f, 0.7f, 0.0f));
                glow.color = (side == 0 ? red : (police ? blue : red)) * (kLightBarWashPower * w * policeLightStrength);
                lights->push_back(glow);
            }
        }
    }

    // Burning cars: flames from the engine bay, a column of smoke, a flickering glow on the street.
    int fireLights = 0;
    for (const CarFire& f : sim.services().fires()) {
        if (glm::length(f.position - viewPos) > 500.0f)
            continue;
        const float burn = f.out ? 0.0f : (f.smoulder > 0.0f ? 0.0f : f.intensity);
        const float seed = float(f.carId) * 1.7f;
        if (lights && burn > 0.02f && fireLights < 4 && glm::length(f.position - viewPos) < 150.0f) {
            redline::LocalLight glow;
            glow.position = f.position + glm::vec3(0.0f, 1.2f, 0.0f);
            glow.radius = 7.0f + 5.0f * burn;
            const float flick = 0.8f + 0.12f * std::sin(time * 17.0f + seed) + 0.08f * std::sin(time * 6.3f + seed * 2.0f);
            glow.color = glm::vec3(1.0f, 0.45f, 0.13f) * (22.0f + 48.0f * burn) * flick; // (was 60-180: at night it floodlit the street and its haze hid the smoke)
            // In daylight the sun drowns most of it, as it does in real life (and as the light bars' wash):
            // at full strength by day the burning car lit everything round it orange-gold, brighter than the
            // sun (PC crash demo 12-28). Local lights are on the night scale (Photometry.h), the sun isn't.
            glow.color *= 0.12f + 0.88f * std::clamp(darkness, 0.0f, 1.0f);
            glow.halo = 0.2f; // it sits in its own smoke: a full glow in the haze painted orange over the black column
            lights->push_back(glow);
            ++fireLights;
        }
        // The wind where it burns leans the flames and carries the smoke off.
        const glm::vec3 wind = sim.weather().at(f.position).wind;
        const glm::vec3 lean(std::clamp(wind.x * 0.06f, -0.5f, 0.5f), 0.0f, std::clamp(wind.z * 0.06f, -0.5f, 0.5f));
        if (burn > 0.02f) {
            // Where it's burning: the engine bay first, then wherever it has spread to
            // (carFireSpots: grille, wheel arches, windscreen, side windows, roof, back).
            struct Source {
                glm::vec3 at, out;
                float size;
            };
            std::vector<Source> sources;
            sources.push_back({f.position, glm::vec3(0.0f, 1.0f, 0.0f), 1.0f});
            const std::vector<CarFireSpot>& spots = carFireSpots();
            for (size_t si = 1; si < spots.size(); ++si) {
                const float st = carFireSpotStrength(spots[si], f.burning) * spots[si].flames;
                if (st > 0.03f)
                    sources.push_back({f.carPosition + f.rotation * (spots[si].at * f.halfExtents),
                                       glm::normalize(f.rotation * spots[si].out), st});
            }
            if (m_fireCards[0]) {
                // Flames from the baked simulations (fx/FireFlipbooks.h): cards standing
                // upright, turned to face the camera about the vertical only, so every
                // flame rises straight up and the wind leans them all the same way. Each
                // source gets a few, from different simulations and points in their loops,
                // so no two look alike: the engine bay the big rolling fire with small
                // flames round its foot and wisps tearing off its top, the spots it has
                // spread to tongues out of the window or arch.
                // Past the engine bay's two big ones each card is optional: far off, or when the frame's
                // effects are over budget (fx::effectDetail), some fade out, so the budget doesn't have
                // to leave out smoke instead.
                int cardCount = 0;
                auto card = [&](fx::FireSim sim, const glm::vec3& foot, float scale, float phase, bool mirror,
                                const glm::vec3& outward, float opacity, float bright) {
                    const redline::Mesh* mesh = m_fireCards[size_t(sim)].get();
                    const int n = cardCount++;
                    if (!mesh || scale <= 0.02f)
                        return;
                    const float w = fx::fireSimWidth(sim) * scale, h = 2.0f * w;
                    glm::vec3 toCam = viewPos - foot;
                    toCam.y = 0.0f;
                    const float d = glm::length(toCam);
                    if (n >= 2) {
                        opacity *= fx::effectKeep(0.15f + 0.8f * hash01(seed * 3.7f + float(n) * 7.13f), d);
                        if (opacity < 0.02f)
                            return;
                    }
                    const glm::vec3 face = d > 1e-3f ? toCam / d : glm::vec3(0.0f, 0.0f, 1.0f);
                    const glm::vec3 right(face.z, 0.0f, -face.x);
                    glm::mat3 m(right * (mirror ? -w : w), glm::vec3(0.0f, h, 0.0f), face);
                    m[1] += (lean + outward) * h;
                    const float clock = std::fmod(time * fx::kFireFps + phase, float(fx::kFireFrames) * 1000.0f);
                    // The simulation's source sits about 0.11 of the frame's width up from its foot.
                    out.push_back({mesh, m, foot - glm::vec3(0.0f, 0.11f * w, 0.0f),
                                   glm::vec4(opacity, clock, bright, fx::kFireFlags + fx::kFireFlag)});
                };
                const float bright = 1.3f + 0.9f * burn; // (2.6-4.4 burnt out to white steam)
                for (size_t sidx = 0; sidx < sources.size(); ++sidx) {
                    const Source& src = sources[sidx];
                    const float sseed = seed + float(sidx) * 17.3f;
                    const float ph = 7.0f * hash01(sseed) * float(fx::kFireFrames);
                    const glm::vec3 side = glm::vec3(src.out.x, 0.0f, src.out.z);
                    if (sidx == 0) {
                        const float s = (0.55f + 0.5f * burn);
                        const glm::vec3 along = f.rotation * glm::vec3(0.0f, 0.0f, 0.42f);
                        card(fx::FireSim::Engine, src.at - along * s, s, ph, false, glm::vec3(0.0f), 0.95f, bright);
                        card(fx::FireSim::Engine, src.at + along * s, s * 0.85f, ph + 13.7f, true, glm::vec3(0.0f), 0.9f, bright);
                        card(fx::FireSim::Small, src.at + f.rotation * glm::vec3(0.55f, -0.1f, 0.1f), 0.8f + 0.5f * burn, ph + 5.3f, false,
                             glm::vec3(0.0f), 0.9f, bright);
                        card(fx::FireSim::Small, src.at + f.rotation * glm::vec3(-0.6f, -0.1f, -0.15f), 0.75f + 0.5f * burn, ph + 21.1f, true,
                             glm::vec3(0.0f), 0.9f, bright);
                        card(fx::FireSim::Wisps, src.at + f.rotation * glm::vec3(0.2f, 0.15f, 0.55f), 0.9f * s + 0.3f, ph + 9.9f, false,
                             glm::vec3(0.0f), 0.8f, bright * 0.9f);
                        // Fully involved (the reference car fires: flames pour out of the whole cabin two to
                        // three times the car's height, and burning fuel spreads under it in a pool of low
                        // flames): past half its burn, a blaze over the cabin and a ring of low flames round
                        // its foot, growing with it.
                        const float involved = std::clamp((burn - 0.45f) / 0.55f, 0.0f, 1.0f);
                        if (involved > 0.0f) {
                            const glm::vec3 cabin = f.carPosition + f.rotation * glm::vec3(0.0f, 1.15f * f.halfExtents.y, -0.1f * f.halfExtents.z);
                            const glm::vec3 len = f.rotation * glm::vec3(0.0f, 0.0f, 0.45f * f.halfExtents.z);
                            card(fx::FireSim::Engine, cabin - len * 0.5f, 0.6f + 0.9f * involved, ph + 3.1f, false, glm::vec3(0.0f), 0.95f, bright * 1.1f);
                            card(fx::FireSim::Engine, cabin + len * 0.6f, 0.5f + 0.8f * involved, ph + 17.9f, true, glm::vec3(0.0f), 0.9f, bright);
                            card(fx::FireSim::Licks, cabin + glm::vec3(0.0f, 0.4f, 0.0f), 0.8f + 1.0f * involved, ph + 26.3f, false, glm::vec3(0.0f), 0.85f, bright);
                            card(fx::FireSim::Wisps, cabin + glm::vec3(0.0f, 1.2f + 0.8f * involved, 0.0f), 0.9f + 0.9f * involved, ph + 11.4f, true, glm::vec3(0.0f), 0.75f, bright * 0.9f);
                            // The pool: low flames licking out from under the sills and bumpers.
                            const glm::vec3 ground = f.carPosition + glm::vec3(0.0f, 0.02f, 0.0f);
                            for (int q = 0; q < 6; ++q) {
                                const float a = float(q) / 6.0f * 6.2831853f + seed;
                                const glm::vec3 rim = f.rotation * glm::vec3(std::cos(a) * (f.halfExtents.x + 0.25f), 0.0f,
                                                                             std::sin(a) * (f.halfExtents.z + 0.2f));
                                card(fx::FireSim::Small, ground + rim, (0.45f + 0.35f * hash01(sseed + float(q))) * involved, ph + 4.7f * float(q),
                                     q % 2 == 1, glm::vec3(0.0f), 0.85f, bright);
                            }
                        }
                        // Heat shimmer: the air over the fire wobbles what is behind it (params.y < 0).
                        {
                            glm::vec3 toCam = viewPos - src.at;
                            toCam.y = 0.0f;
                            const float d = glm::length(toCam);
                            const glm::vec3 face = d > 1e-3f ? toCam / d : glm::vec3(0.0f, 0.0f, 1.0f);
                            const float w = 2.4f * s, h = 3.2f * s;
                            glm::mat3 m(glm::vec3(face.z, 0.0f, -face.x) * w, glm::vec3(0.0f, h, 0.0f), face);
                            m[1] += lean * h;
                            out.push_back({m_fireCards[size_t(fx::FireSim::Engine)].get(), m, src.at + glm::vec3(0.0f, 0.6f * s, 0.0f) + face * 0.3f,
                                           glm::vec4(1.0f, -(0.3f + 0.35f * burn), 0.0f, fx::kFireFlags + fx::kFireFlag)}); // (stronger bent whole buildings)
                        }
                    } else {
                        const float sz = src.size;
                        const bool low = src.at.y - f.carPosition.y < 0.6f; // wheel arches, the sills: low flames round the tyres
                        card(low ? fx::FireSim::Small : fx::FireSim::Licks, src.at, (low ? 1.1f : 0.9f) * (0.45f + 0.55f * sz), ph,
                             (sidx & 1) != 0, side * 0.3f, 0.9f, bright * (0.85f + 0.15f * sz));
                        if (sz > 0.6f && !low)
                            card(fx::FireSim::Wisps, src.at + side * 0.15f, 0.7f * sz, ph + 17.0f,
                                 (sidx & 1) == 0, side * 0.35f, 0.7f, bright * 0.85f);
                    }
                }
            }
            // Flames: a few tall tongues and many short quick ones round their feet, each
            // flickering on its own beat and leaning with the wind. Most are thin torn sheets
            // (turned every way, so the fire reads as ragged, layered fronts and not cones),
            // the tall ones wrapped in a dim, darker-orange sheath round a bright core, with
            // licks tearing off their tips, rising and dying away.
            for (size_t sidx = 0; sidx < (m_fireCards[0] ? 0 : sources.size()); ++sidx) { // (textures off: drawn tongues)
                const Source& src = sources[sidx];
                const float sseed = seed + float(sidx) * 17.3f;
                const float sz = src.size;
                const int tall = std::max(1, int(std::lround((4.0f + 6.0f * burn) * sz)));
                const int fringe = int(std::lround((10.0f + 16.0f * burn) * sz));
                const glm::vec3 side = glm::vec3(src.out.x, 0.0f, src.out.z); // a side spot's flames leave sideways, then curl up
                for (int i = 0; i < tall + fringe; ++i) {
                    const bool big = i < tall;
                    const float k = float(i);
                    const float beat = 7.0f + 6.0f * hash01(k * 1.31f + sseed);
                    const float flick = 0.7f + 0.3f * std::sin(time * beat + k * 2.1f + sseed) + 0.15f * std::sin(time * beat * 2.7f + k);
                    const float ang = k * 2.39996f + sseed;
                    const float spread = sidx == 0 ? 1.0f : 0.55f;
                    const float rad = (big ? 0.1f + 0.3f * hash01(k + sseed) * burn : 0.25f + 0.45f * hash01(k * 1.7f + sseed) * (0.5f + 0.5f * burn)) * spread;
                    const glm::vec3 at = src.at + glm::vec3(std::cos(ang) * rad * 1.4f, sidx == 0 ? -0.2f : -0.05f, std::sin(ang) * rad);
                    const float h = (big ? 0.7f + 1.6f * burn : 0.25f + 0.5f * burn) * flick * (0.6f + 0.5f * hash01(k * 3.1f + sseed)) *
                                    (0.45f + 0.55f * sz);
                    const float wdt = (big ? 0.45f + 0.4f * burn : 0.2f + 0.16f * burn) * (0.6f + 0.4f * sz);
                    const bool sheet = !big || i % 2 == 1;
                    const float thick = sheet ? 0.6f + 0.4f * hash01(k * 7.7f + sseed) : 1.0f;
                    glm::mat3 m = yawMat(time * 0.6f + k * 1.9f) * glm::mat3(glm::vec3(wdt, 0, 0), glm::vec3(0, h, 0), glm::vec3(0, 0, wdt * thick));
                    m[1] += (lean + side * 0.2f) * h; // the tip trails downwind (and out of a window or arch)
                    const redline::Mesh* tongue = sheet ? m_flameSheet.get() : m_flame.get();
                    out.push_back({tongue, m * 1.25f, at, fx::fireParams(big ? 0.8f : 0.65f, (big ? 0.34f : 0.2f) + 0.2f * burn, (big ? 1.7f : 1.3f) + 1.2f * burn)});
                    if (big) {
                        // The sheath: deeper orange-red, dimmer, mostly see-through.
                        out.push_back({m_flame.get(), m * 1.5f, at - glm::vec3(0.0f, 0.1f, 0.0f), fx::fireParams(0.4f, 0.04f, 0.8f + 0.4f * burn)});
                        out.push_back({m_flameCore.get(), m * 0.75f, at, fx::fireParams(0.9f, 0.72f, 2.8f + 1.5f * burn)});
                        // Licks torn off the tip: rising, shrinking, fading.
                        const float age = std::fmod(time * (1.3f + 0.6f * hash01(k * 2.9f + sseed)) + k * 0.41f + sseed, 1.0f);
                        const float l = (1.0f - age) * (0.25f + 0.2f * burn) * (0.5f + 0.5f * sz);
                        if (l > 0.03f) {
                            const glm::vec3 tip = at + glm::vec3(0.0f, (0.75f + 0.9f * age) * h * 1.25f, 0.0f) + (lean + side * 0.3f) * (h + age * 2.0f);
                            const glm::mat3 lm = yawMat(time * 1.7f + k) * glm::mat3(glm::vec3(l, 0, 0), glm::vec3(0, l * 1.8f, 0), glm::vec3(0, 0, l * 0.4f));
                            out.push_back({m_flameSheet.get(), lm, tip,
                                           fx::fireParams(0.75f * std::pow(1.0f - age, 1.5f), 0.18f + 0.15f * (1.0f - age), 1.4f + burn)});
                        }
                    }
                }
            }
            // Embers: flecks lifted by the heat, swirling up and winking out (mostly off the biggest fires).
            const int embers = int(8.0f + 22.0f * burn) + 4 * int(sources.size() - 1);
            for (int i = 0; i < embers; ++i) {
                const float k = float(i);
                const Source& src = sources[size_t(i) % sources.size() == 0 || i < 8 ? 0 : size_t(i) % sources.size()];
                const float life = 1.6f + 1.4f * hash01(k * 5.3f + seed);
                const float age = std::fmod(time + k * 0.37f + seed, life) / life;
                const float swirl = time * (1.5f + hash01(k + seed)) + k;
                const glm::vec3 at = src.at + glm::vec3((hash01(k * 2.7f + seed) - 0.5f) * 1.6f * src.size + std::sin(swirl) * 0.3f * age,
                                                        0.3f + age * (3.0f + 4.0f * burn) * (0.5f + 0.5f * src.size),
                                                        (hash01(k * 4.1f + seed) - 0.5f) * 1.0f * src.size + std::cos(swirl) * 0.3f * age) +
                                     lean * (age * 6.0f);
                const float glow = (1.0f - age) * (0.6f + 0.4f * std::sin(time * 23.0f + k * 3.0f));
                if (glow <= 0.05f)
                    continue;
                out.push_back({m_ember.get(), yawMat(swirl) * glow, at});
            }
        }
        // Smoke: a rolling column. Thick and near-black while it burns (fuel,
        // tyres, plastics), lit orange from below by the flames, rising and
        // spreading into a grey plume that the wind bends over; thin and grey from
        // a smoulder or once it's out. Billow mode (params.y 2) erodes each puff's
        // outline with rising 3D turbulence so they merge into one mass.
        const float thick = f.out || burn <= 0.02f ? 0.35f : 0.5f + 0.5f * burn;
        static const bool oldPuffs = std::getenv("REDLINE_FX_PUFFS") != nullptr; // (the round puffs instead, to compare)
        const bool column = !oldPuffs && fx::smokeColumnReady();
        const int puffs = column ? 0 : burn > 0.02f ? 30 : 16;
        const float windSpeed = glm::length(glm::vec2(wind.x, wind.z));
        if (column) {
            // The column from the baked smoke simulation (fx/SmokeColumn): black and thick and lit
            // orange at its foot by the flames while it burns, grey and thin from a smoulder. (Real
            // car fires: the soot rises straight out of the flame tips, rolling, and spreads into a
            // dark plume tens of metres up.)
            fx::SmokeColumn c;
            c.base = f.position + glm::vec3(0.0f, burn > 0.02f ? 0.3f + 0.4f * burn : 0.4f, 0.0f); // in among the flames (they hide it)
            c.width = fx::fireSimWidth(fx::FireSim::Plume) * (burn > 0.02f ? 0.32f + 0.19f * burn : 0.27f);
            c.thickness = (burn > 0.02f ? 1.0f : 0.55f) * thick / (0.5f + 0.5f * thick);
            c.glow = burn > 0.02f ? burn : 0.0f;
            c.black = burn > 0.02f;
            c.segments = burn > 0.02f ? 11 : 6;
            c.seed = seed + float(f.carId % 7);
            fx::drawSmokeColumn(c, viewPos, wind, time, out);
        }
        for (int i = 0; i < puffs; ++i) {
            const float life = 9.0f;
            const float age = std::fmod(time + float(i) * life / float(puffs) + seed, life) / life; // 0..1
            const float drift = age * age * (6.0f + 1.2f * windSpeed);
            const glm::vec3 dir = windSpeed > 0.3f ? glm::vec3(wind.x, 0.0f, wind.z) / windSpeed : glm::vec3(0.94f, 0.0f, 0.34f);
            const float wob = float(i) * 1.7f + seed;
            const glm::vec3 at = f.position + dir * drift +
                                 glm::vec3(std::sin(wob) * age * 1.8f, 0.7f + age * 13.0f * thick / (1.0f + 0.12f * windSpeed),
                                           std::cos(wob * 1.3f) * age * 1.8f);
            const float size = (0.45f + age * 3.8f) * thick * (0.85f + 0.3f * hash01(float(i) + seed));
            if (size < 0.05f)
                continue;
            const bool black = burn > 0.02f && age < 0.35f + 0.45f * burn;
            const float opacity = (black ? 0.95f : 0.75f) * (1.0f - age * age) * std::min(1.0f, age * 8.0f);
            const float firelit = burn > 0.02f ? std::max(0.0f, 1.0f - age * 4.0f) * burn * 0.9f : 0.0f; // (2.5: at night the first puffs glowed as an orange ball)
            out.push_back({(black ? m_smoke : m_smokeGrey).get(), yawMat(wob + age * 0.8f) * glm::mat3(size * 1.3f), at,
                           glm::vec4(opacity, 2.0f, firelit, 288)});
        }
    }

    // The crews: officers' pistols, hose water, stretchers.
    for (const auto& pp : sim.pedestrians().people()) {
        const Pedestrian& p = *pp;
        if (p.role == Pedestrian::Role::Civilian || p.hidden || p.state != Pedestrian::State::Responding)
            continue;
        if (glm::length(p.position - viewPos) > 160.0f)
            continue;
        auto bone = [&](int b) {
            return BoneTransform{glm::mix(p.previousBones[size_t(b)].position, p.bones[size_t(b)].position, blend),
                                 glm::slerp(p.previousBones[size_t(b)].rotation, p.bones[size_t(b)].rotation, blend)};
        };
        using A = Pedestrian::Action;
        if (p.role == Pedestrian::Role::Officer && !p.disarmed && (p.orders.action == A::AimPistol || p.orders.action == A::PistolLow)) {
            const BoneTransform fore = bone(ForeArmR);
            const float len = sim.pedestrians().rigOf(p).boneLength(ForeArmR);
            // The gun's +Z (muzzle) down the forearm, its +Y along the bone's +Z.
            const glm::mat3 toGun(glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0));
            const glm::mat3 r = glm::mat3_cast(fore.rotation) * toGun;
            const glm::vec3 grip = fore.position + fore.rotation * glm::vec3(0.0f, -len - 0.05f, 0.02f);
            // Soldiers (six stars) carry rifles.
            bool soldier = false;
            for (const auto& u : sim.services().units())
                if (u->id == p.unit) {
                    soldier = u->army;
                    break;
                }
            const redline::Mesh* gun = soldier ? m_rifle.get() : m_pistol.get();
            out.push_back({gun, r, grip});
            if (sim.time() - p.orders.lastShot < 0.06f)
                out.push_back({m_flash.get(), r, grip + r * (soldier ? m_rifleMuzzle : m_pistolMuzzle)});
        }
        if (p.role == Pedestrian::Role::Firefighter && p.orders.action == A::Hose && p.orders.hasFace) {
            // A stream of water from the nozzle at the hip, arcing onto the fire.
            const glm::vec3 hand = bone(ForeArmR).position + bone(ForeArmR).rotation * glm::vec3(0.0f, -0.3f, 0.0f);
            const glm::vec3 target = p.orders.face;
            const glm::vec3 d = target - hand;
            const float dist = glm::length(glm::vec2(d.x, d.z));
            const int drops = 26;
            for (int i = 0; i < drops; ++i) {
                const float t = std::fmod(float(i) / float(drops) + time * 1.9f + float(p.id) * 0.13f, 1.0f);
                glm::vec3 at = hand + d * t;
                at.y += std::sin(t * kPi) * (0.6f + dist * 0.12f);
                at += glm::vec3(hash01(float(i) + p.id) - 0.5f, 0.0f, hash01(float(i) * 1.3f + p.id) - 0.5f) * (0.12f * t);
                glm::vec3 dir = glm::normalize(d + glm::vec3(0.0f, std::cos(t * kPi) * (1.2f + dist * 0.3f), 0.0f));
                const glm::vec3 up = std::abs(dir.y) > 0.95f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
                const glm::vec3 side = glm::normalize(glm::cross(up, dir));
                const glm::mat3 m(side, glm::cross(dir, side), dir * 2.2f);
                out.push_back({m_drop.get(), m * (1.0f + t * 1.2f), at});
            }
        }
    }
    // Spike strips: the lattice folds out across the road as it's thrown.
    for (const pursuit::SpikeStrip& s : sim.services().spikeStrips()) {
        const float length = glm::length(s.to - s.from), share = s.out(sim.time());
        if (share < 0.02f || length < 0.1f || glm::length(glm::vec2(viewPos.x, viewPos.z) - s.from) > 220.0f)
            continue;
        const glm::vec2 d = (s.to - s.from) / length;
        const int pieces = int(std::ceil(length));
        const float each = length * share / float(pieces);
        const glm::mat3 r = yawMat(std::atan2(d.x, d.y)) * glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, each));
        for (int i = 0; i < pieces; ++i) {
            const glm::vec2 at = s.from + d * (each * float(i));
            out.push_back({m_spikes.get(), r, {at.x, s.height + 0.01f, at.y}});
        }
    }
    for (const auto& u : sim.services().units())
        if (u->stretcherOut)
            out.push_back({m_stretcher.get(), yawMat(u->stretcherYaw), u->stretcher});
    // What the player's carrying (a bag of loot), in the left hand.
    if (!sim.carrying().empty() && !sim.playerCar() && sim.player().state() == Player::State::OnFoot) {
        const BoneTransform fore = sim.playerBones()[ForeArmL].at(blend);
        const glm::vec3 hand = fore.position + fore.rotation * glm::vec3(0.0f, -0.36f * sim.rig().scale(), 0.0f);
        // Hangs straight down, swinging with the body's facing.
        out.push_back({m_duffel.get(), yawMat(sim.player().yaw() + 1.5708f), hand});
    }
}

std::vector<SirenSource> ServiceView::sirens(const Simulation& sim) const
{
    std::vector<SirenSource> out;
    for (const auto& a : sim.traffic().agents()) {
        if (!a->unit || !a->orders.siren || a->hold)
            continue;
        SirenSource s;
        s.position = a->car ? a->car->current.position : a->position;
        const Livery l = serviceOf(carCatalogue()[size_t(a->model)]);
        if (armyLivery(l))
            continue; // the National Guard's trucks run without sirens: just the engines
        // A 1950s car has a mechanical siren that winds up and down, as fire engines still do.
        s.kind = sim.carModels()[size_t(a->model)].beacon ? 2 : l == Livery::Ambulance ? 1 : l == Livery::FireEngine ? 2 : 0;
        s.id = a->unit;
        out.push_back(s);
    }
    return out;
}

void ServiceView::message(const std::string& text, float time)
{
    if (text == "BUSTED" || text == "WASTED") {
        if (!banners)
            return;
        m_banner = text;
        m_bannerTime = time;
        return;
    }
    m_lines.push_back({text, time});
    while (m_lines.size() > 5)
        m_lines.pop_front();
}

void ServiceView::radioSubtitle(const std::string& who, const std::string& text, float time)
{
    // Shown about as long as it takes to say (a dispatcher reads ~15 characters a second).
    const float start = m_subs.empty() ? time : std::max(time, m_subs.back().time + m_subs.back().duration);
    m_subs.push_back({who, text, start, std::clamp(float(text.size()) / 15.0f + 1.0f, 2.5f, 30.0f)});
    while (m_subs.size() > 12)
        m_subs.pop_front();
}

void ServiceView::drawHud(OverlayCanvas& hud, glm::ivec2 size, const Simulation& sim, float time, bool flying)
{
    if (size.y <= 0)
        return;
    const float s = float(size.y) / 1080.0f;
    const WantedLevel& wanted = sim.services().wanted();
    const float simTime = sim.time();

    // The stars and cash are the main HUD's (hud/Hud.h); what the police know goes under them.
    if (!flying) {
        if (wanted.active()) {
            std::string line = wanted.hot(simTime) ? "POLICE HAVE EYES ON YOU" : "SEARCHING THE AREA";
            hud.shadowedText(line, {float(size.x) - 42.0f * s, 152.0f * s}, 24.0f * s,
                             wanted.hot(simTime) ? Rgba{1.0f, 0.35f, 0.3f, 1.0f} : Rgba::white(0.9f), TextAlign::Right);
        }
        if (wanted.active() && subtitles) {
            // What they're going on: who, what car, and how fresh it is.
            float y = 180.0f * s;
            const SuspectDescription& d = wanted.description();
            const std::string who = d.person(simTime), car = d.vehicle(simTime);
            if (!who.empty()) {
                hud.shadowedText("Suspect: " + who, {float(size.x) - 40.0f * s, y}, 20.0f * s, Rgba::white(0.85f), TextAlign::Right);
                y += 25.0f * s;
            }
            if (!car.empty()) {
                hud.shadowedText("Vehicle: " + car, {float(size.x) - 40.0f * s, y}, 20.0f * s, Rgba::white(0.85f), TextAlign::Right);
                y += 25.0f * s;
            }
            const int sure = int(std::round(wanted.confidence(simTime) * 100.0f));
            char line2[128];
            std::snprintf(line2, sizeof line2, "Description %d%% fresh  |  %d crime%s, heat %.0f", sure, wanted.crimes(),
                          wanted.crimes() == 1 ? "" : "s", double(wanted.heat()));
            hud.shadowedText(line2, {float(size.x) - 40.0f * s, y}, 19.0f * s, Rgba::white(0.6f), TextAlign::Right);
        }
        // Health, bottom left (only once hurt), when the main HUD's bars aren't up.
        if (healthBar && sim.health() < 99.5f && !sim.bodyEnabled) {
            const glm::vec2 at(40.0f * s, float(size.y) - 56.0f * s), barSize(260.0f * s, 12.0f * s);
            hud.rect(at - glm::vec2(3.0f * s), barSize + glm::vec2(6.0f * s), Rgba::black(0.5f));
            hud.rect(at, {barSize.x * sim.health() / 100.0f, barSize.y}, Rgba{0.86f, 0.13f, 0.16f, 0.95f});
        }
    }

    // Subtitles, bottom centre: the line being said, wrapped.
    if ((subtitles || radioSubtitles) && drawSubtitles) {
        const Subtitle* now = nullptr;
        for (const Subtitle& sub : m_subs)
            if (time >= sub.time && time < sub.time + sub.duration)
                now = &sub;
        if (now) {
            const float px = 25.0f * s, maxWidth = float(size.x) * 0.62f;
            std::vector<std::string> rows;
            std::string row, word;
            const std::string all = now->who + ": " + now->text + " ";
            for (char c : all) {
                if (c != ' ') {
                    word += c;
                    continue;
                }
                const std::string tryRow = row.empty() ? word : row + " " + word;
                if (!row.empty() && hud.textWidth(tryRow, px) > maxWidth) {
                    rows.push_back(row);
                    row = word;
                } else {
                    row = tryRow;
                }
                word.clear();
            }
            if (!row.empty())
                rows.push_back(row);
            // (Over the dice panel and what the players are saying, when Teo is in a game.)
            const float clear = sim.dice().playerIn() ? 440.0f : 120.0f;
            float y = float(size.y) - clear * s - float(rows.size()) * 32.0f * s;
            for (const std::string& r : rows) {
                hud.shadowedText(r, {float(size.x) * 0.5f, y}, px, Rgba{0.85f, 0.95f, 1.0f, 1.0f}, TextAlign::Center);
                y += 32.0f * s;
            }
        }
    }

    // Radio chatter, left, under the health bars and body statuses: each line fades after a while.
    float y = 330.0f * s;
    for (const Line& l : m_lines) {
        if (!subtitles)
            break;
        const float age = time - l.time;
        if (age > 9.0f)
            continue;
        const float alpha = std::clamp(9.0f - age, 0.0f, 1.0f);
        hud.shadowedText(l.text, {40.0f * s, y}, 24.0f * s, Rgba{0.75f, 0.9f, 1.0f, alpha});
        y += 32.0f * s;
    }

    // BUSTED / WASTED.
    const float since = time - m_bannerTime;
    if (since < 6.0f) {
        const float alpha = std::clamp(since * 2.0f, 0.0f, 1.0f) * std::clamp(6.0f - since, 0.0f, 1.0f);
        hud.rect({0.0f, float(size.y) * 0.42f}, {float(size.x), float(size.y) * 0.16f}, Rgba::black(0.45f * alpha));
        hud.shadowedText(m_banner, {float(size.x) * 0.5f, float(size.y) * 0.535f}, 120.0f * s,
                         m_banner == "WASTED" ? Rgba{0.9f, 0.15f, 0.12f, alpha} : Rgba{0.95f, 0.95f, 0.95f, alpha},
                         TextAlign::Center);
    }
}

} // namespace sandbox
