// Flash floods in the game (storm damage SD4): the flood grid's ground, what the
// water does to cars (they float, drift, drown their engines, fill up) and to
// people (wading, swept off their feet, swimming), and the traffic stopping short of it.

#include "Simulation.h"

#include "Island.h"
#include "weather/LakeIce.h"
#include "roads/RoadNetwork.h"
#include "vehicles/softbody/CrashSystem.h"
#include "water/BoatHull.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyInterface.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <unordered_map>

namespace sandbox {

namespace {

JPH::Vec3 toJ(const glm::vec3& v) { return JPH::Vec3(v.x, v.y, v.z); }

float smooth(float a, float b, float x)
{
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// The sea, with any flood water lying deeper than it on top: what a swimmer or a
// boat floats in.
struct FloodWater final : water::WaterSampler {
    water::WaterSampler* sea = nullptr;
    const weather::FloodField* flood = nullptr;
    float height(glm::vec2 xz) override
    {
        float h = sea ? sea->height(xz) : kWaterLevel;
        if (flood && flood->depthAt(xz) > weather::FloodField::kShow)
            h = std::max(h, flood->levelAt(xz));
        return h;
    }
    glm::vec3 velocity(glm::vec2 xz) override
    {
        if (flood && flood->depthAt(xz) > weather::FloodField::kShow) {
            const glm::vec2 v = flood->flowAt(xz);
            return {v.x, 0.0f, v.y};
        }
        return sea ? sea->velocity(xz) : glm::vec3(0.0f);
    }
};

struct CarBox {
    glm::vec3 lo{-0.9f, 0.2f, -2.2f}, hi{0.9f, 1.45f, 2.2f};
};

} // namespace

void Simulation::stepFloods()
{
    if (!m_floods) {
        m_floods = std::make_unique<weather::FloodField>();
        m_floodBlocks.clear();
    }
    weather::FloodField& F = *m_floods;
    if (!F.ground) {
        F.ground = [this](glm::vec2 p) {
            weather::FloodGround g;
            const World& W = *m_world;
            const float terrain = W.groundHeight(p);
            const roads::RoadNetwork& roads = W.roads();
            const bool dry = roads.dryBelowSea(p);
            // The block this is in (sidewalk and lots stand a kerb above the street).
            const int bx = W.blockX(p.x), bz = W.blockZ(p.y);
            const uint64_t key = (uint64_t(uint32_t(bx)) << 32) | uint32_t(bz);
            auto it = m_floodBlocks.find(key);
            if (it == m_floodBlocks.end()) {
                if (m_floodBlocks.size() > 4096)
                    m_floodBlocks.clear();
                glm::vec4 r(1e9f, 1e9f, -1e9f, -1e9f);
                if (W.blockKind(bx, bz) == BlockKind::Urban) {
                    const BlockPlan plan = W.planBlock(bx, bz);
                    r = glm::vec4(plan.x0, plan.z0, plan.x1, plan.z1);
                }
                it = m_floodBlocks.emplace(key, r).first;
            }
            const glm::vec4& r = it->second;
            const bool inBlock = p.x > r.x && p.x < r.z && p.y > r.y && p.y < r.w;
            // What is really there: the collision, looked at from a few metres over the street
            // (under a viaduct's deck, not on it). Over a trench a street crosses on a slab:
            // look again under the slab, so the water can run along the trench beneath it.
            const float top = std::max(terrain, 0.0f) + 3.0f;
            redline::physics::RayHit hit = m_physics->castRay({p.x, top, p.y}, {p.x, terrain - 40.0f, p.y}, true);
            if (hit.hit && (dry || roads.trenchNear(p, 20.0f))) {
                const redline::physics::RayHit under = m_physics->castRay({p.x, hit.point.y - 0.8f, p.y}, {p.x, terrain - 40.0f, p.y}, true);
                if (under.hit && under.point.y < hit.point.y - 3.0f)
                    hit = under;
            }
            if (hit.hit)
                g.height = hit.point.y;
            else if (dry)
                g.height = terrain; // a trench's floor (the height grid's, close enough until the collision comes)
            else // the city streets are at 0 (the height grid smears the trench's cut a cell or two wide)
                g.height = (W.blockKind(bx, bz) == BlockKind::Urban ? std::max(terrain, 0.0f) : terrain) + (inBlock ? W.settings().kerbHeight : 0.0f);
            // The lake, the harbour, a river or a tarn: water that holds its own level
            // (not a trench's floor, dug below the lake's level but dry behind its walls).
            // Ice on it (or floes, a dock float) is still the water underneath: what the
            // ray hit floats within a metre of the level over a bed below it.
            const auto onWater = [&](float level) { return g.height < level || (terrain < level - 0.05f && g.height < level + 1.0f); };
            float inland = 0.0f;
            if (W.island().inlandWater(p, &inland) && onWater(inland)) {
                g.kind = weather::FloodBed::Lake;
                g.level = inland;
                return g;
            }
            if (!dry && (g.height < kWaterLevel - 0.05f || (hit.hit && onWater(kWaterLevel))) && !roads.trenchNear(p, 60.0f)) {
                g.kind = weather::FloodBed::Lake;
                g.level = kWaterLevel;
                return g;
            }
            if (g.height < -1.5f && (dry || roads.trenchNear(p, 30.0f)))
                g.kind = weather::FloodBed::Trench;
            else if (inBlock)
                g.kind = weather::FloodBed::Paved;
            else if (roads.inStreetStrip(p) || roads.onCorridor(p, 0.0f))
                g.kind = weather::FloodBed::Street;
            else if (W.blockKind(bx, bz) == BlockKind::Urban)
                g.kind = weather::FloodBed::Paved;
            else
                g.kind = weather::FloodBed::Ground;
            g.rough = !hit.hit; // terrain and the road plan only, for now
            return g;
        };
        F.pumpsPowered = [this](glm::vec2 p) { return !m_grid || m_grid->powered(p); };
        // SD5: rivers backing up behind the spring ice jams (seasons S9's LakeIce):
        // the water stands up to ~2.5 m higher just upstream of a jam's toe.
        // In the city the river runs between dredged, walled banks (and the harbour
        // locks hold it), so a jam only lifts it a little there; out in the country
        // it spills over its natural banks into the fields and roads.
        const auto walled = [this](glm::vec2 p) {
            // How built-up the river's banks are round the jam (the water and the
            // parks along it read as open country, so look out to ~400 m).
            float u = 0.0f;
            for (int k = 0; k < 16; ++k) {
                const float a = 0.3927f * float(k), r = k % 2 ? 400.0f : 200.0f;
                u = std::max(u, m_weather->urbanAt(p + r * glm::vec2(std::cos(a), std::sin(a))));
            }
            return 1.0f - 0.85f * u;
        };
        F.lakeRise = [this, walled](glm::vec2 p) {
            glm::vec2 toe(0.0f);
            const float r = m_ice ? m_ice->jamRise(p, &toe) : 0.0f;
            if (r <= 0.0f)
                return 0.0f;
            // Only the river itself: the lake and the sea it runs into keep their level.
            const RiverInfo river = m_world->island().river(p);
            if (!(river.distance < river.halfWidth + 2.0f))
                return 0.0f;
            // Past the shoreline the river's course runs on out under the lake: there
            // it's the lake, and the backwater falls away to its level over ~20 m.
            const float shore = m_world->island().shoreDistance(p);
            return r * walled(toe) * std::clamp((shore + 20.0f) / 20.0f, 0.0f, 1.0f);
        };
        F.lakeRiseNear = [this, walled](glm::vec2 p, float radius) {
            float best = 0.0f;
            if (m_ice)
                for (const weather::LakeIce::Jam& j : m_ice->jams())
                    if (glm::length(j.pos - p) < radius + 500.0f) // a jam backs the river up ~400 m upstream
                        best = std::max(best, std::min(2.5f, 0.6f * j.pile) * walled(j.pos));
            return best;
        };
    }
    const glm::vec3 focus3 = m_playerCar ? m_playerCar->current.position : m_player->feet();
    F.enabled = stormDamageEnabled;
    F.step(kStep, *m_weather, {focus3.x, focus3.z});

    // The mess it leaves (SD4 aftermath): lids the sewers threw off, water standing in the
    // trenches and low streets once the rain's done. Crews pump it out while they're on the
    // job (and the last of it when they finish).
    if (m_storm) {
        m_floodMessIn -= kStep;
        if (F.active() && m_floodMessIn <= 0.0f) {
            m_floodMessIn = 2.0f;
            for (const weather::FloodGeyser& g : F.geysers())
                if (g.strength > 0.4f) // strong enough to have thrown the lid
                    m_storm->reportMess(weather::StormDamage::Mess::Kind::ManholeOpen, {g.at.x, F.levelAt(g.at) - F.depthAt(g.at), g.at.y}, g.key);
            if (F.rainUsed() < 3.0f) {
                glm::vec2 at(0.0f);
                const float d = F.deepest(&at);
                const glm::ivec2 c((at - F.origin()) / weather::FloodField::kCell);
                const weather::FloodBed k = F.kind(std::clamp(c.x, 0, weather::FloodField::kN - 1), std::clamp(c.y, 0, weather::FloodField::kN - 1));
                if (d > 0.3f && (k == weather::FloodBed::Street || k == weather::FloodBed::Trench))
                    m_storm->reportMess(weather::StormDamage::Mess::Kind::Floodwater, {at.x, F.levelAt(at) - d, at.y});
            }
            // Water that's gone by itself.
            for (const weather::StormDamage::Mess& m : std::vector<weather::StormDamage::Mess>(m_storm->messes()))
                if (m.kind == weather::StormDamage::Mess::Kind::Floodwater && F.covers({m.at.x, m.at.z}) && F.depthAt({m.at.x, m.at.z}) < 0.04f &&
                    !m_storm->crewedJobFor(m.id))
                    m_storm->resolveMess(m.id);
        }
        for (const weather::StormJob& j : m_storm->jobs())
            if (j.kind == weather::StormJob::Kind::PumpOut) {
                if (j.crewed)
                    F.setPump(j.target, {j.at.x, j.at.z}, 45.0f, 1.5f); // two trailer pumps, ~12,000 gpm each
                else if (F.pumping(j.target))
                    F.removePump(j.target);
            }
        for (const weather::StormDamage::Mess& m : m_storm->takeClearedMesses())
            if (m.kind == weather::StormDamage::Mess::Kind::Floodwater) {
                F.removePump(m.id);
                F.setPump(m.id, {m.at.x, m.at.z}, 70.0f, 6.0f, 90.0f); // the last of it, hoses everywhere
            }
    }

    // The swimmer (and boats) float in the flood where it is deeper than the sea.
    if (F.active()) {
        if (!m_floodWater)
            m_floodWater = std::make_unique<FloodWater>();
        auto* fw = static_cast<FloodWater*>(m_floodWater.get());
        fw->sea = m_sea.get();
        fw->flood = &F;
        m_player->water = fw;
        const glm::vec3 f = m_player->feet();
        if (F.depthAt({f.x, f.z}) > weather::FloodField::kShow)
            m_player->swimBottom = std::max(m_player->swimBottom, F.levelAt({f.x, f.z}) - F.depthAt({f.x, f.z}));
    }
    if (!F.active()) {
        m_carFlooded.clear();
        // Engines that drowned stay dead after the water's gone.
        for (const auto& car : m_cars->cars())
            if (car->vehicle && !m_hydrolocked.empty() && m_hydrolocked.count(car->id))
                car->vehicle->setEnginePower(0.0f);
        return;
    }

    // People in it: wading slows you (knee deep about a third, waist deep to a crawl);
    // fast water knocks you down (depth x speed past ~0.6 m2/s takes an adult's feet).
    {
        const glm::vec3 f = m_player->feet();
        const float d = F.depthAt({f.x, f.z});
        if (d > 0.08f && m_player->state() == Player::State::OnFoot) {
            Player::BodyMods& mods = m_player->body;
            mods.speed *= 1.0f - 0.75f * smooth(0.08f, 1.0f, d);
            if (d > 0.35f)
                mods.canSprint = false;
            if (d > 0.6f)
                mods.canJump = false;
            const glm::vec2 v = F.flowAt({f.x, f.z});
            const float hv = d * glm::length(v);
            static float sweptFor = 0.0f;
            sweptFor = hv > 0.6f ? sweptFor + kStep : 0.0f;
            if (sweptFor > 0.8f) {
                sweptFor = 0.0f;
                const glm::vec2 dir = glm::normalize(v);
                m_player->knockDown(glm::vec3(dir.x, 0.15f, dir.y) * (2.0f + 2.0f * hv));
            }
        }
    }

    // Cars: buoyancy at the four corners, the current dragging the hull, water into
    // the cabin, and an engine that breathes water drowns (hydrolock, for good).
    static std::unordered_map<int, CarBox> boxes;
    JPH::BodyInterface& bi = m_physics->bodies();
    for (const auto& car : m_cars->cars()) {
        if (!car->vehicle)
            continue;
        if (!m_hydrolocked.empty() && m_hydrolocked.count(car->id)) {
            car->vehicle->setEnginePower(0.0f);
            if (car->crash)
                car->crash->seized = true;
        }
        const glm::vec3 pos = car->current.position;
        if (!F.covers({pos.x, pos.z}))
            continue;
        if (F.depthAt({pos.x, pos.z}) < 0.08f && m_carFlooded.find(car->id) == m_carFlooded.end())
            continue;
        auto bit = boxes.find(car->model);
        if (bit == boxes.end()) {
            CarBox b;
            const auto& hull = car->vehicle->settings().hullPoints;
            if (!hull.empty()) {
                b.lo = glm::vec3(1e9f), b.hi = glm::vec3(-1e9f);
                for (const glm::vec3& h : hull)
                    b.lo = glm::min(b.lo, h), b.hi = glm::max(b.hi, h);
            }
            bit = boxes.emplace(car->model, b).first;
        }
        const CarBox& box = bit->second;
        const glm::quat rot = car->current.rotation;
        const glm::vec3 size = box.hi - box.lo;
        float& cabin = m_carFlooded[car->id];
        float wetSum = 0.0f;
        const float corner = size.x * size.z * 0.25f * 0.8f; // footprint per corner (a car isn't a box)
        const float mass = car->vehicle->settings().mass;
        const float bodyH = std::max(size.y - std::max(box.lo.y, 0.0f), 0.6f);
        for (int c = 0; c < 4; ++c) {
            const glm::vec3 local((c & 1) ? box.hi.x * 0.8f : box.lo.x * 0.8f, box.lo.y, (c & 2) ? box.hi.z * 0.75f : box.lo.z * 0.75f);
            const glm::vec3 w = pos + rot * local;
            const float level = F.levelAt({w.x, w.z});
            const float under = level - w.y; // how deep the floor pan is under the water
            if (under <= 0.0f)
                continue;
            const float sub = std::min(under, bodyH);
            wetSum += sub;
            // Air in the body keeps it up until the cabin fills; then only the metal, glass and
            // tyres displace anything (a few percent of the outline).
            const float air = 1.0f - 0.94f * cabin;
            const float lift = 1000.0f * 9.81f * corner * sub * air;
            bi.AddForce(car->vehicle->body(), JPH::Vec3(0.0f, std::min(lift, mass * 9.81f * 0.6f), 0.0f), toJ(w));
        }
        const float wet = wetSum * 0.25f;
        if (wet <= 0.0f) {
            cabin = std::max(0.0f, cabin - kStep / 600.0f); // drains out (slowly) back on dry ground
            if (cabin <= 0.0f)
                m_carFlooded.erase(car->id);
            continue;
        }
        // Water in through the door seals once it's over the sills.
        // (A car afloat fills in a minute or three, settles, and sinks nose first.)
        // Water finds the door seals, vents and the holes in the floor pan as soon as
        // the floor is under: most cars are full and going down in one to two minutes.
        const float sill = 0.1f;
        if (wet > sill)
            cabin = std::min(1.0f, cabin + kStep * (0.006f + (wet - sill) / 22.0f));
        // Drag: the hull against the water moving past it (both ways: the current pushes
        // a floating car, and driving in fast throws up a bow wave that stops you hard).
        const glm::vec3 v3 = car->vehicle->state().velocity;
        const glm::vec2 flow = F.flowAt({pos.x, pos.z});
        const glm::vec2 rel = flow - glm::vec2(v3.x, v3.z);
        const float rs = glm::length(rel);
        if (rs > 0.01f) {
            const glm::vec3 fwd = rot * glm::vec3(0, 0, 1);
            const glm::vec2 f2 = glm::normalize(glm::vec2(fwd.x, fwd.z) + glm::vec2(1e-6f, 0.0f));
            const float along = std::abs(glm::dot(rel / rs, f2));
            const float area = glm::mix(size.z, size.x, along) * std::min(wet, bodyH);
            const glm::vec2 drag = 0.5f * 1000.0f * 1.05f * area * rs * rel;
            const float cap = mass * 12.0f; // never more than stops it in a step or two
            const float dl = glm::length(drag);
            const glm::vec2 df = dl > cap ? drag * (cap / dl) : drag;
            bi.AddForce(car->vehicle->body(), JPH::Vec3(df.x, 0.0f, df.y), toJ(pos + glm::vec3(0.0f, 0.4f, 0.0f)));
        }
        // The air intake sits ~0.5-0.7 m up behind the grille: water there with the
        // engine turning and it's done.
        if (car->driven && car->vehicle->enginePower() > 0.0f) {
            const glm::vec3 nose = pos + rot * glm::vec3(0.0f, box.lo.y, box.hi.z * 0.7f);
            const float atNose = F.levelAt({nose.x, nose.z}) - nose.y; // over the bottom of the body at the grille
            const float intake = 0.45f; // the intake's mouth, ~0.45 m over the body's underside (higher on trucks: their bodies sit higher)
            const float speed = glm::length(glm::vec2(v3.x, v3.z));
            // A bow wave at speed lifts the water at the grille.
            const float bow = std::min(0.35f, speed * speed * 0.012f);
            if (atNose + bow > intake) {
                // Hydrolock: water doesn't compress, the rods bend. Dead for good (the crash
                // model's own engine state says so too, so nothing brings it back).
                car->vehicle->setEnginePower(0.0f);
                if (car->crash)
                    car->crash->seized = true;
                m_hydrolocked.insert(car->id);
                m_drownedEngines.push_back(car->id);
            }
        }
    }
}

} // namespace sandbox
