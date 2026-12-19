// Headless checks of stealth and the power grid on the real island (no window).
//
//   * the 11 substations are placed, inside the island, each with its district;
//   * knocking one out puts its district in the dark (lights, traffic signals),
//     a crew restores it later; shooting a transformer blows it up;
//   * the Blackout Sequence: the right order unseals Unit 0, a wrong one resets;
//   * detection meters fill gradually (nobody knows the instant they see you),
//     faster in daylight than at night, not at all from behind or while hidden;
//   * a civilian whose meter rises comes over to look (Investigating).
//
// Run RedlineStealthChecks; non-zero exit if any check failed.

#include "Simulation.h"
#include "Streets.h"
#include "World.h"
#include "power/PowerGrid.h"
#include "power/Substations.h"
#include "power/Yard.h"
#include "stealth/Stealth.h"

#include <cmath>
#include <cstdio>
#include <functional>
#include <glm/geometric.hpp>
#include <memory>
#include <string>
#include <vector>

using namespace sandbox;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

std::vector<power::PowerEvent> stepGrid(power::PowerGrid& grid, float& time, float seconds, const glm::vec3& player)
{
    std::vector<power::PowerEvent> all;
    const int steps = int(seconds * 10.0f);
    for (int i = 0; i < steps; ++i) {
        time += 0.1f;
        grid.step({}, player, true, nullptr, nullptr, nullptr, time, 0.1f);
        for (auto& e : grid.takeEvents())
            all.push_back(e);
    }
    return all;
}

bool has(const std::vector<power::PowerEvent>& ev, power::PowerEvent::Kind k)
{
    for (const auto& e : ev)
        if (e.kind == k)
            return true;
    return false;
}

// Time (s) for watcher `id` to reach Alerted, or -1 within `limit`.
struct Scenario {
    glm::vec3 feet;
    float daylight = 1.0f;
    bool crouched = false, hidden = false;
    combat::WeaponClass drawn = combat::WeaponClass::Handgun;
    bool aiming = true;
};

} // namespace

int main()
{
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    const World& w = *world;

    std::printf("Substations:\n");
    check(w.utilitySites().size() == power::substationDefs().size(), "every substation has a yard",
          double(w.utilitySites().size()));
    {
        int urban = 0, inside = 0;
        for (const UtilitySite& s : w.utilitySites()) {
            urban += s.urban ? 1 : 0;
            const glm::vec3 c = power::yardToWorld(w, s, glm::vec3(0.0f));
            const float half = w.sizeMetres() * 0.5f;
            inside += std::abs(c.x) < half && std::abs(c.z) < half && c.y > -2.0f ? 1 : 0;
            std::printf("    %-28s %-18s %s at %.0f %.0f (ground %.1f)\n", s.name.c_str(), "", s.urban ? "city lot " : "country  ",
                        double(c.x), double(c.z), double(c.y));
        }
        check(urban >= 7, "the city ones are on city lots", urban);
        check(inside == int(w.utilitySites().size()), "all on the island, above water", inside);
    }

    std::printf("Blackouts:\n");
    {
        power::PowerGrid grid(w);
        float time = 0.0f;
        const glm::vec3 far{1e6f, 0.0f, 1e6f}; // the player is nowhere near: crews work on the clock
        for (const power::Substation& s : grid.substations())
            std::printf("    %s feeds %s: x %.0f..%.0f, z %.0f..%.0f\n", s.def->name, s.def->district, double(s.areaMin.x),
                        double(s.areaMax.x), double(s.areaMin.y), double(s.areaMax.y));
        const power::Substation& s0 = grid.substations()[0];
        const glm::vec2 mid = (s0.areaMin + s0.areaMax) * 0.5f;
        check(grid.power(mid) > 0.99f, "the district has power to start with", grid.power(mid));
        check(grid.feederOf(mid) == 0, "and that substation feeds it", grid.feederOf(mid));
        grid.knockOut(0, false, time);
        auto ev = stepGrid(grid, time, 3.0f, far);
        check(has(ev, power::PowerEvent::Kind::Outage), "an outage was reported", 0);
        check(grid.power(mid) < 0.1f, "the district went dark (after a flicker)", grid.power(mid));
        std::vector<power::BlackoutZone> zones;
        grid.blackoutZones(mid, 8, zones);
        check(!zones.empty(), "the renderer gets a dark zone", double(zones.size()));
        // Traffic signals in the district are out.
        streets::setPowerQuery([](const void* g, glm::vec2 p) { return static_cast<const power::PowerGrid*>(g)->powered(p); }, &grid);
        check(!streets::hasPower(mid), "the streets there have no power (signals go dark, junctions become all-way stops)", 0);
        {
            // A signalled junction in the district has its lights off.
            int found = 0, dark = 0;
            for (int lz = 0; lz < w.blocksPerSide() && found < 40; ++lz)
                for (int lx = 0; lx < w.blocksPerSide() && found < 40; ++lx) {
                    const glm::vec2 j = streets::junctionCentre(w, lx, lz);
                    if (j.x < s0.areaMin.x + 20.0f || j.x > s0.areaMax.x - 20.0f || j.y < s0.areaMin.y + 20.0f ||
                        j.y > s0.areaMax.y - 20.0f || !streets::hasSignals(w, lx, lz))
                        continue;
                    ++found;
                    dark += streets::signalsWorking(w, lx, lz) ? 0 : 1;
                }
            check(found == 0 || dark == found, "its traffic lights are off", double(dark));
        }
        const power::Substation& other = grid.substations()[4];
        check(grid.power((other.areaMin + other.areaMax) * 0.5f) > 0.99f, "another district still has power", 1);
        // A crew comes and fixes it.
        float took = 0.0f;
        bool restored = false;
        for (; took < 400.0f && !restored; took += 5.0f)
            restored = has(stepGrid(grid, time, 5.0f, far), power::PowerEvent::Kind::Restored);
        stepGrid(grid, time, 3.0f, far);
        check(restored && took > 40.0f, "a repair crew restored it, not straight away", took);
        check(grid.power(mid) > 0.99f, "lights back on", grid.power(mid));
        streets::setPowerQuery(nullptr, nullptr);

        // Shooting a transformer's bushings until it blows.
        const power::Substation& s2 = grid.substations()[2];
        const power::YardLayout& L = power::yardLayout();
        const glm::vec3 bushing = power::yardToWorld(w, *s2.site, L.transformers[0] + glm::vec3(0.0f, L.transformerHalf.y * 2.0f + 0.8f, 0.0f));
        int shots = 0;
        bool boom = false;
        for (; shots < 60 && !boom; ++shots) {
            grid.bulletHit(bushing, 16.0f, time);
            boom = has(stepGrid(grid, time, 0.2f, far), power::PowerEvent::Kind::Explosion);
        }
        check(boom && shots > 2, "a few pistol rounds into the bushings blow the transformer", shots);
        check(grid.substations()[2].dark(), "and the substation goes down", 0);
        const float tankHp = grid.substations()[2].transformer[1];
        const glm::vec3 tank = power::yardToWorld(w, *s2.site, L.transformers[1] + glm::vec3(0.0f, L.transformerHalf.y, 0.0f));
        grid.bulletHit(tank, 16.0f, time);
        check(grid.substations()[2].transformer[1] > tankHp - 16.0f, "the steel tank shrugs off more than the porcelain",
              tankHp - grid.substations()[2].transformer[1]);
    }

    std::printf("The Blackout Sequence:\n");
    {
        power::PowerGrid grid(w);
        float time = 0.0f;
        const glm::vec3 far{1e6f, 0.0f, 1e6f};
        const auto& order = power::PowerGrid::sequenceOrder();
        grid.knockOut(order[0], false, time);
        grid.knockOut(order[1], false, time);
        check(grid.sequenceProgress() == 2, "two right ones in a row", grid.sequenceProgress());
        grid.knockOut(order[5], false, time);
        check(grid.sequenceProgress() == 0, "a wrong one sets it back to the start", grid.sequenceProgress());
        for (int i : {order[0], order[1]})
            grid.restore(i, time);
        grid.restore(order[5], time);
        stepGrid(grid, time, 2.0f, far);
        bool unsealed = false;
        for (int k = 0; k < 11; ++k) {
            grid.knockOut(order[size_t(k)], false, time);
            unsealed = unsealed || has(stepGrid(grid, time, 0.5f, far), power::PowerEvent::Kind::Unit0Unsealed);
            grid.restore(order[size_t(k)], time);
        }
        check(unsealed && grid.unit0Unsealed(), "all eleven in order: Unit 0 unsealed", grid.sequenceProgress());
        std::printf("    first clue: \"%s\"\n", power::PowerGrid::sequenceClue(0));
    }

    std::printf("Detection meters:\n");
    Simulation::deterministic = true; // same game every run
    Simulation sim(world);
    SimInput idle;
    for (int i = 0; i < 60 * 6; ++i)
        sim.update(idle, Simulation::kStep);
    {
        const float day = stealth::Stealth::lightAt(w, &sim.grid(), sim.player().feet(), 1.0f);
        const float night = stealth::Stealth::lightAt(w, &sim.grid(), sim.player().feet(), 0.0f);
        check(day > 0.95f && night < 0.7f && night > 0.05f, "daylight is bright, a lit street at night is dimmer", night);
        const int feeder = sim.grid().feederOf({sim.player().feet().x, sim.player().feet().z});
        if (feeder >= 0) {
            sim.grid().knockOut(feeder, false, sim.time());
            for (int i = 0; i < 60 * 3; ++i)
                sim.update(idle, Simulation::kStep);
            const float black = stealth::Stealth::lightAt(w, &sim.grid(), sim.player().feet(), 0.0f);
            check(black < night * 0.6f, "a blackout at night is much darker", black);
            sim.grid().restore(feeder, sim.time());
            for (int i = 0; i < 60 * 4; ++i) // (the lights flicker back on)
                sim.update(idle, Simulation::kStep);
        } else {
            std::printf("    (spawn isn't in a substation's district: blackout darkness not checked)\n");
        }
    }

    // A civilian, frozen in place; the player is put where we want relative to them.
    auto facing = [](float yaw) { return glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)); };
    auto runScenario = [&](const Pedestrian& p, const Scenario& sc, float limit, float* meterAt = nullptr, float probe = 0.0f) {
        stealth::Stealth st;
        stealth::StealthInputs in;
        in.feet = sc.feet;
        in.chest = sc.feet + glm::vec3(0.0f, 1.35f, 0.0f);
        in.crouched = sc.crouched;
        in.hidden = sc.hidden;
        in.drawn = sc.drawn;
        in.aiming = sc.aiming;
        in.daylight = sc.daylight;
        float t = sim.time(), alertAt = -1.0f;
        const float dt = Simulation::kStep;
        for (float e = 0.0f; e < limit; e += dt) {
            t += dt;
            st.step(w, &sim.grid(), sim.pedestrians(), sim.player(), nullptr, sim.physics(), in, t, dt);
            st.takeAlerts();
            st.takeMessages();
            auto it = st.watchers().find(p.id);
            const float m = it == st.watchers().end() ? 0.0f : it->second.meter;
            if (meterAt && e <= probe)
                *meterAt = m;
            if (it != st.watchers().end() && it->second.state == stealth::Alert::Alerted) {
                alertAt = e;
                break;
            }
        }
        st.clear(sim.physics());
        return alertAt;
    };
    // Pick calm civilians near the player with a clear view 10 m ahead.
    std::vector<Pedestrian*> picks;
    for (auto& pp : sim.pedestrians().people())
        if (pp->role == Pedestrian::Role::Civilian && pp->state == Pedestrian::State::Walking && !pp->stationed && !pp->hidden &&
            glm::length(pp->position - sim.player().feet()) < 90.0f)
            picks.push_back(pp.get());
    check(!picks.empty(), "people about near the player", double(picks.size()));
    float dayT = -1.0f, nightT = -1.0f, early = 0.0f, behind = 0.0f, hiddenT = 0.0f;
    const Pedestrian* used = nullptr;
    for (Pedestrian* p : picks) {
        // Freeze them: they don't move unless the simulation steps.
        const glm::vec3 ahead = p->position + facing(p->yaw) * 10.0f;
        Scenario sc;
        sc.feet = ahead;
        dayT = runScenario(*p, sc, 8.0f, &early, 0.15f);
        if (dayT < 0.0f)
            continue; // something in the way: try someone else
        used = p;
        sc.daylight = 0.0f;
        nightT = runScenario(*p, sc, 15.0f);
        Scenario back = sc;
        back.daylight = 1.0f;
        back.feet = p->position - facing(p->yaw) * 10.0f;
        float behindMeter = 0.0f;
        runScenario(*p, back, 3.0f, &behindMeter, 3.0f);
        behind = behindMeter;
        Scenario hid = sc;
        hid.daylight = 1.0f;
        hid.hidden = true;
        float hiddenMeter = 0.0f;
        runScenario(*p, hid, 3.0f, &hiddenMeter, 3.0f);
        hiddenT = hiddenMeter;
        break;
    }
    check(used != nullptr, "someone had a clear view of the player", 0);
    check(early < 0.5f, "a gun in plain view 10 m away: not noticed the instant they see it", early);
    check(dayT > 0.3f && dayT < 4.0f, "but they're alerted within a few seconds in daylight", dayT);
    check(nightT < 0.0f || nightT > dayT * 1.2f, "slower to notice at night", nightT);
    check(behind < 0.05f, "nobody sees you 10 m behind them", behind);
    check(hiddenT < 0.01f, "nobody sees you hidden", hiddenT);

    // Creeping about (no weapon) close by: they only get suspicious and come over.
    if (used) {
        Pedestrian& p = *sim.pedestrians().find(used->id);
        stealth::Stealth st;
        stealth::StealthInputs in;
        in.feet = p.position + facing(p.yaw) * 4.0f;
        in.chest = in.feet + glm::vec3(0.0f, 0.9f, 0.0f);
        in.crouched = true;
        in.daylight = 1.0f;
        float t = sim.time(), peak = 0.0f;
        bool investigating = false;
        for (int i = 0; i < 60 * 8; ++i) {
            t += Simulation::kStep;
            st.step(w, &sim.grid(), sim.pedestrians(), sim.player(), nullptr, sim.physics(), in, t, Simulation::kStep);
            st.takeAlerts();
            if (auto it = st.watchers().find(p.id); it != st.watchers().end())
                peak = std::max(peak, it->second.meter);
            investigating = investigating || p.state == Pedestrian::State::Investigating;
        }
        check(peak > 0.15f && peak < 0.999f, "creeping up close makes them wonder, not raise the alarm", peak);
        check(investigating, "and they come over to have a look", 0);
        st.clear(sim.physics());
    }

    // Running past behind someone (no weapon, nothing odd): they hear it and glance, but
    // never get suspicious (playtest: crowds stopped to stare whenever Teo jogged by).
    if (used) {
        Pedestrian& p = *sim.pedestrians().find(used->id);
        stealth::Stealth st;
        stealth::StealthInputs in;
        in.feet = p.position - facing(p.yaw) * 3.0f;
        in.chest = in.feet + glm::vec3(0.0f, 1.35f, 0.0f);
        in.velocity = facing(p.yaw + 1.57f) * 6.0f;
        in.daylight = 1.0f;
        float t = sim.time(), peak = 0.0f;
        for (int i = 0; i < 60 * 5; ++i) {
            t += Simulation::kStep;
            st.step(w, &sim.grid(), sim.pedestrians(), sim.player(), nullptr, sim.physics(), in, t, Simulation::kStep);
            st.takeAlerts();
            if (auto it = st.watchers().find(p.id); it != st.watchers().end())
                peak = std::max(peak, it->second.meter);
        }
        check(peak > 0.0f && peak < 0.2f, "running past behind someone: they hear it and glance, no more", peak);
        check(p.state != Pedestrian::State::Investigating, "...and don't stop to stare", double(int(p.state)));
        st.clear(sim.physics());
    }

    // A gun seen, then out of sight: they never walk over to where it was (they keep away).
    if (used) {
        Pedestrian& p = *sim.pedestrians().find(used->id);
        stealth::Stealth st;
        stealth::StealthInputs in;
        in.feet = p.position + facing(p.yaw) * 16.0f;
        in.chest = in.feet + glm::vec3(0.0f, 1.35f, 0.0f);
        in.drawn = combat::WeaponClass::Handgun;
        in.daylight = 1.0f;
        float t = sim.time();
        bool walkedOver = false, reached = false;
        for (int i = 0; i < 60 * 4; ++i) {
            t += Simulation::kStep;
            if (i == 14) // a glimpse (a quarter second), then hidden
                in.hidden = true;
            st.step(w, &sim.grid(), sim.pedestrians(), sim.player(), nullptr, sim.physics(), in, t, Simulation::kStep);
            st.takeAlerts();
            if (auto it = st.watchers().find(p.id); it != st.watchers().end())
                reached = reached || it->second.state >= stealth::Alert::Suspicious;
            walkedOver = walkedOver || (p.state == Pedestrian::State::Investigating && p.orders.hasGoal);
        }
        check(!walkedOver, "a glimpse of a gun: nobody walks over to look for it", double(reached));
        st.clear(sim.physics());
    }

    if (g_failures == 0)
        std::printf("\nAll stealth checks passed\n");
    else
        std::printf("\n%d stealth check(s) FAILED\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
