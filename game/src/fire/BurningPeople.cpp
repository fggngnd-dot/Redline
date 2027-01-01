#include "fire/BurningPeople.h"

#include "Pedestrians.h"
#include "fx/EffectBudget.h"
#include "fx/ExplosionFx.h"
#include "fx/FireFlipbooks.h"
#include "fx/SmokeColumn.h"

#include <algorithm>
#include <cmath>

using namespace redline;
using namespace redline::physics;

namespace sandbox {
namespace {
float hash01(float x) { return std::fmod(std::abs(std::sin(x * 12.9898f) * 43758.5453f), 1.0f); }
} // namespace

BurningPeopleView::BurningPeopleView()
{
    for (int k = 0; k < 4; ++k) {
        // A card standing on its foot (x -0.5..0.5, y 0..1, facing +z), in rows so a lean bends it smoothly; uv
        // across one flipbook frame (v down). (As ServiceView's car fire cards.)
        const int layer = fx::fireFlipbookLayer(fx::FireSim(k));
        if (layer < 0)
            continue;
        MeshData d;
        constexpr int kRows = 6;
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
        d.bounds.include(glm::vec3(-0.5f, 0.0f, -0.5f));
        d.bounds.include(glm::vec3(0.5f, 1.0f, 0.5f));
        for (uint32_t r = 0; r < uint32_t(kRows); ++r) {
            const uint32_t a = r * 2;
            for (uint32_t idx : {a, a + 1, a + 3, a, a + 3, a + 2, a, a + 3, a + 1, a, a + 2, a + 3})
                d.indices.push_back(idx);
        }
        m_cards[size_t(k)] = std::make_unique<Mesh>(d);
    }
}

void BurningPeopleView::draw(const PedestrianSystem& people, float blend, const glm::vec3& viewPos, float time, const glm::vec3& wind,
                             std::vector<MeshInstance>& out, std::vector<LocalLight>* lights)
{
    if (!m_cards[size_t(fx::FireSim::Small)])
        return;
    for (const auto& pp : people.people()) {
        const Pedestrian& p = *pp;
        if ((p.burning <= 0.0f && p.smoulder <= 0.0f) || p.hidden)
            continue;
        const auto& now = p.drawBones();
        const auto& before = p.drawPreviousBones();
        auto at = [&](int b) { return glm::mix(before[size_t(b)].position, now[size_t(b)].position, blend); };
        if (glm::length(at(Pelvis) - viewPos) > 160.0f)
            continue;
        const float seedS = float(p.id) * 3.17f;
        if (p.burning <= 0.0f) {
            // Flames out: thin grey wisps still rising off the char and the clothes, dying away.
            if (fx::smokeColumnReady()) {
                fx::SmokeColumn c;
                c.base = at(Chest) + glm::vec3(0.0f, 0.1f, 0.0f);
                c.width = 0.3f;
                c.thickness = 0.5f * std::pow(p.smoulder / std::max(p.smoulderFor, 1.0f), 0.7f);
                c.black = false;
                c.segments = 6;
                c.seed = seedS;
                fx::drawSmokeColumn(c, viewPos, wind, time, out);
            }
            continue;
        }
        // How big: catching (the first second), at its height, dying down over its last few seconds.
        const float grow = std::clamp(p.burning / 1.2f, 0.15f, 1.0f);
        const float fade = std::clamp(p.burnLeft / 3.5f, 0.0f, 1.0f);
        const float size = 1.5f * grow * (0.35f + 0.65f * fade); // (clothes alight: flames as tall as they are)
        if (size < 0.03f)
            continue;
        // Running: the flames stream back off them.
        glm::vec3 lean = glm::vec3(std::clamp(wind.x * 0.05f, -0.4f, 0.4f), 0.0f, std::clamp(wind.z * 0.05f, -0.4f, 0.4f));
        lean -= glm::vec3(p.velocity.x, 0.0f, p.velocity.y) * 0.12f; // (velocity: x, z on the ground)
        lean = glm::vec3(std::clamp(lean.x, -0.8f, 0.8f), 0.0f, std::clamp(lean.z, -0.8f, 0.8f));
        const float seed = float(p.id) * 3.17f;
        int n = 0;
        auto card = [&](fx::FireSim sim, const glm::vec3& foot, float scale, float phase, bool mirror, float opacity) {
            const Mesh* mesh = m_cards[size_t(sim)].get();
            const int k = n++;
            if (!mesh || scale <= 0.02f)
                return;
            const float w = fx::fireSimWidth(sim) * scale, h = 2.0f * w;
            glm::vec3 toCam = viewPos - foot;
            toCam.y = 0.0f;
            const float d = glm::length(toCam);
            if (k >= 3) {
                opacity *= fx::effectKeep(0.2f + 0.7f * hash01(seed + float(k) * 7.13f), d);
                if (opacity < 0.02f)
                    return;
            }
            const glm::vec3 face = d > 1e-3f ? toCam / d : glm::vec3(0.0f, 0.0f, 1.0f);
            const glm::vec3 right(face.z, 0.0f, -face.x);
            glm::mat3 m(right * (mirror ? -w : w), glm::vec3(0.0f, h, 0.0f), face);
            m[1] += lean * h;
            const float clock = std::fmod(time * fx::kFireFps + phase, float(fx::kFireFrames) * 1000.0f);
            out.push_back({mesh, m, foot - glm::vec3(0.0f, 0.11f * w, 0.0f), glm::vec4(opacity, clock, 1.6f, fx::kFireFlags + fx::kFireFlag)});
        };
        const float ph = 7.0f * hash01(seed) * float(fx::kFireFrames);
        const glm::vec3 chest = at(Chest), pelvis = at(Pelvis), head = at(Head);
        // The body's trunk: a rolling fire up the back and chest, licks off the arms and legs, wisps off the top.
        card(fx::FireSim::Licks, glm::mix(pelvis, chest, 0.3f), 0.55f * size, ph, false, 0.9f);
        card(fx::FireSim::Small, chest - glm::vec3(0.0f, 0.15f, 0.0f), 0.85f * size, ph + 11.3f, true, 0.9f);
        card(fx::FireSim::Small, pelvis - glm::vec3(0.0f, 0.1f, 0.0f), 0.7f * size, ph + 5.1f, false, 0.85f);
        card(fx::FireSim::Wisps, head + glm::vec3(0.0f, 0.05f, 0.0f), 0.45f * size, ph + 19.7f, true, 0.7f);
        card(fx::FireSim::Small, at(ForeArmL), 0.45f * size, ph + 23.9f, false, 0.8f);
        card(fx::FireSim::Small, at(ForeArmR), 0.45f * size, ph + 2.3f, true, 0.8f);
        card(fx::FireSim::Small, at(ShinL) + glm::vec3(0.0f, 0.15f, 0.0f), 0.5f * size, ph + 14.2f, true, 0.8f);
        card(fx::FireSim::Small, at(ShinR) + glm::vec3(0.0f, 0.15f, 0.0f), 0.5f * size, ph + 27.6f, false, 0.8f);
        // Burning clothes and hair give off a thin dark plume, lit from under by the flames.
        if (fx::smokeColumnReady()) {
            fx::SmokeColumn c;
            c.base = glm::vec3(chest.x, std::max(head.y, chest.y) + 0.25f, chest.z);
            c.width = 0.22f + 0.08f * size; // (a person: a narrow plume, not a car fire's column)
            c.thickness = 0.75f * grow * (0.4f + 0.6f * fade);
            c.glow = 0.5f;
            c.black = true;
            c.segments = 14;
            c.seed = seed;
            fx::drawSmokeColumn(c, viewPos, wind, time, out);
        }
        if (lights) {
            LocalLight l;
            const float flick = 0.85f + 0.15f * std::sin(time * 17.0f + seed) * std::sin(time * 7.3f + seed * 0.5f);
            l.position = chest + glm::vec3(0.0f, 0.3f, 0.0f);
            l.radius = 7.0f;
            l.color = glm::vec3(1.0f, 0.45f, 0.12f) * (5.0f * size * flick);
            lights->push_back(l);
        }
    }
}

} // namespace sandbox
