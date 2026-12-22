// Headless checks of how the police end a car chase (no window):
//
//   * the geometry: where a cruiser goes for a PIT, a spike strip sliding out
//     and back, where a roadblock stands and that it leaves a way round;
//   * the real thing in the game's own simulation, downtown in Shy Town: a
//     cruiser PITs a fleeing car, a strip lets its tyres down one by one, a
//     roadblock throws its spikes, cars already on their way get ahead of a
//     long chase and block the road, and a suspect who stops is boxed in and
//     pulled out of the car;
//   * six stars: the National Guard's gunship flies in from Fort Ironclad and its
//     door gunner fires, and a Guard roadblock shoots instead of throwing spikes.
//
// Run RedlinePursuitChecks; it prints what happened and returns non-zero if
// any check failed. PURSUIT_VERBOSE=1 also prints the chase twice a second.

#include "Simulation.h"
#include "Streets.h"
#include "World.h"
#include "services/PursuitTactics.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <functional>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>
#include <vector>

using namespace sandbox;

namespace {

int g_failures = 0;
std::vector<std::string> g_heard;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.1f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

bool heard(const std::string& part)
{
    for (const std::string& h : g_heard)
        if (h.find(part) != std::string::npos)
            return true;
    return false;
}

float run(Simulation& sim, float seconds, const std::function<SimInput()>& input, const std::function<bool()>& done = {})
{
    const float start = sim.time();
    const int steps = int(seconds * 60.0f);
    for (int i = 0; i < steps; ++i) {
        sim.update(input(), Simulation::kStep);
        for (std::string& m : sim.takeMessages()) {
            std::printf("    %6.1f s  %s\n", double(sim.time()), m.c_str());
            g_heard.push_back(std::move(m));
        }
        for (RadioLine& m : sim.takeRadio()) {
            std::printf("    %6.1f s  [radio] %s: %s\n", double(sim.time()), m.who.c_str(), m.text.c_str());
            g_heard.push_back("[radio] " + m.text);
        }
        if (std::getenv("PURSUIT_VERBOSE") && i % 30 == 0 && sim.playerCar()) {
            const glm::vec3 p = sim.playerCar()->current.position;
            std::printf("      car %.0f %.0f at %.1f m/s, %d stars, pit stage %d\n", double(p.x), double(p.z),
                        double(sim.playerCar()->vehicle->state().forwardSpeed), sim.services().wanted().stars(), int(sim.services().pit().stage));
            for (const auto& u : sim.services().units())
                for (const auto& a : sim.traffic().agents())
                    if (a->id == u->agent)
                        std::printf("        unit %u phase %d at %.0f %.0f (%.0f m) %.1f m/s phys %d hold %d\n", u->id, int(u->phase),
                                    double(a->position.x), double(a->position.z),
                                    double(glm::length(glm::vec2(a->position.x - p.x, a->position.z - p.z))), double(a->speed), a->car != nullptr,
                                    int(a->hold));
        }
        if (done && done())
            break;
    }
    return sim.time() - start;
}

SimInput idleInput() { return {}; }
SimInput brakeInput()
{
    SimInput in;
    in.drive.handbrake = true;
    return in;
}

// Someone at the wheel: along a straight road in the right-hand lane at `want` m/s.
struct Driver {
    Simulation& sim;
    glm::vec2 from, dir;
    float want;
    SimInput operator()() const
    {
        SimInput in;
        const Car* c = sim.playerCar();
        if (!c)
            return in;
        const glm::vec3 p = c->current.position;
        const glm::vec2 pos{p.x, p.z};
        const float speed = c->vehicle->state().forwardSpeed;
        const glm::vec2 aim = from + dir * (glm::dot(pos - from, dir) + 8.0f + std::abs(speed) * 0.6f);
        const glm::vec3 local = glm::inverse(c->current.rotation) * glm::vec3(aim.x - p.x, 0.0f, aim.y - p.z);
        in.drive.steer = std::clamp(-std::atan2(local.x, std::max(local.z, 0.1f)) * 2.0f, -1.0f, 1.0f);
        in.drive.throttle = speed < want ? std::clamp((want - speed) * 0.4f + 0.15f, 0.0f, 1.0f) : 0.0f;
        in.drive.brake = speed > want + 1.5f ? 0.3f : 0.0f;
        return in;
    }
};

// The longest straight run of road near `near`, up to 12 junctions: its start and which way.
struct Run {
    int lx = 0, lz = 0, blocks = 0;
    Heading h = Heading::PosX;
};
Run longestRun(const World& w, glm::vec2 near)
{
    Run best;
    const glm::vec2 rel = (near - w.origin()) / w.pitch();
    const int cx = int(rel.x), cz = int(rel.y);
    for (int dz = -5; dz <= 5; ++dz)
        for (int dx = -5; dx <= 5; ++dx)
            for (int k = 0; k < 4; ++k) {
                const Heading h = Heading(k);
                int lx = cx + dx, lz = cz + dz, n = 0;
                while (n < 12 && streets::roadFrom(w, lx, lz, h) == RoadKind::Street) {
                    step(lx, lz, h);
                    ++n;
                }
                if (n > best.blocks)
                    best = {cx + dx, cz + dz, n, h};
            }
    return best;
}

void geometry(const World& w, const Run& road)
{
    std::printf("The geometry:\n");
    using namespace pursuit;
    check(crosses({0, -1}, {0, 1}, {-1, 0}, {1, 0}), "a wheel rolling over a line crosses it", 1);
    check(!crosses({3, -1}, {3, 1}, {-1, 0}, {1, 0}), "and past its end doesn't", 0);

    SpikeStrip s;
    s.from = {0, 0};
    s.to = {10, 0};
    s.thrownAt = 5.0f;
    check(s.out(5.0f) == 0.0f && s.out(6.0f) == 1.0f, "a thrown strip slides right out", s.out(6.0f));
    s.pulledAt = 8.0f;
    check(s.out(9.0f) == 0.0f, "and back in when it's pulled", s.out(9.0f));

    Body target, cruiser;
    target.forward = cruiser.forward = {1, 0};
    target.velocity = {12, 0};
    const glm::vec2 right = rightOf(target.forward);
    cruiser.position = glm::vec2(-12.0f, 0.0f);
    check(sideOf(target, cruiser.position) < 0.0f, "from right behind, the cruiser goes up the left", sideOf(target, cruiser.position));
    check(!pitApproach(cruiser, target, -1.0f).inPosition && pitApproach(cruiser, target, -1.0f).speed > 12.0f, "12 m back it closes in",
          pitApproach(cruiser, target, -1.0f).speed);
    cruiser.position = glm::vec2(-6.0f, 0.0f);
    check(pitApproach(cruiser, target, -1.0f).speed <= 12.0f, "but doesn't ram the bumper before it has pulled out", pitApproach(cruiser, target, -1.0f).speed);
    cruiser.position = glm::vec2(-target.halfLength * 0.45f - cruiser.halfLength, 0.0f) - right * (1.9f + 0.35f);
    check(pitApproach(cruiser, target, -1.0f).inPosition, "bumper by the rear wheel: in position", pitApproach(cruiser, target, -1.0f).across);
    const PitPlan hit = pitStrike(cruiser, target, -1.0f);
    check(glm::dot(hit.aim - cruiser.position, right) > 1.0f, "and the nudge steers into the car", glm::dot(hit.aim - cruiser.position, right));

    const glm::vec2 d = headingDir(road.h);
    const glm::vec2 at = streets::junctionCentre(w, road.lx, road.lz) + d * 20.0f;
    const BlockPoint b = blockPoint(w, at, d * 15.0f, 3);
    check(b.found && b.distance > 2.0f * w.pitch(), "a block goes well ahead", b.distance);
    check(std::abs(glm::dot(b.centre - at, rightOf(d))) < 0.5f, "on the suspect's own road", glm::dot(b.centre - at, rightOf(d)));
    float covered = 0.0f, widest = 0.0f;
    for (int slot = 0; slot < 2; ++slot) {
        const Slot c = blockSlot(w, b, slot);
        const glm::vec2 nose{std::sin(c.yaw), std::cos(c.yaw)};
        const float half = std::abs(glm::dot(nose, rightOf(d))) * 2.6f + std::abs(glm::dot(nose, d)) * 1.0f;
        covered += half * 2.0f;
        widest = std::max(widest, std::abs(glm::dot(c.position - b.centre, rightOf(d))) + half);
    }
    check(covered > w.roadWidth() * 0.7f, "two cars close most of the road (metres)", covered);
    check(widest < w.roadWidth() * 0.5f + 0.3f, "and leave the sidewalks: there's a way round", widest);
    const float offRoad = w.pitch() * 0.5f;
    check(!blockPoint(w, at + rightOf(d) * offRoad, d * 15.0f, 3).found, "no block for someone who isn't on the road", 0);
}

} // namespace

int main(int argc, char** argv)
{
    // All of it, or just the scenes with this in their name: RedlinePursuitChecks helicopter
    auto scene = [&](const char* name) {
        if (argc > 1 && !std::strstr(name, argv[1]))
            return false;
        std::printf("%s:\n", name);
        return true;
    };
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation::deterministic = true; // same game every run
    Simulation sim(world);
    run(sim, 4.0f, idleInput);
    const glm::vec3 home = sim.player().feet();
    const Run road = longestRun(*world, {home.x, home.z});
    std::printf("Longest straight near the start: %d blocks\n", road.blocks);
    check(road.blocks >= 8, "a long straight street to run on", road.blocks);
    geometry(*world, road);

    auto& services = sim.services();
    const glm::vec2 dir = headingDir(road.h);
    const glm::vec2 lane = streets::junctionCentre(*world, road.lx, road.lz) + rightOf(dir) * streets::laneOffset(*world);
    const float yaw = std::atan2(dir.x, dir.y);
    const int usualCars = sim.traffic().maxCars;
    auto startAt = [&](float along, bool quiet = true) {
        sim.resetAfterStressTest(); // (the last scene's wrecks, arrest and crowds would bleed into this one)
        sim.traffic().maxCars = quiet ? 0 : usualCars; // an empty street: only the chase
        const glm::vec2 p = lane + dir * along;
        sim.dropPlayerAt(p.x, p.y, 0.0f);
        run(sim, 1.0f, idleInput);
        services.standDown();
        services.wanted().clear();
        services.record().clear();
        services.clear(sim.traffic(), const_cast<PedestrianSystem&>(sim.pedestrians()));
        g_heard.clear();
        sim.spawnPlayerInCar(0, {p.x, world->groundHeight(p) + 0.6f, p.y}, yaw);
        run(sim, 1.0f, brakeInput);
    };
    auto flats = [&] {
        int n = 0;
        for (int k = 0; k < 4; ++k)
            n += sim.playerCar() && sim.playerCar()->vehicle->flat(k) ? 1 : 0;
        return n;
    };

    if (scene("A PIT")) {
        startAt(45.0f);
        services.requestTrafficStop(false); // a patrol car right behind
        run(sim, 1.5f, Driver{sim, lane, dir, 11.0f});
        sim.reportPlayer(2);
        const int before = services.pit().strikes;
        const float took = run(sim, 55.0f, Driver{sim, lane, dir, 11.0f}, [&] { return services.pit().strikes > before; });
        check(services.pit().strikes > before, "a cruiser caught up, lined up and nudged the car", took);
        check(heard("PIT"), "the dispatcher put it on the air", 0);
        run(sim, 2.5f, Driver{sim, lane, dir, 11.0f});
        check(services.pit().lastSpun, "the car was spun round", services.pit().spun);
    }

    if (scene("Over a spike strip")) {
        startAt(45.0f);
        const glm::vec2 line = streets::junctionCentre(*world, road.lx, road.lz) + dir * 80.0f, across = rightOf(dir) * 6.5f;
        const uint32_t strip = services.throwSpikes(*world, line + across, line - across, sim.time());
        run(sim, 12.0f, Driver{sim, lane, dir, 12.0f}, [&] { return services.timesSpiked() > 0; });
        check(services.timesSpiked() == 1, "the tyres picked up quills", services.timesSpiked());
        check(flats() == 0, "nothing flat at once: the air goes slowly", flats());
        services.pullSpikes(strip, sim.time());
        const float took = run(sim, 12.0f, Driver{sim, lane, dir, 9.0f}, [&] { return flats() == 4; });
        check(flats() == 4, "then all four went down", took);
        check(services.spikeStrips().empty(), "and the strip is off the road", double(services.spikeStrips().size()));
    }

    if (scene("Into a roadblock")) {
        startAt(45.0f);
        const int spikedBefore = services.timesSpiked();
        services.requestRoadblock(4, 2);
        sim.reportPlayer(4);
        run(sim, 9.0f, brakeInput);
        int across = 0, officers = 0;
        for (const auto& u : services.units())
            if (u->phase == ServiceUnit::Phase::Blocking) {
                for (const auto& a : sim.traffic().agents())
                    if (a->id == u->agent && a->hold)
                        ++across;
                officers += u->crewOut ? int(u->crew.size()) : 0;
            }
        check(across == 2, "two cars stand across the road", across);
        check(officers == 4, "their officers are out", officers);
        run(sim, 30.0f, Driver{sim, lane, dir, 16.0f}, [&] { return services.timesSpiked() > spikedBefore; });
        check(services.roadblock().strip != 0, "an officer threw the spikes as the car came up", services.roadblock().strip);
        check(services.timesSpiked() > spikedBefore, "and it went over them", services.timesSpiked() - spikedBefore);
    }

    if (scene("A long chase (cars on their way get ahead of it)")) {
        startAt(14.0f); // (no other traffic: the driver here would only crash into it)
        sim.reportPlayer(4);
        const int before = services.roadblock().setUp;
        sim.godMode = true;
        services.arrests = false; // so that it goes on until two cars get ahead of it
        bool ordered = false;
        int across = 0; // the most cars across the road at once
        float lateFor = -1.0f; // the block (by when it was ordered) the car came to before all its cars were there
        int late = 0;
        // Up and down the long street, seen by an officer the whole time (as by a helicopter).
        glm::vec2 way = dir;
        glm::vec2 from = lane;
        const glm::vec2 start = streets::junctionCentre(*world, road.lx, road.lz);
        float took = 0.0f;
        for (int leg = 0; leg < 8 && across < 2; ++leg) {
            const float length = float(road.blocks) * world->pitch() - 30.0f;
            took += run(sim, 45.0f, Driver{sim, from, way, 17.0f}, [&] {
                if (sim.playerCar())
                    services.wanted().sighting(sim.playerCar()->current.position, sim.time(), {});
                ordered |= services.roadblock().active;
                int now = 0;
                for (const auto& u : services.units())
                    if (const TrafficAgent* a = sim.traffic().findAgent(u->agent); a && u->phase == ServiceUnit::Phase::Blocking)
                        now += a->hold;
                across = std::max(across, now);
                const auto& block = services.roadblock();
                if (block.active && !block.set && block.orderedAt != lateFor && sim.playerCar()) {
                    const glm::vec3 c = sim.playerCar()->current.position;
                    const float ahead = glm::dot(block.at.centre - glm::vec2(c.x, c.z), block.at.travel);
                    if (ahead > 0.0f && ahead < 40.0f) {
                        lateFor = block.orderedAt;
                        ++late;
                    }
                }
                const glm::vec3 p = sim.playerCar() ? sim.playerCar()->current.position : home;
                const float along = glm::dot(glm::vec2(p.x, p.z) - start, dir);
                return across >= 2 || (way == dir ? along > length : along < 30.0f);
            });
            way = -way;
            from = start + rightOf(way) * streets::laneOffset(*world);
            const glm::vec3 p = sim.playerCar() ? sim.playerCar()->current.position : home;
            const float along = std::clamp(glm::dot(glm::vec2(p.x, p.z) - start, dir), 20.0f, length);
            const glm::vec2 q = from + dir * along;
            if (across < 2)
                sim.spawnPlayerInCar(0, {q.x, world->groundHeight(q) + 0.6f, q.y}, std::atan2(way.x, way.y));
        }
        services.arrests = true;
        sim.godMode = false;
        check(ordered, "dispatch ordered a roadblock ahead of the chase", took);
        check(services.roadblock().setUp > before, "and the cars drove there and closed the road (at most, at once)", across);
        check(late == 0, "never still on their way when the chase got there (late)", late);
        check(heard("roadblock"), "it went out on the radio", 0);
    }

    if (scene("Cut off ahead (chase roles)")) {
        startAt(14.0f);
        sim.reportPlayer(3);
        sim.godMode = true;
        services.arrests = false;
        const auto before = services.chaseStats();
        int maxIntercepting = 0, maxParallel = 0, maxChasing = 0, lastPlans = services.chaseStats().plans;
        glm::vec2 way = dir;
        glm::vec2 from = lane;
        const glm::vec2 start = streets::junctionCentre(*world, road.lx, road.lz);
        const float length = float(road.blocks) * world->pitch() - 30.0f;
        for (int leg = 0; leg < 10; ++leg) {
            run(sim, 45.0f, Driver{sim, from, way, 16.0f}, [&] {
                if (sim.playerCar())
                    services.wanted().sighting(sim.playerCar()->current.position, sim.time(), {});
                int ic = 0, pa = 0, ch = 0;
                for (const auto& u : services.units()) {
                    ic += u->chaseRole == ServiceUnit::ChaseRole::Intercept;
                    pa += u->chaseRole == ServiceUnit::ChaseRole::Parallel;
                    ch += u->phase == ServiceUnit::Phase::Pursuit &&
                          (u->chaseRole == ServiceUnit::ChaseRole::Lead || u->chaseRole == ServiceUnit::ChaseRole::Follow);
                }
                maxIntercepting = std::max(maxIntercepting, ic);
                maxParallel = std::max(maxParallel, pa);
                // (Counted just after each re-plan: a car that has only just caught up chases
                // until the next one, a second at most.)
                if (services.chaseStats().plans != lastPlans) {
                    lastPlans = services.chaseStats().plans;
                    maxChasing = std::max(maxChasing, ch);
                }
                const glm::vec3 p = sim.playerCar() ? sim.playerCar()->current.position : home;
                const float along = glm::dot(glm::vec2(p.x, p.z) - start, dir);
                return way == dir ? along > length : along < 30.0f;
            });
            const auto& st = services.chaseStats();
            if (st.inPlace > before.inPlace && st.parallels > before.parallels && (st.joined > before.joined || leg >= 5))
                break;
            way = -way;
            from = start + rightOf(way) * streets::laneOffset(*world);
            const glm::vec3 p = sim.playerCar() ? sim.playerCar()->current.position : home;
            const float along = std::clamp(glm::dot(glm::vec2(p.x, p.z) - start, dir), 20.0f, length);
            const glm::vec2 q = from + dir * along;
            sim.spawnPlayerInCar(0, {q.x, world->groundHeight(q) + 0.6f, q.y}, std::atan2(way.x, way.y));
        }
        services.arrests = true;
        sim.godMode = false;
        const auto& st = services.chaseStats();
        std::printf("    intercepts %d (in place %d, pulled out after him %d, late %d, called off %d), parallels %d, most at once: %d cutting off, %d parallel, %d chasing; "
                    "%d plans, slowest %.2f ms\n",
                    st.intercepts - before.intercepts, st.inPlace - before.inPlace, st.joined - before.joined, st.late - before.late, st.called - before.called,
                    st.parallels - before.parallels, maxIntercepting, maxParallel, maxChasing, st.plans - before.plans, double(st.worstPlanMs));
        check(st.intercepts > before.intercepts, "cars on their way went to cut him off at a junction ahead", st.intercepts - before.intercepts);
        check(st.inPlace > before.inPlace, "and got there first, waiting in the side street", st.inPlace - before.inPlace);
        // (Whether he then comes through that junction is up to the driving: it's reported, not required.)
        std::printf("    pulled out after him as he came through: %d\n", st.joined - before.joined);
        check(st.parallels > before.parallels, "someone kept level a street over", st.parallels - before.parallels);
        check(maxChasing <= 3, "no conga line: at most three right behind him", maxChasing);
        check(heard("Cutting him off") || heard("beat him to") || heard("heading him off"), "it went out on the radio", 0);
        check(st.worstPlanMs < 25.0f, "planning stays cheap (slowest plan, ms, route fields included)", st.worstPlanMs);
    }

    if (scene("Boxed in")) {
        startAt(45.0f);
        sim.godMode = true; // (a hard knock on the way mustn't send him to hospital before the arrest)
        services.requestTrafficStop(false);
        run(sim, 1.5f, Driver{sim, lane, dir, 11.0f});
        sim.reportPlayer(2);
        run(sim, 8.0f, Driver{sim, lane, dir, 9.0f});
        // (Up to two minutes: when no patrol happens to be near, the stop is answered from
        // the district station, about a minute's drive, before the officers can walk up.)
        const float took = run(sim, 120.0f, brakeInput, [&] { return sim.busted(); });
        check(heard("Out of the car"), "the officers got out and came up to the car", took);
        check(sim.busted(), "and pulled the driver out: busted at the wheel", took);
        sim.godMode = false;
        run(sim, 10.0f, idleInput, [&] { return !sim.busted(); }); // let go at the station now, not partway into the next scene
    }

    if (scene("A speed trap")) {
        startAt(14.0f);
        services.requestSpeedTrap(2);
        run(sim, 1.0f, brakeInput);
        bool parked = false;
        for (const auto& u : services.units())
            for (const auto& a : sim.traffic().agents())
                if (u->trap && a->id == u->agent)
                    parked = a->hold && !a->lightsOn;
        check(parked, "a patrol car sits at the kerb with its lights off", parked);
        run(sim, 12.0f, Driver{sim, lane, dir, 10.0f}, [&] { return services.trafficStop().active(); });
        check(!services.trafficStop().active(), "driving by at the limit: nothing", 0);
        startAt(14.0f);
        services.requestSpeedTrap(2);
        const float took = run(sim, 14.0f, Driver{sim, lane, dir, 22.0f}, [&] { return services.trafficStop().active(); });
        check(heard("Speed trap! Clocked at"), "speeding by: clocked", took);
        check(services.trafficStop().active(), "and lit up", took);
    }

    if (scene("The helicopter")) {
        startAt(14.0f);
        sim.reportPlayer(3);
        sim.godMode = true;
        services.arrests = false;
        const auto& air = services.air();
        const int before = air.sorties;
        const glm::vec3 pad = air.position;
        float took = run(sim, 240.0f, brakeInput, [&] {
            services.wanted().sighting(sim.playerCar() ? sim.playerCar()->current.position : home, sim.time(), {});
            return air.phase == AirUnit::Phase::OnStation;
        });
        check(air.phase == AirUnit::Phase::OnStation && air.sorties == before + 1, "it took off from its pad and flew in (seconds)", took);
        check(took > 20.0f && glm::length(pad - air.position) > 50.0f, "the whole way (metres)", glm::length(pad - air.position));
        // Along a long stretch at speed: it keeps up, and never goes through anything.
        startAt(14.0f);
        sim.reportPlayer(3);
        services.requestAir();
        float lowest = 1e9f, furthest = 0.0f;
        int seen = 0, steps = 0;
        run(sim, 25.0f, Driver{sim, lane, dir, 16.0f}, [&] {
            const glm::vec3 p = air.position, q = air.previousPosition;
            if (steps > 2 && sim.physics().castRay(q, p).hit)
                lowest = -1.0f;
            if (const auto down = sim.physics().castRay(p, p - glm::vec3(0, 400, 0)); down.hit)
                lowest = std::min(lowest, down.fraction * 400.0f);
            if (sim.playerCar())
                furthest = std::max(furthest, glm::length(glm::vec2(p.x - sim.playerCar()->current.position.x, p.z - sim.playerCar()->current.position.z)));
            seen += air.eyesOn;
            ++steps;
            return false;
        });
        check(lowest > 8.0f, "flying clear of every roof (metres)", lowest);
        check(furthest < 220.0f, "it stays with the chase (metres)", furthest);
        check(seen > steps / 3, "with eyes on the car much of the time (%)", 100.0 * seen / std::max(steps, 1));
        check(heard("Air One"), "and the dispatcher passes it on", 0);
        // Night: the searchlight finds you, and goes with you.
        sim.setDaylight(0.0f);
        float off = 1e9f;
        took = run(sim, 60.0f, brakeInput, [&] {
            if (air.eyesOn && sim.playerCar())
                off = std::min(off, glm::length(glm::vec2(air.lightAim.x - sim.playerCar()->current.position.x,
                                                          air.lightAim.z - sim.playerCar()->current.position.z)));
            if (std::getenv("PURSUIT_VERBOSE") && std::fmod(sim.time(), 2.0f) < Simulation::kStep && sim.playerCar()) {
                const glm::vec3 p = sim.playerCar()->current.position, k = services.wanted().lastKnown();
                std::printf("      air phase %d, %.0f m off, %.0f up, light %.0f m off, spotted %.2f, last known %.0f m off, clear %d\n", int(air.phase),
                            double(glm::length(glm::vec2(air.position.x - p.x, air.position.z - p.z))), double(air.position.y - p.y),
                            double(glm::length(glm::vec2(air.lightAim.x - p.x, air.lightAim.z - p.z))), double(air.spotted),
                            double(glm::length(glm::vec2(k.x - p.x, k.z - p.z))), int(!sim.physics().castRay(air.position - glm::vec3(0, 1.2f, 0), p + glm::vec3(0, 1.6f, 0)).hit));
            }
            return off < AirUnit::kLightRadius * 0.5f;
        });
        std::printf("      found in the dark after %.0f s\n", double(took));
        check(air.lightOn && off < AirUnit::kLightRadius, "at night its searchlight is on the car (metres off)", off);
        sim.setDaylight(1.0f);
        services.standDown();
        took = run(sim, 300.0f, idleInput, [&] { return air.phase == AirUnit::Phase::Parked; });
        check(air.phase == AirUnit::Phase::Parked, "called off, it flies home and lands (seconds)", took);
        services.arrests = true;
        sim.godMode = false;
    }

    if (scene("A Guard roadblock (six stars)")) {
        startAt(45.0f);
        sim.godMode = true; // (the soldiers shoot)
        services.requestRoadblock(4, 3, true);
        sim.reportPlayer(6);
        run(sim, 10.0f, brakeInput);
        int across = 0, soldiers = 0, guard = 0;
        for (const auto& u : services.units())
            if (u->phase == ServiceUnit::Phase::Blocking) {
                guard += u->army;
                for (const auto& a : sim.traffic().agents())
                    if (a->id == u->agent && a->hold)
                        ++across;
                soldiers += u->crewOut ? int(u->crew.size()) : 0;
            }
        check(services.roadblock().army && guard == 3, "three Guard trucks were sent", guard);
        check(across == 3, "all three stand across the road", across);
        check(soldiers >= 9, "their soldiers are out behind them", soldiers);
        const int spikedBefore = services.timesSpiked();
        run(sim, 20.0f, Driver{sim, lane, dir, 14.0f}, [&] { return services.roadblock().roundsFired >= 6; });
        check(services.roadblock().roundsFired >= 6, "they open fire as the car comes up (rounds)", services.roadblock().roundsFired);
        check(services.roadblock().strip == 0 && services.timesSpiked() == spikedBefore, "with rifles, not spikes", services.roadblock().strip);
        services.standDown();
        run(sim, 5.0f, brakeInput);
        sim.godMode = false;
    }

    if (scene("The Guard's gunship (six stars)")) {
        startAt(14.0f);
        sim.reportPlayer(6);
        sim.godMode = true;
        services.arrests = false;
        const auto& guard = services.armyAir();
        const int before = guard.sorties;
        float took = run(sim, 360.0f, brakeInput, [&] {
            services.wanted().sighting(sim.playerCar() ? sim.playerCar()->current.position : home, sim.time(), {});
            return guard.phase == AirUnit::Phase::OnStation;
        });
        check(guard.based && guard.army, "Guard Six is based at Fort Ironclad", 0);
        check(guard.phase == AirUnit::Phase::OnStation && guard.sorties == before + 1, "at six stars it took off and flew in (seconds)", took);
        check(heard("Guard Six"), "the dispatcher calls it in", 0);
        // Down the long street: it keeps with the car, clear of the roofs and of Air One, and the door gunner fires.
        startAt(14.0f);
        sim.reportPlayer(6);
        services.requestAir();
        services.requestArmyAir();
        const int shotsBefore = guard.shotsFired;
        float lowest = 1e9f, closest = 1e9f, furthest = 0.0f;
        int steps = 0;
        run(sim, 25.0f, Driver{sim, lane, dir, 14.0f}, [&] {
            const glm::vec3 p = guard.position, q = guard.previousPosition;
            if (steps > 2 && sim.physics().castRay(q, p).hit)
                lowest = -1.0f;
            if (const auto down = sim.physics().castRay(p, p - glm::vec3(0, 400, 0)); down.hit)
                lowest = std::min(lowest, down.fraction * 400.0f);
            if (services.air().phase == AirUnit::Phase::OnStation)
                closest = std::min(closest, glm::length(p - services.air().position));
            if (sim.playerCar())
                furthest = std::max(furthest, glm::length(glm::vec2(p.x - sim.playerCar()->current.position.x, p.z - sim.playerCar()->current.position.z)));
            if (std::getenv("PURSUIT_VERBOSE") && steps % 60 == 0)
                std::printf("      guard phase %d eyes %d spotted %.2f shots %d dist %.0f\n", int(guard.phase), int(guard.eyesOn), double(guard.spotted),
                            guard.shotsFired, double(glm::length(p - sim.player().feet())));
            ++steps;
            return false;
        });
        check(lowest > 8.0f, "flying clear of every roof (metres)", lowest);
        check(closest > 15.0f, "never on top of Air One (metres)", closest);
        check(furthest < 280.0f, "it stays with the chase (metres)", furthest);
        check(guard.shotsFired > shotsBefore, "the door gunner fires on the car (rounds)", guard.shotsFired - shotsBefore);
        services.standDown();
        took = run(sim, 30.0f, idleInput, [&] { return guard.phase == AirUnit::Phase::Returning; });
        check(guard.phase == AirUnit::Phase::Returning, "called off, it heads home (seconds)", took);
        services.arrests = true;
        sim.godMode = false;
    }

    std::printf("\n%s (%d failed)\n", g_failures ? "SOME CHECKS FAILED" : "all pursuit checks passed", g_failures);
    return g_failures ? 1 : 0;
}
