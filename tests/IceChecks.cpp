// Headless checks of the ice on Kaskaw's water (winter S5: weather/LakeIce,
// weather/IceMesh, and the sim's ice: collision, loads, falling through).
//
//   * the physics of one patch of water: ice thickens by Stefan's law with the
//     snow's blanket in the way (and about as fast as Lebedev's field formula),
//     heavy snow floods thin ice into white snow ice, calm water skins over
//     where wind-stirred water only makes pancakes, the salt sea needs it
//     colder, a thaw melts and rots it;
//   * what it holds (Gold's P = A h^2): a person on 5 cm, not on 2; a car on
//     20 cm, not on 8;
//   * a whole little lake: the sheltered cove freezes first and thickest, the
//     open middle stays open; a January has ice, a July none; holes freeze over;
//   * the waves die under the ice; boats push through thin ice, not thick;
//   * the mesh: a top with ragged edges, broken edges down past the waterline,
//     a hole cut where the ice was broken;
//   * grip: bare lake ice is slicker than a glazed road, snow on it bites;
//   * in the game: Teo walks out onto thick ice and stays up; on thin ice it
//     cracks and gives way and he's in the freezing water; he can haul himself
//     out of a hole onto good ice; a car drives on 35 cm and goes through 6 cm.
//
// Run RedlineIceChecks; non-zero exit if any check failed.

#include "Simulation.h"
#include "World.h"
#include "water/WaterSystem.h"
#include <redline/physics/Humanoid.h>
#include "weather/IceMesh.h"
#include "weather/LakeIce.h"
#include "weather/RoadGrip.h"
#include "weather/WeatherSystem.h"

#include <glm/glm.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

using namespace sandbox;
using namespace sandbox::weather;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.4f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

// Grows a patch of calm fresh water's ice for `days` at a steady air temperature.
LakeIce::CellState grow(float air, float days, float snow = 0.0f, float wind = 3.0f, float h0 = 0.0f, float snowRate = 0.0f)
{
    LakeIce::CellState c;
    c.tw = 0.0f;
    c.h = h0;
    c.snow = snow;
    c.depth = 2.0f;
    c.open = 0.0f;
    c.fast = true;
    for (int i = 0; i < int(days * 24.0f); ++i)
        LakeIce::physics(c, 3600.0f, air, wind, snowRate, 0.0f);
    return c;
}

// A 4 km map: a round lake 1.4 km across in the middle, with a narrow cove
// running off its north side (sheltered: land all round but the mouth).
IceGeography littleLake()
{
    IceGeography g;
    g.origin = glm::vec2(-2000.0f);
    g.size = 4000.0f;
    g.stillLevel = -1.0f;
    g.shoreDistance = [](glm::vec2 p) {
        const float lake = glm::length(p) - 700.0f;
        // The cove: a channel 120 m wide from the lake north to y -1300.
        const float coveX = std::abs(p.x) - 60.0f;
        const float coveY = std::max(-1300.0f - p.y, p.y + 650.0f);
        const float cove = std::max(coveX, coveY);
        return std::min(lake, cove);
    };
    g.inLake = [](glm::vec2) { return true; };
    g.inRiver = [](glm::vec2) { return false; };
    g.floor = [](glm::vec2 p) { return glm::length(p) < 700.0f ? -15.0f : -3.0f; };
    return g;
}

// The little lake with a river 70 m wide running into it from the south.
IceGeography riverLake()
{
    IceGeography g = littleLake();
    g.inRiver = [](glm::vec2 p) { return std::abs(p.x) < 35.0f && p.y > 690.0f && p.y < 1900.0f; };
    return g;
}

} // namespace

int main()
{
    std::printf("Ice on a patch of calm water\n");
    {
        // Stefan with the air's film: h^2/(2k) + h/H = (Tf - Ta) t / (rho L), H = 8 + 3.2 u.
        const float dT = 10.0f, t = 7.0f * 86400.0f, H = 8.0f + 3.2f * 3.0f, k = 2.24f;
        const float rhs = dT * t / (917.0f * 334000.0f);
        const float stefan = (-1.0f / H + std::sqrt(1.0f / (H * H) + 2.0f * rhs / k)) * k;
        const LakeIce::CellState week = grow(-10.0f, 7.0f);
        check(std::abs(week.h - stefan) < 0.12f * stefan, "a week at -10 C grows what Stefan's law says (m)", week.h);
        const float lebedev = 0.0133f * std::pow(70.0f, 0.58f); // m, 70 freezing degree-days
        check(week.h > 0.6f * lebedev && week.h < 1.6f * lebedev, "and roughly Lebedev's field formula (1.33 FDD^0.58 cm)", week.h / lebedev);
        check(week.white < 0.01f, "ice grown from below is clear (black ice)", week.white);
        // 5 cm of snow on 25 cm of ice (light enough not to flood it).
        const LakeIce::CellState blanket = grow(-10.0f, 7.0f, 0.0f, 3.0f, 0.25f, 0.0f);
        const LakeIce::CellState snowy = [] {
            LakeIce::CellState c = grow(-10.0f, 0.0f, 0.0f, 3.0f, 0.25f);
            c.snow = 0.05f;
            for (int i = 0; i < 7 * 24; ++i)
                LakeIce::physics(c, 3600.0f, -10.0f, 3.0f, 0.0f, 0.0f);
            return c;
        }();
        check(snowy.h - 0.25f < 0.65f * (blanket.h - 0.25f), "5 cm of snow on it slows the growth (insulation)",
              (snowy.h - 0.25f) / (blanket.h - 0.25f));
        // 25 cm of snow on 4 cm of ice: it floods and freezes into white snow ice.
        LakeIce::CellState flood = grow(-8.0f, 0.0f, 0.0f, 3.0f, 0.04f);
        flood.snow = 0.25f;
        LakeIce::physics(flood, 3600.0f, -8.0f, 3.0f, 0.0f, 0.0f);
        check(flood.white > 0.3f && flood.h > 0.06f, "heavy snow floods thin ice into white snow ice", flood.white);

        // Fresh water cooling from 6 C: calm and sheltered skins over within days; open and windy makes pancakes.
        LakeIce::CellState calm, rough;
        calm.tw = rough.tw = 6.0f;
        calm.depth = rough.depth = 12.0f;
        calm.open = 0.05f;
        rough.open = 0.9f;
        for (int i = 0; i < 12 * 24; ++i) {
            LakeIce::physics(calm, 3600.0f, -8.0f, 2.0f, 0.0f, 0.0f);
            LakeIce::physics(rough, 3600.0f, -8.0f, 10.0f, 0.0f, 0.0f);
        }
        check(calm.h > 0.01f, "calm sheltered 12 m water at 6 C is frozen over within 12 days at -8 C (m)", calm.h);
        check(rough.h < 0.004f, "open water in a 10 m/s wind doesn't make a sheet", rough.h);
        LakeIce::CellState salt;
        salt.tw = 4.0f;
        salt.depth = 8.0f;
        salt.fresh = false;
        salt.tf = -1.8f;
        salt.basal = 22.0f;
        LakeIce::CellState fresh = salt;
        fresh.fresh = true;
        fresh.tf = 0.0f;
        fresh.basal = 2.0f;
        for (int i = 0; i < 5 * 24; ++i) {
            LakeIce::physics(salt, 3600.0f, -3.0f, 3.0f, 0.0f, 0.0f);
            LakeIce::physics(fresh, 3600.0f, -3.0f, 3.0f, 0.0f, 0.0f);
        }
        check(fresh.h > salt.h + 0.005f, "the salt sea freezes later than fresh water at -3 C", fresh.h - salt.h);
        // A spring thaw: +6 C and March sun.
        LakeIce::CellState spring = grow(-10.0f, 0.0f, 0.0f, 3.0f, 0.25f);
        for (int i = 0; i < 10 * 24; ++i)
            LakeIce::physics(spring, 3600.0f, 6.0f, 4.0f, 0.0f, LakeIce::sunOnWater(75.0f));
        check(spring.h < 0.12f, "ten days of a +6 C March thaw melt 25 cm down past half (m)", spring.h);
        check(spring.rot > 0.5f || spring.h == 0.0f, "and it's rotten (candled) long before it's gone", spring.rot);
        check(LakeIce::sunOnWater(172.0f) > 3.0f * LakeIce::sunOnWater(355.0f), "June's sun is several times December's",
              LakeIce::sunOnWater(172.0f) / LakeIce::sunOnWater(355.0f));
    }

    std::printf("What it holds\n");
    {
        IceHere ice;
        ice.thickness = 0.05f;
        check(ice.capacity() > 150.0f, "5 cm of clear ice holds a person (kg)", ice.capacity());
        ice.thickness = 0.02f;
        check(ice.capacity() < 80.0f, "2 cm doesn't (kg)", ice.capacity());
        ice.thickness = 0.2f;
        check(ice.capacity() > 2500.0f, "20 cm holds a car (kg)", ice.capacity());
        ice.thickness = 0.08f;
        check(ice.capacity() < 1400.0f, "8 cm doesn't (kg)", ice.capacity());
        IceHere rotten = ice;
        rotten.thickness = 0.2f;
        rotten.rot = 0.8f;
        IceHere white = rotten;
        white.rot = 0.0f;
        white.white = 1.0f;
        check(rotten.capacity() < 0.4f * IceHere{0.2f}.capacity(), "rotten ice holds far less", rotten.capacity());
        check(white.capacity() < IceHere{0.2f}.capacity(), "white snow ice is weaker than clear", white.capacity());
        IceHere sea{0.2f};
        sea.fresh = false;
        check(sea.capacity() < IceHere{0.2f}.capacity(), "salty sea ice is weaker than lake ice", sea.capacity());
    }

    std::printf("A little lake through a winter\n");
    {
        WeatherSystem wx(5);
        wx.setDayOfYear(30.0f); // 31 January
        LakeIce lake(littleLake(), 3);
        lake.settle(wx);
        const float cove = lake.thicknessAt({0.0f, -1100.0f});
        const float middle = lake.thicknessAt({0.0f, 0.0f});
        check(cove > 0.06f, "the sheltered cove is frozen by the end of January (m)", cove);
        check(middle < cove * 0.5f, "the open middle of the lake has far less", middle);
        check(lake.openness({0.0f, 0.0f}) > lake.openness({0.0f, -1100.0f}) + 0.2f, "the cove is sheltered, the middle open",
              lake.openness({0.0f, 0.0f}) - lake.openness({0.0f, -1100.0f}));
        wx.setDayOfYear(196.0f);
        LakeIce summer(littleLake(), 3);
        summer.settle(wx);
        check(summer.totals().solidArea == 0.0f, "no ice in July", summer.totals().solidArea);
        check(!iceSeason(196.0f) && iceSeason(15.0f) && iceSeason(340.0f), "the ice season runs late November to early April", 0.0);

        // Breaking it, and it freezing over again.
        LakeIce held(littleLake(), 3);
        held.force(0.25f);
        const glm::vec2 spot(0.0f, -1100.0f);
        const float before = held.thicknessAt(spot);
        check(before > 0.15f, "forced ice in the cove (m)", before);
        const uint32_t v0 = held.version();
        const LakeIce::Load person = held.bear(7, spot, 80.0f, 0.3f, 1.0f / 60.0f);
        check(!person.breaks && person.stress < 0.2f, "25 cm holds a person easily (load / capacity)", person.stress);
        const LakeIce::Load truck = held.bear(8, spot, 30000.0f, 2.0f, 1.0f / 60.0f);
        check(truck.breaks, "a 30 t truck goes through it", truck.stress);
        check(held.thicknessAt(spot) < 0.01f && held.version() != v0, "and leaves a hole", held.thicknessAt(spot));
        // Creep: a car parked on 14 cm (over half what it holds) breaks through in time.
        LakeIce creep(littleLake(), 3);
        creep.force(0.16f);
        const glm::vec2 park(0.0f, -1000.0f);
        const float cap = creep.at(park).capacity();
        bool gone = false;
        float waited = 0.0f;
        for (int i = 0; i < 60 * 60 * 30 && !gone; ++i) {
            gone = creep.bear(9, park, cap * 0.8f, 1.6f, 1.0f / 60.0f).breaks;
            waited += 1.0f / 60.0f;
        }
        check(gone && waited > 60.0f, "a load at 80% of what it holds breaks through after a while, not at once (s)", waited);
        // The hole freezes over in a cold snap.
        wx.setDayOfYear(20.0f);
        wx.setRegime(Regime::Fair, true);
        wx.pushAnomaly(-12.0f);
        held.breakAt({0.0f, -1150.0f}, 1.5f);
        const size_t holes = held.holes().size();
        for (int i = 0; i < 4 * 60 * 60; ++i)
            held.step(1.0f / 6.0f, wx); // 40 game minutes in 1/6 s steps (5.3 hours of weather)
        float refrozen = 0.0f;
        for (const LakeIce::Hole& h : held.holes())
            refrozen = std::max(refrozen, h.ice);
        check(holes >= 1 && (refrozen > 0.008f || held.holes().size() < holes), "a hole skins over again in a cold snap (m)", refrozen);
    }

    std::printf("A river breaks up in the spring (S9)\n");
    {
        WeatherSystem wx(5);
        wx.setDayOfYear(80.0f); // 21 March
        wx.setRegime(Regime::Fair, true);
        wx.frozen = false;
        wx.timeScale = 60.0f;
        // A cold snap holds it: no freshet, no break-up.
        LakeIce cold(riverLake(), 3);
        cold.force(0.3f);
        cold.holdFreshet = 0.0f;
        wx.pushAnomaly(-12.0f);
        for (int i = 0; i < 400; ++i)
            cold.step(2.0f, wx);
        std::vector<LakeIce::RiverIce> near;
        cold.riverIceNear({0.0f, 1300.0f}, 700.0f, near);
        float floes = 0.0f;
        for (const auto& r : near)
            floes += r.floes;
        check(cold.thicknessAt({0.0f, 1300.0f}) > 0.1f && floes < 0.5f, "in a cold March week the river ice holds (m)", cold.thicknessAt({0.0f, 1300.0f}));
        // A thaw and the melt running off: the freshet.
        wx.pushAnomaly(+22.0f);
        LakeIce thaw(riverLake(), 3);
        thaw.force(0.3f);
        thaw.holdFreshet = 30.0f;
        float maxRun = 0.0f, maxRise = 0.0f;
        size_t jams = 0;
        bool moving = false;
        for (int i = 0; i < 1500; ++i) {
            thaw.step(2.0f, wx);
            thaw.riverIceNear({0.0f, 1300.0f}, 700.0f, near);
            float run = 0.0f;
            for (const auto& r : near) {
                run += r.floes;
                moving = moving || (r.speed > 0.5f && r.floes > 0.05f && r.down.y < -0.5f);
            }
            maxRun = std::max(maxRun, run);
            jams = std::max(jams, thaw.jams().size());
            maxRise = std::max(maxRise, thaw.jamRise({0.0f, 900.0f}));
        }
        check(thaw.riverFlow() > 1.5f, "the freshet quickens the river (m/s)", thaw.riverFlow());
        check(maxRun > 0.5f, "the sheet breaks into floes (m of ice, summed)", maxRun);
        check(moving, "the floes run downstream toward the lake", moving ? 1.0 : 0.0);
        check(jams >= 1, "they jam against the lake ice at the mouth", double(jams));
        check(maxRise > 0.2f, "and the jam backs the river up (m)", maxRise);
        check(thaw.thicknessAt({0.0f, 1500.0f}) < 0.01f, "the river runs open behind it", thaw.thicknessAt({0.0f, 1500.0f}));
    }

    std::printf("Waves and boats\n");
    {
        LakeIce ice(littleLake(), 3);
        ice.force(0.25f);
        water::WaterGeography g;
        const IceGeography lg = littleLake();
        g.shoreDistance = lg.shoreDistance;
        g.halfSize = 2000.0f;
        g.iceCover = [&ice](glm::vec2 p) { return ice.coverAt(p); };
        water::WaterSystem wsys(4, g);
        wsys.settle({12.0f, 0.0f}, 0.2f, {0.0f, 0.0f, -1100.0f});
        const float under = wsys.exposureAt({0.0f, -1100.0f});
        check(under < 0.02f, "no waves under the ice in the cove", under);
        LakeIce open(littleLake(), 3);
        water::WaterGeography g2 = g;
        g2.iceCover = [&open](glm::vec2 p) { return open.coverAt(p); };
        water::WaterSystem wopen(4, g2);
        wopen.settle({12.0f, 0.0f}, 0.2f, {0.0f, 0.0f, 0.0f});
        check(wopen.exposureAt({0.0f, 0.0f}) > 0.1f, "but the open lake has its waves", wopen.exposureAt({0.0f, 0.0f}));

        LakeIce thin(littleLake(), 3), thick(littleLake(), 3);
        thin.force(0.04f);
        thick.force(0.3f);
        const glm::vec2 bow(0.0f, -1100.0f), v(0.0f, -2.0f);
        const float fThin = thin.shove(bow, v, 2.6f, 1.0f / 60.0f);
        const float fThick = thick.shove(bow, v, 2.6f, 1.0f / 60.0f);
        check(fThick > 4.0f * fThin, "thick ice pushes back on a bow far harder than thin (ratio)", fThick / std::max(fThin, 1.0f));
        check(fThick > 15000.0f, "30 cm stops a 25 ft boat (N, more than its thrust)", fThick);
        check(!thin.holes().empty(), "a bow moving through thin ice breaks a channel", double(thin.holes().size()));
    }

    std::printf("The mesh\n");
    {
        LakeIce ice(littleLake(), 3);
        ice.force(0.25f);
        IceChunkMesh m;
        buildIceChunk(ice, {-64.0f, -1200.0f}, 128.0f, 2.0f, true, false, m);
        check(!m.empty() && m.topIndices > 0, "a square of the cove's ice has a top (triangles)", double(m.topIndices / 3));
        check(m.data.indices.size() == m.topIndices, "it runs on under the shore (no edge where the land hides it)",
              double((m.data.indices.size() - m.topIndices) / 3));
        bool allIce = true;
        float lowest = 1e9f, highest = -1e9f;
        for (const redline::Vertex& v : m.data.vertices) {
            allIce = allIce && v.material == float(redline::Material::Ice);
            if (v.uv.y < 0.5f) {
                lowest = std::min(lowest, v.position.y);
                highest = std::max(highest, v.position.y);
            }
        }
        check(allIce, "every vertex is Material::Ice", 0.0);
        check(lowest > -1.0f && highest < -0.85f, "the top floats a little above the water (lowest)", lowest);
        IceChunkMesh flat;
        buildIceChunk(ice, {-64.0f, -1200.0f}, 128.0f, 2.0f, false, true, flat);
        ice.breakAt({0.0f, -1150.0f}, 3.0f);
        IceChunkMesh holed, holedEdges;
        buildIceChunk(ice, {-64.0f, -1200.0f}, 128.0f, 2.0f, false, true, holed);
        buildIceChunk(ice, {-64.0f, -1200.0f}, 128.0f, 2.0f, false, false, holedEdges);
        auto area = [](const IceChunkMesh& mesh) {
            double a = 0.0;
            for (size_t i = 0; i + 2 < mesh.topIndices; i += 3) {
                const glm::vec3 p0 = mesh.data.vertices[mesh.data.indices[i]].position, p1 = mesh.data.vertices[mesh.data.indices[i + 1]].position,
                                p2 = mesh.data.vertices[mesh.data.indices[i + 2]].position;
                a += 0.5 * std::abs(double((p1.x - p0.x) * (p2.z - p0.z) - (p2.x - p0.x) * (p1.z - p0.z)));
            }
            return a;
        };
        const double lost = area(flat) - area(holed);
        check(holed.signature != flat.signature && lost > 12.0 && lost < 60.0, "a 3 m hole broken in it cuts the top (m2 gone)", lost);
        check(holedEdges.data.indices.size() > holedEdges.topIndices, "with a broken edge round the hole, down past the waterline",
              double((holedEdges.data.indices.size() - holedEdges.topIndices) / 3));
    }

    std::printf("Grip\n");
    {
        RoadGripInput in;
        in.kind = Ground::LakeIce;
        in.ground.air = -5.0f;
        const float bare = roadGrip(in).surface.grip;
        in.iceSnow = 0.05f;
        const float snowy = roadGrip(in).surface.grip;
        in.iceSnow = 0.0f;
        in.iceRot = 1.0f;
        in.ground.air = 2.0f;
        const float melting = roadGrip(in).surface.grip;
        check(bare < 0.15f, "bare lake ice: tyres barely grip", bare);
        check(snowy > 0.2f && snowy < 0.4f, "snow on it gives them something to bite", snowy);
        check(melting < bare, "thawing ice under melt water is slicker still", melting);
    }

    std::printf("In the game\n");
    {
        WorldSettings settings;
        auto world = std::make_shared<const World>(settings);
        Simulation::deterministic = true;
        Simulation sim(world);
        sim.holdWhenWasted = true;
        sim.weather().setDayOfYear(20.0f);
        sim.weather().setRegime(Regime::Fair, true);
        sim.weather().frozen = true; // the ice holds as set
        SimInput idle;
        auto run = [&](const SimInput& in, float seconds) {
            std::vector<std::string> said;
            for (int i = 0; i < int(seconds * 60.0f); ++i) {
                sim.update(in, Simulation::kStep);
                for (std::string& m : sim.takeMessages())
                    said.push_back(std::move(m));
            }
            return said;
        };
        auto saidAny = [](const std::vector<std::string>& said, const std::string& what) {
            for (const std::string& m : said)
                if (m.find(what) != std::string::npos)
                    return true;
            return false;
        };
        // Find good ice off Shy Town's lakefront (the sheltered shore ice).
        sim.lakeIce().force(0.35f);
        glm::vec2 spot(0.0f);
        float best = 0.0f;
        for (float z = -3400.0f; z <= -2600.0f; z += 100.0f)
            for (float x = 1100.0f; x < 1600.0f; x += 10.0f) {
                const float t = sim.lakeIce().thicknessAt({x, z});
                // A spot with good ice for 6 m all round.
                float ring = t;
                for (int k = 0; k < 8; ++k)
                    ring = std::min(ring, sim.lakeIce().thicknessAt(glm::vec2(x, z) + 6.0f * glm::vec2(std::cos(k * 0.785f), std::sin(k * 0.785f))));
                if (ring > best && sim.world().groundHeight({x, z}) < -3.0f) {
                    best = ring;
                    spot = {x, z};
                }
            }
        check(best > 0.25f, "there's thick shore ice off the lakefront (m)", best);
        const float top = sim.lakeIce().topAt(spot);
        sim.spawnPlayer({spot.x, top + 0.1f, spot.y}, 0.0f);
        run(idle, 2.0f);
        SimInput walk;
        walk.cameraYaw = 1.5708f;
        walk.move = {0.0f, 1.0f};
        walk.walk = true;
        run(walk, 2.0f);
        run(idle, 1.0f);
        check(sim.player().state() == Player::State::OnFoot && sim.player().feet().y > -1.2f,
              "Teo stands and walks on 35 cm of ice (feet y)", sim.player().feet().y);
        check(sim.player().footGrip < 0.5f, "his boots slip about on it (grip)", sim.player().footGrip);

        // Deep snow on the ice: he wades through it, slower, knees high.
        {
            auto pace = [&](float seconds) {
                sim.spawnPlayer({spot.x, sim.lakeIce().topAt(spot) + 0.1f, spot.y}, 0.0f);
                run(idle, 1.0f);
                SimInput go;
                go.cameraYaw = 1.5708f;
                go.move = {0.0f, 1.0f};
                run(go, 1.0f); // up to speed
                const glm::vec3 a = sim.player().feet();
                run(go, seconds);
                const glm::vec3 b = sim.player().feet();
                return glm::length(glm::vec2(b.x - a.x, b.z - a.z)) / seconds;
            };
            sim.lakeIce().setSnow(0.0f);
            const float bare = pace(2.0f);
            sim.lakeIce().setSnow(0.45f);
            const float deep = pace(2.0f);
            check(sim.player().footSink > 0.4f, "he knows he's knee-deep in snow (m)", sim.player().footSink);
            check(deep < bare * 0.85f && deep > bare * 0.3f, "and wades through it slower (deep/bare pace)", bare > 0.0f ? deep / bare : 0.0f);
            sim.lakeIce().force(0.35f);
        }

        // Thin ice: it cracks and gives way.
        sim.lakeIce().force(0.022f);
        float thinSpot = 0.0f;
        glm::vec2 thinAt = spot;
        for (float x = spot.x - 60.0f; x < spot.x + 60.0f; x += 4.0f) {
            const float t = sim.lakeIce().thicknessAt({x, spot.y});
            if (t > thinSpot && sim.world().groundHeight({x, spot.y}) < -3.0f) {
                thinSpot = t;
                thinAt = {x, spot.y};
            }
        }
        sim.spawnPlayer({thinAt.x, sim.lakeIce().topAt(thinAt) + 0.05f, thinAt.y}, 0.0f);
        std::vector<std::string> said = run(idle, 3.0f);
        check(saidAny(said, "gave way"), "on 2 cm the ice gives way under him", thinSpot);
        for (std::string& m : run(idle, 3.0f))
            said.push_back(m);
        check(sim.player().swimming(), "and he's in the water", sim.player().feet().y);
        const float h0 = sim.health();
        for (std::string& m : run(idle, 10.0f))
            said.push_back(m);
        check(saidAny(said, "cold water"), "the cold water knocks the breath out of him", 0.0);
        check(sim.health() < h0 - 2.0f, "and saps his health (lost in 10 s)", h0 - sim.health());

        // Hauling out onto good ice.
        sim.lakeIce().force(0.35f);
        sim.lakeIce().breakAt(spot, 1.6f);
        sim.putPlayerInWater(spot.x, spot.y, 0.0f);
        run(idle, 2.0f);
        SimInput kick;
        kick.cameraYaw = 1.5708f;
        kick.move = {0.0f, 1.0f};
        const std::vector<std::string> out = run(kick, 6.0f);
        check(!sim.player().swimming() && sim.player().state() == Player::State::OnFoot, "he hauls himself out of the hole onto the ice",
              sim.player().feet().y);
        check(saidAny(out, "crawl out"), "and is told to spread his weight and get to shore", 0.0);

        // A car: drives on 35 cm, goes through 6 cm.
        sim.lakeIce().force(0.35f);
        run(idle, 0.5f);
        sim.spawnPlayerInCar(0, {spot.x, sim.lakeIce().topAt(spot) + 0.8f, spot.y}, 1.5708f);
        run(idle, 2.0f);
        const Car* car = sim.playerCar();
        check(car && car->current.position.y > -1.2f, "a car sits on 35 cm of ice (y)", car ? car->current.position.y : -99.0);
        bool icy = false;
        if (car)
            for (const auto& r : car->road)
                icy = icy || r.grip < 0.3f;
        check(icy, "its tyres are on slick ice (grip under 0.3)", car ? car->road[0].grip : 0.0);
        sim.lakeIce().force(0.06f);
        const std::vector<std::string> through = run(idle, 4.0f);
        car = sim.playerCar();
        check(saidAny(through, "broke under the car") || (car && car->current.position.y < -1.6f), "on 6 cm the car goes through",
              car ? car->current.position.y : 0.0);

        // Wading off the lakefront in open water: waist-deep he slogs along at
        // about a metre a second with his arms up out of it.
        sim.lakeIce().force(0.0f);
        run(idle, 0.5f);
        glm::vec2 wade(0.0f);
        float bestWade = 9.0f;
        const float still = -1.0f; // Island kWaterLevel
        for (float z = -3600.0f; z <= -1500.0f; z += 25.0f)
            for (float x = 900.0f; x < 1700.0f; x += 2.0f) {
                const float d = still - sim.world().groundHeight({x, z});
                if (std::abs(d - 1.0f) > 0.08f)
                    continue;
                // Gentle all round, so a few metres' walk stays waist-deep.
                float worst = 0.0f;
                for (int k = 0; k < 8; ++k) {
                    const glm::vec2 q = glm::vec2(x, z) + 4.0f * glm::vec2(std::cos(k * 0.785f), std::sin(k * 0.785f));
                    worst = std::max(worst, std::abs(still - sim.world().groundHeight(q) - 1.0f));
                }
                if (worst < bestWade) {
                    bestWade = worst;
                    wade = {x, z};
                }
            }
        check(bestWade < 0.3f, "there's a gentle waist-deep shelf off the shore (worst m off)", bestWade);
        if (std::getenv("WADE_DEBUG"))
            std::printf("    wade spot %.1f %.1f\n", wade.x, wade.y);
        sim.spawnPlayer({wade.x, sim.world().groundHeight(wade) + 0.1f, wade.y}, 0.0f);
        run(idle, 1.5f);
        const float standing = sim.player().wadeDepth;
        SimInput slog;
        slog.cameraYaw = 0.0f;
        slog.move = {0.0f, 1.0f};
        run(slog, 0.8f);
        const glm::vec3 w0 = sim.player().feet();
        run(slog, 1.5f);
        const glm::vec3 w1 = sim.player().feet();
        const float wadePace = glm::length(glm::vec2(w1.x - w0.x, w1.z - w0.z)) / 1.5f;
        check(standing > 0.8f && standing < 1.3f && !sim.player().swimming(), "Teo stands waist-deep (m of water)", standing);
        check(wadePace > 0.6f && wadePace < 1.6f, "and wades at about a metre a second (m/s)", wadePace);
        {
            using namespace redline::physics;
            const auto& b = sim.player().bones();
            const float surface = sim.water().heightAt({w1.x, w1.z});
            const glm::vec3 hl = b[ForeArmL].position + b[ForeArmL].rotation * glm::vec3(0.0f, -0.26f, 0.0f);
            const glm::vec3 hr = b[ForeArmR].position + b[ForeArmR].rotation * glm::vec3(0.0f, -0.26f, 0.0f);
            check(sim.player().wadeDepth < 0.75f || std::min(hl.y, hr.y) > surface + 0.03f, "his hands are held up out of the water (m over)",
                  std::min(hl.y, hr.y) - surface);
        }

        // A bag carried by its handles (standing on the shore ice): the arm
        // hangs out from his hip with the weight; a gun out moves it left.
        sim.lakeIce().force(0.35f);
        sim.spawnPlayer({spot.x, sim.lakeIce().topAt(spot) + 0.1f, spot.y}, 0.0f);
        run(idle, 1.5f);
        auto handOut = [&](bool right) {
            using namespace redline::physics;
            const auto& b = sim.player().bones();
            const size_t fore = right ? ForeArmR : ForeArmL;
            const glm::vec3 hand = b[fore].position + b[fore].rotation * glm::vec3(0.0f, -0.26f, 0.0f);
            const glm::vec3 side = glm::normalize(b[right ? UpperArmR : UpperArmL].position - b[Chest].position);
            return glm::dot(hand - b[Pelvis].position, glm::normalize(glm::vec3(side.x, 0.0f, side.z)));
        };
        const float plain = handOut(true);
        sim.player().handBag = true;
        run(idle, 1.0f);
        const float carrying = handOut(true);
        check(sim.player().bagSide() > 0 && sim.player().bagBlend() > 0.9f, "a bag in his right hand (blend)", sim.player().bagBlend());
        check(carrying > plain + 0.02f, "the arm hangs out from the hip with its weight (m further out)", carrying - plain);
        sim.player().handBagGunOut = true;
        run(idle, 1.0f);
        check(sim.player().bagSide() < 0 && sim.player().bagBlend() > 0.9f, "a gun out moves it to his left hand", sim.player().bagSide());
        sim.player().handBag = false;
        sim.player().handBagGunOut = false;
        run(idle, 1.0f);
        check(sim.player().bagBlend() < 0.05f, "put down, the arm comes back", sim.player().bagBlend());
    }

    std::printf(g_failures == 0 ? "All ice checks passed.\n" : "%d ice check(s) FAILED.\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
