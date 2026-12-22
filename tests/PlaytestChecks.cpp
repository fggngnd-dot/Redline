// Headless checks of fixes from vvslov's first Windows playtest (no window).
//
//   * walking into a parked car doesn't fling Teo (it used to read as the car
//     hitting him at walking pace with all its mass);
//   * a car blowing up with Teo inside kills him; wasted, the world goes on and
//     the game waits (as long as you like) until you choose to wake up at the
//     hospital; a big blast at his feet kills him too;
//   * after gunshots, people who ran calm down about 15 s after the last shot;
//   * the dev menu's stress-test reset clears wrecks, props, police and the wanted level.
//
// Run RedlinePlaytestChecks; non-zero exit if any check failed.

#include "Simulation.h"
#include "bikes/Bikes.h"
#include "combat/Combat.h"
#include <redline/physics/Humanoid.h>
#include "World.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <glm/geometric.hpp>
#include <memory>
#include <string>

using namespace sandbox;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.2f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

std::vector<std::string> run(Simulation& sim, const SimInput& in, float seconds)
{
    std::vector<std::string> said;
    const int steps = int(seconds * 60.0f);
    for (int i = 0; i < steps; ++i) {
        sim.update(in, Simulation::kStep);
        for (std::string& m : sim.takeMessages())
            said.push_back(std::move(m));
    }
    return said;
}

bool saidAny(const std::vector<std::string>& said, const std::string& what)
{
    for (const std::string& m : said)
        if (m.find(what) != std::string::npos)
            return true;
    return false;
}

const Car* nearestParked(Simulation& sim)
{
    const Car* car = nullptr;
    float best = 1e9f;
    for (const auto& c : sim.cars().cars()) {
        const float d = glm::length(c->current.position - sim.player().feet());
        if (d < best && glm::length(c->vehicle->state().velocity) < 0.3f && !c->aiDriving) {
            best = d;
            car = c.get();
        }
    }
    return car;
}

int fleeingNear(Simulation& sim, float radius)
{
    int n = 0;
    for (const auto& p : sim.pedestrians().people())
        if (p->state == Pedestrian::State::Fleeing && glm::length(p->position - sim.player().feet()) < radius)
            ++n;
    return n;
}

} // namespace

int main()
{
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation::deterministic = true; // same game every run
    Simulation sim(world);
    sim.fight().ambient = false;
    sim.holdWhenWasted = true;
    SimInput idle;
    run(sim, idle, 6.0f);
    const glm::vec3 home = sim.player().feet(); // a busy street (where the game starts)

    // --- Walking into a parked car ---
    {
        const Car* car = nearestParked(sim);
        check(car != nullptr, "a parked car nearby", car ? 1 : 0);
        if (car) {
            const glm::vec3 side = car->current.rotation * glm::vec3(1, 0, 0);
            const glm::vec3 c = car->current.position;
            const glm::vec3 start = c + side * 3.2f;
            sim.dropPlayerAt(start.x, start.z, std::atan2(-side.x, -side.z), c.y + 3.0f);
            run(sim, idle, 1.0f);
            const glm::vec3 to = c - sim.player().feet();
            SimInput walk;
            walk.cameraYaw = std::atan2(to.x, -to.z);
            walk.move = {0.0f, 1.0f};
            bool flung = false;
            float closest = 1e9f;
            for (int i = 0; i < 60 * 4; ++i) {
                walk.sprint = i > 60;
                sim.update(walk, Simulation::kStep);
                flung = flung || sim.player().state() == Player::State::Ragdoll;
                closest = std::min(closest, glm::length(glm::vec2(sim.player().feet().x - c.x, sim.player().feet().z - c.z)));
            }
            check(closest < 1.6f, "Teo walked right up to the car (m from its middle)", closest);
            check(!flung, "and running into it didn't fling him", flung);
        }
    }

    // --- Climbing over a parked car: over the roof from its side, a slide across its bonnet ---
    {
        const Car* car = nearestParked(sim);
        if (car) {
            const CarModelData& md = sim.carModels()[size_t(car->model)];
            const glm::vec3 side = car->current.rotation * glm::vec3(1, 0, 0);
            const glm::vec3 fwd = car->current.rotation * glm::vec3(0, 0, 1);
            const glm::vec3 c = car->current.position + car->current.rotation * md.center;
            auto over = [&](const glm::vec3& along, const char* what, float minS, float maxS) {
                const glm::vec3 start = along + side * (md.halfExtents.x + 0.45f);
                sim.dropPlayerAt(start.x, start.z, std::atan2(-side.x, -side.z), c.y + 3.0f);
                run(sim, idle, 1.0f);
                SimInput jump;
                jump.jump = true;
                sim.update(jump, Simulation::kStep);
                const bool went = sim.player().clambering();
                float took = 0.0f, high = -1e9f;
                for (int i = 0; i < 60 * 4 && sim.player().clambering(); ++i) {
                    sim.update(idle, Simulation::kStep);
                    took += Simulation::kStep;
                    high = std::max(high, sim.player().bones()[redline::physics::Pelvis].position.y);
                }
                run(sim, idle, 0.5f);
                const float across = glm::dot(sim.player().feet() - along, side);
                check(went, (std::string(what) + ": jump at it and he goes").c_str(), went ? 1 : 0);
                check(across < -(md.halfExtents.x + 0.1f), (std::string(what) + ": lands on the far side (m past the middle)").c_str(), -across);
                check(took > minS && took < maxS, (std::string(what) + ": in real time (s)").c_str(), took);
                check(sim.player().state() == Player::State::OnFoot, (std::string(what) + ": and on his feet").c_str(), 0.0);
                return high;
            };
            const float roofHips = over(c, "over the roof", 1.8f, 2.6f);
            const float bonnetHips = over(c + fwd * (md.halfExtents.z - 0.55f), "across the bonnet", 0.9f, 1.5f);
            check(roofHips > bonnetHips + 0.15f, "the roof takes him higher than the bonnet (m)", roofHips - bonnetHips);
        }
    }

    // --- Hit hard (a truck): he lies a moment, gets up slowly, then weaves ---
    {
        run(sim, idle, 1.0f);
        const glm::vec3 was = sim.player().feet();
        const float yaw = sim.player().yaw();
        const glm::vec3 ahead(std::sin(yaw), 0.0f, std::cos(yaw));
        sim.player().knockDown(-ahead * 9.0f + glm::vec3(0.0f, 1.5f, 0.0f)); // a box truck's side at ~30 km/h
        const bool hard = sim.player().hardHit();
        float downFor = 0.0f, upFor = 0.0f;
        int i = 0;
        for (; i < 60 * 15 && sim.player().state() != Player::State::OnFoot; ++i) {
            sim.update(idle, Simulation::kStep);
            (sim.player().state() == Player::State::GettingUp ? upFor : downFor) += Simulation::kStep;
        }
        const float dazed = sim.player().dazed();
        check(hard, "a truck-speed knock counts as a hard hit", hard ? 1 : 0);
        check(upFor > 1.6f && upFor < 4.5f, "hurt get-up: slow, hands and knees to standing (s)", upFor);
        check(dazed > 1.0f, "up, but dazed for a few seconds (s)", dazed);
        // He tries to sprint straight ahead: no sprint yet, and the line wanders.
        SimInput go;
        go.move = {0.0f, 1.0f};
        go.sprint = true;
        go.cameraYaw = std::atan2(ahead.x, -ahead.z);
        const glm::vec3 from = sim.player().feet();
        float fastest = 0.0f, wander = 0.0f;
        for (int k = 0; k < 60; ++k) {
            sim.update(go, Simulation::kStep);
            const glm::vec3 v = sim.player().velocity();
            fastest = std::max(fastest, glm::length(glm::vec2(v.x, v.z)));
            const glm::vec3 d = sim.player().feet() - from;
            wander = std::max(wander, std::abs(d.x * ahead.z - d.z * ahead.x));
        }
        check(fastest < 4.5f, "dazed: no sprinting off (m/s)", fastest);
        check(wander > 0.05f, "dazed: his line wanders off to the side (m)", wander);
        run(sim, idle, 4.0f);
        check(sim.player().dazed() == 0.0f, "his head clears", sim.player().dazed());
        sim.player().knockDown(-ahead * 3.0f + glm::vec3(0.0f, 1.0f, 0.0f));
        check(!sim.player().hardHit(), "a shove isn't a hard hit", sim.player().hardHit() ? 1 : 0);
        run(sim, idle, 6.0f);
        sim.dropPlayerAt(was.x, was.z, yaw, was.y + 0.2f); // back where the next scene expects him
        run(sim, idle, 1.0f);
    }

    // --- Knocked off his feet with a pistol out: he shoots back on the way down ---
    {
        run(sim, idle, 1.0f);
        SimInput arm;
        arm.combat.select = int(combat::WeaponId::Pistol);
        arm.combat.refillAmmo = true;
        sim.update(arm, Simulation::kStep);
        run(sim, idle, 1.5f);
        const glm::vec3 f = sim.player().feet();
        const float yaw = sim.player().yaw();
        const glm::vec3 ahead(std::sin(yaw), 0.0f, std::cos(yaw));
        SimInput hold;
        hold.combat.aim = true;
        hold.combat.cameraPos = f + glm::vec3(0.0f, 1.6f, 0.0f) - ahead * 3.0f;
        hold.combat.cameraDir = ahead;
        for (int i = 0; i < 30; ++i)
            sim.update(hold, Simulation::kStep);
        const int before = sim.combat().magazine(combat::WeaponId::Pistol);
        sim.player().knockDown(-ahead * 4.0f + glm::vec3(0.0f, 1.0f, 0.0f)); // shoved over backwards
        int firedDown = 0, upFrames = 0;
        for (int i = 0; i < 60 * 3; ++i) {
            SimInput in = hold;
            in.combat.fire = true;
            in.combat.firePressed = i % 12 == 0;
            sim.update(in, Simulation::kStep);
            if (sim.player().state() == Player::State::Ragdoll) {
                const int now = sim.combat().magazine(combat::WeaponId::Pistol);
                firedDown = before - now;
                using namespace redline::physics;
                const auto& b = sim.player().bones();
                const glm::vec3 arm = b[ForeArmR].rotation * glm::vec3(0.0f, -1.0f, 0.0f);
                const glm::vec3 to = glm::normalize(sim.combat().aimPoint() - b[UpperArmR].position);
                upFrames += glm::dot(arm, to) > 0.7f ? 1 : 0;
            }
        }
        check(firedDown >= 2, "knocked down with a pistol out, he shoots back (rounds)", firedDown);
        check(upFrames > 40, "his gun arm stays on them through the fall (frames)", upFrames);
        run(sim, idle, 6.0f);
        SimInput fists;
        fists.combat.select = int(combat::WeaponId::Fists);
        sim.update(fists, Simulation::kStep);
        run(sim, idle, 1.0f);
    }

    // --- Thrown off a bike: a foot catches on the pedal a moment ---
    {
        const Car* car = nearestParked(sim);
        const glm::vec3 was = sim.player().feet();
        const float wasYaw = sim.player().yaw();
        if (car) {
            const glm::vec3 side = car->current.rotation * glm::vec3(1, 0, 0);
            const glm::vec3 c = car->current.position;
            const glm::vec3 start = c + side * 14.0f;
            sim.dropPlayerAt(start.x, start.z, std::atan2(-side.x, -side.z), c.y + 3.0f);
            run(sim, idle, 1.0f);
            const float yaw = std::atan2(-side.x, -side.z);
            bikes::Bike* b = sim.bikes().spawn(int(bikes::BikeModel::VelocitronAero), sim.player().feet() + glm::vec3(0.0f, 0.4f, 0.0f), yaw);
            sim.putPlayerOnBike(*b);
            sim.forceFootSnag = true;
            SimInput ride;
            ride.drive.throttle = 1.0f;
            ride.sprint = true;
            ride.cameraYaw = std::atan2(-side.x, side.z);
            bool thrown = false, caught = false, nanFree = true;
            float heldFor = 0.0f;
            for (int i = 0; i < 60 * 14 && !(thrown && !sim.player().footSnagged() && heldFor > 0.0f); ++i) {
                if (i == 150 && sim.playerBike())
                    sim.bikes().throwRider(*sim.playerBike(), 1.0f); // over the bars at ~5 m/s (as on hitting a kerb)
                sim.update(sim.playerBike() ? ride : idle, Simulation::kStep);
                thrown = thrown || (sim.playerBike() == nullptr && sim.player().state() == Player::State::Ragdoll);
                if (sim.player().footSnagged()) {
                    caught = true;
                    heldFor += Simulation::kStep;
                }
                nanFree = nanFree && !std::isnan(sim.player().feet().x);
                if (std::getenv("BIKE_DEBUG") && i % 30 == 0)
                    std::printf("    t %.1f bike %d speed %.1f at %.1f %.1f (car %.1f %.1f) state %d\n", i / 60.0f, sim.playerBike() != nullptr,
                                b ? sim.bikes().speed(*b) : 0.0f, sim.player().feet().x, sim.player().feet().z, c.x, c.z, int(sim.player().state()));
            }
            sim.forceFootSnag = false;
            check(thrown, "thrown off the bike at speed", thrown ? 1 : 0);
            check(caught && heldFor > 0.05f && heldFor < 0.8f, "a foot catches on the pedal a moment, then tears free (s)", heldFor);
            check(nanFree, "and the body stays whole", nanFree ? 1 : 0);
            run(sim, idle, 6.0f);
            sim.dropPlayerAt(was.x, was.z, wasYaw, was.y + 0.2f); // back where the next scene expects him
            run(sim, idle, 1.5f);
        }
    }

    // --- Blown up in a car: wasted, watch as long as you like, wake up at the hospital ---
    {
        sim.takeMessages();
        SimInput in;
        in.enterExit = true;
        sim.update(in, Simulation::kStep);
        run(sim, idle, 3.0f);
        const Car* car = sim.playerCar();
        check(car != nullptr, "Teo got in the car", car ? 1 : 0);
        if (car) {
            sim.blastAt(car->current.position + glm::vec3(0.0f, 0.5f, 0.0f), 9.0f, 16.0f);
            sim.update(idle, Simulation::kStep);
            check(sim.wasted(), "the car blew up with him in it: wasted", sim.health());
            run(sim, idle, 20.0f);
            check(sim.wasted() && sim.wastedWaiting(), "20 s later the game still waits on the aftermath", sim.wasted());
            check(sim.wastedFade() == 0.0f, "with the screen clear", sim.wastedFade());
            SimInput wake;
            wake.wakeUp = true;
            sim.update(wake, Simulation::kStep);
            float darkest = 0.0f;
            std::vector<std::string> said;
            for (int i = 0; i < 60 * 3; ++i) {
                sim.update(idle, Simulation::kStep);
                darkest = std::max(darkest, sim.wastedFade());
                for (std::string& m : sim.takeMessages())
                    said.push_back(std::move(m));
            }
            check(!sim.wasted() && saidAny(said, "Wasted: taken to"), "Space: he wakes up at the hospital", !sim.wasted());
            check(darkest > 0.9f, "through a fade to black", darkest);
            check(sim.health() > 99.0f, "patched up", sim.health());
        }
    }

    // --- A big blast at his feet ---
    {
        run(sim, idle, 3.0f);
        sim.blastAt(sim.player().feet() + glm::vec3(0.8f, 0.3f, 0.0f), 9.0f, 16.0f);
        sim.update(idle, Simulation::kStep);
        check(sim.wasted(), "a car blowing up next to him kills him too", sim.health());
        SimInput wake;
        wake.wakeUp = true;
        run(sim, idle, 5.0f);
        sim.update(wake, Simulation::kStep);
        run(sim, idle, 3.0f);
        check(!sim.wasted(), "and he wakes up again", !sim.wasted());
    }

    // --- Panic after gunshots fades ---
    {
        // Away from the burning wreck (people keep clear of a fire, rightly).
        sim.dropPlayerAt(home.x, home.z, 0.0f);
        run(sim, idle, 10.0f);
        sim.combat().give(combat::WeaponId::Pistol, 60);
        sim.combat().select(combat::WeaponId::Pistol);
        run(sim, idle, 1.0f);
        int peak = 0;
        for (int shot = 0; shot < 4; ++shot) {
            SimInput fire;
            fire.combat.aim = true;
            fire.combat.fire = fire.combat.firePressed = true;
            fire.combat.cameraPos = sim.player().feet() + glm::vec3(0.0f, 1.7f, 0.0f);
            fire.combat.cameraDir = glm::normalize(glm::vec3(0.3f, 1.0f, -0.2f)); // into the air
            sim.update(fire, Simulation::kStep);
            SimInput hold;
            hold.combat.aim = true;
            hold.combat.cameraPos = fire.combat.cameraPos;
            hold.combat.cameraDir = fire.combat.cameraDir;
            run(sim, hold, 0.6f);
            peak = std::max(peak, fleeingNear(sim, 80.0f));
        }
        sim.combat().select(combat::WeaponId::Fists);
        run(sim, idle, 3.0f);
        peak = std::max(peak, fleeingNear(sim, 80.0f));
        check(peak > 0, "shots fired: people run", peak);
        run(sim, idle, 25.0f);
        const int still = fleeingNear(sim, 80.0f);
        if (std::getenv("PLAYTEST_VERBOSE"))
            for (const auto& p : sim.pedestrians().people())
                if (p->state == Pedestrian::State::Fleeing && glm::length(p->position - sim.player().feet()) < 80.0f)
                    std::printf("    fleeing %u (%d %s): %.1f s since scared, %.0f m from threat, state time %.1f\n", p->id, int(p->pending.kind), p->pending.what.c_str(),
                                double(p->sinceScare), double(glm::length(p->position - p->threat)), double(p->stateTime));
        check(still <= peak / 5, "half a minute after the last shot they've calmed down (still running)", still);
    }

    // --- Stress-test reset: wrecks, props, police and the wanted level go, the streets refill ---
    {
        const glm::vec3 at = sim.player().feet();
        for (int i = 0; i < 6; ++i)
            sim.cars().spawn(i % int(sim.carModels().size()), uint32_t(i), at + glm::vec3(6.0f + float(i) * 5.0f, 2.0f, 6.0f), 0.0f);
        for (int i = 0; i < 10; ++i)
            sim.spawnProp(PropKind(i % int(PropKind::Count)), at + glm::vec3(-4.0f, 1.0f + float(i), 4.0f), 0.0f);
        sim.services().wanted().crime(3, at, 0.0f, {}, true);
        run(sim, idle, 1.0f);
        sim.blastAt(at + glm::vec3(10.0f, 0.5f, 6.0f), 9.0f, 1.0f);
        run(sim, idle, 1.0f);
        const size_t carsBefore = sim.cars().cars().size(), propsBefore = sim.props().size();
        const int starsBefore = sim.services().wanted().stars();
        const glm::vec3 was = sim.player().feet();
        sim.resetAfterStressTest();
        check(sim.props().empty() && propsBefore > 0, "reset: props gone (were)", double(propsBefore));
        check(sim.cars().cars().empty() && carsBefore > 0, "reset: cars and wrecks gone (were)", double(carsBefore));
        check(sim.services().wanted().stars() == 0 && starsBefore > 0, "reset: wanted level cleared (was)", starsBefore);
        check(glm::length(glm::vec2(sim.player().feet().x - was.x, sim.player().feet().z - was.z)) < 1.0f, "reset: Teo stays where he was (m)",
              glm::length(glm::vec2(sim.player().feet().x - was.x, sim.player().feet().z - was.z)));
        run(sim, idle, 6.0f);
        check(!sim.pedestrians().people().empty(), "reset: people walk the streets again", double(sim.pedestrians().people().size()));
        check(!sim.cars().cars().empty(), "reset: parked cars and traffic come back", double(sim.cars().cars().size()));
        check(sim.health() > 99.0f, "reset: Teo healthy", sim.health());
    }

    return g_failures == 0 ? 0 : 1;
}
