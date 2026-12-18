#include "power/PowerView.h"

#include "Simulation.h"
#include "power/Yard.h"

#include <redline/MeshBuilder.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>

namespace sandbox::power {

using redline::Material;
using redline::MeshBuilder;

namespace {

float hash01(float x)
{
    const float s = std::sin(x * 12.9898f) * 43758.5453f;
    return s - std::floor(s);
}
glm::mat3 yawMat(float yaw) { return glm::mat3_cast(glm::angleAxis(yaw, glm::vec3(0, 1, 0))); }

} // namespace

PowerView::PowerView()
{
    for (int k = 0; k < 3; ++k) {
        m_transformer[size_t(k)] = std::make_unique<redline::Mesh>(buildTransformer(false, k + 1));
        m_burnt[size_t(k)] = std::make_unique<redline::Mesh>(buildTransformer(true, k + 1));
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.5f, 0.0f}, {0.3f, 0.6f, 0.3f}, {1.0f, 0.42f, 0.08f}, Material::Emissive, 10, 8);
        m_flame = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.35f, 0.0f}, {0.2f, 0.38f, 0.2f}, {1.0f, 0.8f, 0.4f}, Material::Emissive, 10, 8);
        m_flameCore = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        MeshBuilder mb;
        mb.ellipsoid({0.0f, 0.0f, 0.0f}, {0.6f, 0.5f, 0.6f}, {0.09f, 0.09f, 0.1f}, Material::Plain, 12, 8);
        m_smoke = std::make_unique<redline::Mesh>(mb.data());
    }
    {
        // A spark: a short white-hot streak along +Z.
        MeshBuilder mb;
        mb.box({-0.008f, -0.008f, 0.0f}, {0.008f, 0.008f, 0.22f}, {1.0f, 0.85f, 0.55f}, Material::Emissive);
        m_spark = std::make_unique<redline::Mesh>(mb.data());
    }
}

PowerView::~PowerView() = default;

void PowerView::draw(const Simulation& sim, const glm::vec3& viewPos, float time, std::vector<redline::MeshInstance>& out)
{
    const PowerGrid& grid = sim.grid();
    const World& world = grid.world();
    const auto& stations = grid.substations();
    if (m_yards.size() < stations.size())
        m_yards.resize(stations.size());
    const YardLayout& L = yardLayout();
    for (const Substation& s : stations) {
        const glm::vec3 origin = yardToWorld(world, *s.site, glm::vec3(0.0f));
        const float dist = glm::length(origin - viewPos);
        if (dist > 900.0f)
            continue;
        YardMeshes& m = m_yards[size_t(s.index)];
        if (!m.base) {
            m.base = std::make_unique<redline::Mesh>(buildYard(world, *s.site, YardPart::Base, s.index * 7));
            m.lights = std::make_unique<redline::Mesh>(buildYard(world, *s.site, YardPart::Lights, s.index));
            m.gateClosed = std::make_unique<redline::Mesh>(buildYard(world, *s.site, YardPart::GateClosed, s.index));
            m.gateOpen = std::make_unique<redline::Mesh>(buildYard(world, *s.site, YardPart::GateOpen, s.index));
        }
        const glm::mat3 R = yardRotation(*s.site);
        out.push_back({m.base.get(), R, origin});
        out.push_back({(s.gateOpen ? m.gateOpen : m.gateClosed).get(), R, origin});
        if (!s.dark())
            out.push_back({m.lights.get(), R, origin});
        for (int k = 0; k < YardLayout::kTransformers; ++k) {
            const glm::vec3 at = origin + R * L.transformers[size_t(k)];
            const bool blown = s.transformer[size_t(k)] <= 0.0f;
            out.push_back({(blown ? m_burnt : m_transformer)[size_t(k)].get(), R, at});
            if (dist > 400.0f)
                continue;
            // Fire on a blown transformer, then smoke for a good while after.
            const float fire = s.fire[size_t(k)];
            const float seed = float(s.index * 3 + k) * 1.7f;
            if (fire > 0.0f) {
                const float burn = std::min(1.0f, fire / 15.0f);
                const int tongues = 4 + int(burn * 8.0f);
                for (int i = 0; i < tongues; ++i) {
                    const float f = float(i);
                    const float flick = 0.75f + 0.35f * std::sin(time * (9.0f + f * 1.3f) + f * 2.1f + seed);
                    const float ang = f * 2.39996f + seed;
                    const float rad = 0.3f + 1.0f * hash01(f + seed);
                    const glm::vec3 p = at + R * glm::vec3(std::cos(ang) * rad, 2.9f, std::sin(ang) * rad * 0.7f);
                    const float h = (0.9f + 1.8f * burn) * flick * (0.6f + 0.5f * hash01(f * 3.1f + seed));
                    const float w = 0.8f + 0.8f * burn;
                    const glm::mat3 sm = yawMat(time * 0.6f + f) * glm::mat3(glm::vec3(w, 0, 0), glm::vec3(0, h, 0), glm::vec3(0, 0, w));
                    out.push_back({m_flame.get(), sm, p});
                    out.push_back({m_flameCore.get(), sm * 0.8f, p});
                }
            }
            if (blown && s.dark()) {
                const float thick = fire > 0.0f ? 1.0f : 0.45f;
                for (int i = 0; i < 12; ++i) {
                    const float life = 8.0f;
                    const float age = std::fmod(time + float(i) * life / 12.0f + seed, life) / life;
                    const glm::vec3 p = at + glm::vec3(age * age * 6.0f + std::sin(float(i) * 1.7f) * age * 1.5f, 3.2f + age * 14.0f * thick,
                                                       age * age * 2.0f + std::cos(float(i) * 2.3f) * age * 1.5f);
                    const float size = (0.6f + age * 3.5f) * thick * (1.0f - age * 0.35f);
                    out.push_back({m_smoke.get(), glm::mat3(size), p});
                }
            }
        }
    }
    // Sparks: a spray from each hit for half a second.
    for (const auto& [where, when] : sim.powerSparks()) {
        const float age = float(sim.time()) - when;
        if (age < 0.0f || age > 0.5f || glm::length(where - viewPos) > 200.0f)
            continue;
        for (int i = 0; i < 14; ++i) {
            const float f = float(i) + when * 13.0f;
            const glm::vec3 dir = glm::normalize(glm::vec3(hash01(f) - 0.5f, hash01(f * 1.3f) * 0.8f + 0.2f, hash01(f * 2.1f) - 0.5f));
            const glm::vec3 p = where + dir * (age * 7.0f) + glm::vec3(0.0f, -4.9f * age * age, 0.0f);
            const glm::vec3 z = dir, x = glm::normalize(glm::cross(glm::vec3(0, 1, 0), z) + glm::vec3(1e-4f));
            const glm::vec3 y = glm::cross(z, x);
            out.push_back({m_spark.get(), glm::mat3(x, y, z * (1.0f - age * 1.6f)), p});
        }
    }
}

} // namespace sandbox::power
