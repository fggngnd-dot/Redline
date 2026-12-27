#include "fuel/FuelView.h"

#include "Simulation.h"
#include "power/PowerGrid.h"
#include "fx/EffectBudget.h"
#include "fx/ExplosionFx.h"
#include "fx/SmokeColumn.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <redline/MeshBuilder.h>

namespace sandbox::fuel {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshInstance;

namespace {

float hash01(float x)
{
    const float s = std::sin(x * 12.9898f) * 43758.5453f;
    return s - std::floor(s);
}

glm::mat3 yawMat(float a) { return glm::mat3_cast(glm::angleAxis(a, glm::vec3(0, 1, 0))); }

// Fire, not solid yellow shapes: see-through, glowing, licking upward (fx/ExplosionFx.h).
const glm::vec4 kFlame = fx::fireParams(0.85f, 0.55f, 6.0f);
const glm::vec4 kFlameCore = fx::fireParams(0.9f, 0.95f, 10.0f);

} // namespace

FuelView::FuelView()
{
    m_cylinder = std::make_unique<redline::Mesh>(buildCylinder());
    {
        MeshBuilder mb; // a torn piece of tank shell: a curved plate
        for (int i = 0; i < 6; ++i) {
            const float a0 = float(i) * 0.35f, a1 = float(i + 1) * 0.35f;
            const glm::vec3 p0{std::cos(a0) * 0.52f, std::sin(a0) * 0.52f, -1.1f}, p1{std::cos(a1) * 0.52f, std::sin(a1) * 0.52f, -1.1f};
            mb.quad(p0, p1, p1 + glm::vec3(0, 0, 2.2f), p0 + glm::vec3(0, 0, 2.2f), {0.35f, 0.3f, 0.28f}, Material::Plain);
            mb.quad(p0 + glm::vec3(0, 0, 2.2f), p1 + glm::vec3(0, 0, 2.2f), p1, p0, {0.2f, 0.18f, 0.17f}, Material::Plain);
        }
        m_fragment = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.5f, 0.0f}, {0.5f, 0.55f, 0.5f}, {1.0f, 0.38f, 0.06f}, Material::Plain, 12, 8); // drawn as fire (fx::fireParams)
        m_flame = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.35f, 0.0f}, {0.4f, 0.38f, 0.4f}, {1.0f, 0.78f, 0.35f}, Material::Plain, 10, 8);
        m_flameCore = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb; // gasoline smoke: dense, black
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.5f, 0.42f, 0.5f}, {0.035f, 0.035f, 0.04f}, Material::Plain, 12, 8);
        m_smoke = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.5f, 0.42f, 0.5f}, {0.4f, 0.38f, 0.36f}, Material::Plain, 12, 8);
        m_smokeGrey = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb; // escaping propane: cold, white (the moisture in the air freezing out)
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.5f, 0.5f, 0.5f}, {0.86f, 0.88f, 0.9f}, Material::Plain, 10, 6);
        m_vapour = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {1.0f, 0.85f, 1.0f}, {1.0f, 0.45f, 0.1f}, Material::Plain, 18, 12);
        m_fireball = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {1.0f, 0.9f, 1.0f}, {1.0f, 0.85f, 0.45f}, Material::Plain, 16, 10);
        m_fireballCore = std::make_unique<redline::Mesh>(mb.data());
    }
}

FuelView::~FuelView() = default;

void FuelView::draw(const Simulation& sim, const glm::vec3& viewPos, float time, std::vector<MeshInstance>& out,
                    std::vector<redline::LocalLight>* lights)
{
    const FuelSystem& fs = sim.fuel();
    const World& world = fs.world();
    const auto& sites = world.fuelSites();
    if (m_sites.size() < sites.size())
        m_sites.resize(sites.size());
    struct Glow {
        redline::LocalLight light;
        float distance;
    };
    std::vector<Glow> glows;
    const glm::vec3 up{0.0f, 1.0f, 0.0f};

    for (size_t si = 0; si < sites.size(); ++si) {
        const FuelSite& site = sites[si];
        const glm::vec3 origin = forecourtToWorld(world, site, glm::vec3(0.0f));
        const float dist = glm::length(origin - viewPos);
        if (dist > 800.0f)
            continue;
        const Station* st = nullptr;
        for (const Station& s : fs.stations())
            if (s.site == int(si))
                st = &s;
        SiteMeshes& m = m_sites[si];
        const Brand brand = brandOf(site.name);
        if (!m.base) {
            m.base = std::make_unique<redline::Mesh>(buildForecourt(site, ForecourtPart::Base, int(si)));
            m.lights = std::make_unique<redline::Mesh>(buildForecourt(site, ForecourtPart::Lights, int(si)));
            m.slab = std::make_unique<redline::Mesh>(buildForecourt(site, ForecourtPart::Slab, int(si)));
            m.canopy = std::make_unique<redline::Mesh>(buildCanopy(site, false));
            m.canopyBurnt = std::make_unique<redline::Mesh>(buildCanopy(site, true));
            m.pump = std::make_unique<redline::Mesh>(buildDispenser(brand, false));
            m.pumpBurnt = std::make_unique<redline::Mesh>(buildDispenser(brand, true));
        }
        const glm::mat3 R = forecourtRotation(site);
        const ForecourtLayout L = st ? st->layout : forecourtLayout(site);
        auto at = [&](const glm::vec3& local) { return origin + R * local; };
        // Being rebuilt (construction/): from the cleared lot to the canopy's steel going
        // up, only the slab is the station's; ConstructionView draws the rest.
        const int rebuild = fs.rebuildStage(int(si));
        if (rebuild >= 1 && rebuild <= 4) {
            out.push_back({m.slab.get(), R, origin});
            continue;
        }
        out.push_back({m.base.get(), R, origin});
        const bool powered = sim.grid().powered(site.centre);
        if (powered && !(st && (st->canopyDown || st->kioskBurnt || st->bleve)))
            out.push_back({m.lights.get(), R, origin});
        // The canopy: whole, scorched, or fallen in across the pumps.
        if (st && st->canopyDown) {
            const glm::vec3 mid = (L.canopyMin + L.canopyMax) * 0.5f;
            const glm::mat3 tilt = glm::mat3_cast(glm::angleAxis(0.16f, glm::vec3(1, 0, 0)));
            out.push_back({m.canopyBurnt.get(), R * tilt, at(glm::vec3(0.0f, -L.canopyMin.y + 1.6f, 0.0f)) + R * (mid - tilt * mid)});
        } else {
            out.push_back({(st && st->canopyHeat > 300.0f ? m.canopyBurnt : m.canopy).get(), R, origin});
        }
        // Pumps: standing, knocked over, burnt out.
        for (size_t i = 0; i < L.dispensers.size(); ++i) {
            const Dispenser* d = st ? &st->dispensers[i] : nullptr;
            const glm::vec3 p = at(L.dispensers[i]);
            if (d && d->broken && !d->burnt) {
                const glm::mat3 down = glm::mat3_cast(glm::angleAxis(1.45f, glm::vec3(1, 0, 0)));
                out.push_back({m.pump.get(), R * down, p + R * glm::vec3(0.0f, 0.4f, 0.0f)});
            } else {
                out.push_back({(d && d->burnt ? m.pumpBurnt : m.pump).get(), R, p});
            }
        }
        // The propane cylinders still in the cage.
        if (st) {
            for (const Cylinder& c : st->cylinders)
                if (!c.gone)
                    out.push_back({m_cylinder.get(), R, at(c.local)});
        } else {
            const glm::vec3 c = L.propaneCage, h = L.propaneHalf;
            for (int i = 0; i < L.propaneCylinders; ++i) {
                const int shelf = i / 6, slot = i % 6;
                out.push_back({m_cylinder.get(), R, at({c.x - h.x + 0.15f + float(slot) * ((2.0f * h.x - 0.3f) / 5.0f), shelf == 0 ? 0.2f : 0.95f, c.z})});
            }
        }
        if (!st || dist > 500.0f)
            continue;

        const float seed = float(si) * 3.7f;
        // Spills and pool fires.
        for (size_t pi = 0; pi < st->pools.size(); ++pi) {
            const Pool& p = st->pools[pi];
            const float r = p.radius();
            const glm::vec3 c = at(p.centre);
            // The wet sheen of the spill itself.
            out.push_back({m_smoke.get(), glm::mat3(glm::vec3(r * 2.0f, 0, 0), glm::vec3(0, 0.02f, 0), glm::vec3(0, 0, r * 2.0f)),
                           c + glm::vec3(0.0f, 0.01f, 0.0f)});
            const float h = p.flameHeight();
            if (h <= 0.0f)
                continue;
            const float ps = seed + float(pi) * 1.9f;
            const int tongues = std::clamp(int(p.area() / 1.5f), 3, 36);
            for (int i = 0; i < tongues; ++i) {
                const float k = float(i);
                const float rr = r * std::sqrt((k + 0.5f) / float(tongues));
                const float ang = k * 2.39996f + ps;
                const glm::vec3 base = c + glm::vec3(std::cos(ang) * rr, 0.0f, std::sin(ang) * rr);
                const float flick = 0.7f + 0.4f * std::sin(time * (6.0f + k * 0.9f) + k * 2.1f + ps);
                // Taller in the middle, licking low at the edges.
                const float hh = h * (1.05f - 0.6f * rr / std::max(r, 0.1f)) * flick * (0.7f + 0.5f * hash01(k + ps));
                const float w = std::clamp(r * 0.45f, 0.6f, 3.2f) * (0.7f + 0.4f * hash01(k * 1.3f + ps));
                // Flames from the baked simulations where they're loaded (as the car fires): a big
                // rolling fire in the middle of the pool, smaller ones licking out to its edge.
                const bool middle = rr < r * 0.45f;
                const fx::FireSim sim = middle ? fx::FireSim::Engine : (i % 3 == 0 ? fx::FireSim::Licks : fx::FireSim::Small);
                const float scale = hh / (2.0f * fx::fireSimWidth(sim)) * (middle ? 1.0f : 1.2f);
                // (Far off or over the effect budget, the edge's small ones fade out first: fx::effectKeep.)
                const float keep = middle || i < 3 ? 1.0f : fx::effectKeep(0.1f + 0.85f * hash01(k * 5.1f + ps), glm::length(base - viewPos));
                if (keep < 0.02f && fx::smokeColumnReady())
                    continue;
                if (fx::drawFireCard(sim, base, scale, k * 7.3f + ps * 5.0f, i % 2 == 1, glm::vec3(0.0f), 0.92f * keep, 2.2f, viewPos, time, out))
                    continue;
                const glm::mat3 mm = yawMat(time * 0.5f + k) * glm::mat3(glm::vec3(w, 0, 0), glm::vec3(0, hh, 0), glm::vec3(0, 0, w));
                out.push_back({m_flame.get(), mm, base, kFlame});
                out.push_back({m_flameCore.get(), mm * 0.7f, base, kFlameCore});
            }
            // A column of black smoke, leaning with the wind, as tall as the fire is big.
            if (fx::smokeColumnReady()) {
                fx::SmokeColumn col;
                col.base = c + glm::vec3(0.0f, h * 0.55f, 0.0f);
                col.width = std::clamp(r * 0.9f, 1.4f, 9.0f);
                col.glow = 1.0f;
                col.segments = std::clamp(int(7.5f + 1.25f * h), 9, 15);
                col.seed = ps;
                fx::drawSmokeColumn(col, viewPos, sim.weather().at(c).wind, time, out);
            }
            const int puffs = fx::smokeColumnReady() ? 0 : std::clamp(int(h * 2.0f), 8, 28);
            for (int i = 0; i < puffs; ++i) {
                const float life = 16.0f;
                const float age = std::fmod(time + float(i) * life / float(puffs) + ps, life) / life;
                const glm::vec3 pos = c + glm::vec3(age * age * 14.0f + std::sin(float(i) * 1.7f) * age * 3.0f, h * 0.8f + age * (20.0f + h * 4.0f),
                                                    age * age * 5.0f + std::cos(float(i) * 2.3f) * age * 3.0f);
                const float size = (r * 0.8f + 1.0f + age * (6.0f + h)) * (1.0f - age * 0.3f);
                const float opacity = 0.95f * (1.0f - age * age) * std::min(1.0f, age * 5.0f);
                out.push_back({m_smoke.get(), glm::mat3(size * 1.3f), pos, glm::vec4(opacity, 2, 0, 288)});
            }
            Glow g;
            g.light.position = c + glm::vec3(0.0f, h * 0.35f, 0.0f);
            // As bright as a room fully involved at most (DestructionView): any more and
            // the exposure drops and the whole forecourt goes dark around it.
            g.light.radius = 12.0f + h * 3.0f;
            g.light.color = glm::vec3(1.0f, 0.42f, 0.1f) * std::min(220.0f, 60.0f + 15.0f * h) * (0.85f + 0.15f * std::sin(time * 9.0f + ps));
            g.distance = glm::length(g.light.position - viewPos);
            glows.push_back(g);
        }
        // Relief valves: a white plume, or a roaring jet of flame once it lights.
        for (size_t ci = 0; ci < st->cylinders.size(); ++ci) {
            const Cylinder& c = st->cylinders[ci];
            if (c.gone || !c.venting)
                continue;
            const glm::vec3 valve = at(c.local + glm::vec3(0.0f, 0.47f, 0.0f));
            const float k = float(ci) + seed;
            if (c.lit) {
                const float flick = 0.75f + 0.3f * std::sin(time * 23.0f + k);
                const glm::mat3 mm(glm::vec3(0.25f, 0, 0), glm::vec3(0, 1.6f * flick, 0), glm::vec3(0, 0, 0.25f));
                out.push_back({m_flame.get(), mm, valve, kFlame});
                out.push_back({m_flameCore.get(), mm * 0.7f, valve, kFlameCore});
            } else {
                for (int i = 0; i < 4; ++i) {
                    const float age = std::fmod(time * 2.0f + float(i) * 0.25f + k, 1.0f);
                    out.push_back({m_vapour.get(), glm::mat3(0.15f + age * 0.9f), valve + glm::vec3(0.0f, age * 1.8f, 0.0f),
                                   glm::vec4(0.5f * (1.0f - age), 1, 0, 288)});
                }
            }
        }
        if (L.bulkTank && !st->bulk.gone && st->bulk.venting) {
            const glm::vec3 stack = at(L.bulkCentre + glm::vec3(0.0f, L.bulkRadius + 0.5f, 0.0f));
            if (st->bulk.lit) {
                // The torch off the relief valve: 6-10 m, roaring.
                for (int i = 0; i < 4; ++i) {
                    const float flick = 0.8f + 0.25f * std::sin(time * (17.0f + float(i) * 3.0f) + float(i));
                    const glm::mat3 mm(glm::vec3(0.9f - 0.15f * float(i), 0, 0), glm::vec3(0, (8.0f - float(i)) * flick, 0), glm::vec3(0, 0, 0.9f - 0.15f * float(i)));
                    out.push_back({m_flame.get(), mm, stack + glm::vec3(0.0f, float(i) * 0.4f, 0.0f), kFlame});
                    out.push_back({m_flameCore.get(), mm * 0.6f, stack, kFlameCore});
                }
                Glow g;
                g.light.position = stack + glm::vec3(0.0f, 4.0f, 0.0f);
                g.light.radius = 40.0f;
                g.light.color = glm::vec3(1.0f, 0.5f, 0.15f) * 180.0f;
                g.distance = glm::length(g.light.position - viewPos);
                glows.push_back(g);
            } else {
                for (int i = 0; i < 8; ++i) {
                    const float age = std::fmod(time * 0.8f + float(i) * 0.125f + seed, 1.0f);
                    out.push_back({m_vapour.get(), glm::mat3(0.4f + age * 3.0f), stack + glm::vec3(age * 2.0f, age * 7.0f, 0.0f),
                                   glm::vec4(0.6f * (1.0f - age), 1, 0, 288)});
                }
            }
        }
        // The kiosk burning: flames out of the shop window, smoke over the roof.
        if (st->kioskBurning) {
            const float x0 = L.kioskMin.x + 0.6f, x1 = L.kioskMax.x - 0.6f;
            for (int i = 0; i < 6; ++i) {
                const float x = x0 + (x1 - x0) * (float(i) + 0.5f) / 6.0f;
                const float flick = 0.7f + 0.4f * std::sin(time * (7.0f + float(i)) + float(i) * 2.0f);
                const glm::mat3 mm(glm::vec3(1.0f, 0, 0), glm::vec3(0, 0.25f, 0.9f) * (2.4f * flick), glm::vec3(0, 0, 0.6f));
                out.push_back({m_flame.get(), R * mm, at({x, 2.2f, L.kioskMax.z + 0.2f}), kFlame});
            }
            if (fx::smokeColumnReady()) {
                fx::SmokeColumn col;
                col.base = at({(x0 + x1) * 0.5f, 3.6f, L.kioskMax.z});
                col.width = 2.2f;
                col.glow = 0.6f;
                col.segments = 11;
                col.seed = seed + 2.0f;
                fx::drawSmokeColumn(col, viewPos, sim.weather().at(col.base).wind, time, out);
            }
            for (int i = 0; i < (fx::smokeColumnReady() ? 0 : 10); ++i) {
                const float age = std::fmod(time / 12.0f + float(i) * 0.1f + seed, 1.0f);
                out.push_back({m_smoke.get(), glm::mat3(1.5f + age * 6.0f), at({(x0 + x1) * 0.5f, 4.5f + age * 25.0f, L.kioskMax.z}) +
                                                                          glm::vec3(age * age * 8.0f, 0.0f, 0.0f),
                               glm::vec4(0.9f * (1.0f - age * age) * std::min(1.0f, age * 5.0f), 2, 0, 288)});
            }
        }
        if (st->ventsLit)
            for (size_t i = 0; i < L.tanks.size(); ++i) {
                const glm::vec3 top = at(L.vents + glm::vec3((float(i) - 1.0f) * 0.22f, 4.12f, 0.0f));
                const float flick = 0.7f + 0.4f * std::sin(time * 13.0f + float(i) * 2.0f);
                const glm::mat3 mm(glm::vec3(0.3f, 0, 0), glm::vec3(0, 1.2f * flick, 0), glm::vec3(0, 0, 0.3f));
                out.push_back({m_flame.get(), mm, top, kFlame});
            }
    }

    // Fireballs: an orange ball that swells, rises and rolls into a black mushroom of smoke.
    for (const Fireball& f : fs.fireballs()) {
        const float d = glm::length(f.centre - viewPos);
        if (d > 3000.0f)
            continue;
        if (f.age < f.duration) {
            const float grow = std::min(1.0f, f.age / (f.duration * 0.25f));
            const float r = f.radius * (0.35f + 0.65f * grow);
            const glm::vec3 c = f.centre + up * (f.rise() + r * 0.6f);
            const float fade = 1.0f - std::max(0.0f, (f.age - f.duration * 0.7f) / (f.duration * 0.3f));
            out.push_back({m_fireball.get(), glm::mat3(r), c, fx::fireParams(0.92f, 0.55f + 0.4f * fade, 9.0f * fade + 3.0f)});
            out.push_back({m_fireballCore.get(), glm::mat3(r * 0.72f * fade), c, fx::fireParams(0.95f, 1.0f, 14.0f * fade + 4.0f)});
            for (int i = 0; i < 8; ++i) {
                const float a = float(i) * 0.785f + f.age;
                out.push_back({m_fireball.get(), glm::mat3(r * 0.45f), c + glm::vec3(std::cos(a) * r * 0.7f, -r * 0.3f + std::sin(a * 2.0f) * r * 0.2f, std::sin(a) * r * 0.7f), fx::fireParams(0.92f, 0.55f + 0.4f * fade, 9.0f * fade + 3.0f)});
            }
            Glow g;
            g.light.position = c;
            g.light.radius = f.radius * 5.0f;
            g.light.color = glm::vec3(1.0f, 0.55f, 0.2f) * (350.0f * fade + 60.0f);
            g.distance = 0.0f; // always the brightest light in the frame
            glows.push_back(g);
        }
        // The mushroom: a rising cap and a stem of smoke, hanging for half a minute.
        const float t = std::max(0.0f, f.age - f.duration * 0.5f);
        if (t > 0.0f && t < 30.0f) {
            const float k = t / 30.0f;
            const glm::vec3 cap = f.centre + up * (f.radius * 1.2f + t * f.radius * 0.08f);
            const float opacity = 0.9f * (1.0f - k);
            for (int i = 0; i < 10; ++i) {
                const float a = float(i) * 0.628f;
                out.push_back({m_smoke.get(), glm::mat3(f.radius * (0.55f + 0.4f * k)),
                               cap + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * f.radius * (0.5f + 0.3f * k), glm::vec4(opacity, 2, 0, 288)});
            }
            for (int i = 0; i < 5; ++i)
                out.push_back({m_smoke.get(), glm::mat3(f.radius * 0.4f), f.centre + up * (f.radius * (0.25f + 0.2f * float(i))),
                               glm::vec4(opacity * 0.8f, 2, 0, 288)});
        }
    }
    // Flying cylinders and pieces of tank, trailing fire.
    for (const Flyer& f : fs.flyers()) {
        if (glm::length(f.position - viewPos) > 1500.0f)
            continue;
        out.push_back({(f.cylinder ? m_cylinder : m_fragment).get(), glm::mat3_cast(f.rotation), f.position});
        if (f.burning) {
            const glm::vec3 v = f.landed ? up : -glm::normalize(f.velocity + glm::vec3(0.0f, 1e-3f, 0.0f));
            const float len = f.landed ? 1.2f : std::min(4.0f, glm::length(f.velocity) * 0.12f);
            const glm::vec3 side = glm::normalize(glm::cross(v, std::abs(v.y) < 0.9f ? up : glm::vec3(1, 0, 0)));
            const glm::vec3 fwd = glm::cross(side, v);
            const float w = f.cylinder ? 0.35f : 0.9f;
            const glm::mat3 mm(side * w, v * len, fwd * w);
            out.push_back({m_flame.get(), mm, f.position, kFlame});
            out.push_back({m_flameCore.get(), mm * 0.6f, f.position, kFlameCore});
        }
    }
    if (lights && !glows.empty()) {
        std::sort(glows.begin(), glows.end(), [](const Glow& a, const Glow& b) { return a.distance < b.distance; });
        for (size_t i = 0; i < glows.size() && i < kMaxLights; ++i)
            if (glows[i].distance < 600.0f)
                lights->push_back(glows[i].light);
    }
}

} // namespace sandbox::fuel
