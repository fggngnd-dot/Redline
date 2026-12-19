#include "nuclear/NuclearView.h"

#include "Simulation.h"
#include "nuclear/Plant.h"
#include "nuclear/Reactor.h"
#include "WorldMeshes.h"
#include "destruction/HeroModels.h"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <redline/MeshBuilder.h>

namespace sandbox::nuclear {

using redline::Material;
using redline::MeshBuilder;
using redline::MeshInstance;

namespace {

float hash01(float x)
{
    const float s = std::sin(x * 12.9898f) * 43758.5453f;
    return s - std::floor(s);
}

std::unique_ptr<redline::Mesh> puff(const glm::vec3& colour, Material m, int seg = 12, int rings = 8)
{
    MeshBuilder mb;
    mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.5f, 0.42f, 0.5f}, colour, m, seg, rings);
    return std::make_unique<redline::Mesh>(mb.data());
}

} // namespace

NuclearView::NuclearView()
{
    m_steam = puff({0.9f, 0.91f, 0.93f}, Material::Plain);      // condensed water: bright white
    m_smokeGrey = puff({0.52f, 0.5f, 0.48f}, Material::Plain);  // concrete dust and steam
    m_flash = puff({1.0f, 0.9f, 0.7f}, Material::Emissive, 16, 10);
    m_beacon = puff({1.0f, 0.05f, 0.02f}, Material::Emissive, 8, 6);
}

NuclearView::~NuclearView() = default;

void NuclearView::clear()
{
    m_towers = 1.0f;
}

void NuclearView::draw(const Simulation& sim, const glm::vec3& viewPos, float time, float dt, std::vector<MeshInstance>& out,
                       std::vector<redline::LocalLight>* lights)
{
    if (!sim.hasReactor())
        return;
    const Reactor& r = sim.reactor();
    const PlantLayout& p = r.plant();
    if (!p.valid)
        return;
    const glm::vec3 site(p.centre.x, p.ground, p.centre.y);
    const float dist = glm::length(site - viewPos);
    const bool blown = r.buildingBlown();
    // Units 1 and 2 trip with the grid (the same loss of offsite power): the
    // plumes thin out over a few minutes as the towers' water cools.
    const bool unitsUp = int(r.phase()) < int(Phase::OffsitePowerLost);
    // (Reactor seconds, so a skip ahead or a load lands on the right look.)
    m_towers = unitsUp ? std::min(1.0f, m_towers + dt / 120.0f) : std::clamp(1.0f - r.sinceStart() / 900.0f, 0.0f, std::max(m_towers, 0.0f));
    if (dist > 12000.0f)
        return;

    const int state = blown ? 1 : 0;
    if (!m_unit0[state])
        m_unit0[state] = std::make_unique<redline::Mesh>(buildUnit0(p, state));
    if (dist < 4000.0f)
        out.push_back({m_unit0[state].get(), glm::mat3(1.0f), glm::vec3(0.0f)});

    const glm::vec3 up{0.0f, 1.0f, 0.0f};
    glm::vec3 wind = r.windNow();
    wind.y = 0.0f;
    const float windSpeed = glm::length(wind);
    const glm::vec3 drift = windSpeed > 0.1f ? wind / windSpeed : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 side = glm::cross(up, drift);
    const float lean = std::clamp(windSpeed / 6.0f, 0.2f, 2.0f);

    // Cooling towers: a fat white column rolling out of the throat, bending
    // downwind and breaking up into cloud a few hundred metres off.
    if (m_towers > 0.01f)
        for (int t = 0; t < 2; ++t) {
            if (lotRemoved(destruction::kHeroIdBase | uint64_t(1 + t)))
                continue; // that tower has been brought down
            const glm::vec3 top = towerTop(p, t);
            const int puffs = dist < 3000.0f ? 26 : 14;
            for (int i = 0; i < puffs; ++i) {
                const float life = 70.0f;
                const float age = std::fmod(time + float(i) * life / float(puffs) + float(t) * 13.0f, life) / life;
                const float k = float(i) + float(t) * 31.0f;
                const glm::vec3 pos = top + up * (age * 140.0f * (1.0f - 0.35f * age) + 6.0f) + drift * (age * age * 420.0f * lean) +
                                      side * ((hash01(k) - 0.5f) * 30.0f * age);
                const float size = (p.towerTopR * 1.7f + age * 140.0f) * (0.85f + 0.3f * hash01(k * 1.7f));
                const float opacity = m_towers * 0.85f * (1.0f - age) * (1.0f - age) * std::min(1.0f, age * 8.0f + 0.4f);
                if (opacity > 0.02f)
                    out.push_back({m_steam.get(), glm::mat3(size), pos, glm::vec4(opacity, 0, 0, 288)});
            }
        }

    const glm::vec3 unit0(p.unit0.x, p.ground, p.unit0.y);
    // The hydrogen explosion (Fukushima Unit 1, 12 March 2011): a flash low
    // on the building, a grey-white cloud punching up ~100 m and spreading,
    // concrete raining back down, the whole thing drifting off in a minute.
    const float since = blown ? r.sinceBlast() : 1e9f;
    if (since >= 0.0f && since < 90.0f) {
        if (since < 0.6f) {
            const float f = 1.0f - since / 0.6f;
            out.push_back({m_flash.get(), glm::mat3(30.0f + 40.0f * since), unit0 + up * (p.unit0H * 0.8f)});
            if (lights)
                lights->push_back({unit0 + up * 20.0f, 300.0f, glm::vec3(1.0f, 0.85f, 0.6f) * (400.0f * f)});
        }
        const float grow = 1.0f - std::exp(-since / 2.5f);
        const float fade = 1.0f - std::clamp((since - 25.0f) / 65.0f, 0.0f, 1.0f);
        for (int i = 0; i < 28; ++i) {
            const float k = float(i);
            const float a = k * 2.39996f;
            const float h = hash01(k * 3.1f);
            const float rise = (20.0f + 110.0f * h) * grow;
            const float spread = (10.0f + 45.0f * hash01(k * 1.3f)) * grow * (1.0f + since / 60.0f);
            const glm::vec3 pos = unit0 + up * (p.unit0H + rise) + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * spread +
                                  drift * (since * std::max(windSpeed, 1.0f) * 0.8f);
            const float size = (14.0f + 30.0f * grow + since * 0.6f) * (0.7f + 0.6f * hash01(k * 7.0f));
            out.push_back({(i % 3 == 0 ? m_steam : m_smokeGrey).get(), glm::mat3(size), pos, glm::vec4(0.9f * fade, 0, 0, 288)});
        }
    }

    // Out of the wreck while the core is uncovered or melting: steam and grey
    // smoke, thicker the more is leaving (the release rate), leaning downwind.
    const float release = std::clamp(r.releaseRate() / 2.5e10f, 0.0f, 1.0f);
    const bool boiling = int(r.phase()) >= int(Phase::StationBlackout);
    if (blown || (boiling && release > 0.0f)) {
        const float amount = blown ? std::max(0.25f, release) * (r.phase() == Phase::Stabilised ? 0.5f : 1.0f) : release * 0.3f;
        const int puffs = std::clamp(int(10.0f + 30.0f * amount), 10, 40);
        const glm::vec3 vent = unit0 + up * (blown ? p.unit0H * 0.8f : p.unit0H + p.unit0DomeRise);
        for (int i = 0; i < puffs; ++i) {
            const float life = 40.0f;
            const float k = float(i);
            const float age = std::fmod(time + k * life / float(puffs), life) / life;
            // Each puff gets its own wander (a cycle number in the hash, so it
            // changes every time the puff is reused) so the column billows
            // instead of reading as a row of balls.
            const float cycle = std::floor((time + k * life / float(puffs)) / life);
            const float w0 = hash01(k * 1.31f + cycle * 7.7f) - 0.5f, w1 = hash01(k * 2.71f + cycle * 3.3f) - 0.5f;
            const float boil = std::sin(time * 0.6f + k * 1.7f);
            const glm::vec3 pos = vent + up * (age * (30.0f + 50.0f * amount) + w1 * 8.0f * age + boil * 2.0f * age) +
                                  drift * (age * age * 260.0f * lean + w0 * 20.0f * age) + side * (w0 * 30.0f * age + w1 * 6.0f);
            const float size = (4.0f + age * (25.0f + 40.0f * amount)) * (0.6f + 0.8f * hash01(k * 2.3f + cycle));
            const float opacity = (0.35f + 0.5f * amount) * (1.0f - age) * std::min(1.0f, age * 6.0f + 0.2f);
            out.push_back({(i % 2 ? m_steam : m_smokeGrey).get(), glm::mat3(size), pos, glm::vec4(opacity, 0, 0, 288)});
        }
    }

    // Aircraft warning lights: red, blinking once a second, on each tower's
    // rim and the top of the vent stack (on battery: they stay on in a blackout).
    const bool on = std::fmod(time, 1.5f) < 0.75f;
    if (on) {
        auto beacon = [&](const glm::vec3& at) {
            const float d = glm::length(at - viewPos);
            const float s = std::max(1.2f, d * 0.0018f); // stays a visible dot far away
            out.push_back({m_beacon.get(), glm::mat3(s), at});
            if (lights && d < 600.0f)
                lights->push_back({at, 30.0f, glm::vec3(1.0f, 0.05f, 0.02f) * 40.0f});
        };
        for (int t = 0; t < 2; ++t) {
            if (lotRemoved(destruction::kHeroIdBase | uint64_t(1 + t)))
                continue;
            const glm::vec3 top = towerTop(p, t);
            for (int k = 0; k < 4; ++k) {
                const float a = float(k) * 1.5708f + 0.4f;
                beacon(top + glm::vec3(std::cos(a) * p.towerTopR, 1.0f, std::sin(a) * p.towerTopR));
            }
        }
        if (!lotRemoved(destruction::kHeroIdBase | 3u))
            beacon({p.stack.x, p.ground + p.stackH + 1.0f, p.stack.y});
    }
}

} // namespace sandbox::nuclear
