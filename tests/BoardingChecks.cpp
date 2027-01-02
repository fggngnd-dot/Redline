// Headless checks of getting into a car and out of it (CarBoarding.cpp), against vvslov's reference
// footage (in about 2 s: the door opened while walking up, a duck and a leg in, sat and shut; out
// in about 2 s) and the 12-26 playtest (the car backed up before it was started; Teo popped in):
//
//   * F at the driver's door: the door swings open, he goes down into the seat over about 2 s and
//     the door is pulled shut; no jump of his body anywhere on the way;
//   * the car doesn't move while he's getting in, whatever pedals are held;
//   * then he is at the wheel, his hips where the seat is;
//   * F again, stopped: the door opens, he climbs out over under 2 s and stands beside the car,
//     on his feet, the door swinging shut;
//   * the same in a high cab (a truck) and a semi tractor;
//   * thrown out at speed it's still at once.
//
// Run RedlineBoardingChecks; non-zero exit if any check failed.

#include "CarModels.h"
#include "Cars.h"
#include "Player.h"
#include "Simulation.h"
#include "World.h"
#include "vehicles/Occupants.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyInterface.h>

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <thread>
#include <functional>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>

using namespace sandbox;
namespace phys = redline::physics;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what, double value)
{
    std::printf("  [%s] %s (%.3f)\n", ok ? " ok " : "FAIL", what.c_str(), value);
    if (!ok)
        ++g_failures;
}

using Want = std::function<bool(const CarDesign&, const CarModelData&)>;
int findModel(const Simulation& sim, const Want& want)
{
    const auto& cat = carCatalogue();
    for (size_t i = 0; i < cat.size() && i < sim.carModels().size(); ++i)
        if (!cat[i].hidden && !sim.carModels()[i].astride.on && want(cat[i], sim.carModels()[i]))
            return int(i);
    return -1;
}

struct Trip {
    float inSeconds = 99.0f, outSeconds = 99.0f;
    float biggestJump = 0.0f;   // m the pelvis moved in one step, getting in or out
    float carMoved = 99.0f;     // m the car rolled while he was getting in
    float doorOpenIn = 0.0f;    // most open the door got on the way in
    float doorAfterIn = 1.0f;   // how open it is once he's sat
    float seatError = 99.0f;    // m from his hips to the seat, sat
    float standHeight = 0.0f;   // his pelvis over his feet, out
    float outFromCar = 0.0f;    // m from the car's side line to his feet, out
    bool inCar = false, out = false;
};

Trip trip(Simulation& sim, int model, const char* name)
{
    Trip r;
    const glm::vec3 me = sim.player().feet();
    const float yaw = sim.player().yaw();
    const glm::vec3 fwd(std::sin(yaw), 0.0f, std::cos(yaw));
    const glm::vec3 right(-fwd.z, 0.0f, fwd.x);
    const CarModelData& md = sim.carModels()[size_t(model)];
    // Parked beside him, pointing the way he faces, its driver's door at his shoulder.
    const glm::vec3 carAt = me - right * (std::abs(md.driverDoor.x) * (md.driverDoor.x > 0.0f ? 1.0f : -1.0f)) - fwd * md.driverDoor.z;
    Car* car = sim.spawnCar(model, 3, carAt, yaw);
    if (!car) {
        check(false, std::string(name) + ": spawned", 0.0);
        return r;
    }
    const uint32_t id = car->id;
    for (int i = 0; i < 60; ++i)
        sim.update({}, Simulation::kStep);
    for (int i = 0; i < 60; ++i)
        sim.update({}, Simulation::kStep);
    const glm::vec3 settled = car->current.position;
    for (int i = 0; i < 60; ++i)
        sim.update({}, Simulation::kStep);
    const glm::vec3 parked = car->current.position;
    std::printf("    (parked %.2f m from him; it moved %.3f m in the last second on its own)\n", glm::length(parked - sim.player().feet()),
                glm::length(parked - settled));
    SimInput press;
    press.enterExit = true;
    sim.update(press, Simulation::kStep);
    r.inCar = sim.playerCar() && sim.playerCar()->id == id;
    if (!r.inCar)
        std::printf("    (F didn't put him in it: %s, he is %s)\n", sim.playerCar() ? "in another" : "in none",
                    sim.player().state() == Player::State::OnFoot ? "on foot" : "not on foot");
    SimInput hold; // someone holding the pedals while he climbs in
    hold.drive.throttle = 1.0f;
    hold.drive.brake = 0.0f;
    glm::vec3 last = sim.player().bones()[phys::Pelvis].position;
    float t = 0.0f;
    while (sim.boarding() && t < 5.0f) {
        sim.update(t > 0.5f ? hold : SimInput{}, Simulation::kStep);
        t += Simulation::kStep;
        const glm::vec3 p = sim.player().bones()[phys::Pelvis].position;
        const float j = glm::length(p - last) - glm::length(car->vehicle->state().velocity) * Simulation::kStep;
        if (j > 0.08f)
            std::printf("    (in: a %.3f m step at %.2f s)\n", j, t);
        r.biggestJump = std::max(r.biggestJump, j);
        last = p;
        r.doorOpenIn = std::max(r.doorOpenIn, std::max(car->door[0], car->door[1]));
    }
    r.inSeconds = t;
    r.carMoved = glm::length(car->current.position - parked);
    for (int i = 0; i < 30; ++i)
        sim.update({}, Simulation::kStep);
    r.doorAfterIn = std::max(car->door[0], car->door[1]);
    r.seatError = glm::length(sim.player().bones()[phys::Pelvis].position - sim.seatPosition(*car));
    // And out again.
    sim.update(press, Simulation::kStep);
    last = sim.player().bones()[phys::Pelvis].position;
    t = 0.0f;
    while (sim.boarding() && t < 5.0f) {
        sim.update({}, Simulation::kStep);
        t += Simulation::kStep;
        const glm::vec3 p = sim.player().bones()[phys::Pelvis].position;
        if (glm::length(p - last) > 0.08f)
            std::printf("    (out: a %.3f m step at %.2f s: %.3f %.3f %.3f)\n", glm::length(p - last), t, p.x - last.x, p.y - last.y, p.z - last.z);
        r.biggestJump = std::max(r.biggestJump, glm::length(p - last));
        last = p;
    }
    r.outSeconds = t;
    for (int i = 0; i < 6; ++i) { // the first steps on his feet (no pop at the hand-over)
        sim.update({}, Simulation::kStep);
        const glm::vec3 p = sim.player().bones()[phys::Pelvis].position;
        if (glm::length(p - last) > 0.08f)
            {
                const glm::vec3 l = glm::inverse(car->current.rotation) * (p - last);
                std::printf("    (on his feet: a %.3f m step, step %d: car frame %.3f %.3f %.3f)\n", glm::length(p - last), i, l.x, l.y, l.z);
            }
        r.biggestJump = std::max(r.biggestJump, glm::length(p - last));
        last = p;
    }
    r.out = !sim.playerCar() && sim.player().state() == Player::State::OnFoot;
    r.standHeight = sim.player().bones()[phys::Pelvis].position.y - sim.player().feet().y;
    const glm::vec3 side = car->current.rotation * glm::vec3(1, 0, 0);
    r.outFromCar = std::abs(glm::dot(sim.player().feet() - car->current.position, side));
    std::printf("  %s: in %.2f s, out %.2f s, biggest step %.3f m, car rolled %.3f m, door %.2f then %.2f, hips %.3f m from the seat, "
                "stood %.2f m tall at the hips %.2f m out from the middle\n",
                name, r.inSeconds, r.outSeconds, r.biggestJump, r.carMoved, r.doorOpenIn, r.doorAfterIn, r.seatError, r.standHeight, r.outFromCar);
    return r;
}

} // namespace

int main()
{
    WorldSettings settings;
    auto world = std::make_shared<const World>(settings);
    Simulation::deterministic = true;
    Simulation sim(world);
    sim.animatedBoarding = true;
    sim.fightEnabled = false; // (F near a passer-by grabs them instead)
    for (int i = 0; i < 180; ++i)
        sim.update({}, Simulation::kStep);

    struct Kind {
        const char* name;
        Want want;
        float maxIn; // s from F (a step or two up to the door counts: about 2 s once there)
    };
    const Kind kinds[] = {
        {"a car", [](const CarDesign& d, const CarModelData& m) { return d.style == BodyStyle::Sedan && !m.tractor; }, 2.6f},
        {"a pickup", [](const CarDesign& d, const CarModelData& m) { return d.style == BodyStyle::Pickup && !m.tractor; }, 2.6f},
        {"a semi tractor", [](const CarDesign&, const CarModelData& m) { return m.tractor; }, 2.6f},
    };
    for (const Kind& k : kinds) {
        const int model = findModel(sim, k.want);
        std::printf("%s (model %d):\n", k.name, model);
        if (model < 0) {
            check(false, std::string(k.name) + ": one in the catalogue", 0.0);
            continue;
        }
        const Trip r = trip(sim, model, k.name);
        check(r.inCar, std::string(k.name) + ": F at the door: his car", r.inCar);
        check(r.inSeconds > 1.5f && r.inSeconds < k.maxIn, std::string(k.name) + ": getting in takes about 2 s", r.inSeconds);
        check(r.doorOpenIn > 0.6f, std::string(k.name) + ": the door swings open for him", r.doorOpenIn);
        check(r.doorAfterIn < 0.05f, std::string(k.name) + ": and is shut once he's sat", r.doorAfterIn);
        check(r.carMoved < 0.05f, std::string(k.name) + ": the car doesn't move while he gets in, pedals held or not", r.carMoved);
        check(r.seatError < 0.05f, std::string(k.name) + ": then his hips are in the seat", r.seatError);
        check(r.outSeconds > 1.2f && r.outSeconds < 2.0f, std::string(k.name) + ": getting out takes under 2 s", r.outSeconds);
        check(r.out, std::string(k.name) + ": then he's on his feet", r.out);
        check(r.standHeight > 0.8f, std::string(k.name) + ": standing up", r.standHeight);
        check(r.biggestJump < 0.12f, std::string(k.name) + ": no jump of his body on the way in or out", r.biggestJump);
        // Clear of the way for the next one.
        { const glm::vec3 f = sim.player().feet(); const float y = sim.player().yaw();
          sim.dropPlayerAt(f.x + std::sin(y) * 25.0f, f.z + std::cos(y) * 25.0f, y); }
        for (int i = 0; i < 30; ++i)
            sim.update({}, Simulation::kStep);
    }

    std::printf("Thrown out at speed:\n");
    {
        sim.animatedBoarding = true;
        const int model = findModel(sim, [](const CarDesign& d, const CarModelData&) { return d.style == BodyStyle::Sedan; });
        const glm::vec3 me = sim.player().feet();
        Car* car = sim.spawnCar(model, 5, me + glm::vec3(30.0f, 0.0f, 0.0f), 0.0f);
        sim.putPlayerInCar(*car);
        SimInput press;
        press.enterExit = true;
        sim.update(press, Simulation::kStep);
        check(sim.boarding(), "put at the wheel, stopped, F: he climbs out (not a jump to the kerb)", sim.boarding() ? 1.0 : 0.0);
        for (int i = 0; i < 300 && sim.boarding(); ++i)
            sim.update({}, Simulation::kStep);
        // Rolling at about 30 km/h (the 12-26 playtest: F in the semi threw him onto the floor): brakes, stops, climbs out.
        Car* again = sim.spawnCar(model, 5, sim.player().feet() + glm::vec3(0.0f, 0.0f, 40.0f), 0.0f);
        for (int i = 0; i < 60; ++i)
            sim.update({}, Simulation::kStep);
        sim.putPlayerInCar(*again);
        SimInput go;
        go.drive.throttle = 1.0f;
        for (int i = 0; i < 600 && glm::length(again->vehicle->state().velocity) < 8.5f; ++i)
            sim.update(go, Simulation::kStep);
        const float rolling = glm::length(again->vehicle->state().velocity);
        sim.update(press, Simulation::kStep);
        bool everDown = false;
        float t = 0.0f;
        for (; t < 10.0f && (sim.boarding() || sim.playerCar()); t += Simulation::kStep) {
            sim.update(go, Simulation::kStep); // (still on the throttle: the brake wins)
            everDown = everDown || sim.player().state() == Player::State::Ragdoll;
        }
        std::printf("    (rolling at %.1f m/s, F: out after %.1f s, car at %.2f m/s)\n", rolling, t, glm::length(again->vehicle->state().velocity));
        check(rolling > 7.0f && !everDown && !sim.playerCar() && sim.player().state() == Player::State::OnFoot,
              "rolling at 30 km/h, F: he brakes to a stop and climbs out on his feet (not thrown down)", everDown ? 0.0 : 1.0);
    }
    std::printf("The dev boost (dev menu \"Boost for cars\"):\n");
    {
        // A second from a standstill on the throttle, with and without the boost held: short, so the car
        // is off and rolling before it can reach anything in the street.
        const int model = findModel(sim, [](const CarDesign& d, const CarModelData& m) { return d.style == BodyStyle::Sedan && !m.tractor; });
        auto run = [&](bool boost) {
            Simulation fresh(world); // (a street of its own: nothing left over from the scenes above)
            for (int i = 0; i < 180; ++i)
                fresh.update({}, Simulation::kStep);
            fresh.spawnPlayerInCar(model, fresh.player().feet(), fresh.player().yaw());
            for (int i = 0; i < 30; ++i)
                fresh.update({}, Simulation::kStep);
            SimInput go; // (on the throttle: a car standing still holds itself on its brakes)
            go.drive.throttle = 1.0f;
            go.carBoost = boost;
            for (float t = 0.0f; t < 1.0f; t += Simulation::kStep)
                fresh.update(go, Simulation::kStep);
            return fresh.playerCar() && fresh.playerCar()->vehicle ? glm::length(fresh.playerCar()->vehicle->state().velocity) : -1.0f;
        };
        const float still = run(false), boosted = run(true);
        std::printf("    (after 1 s: %.2f m/s without, %.1f m/s with the boost held)\n", still, boosted);
        check(boosted > still + 4.0f, "the boost held shoves the car forward from a standstill", boosted);
    }
    // Thrown through the windscreen, again and again (12-31: Windows CI lost the road cruise check right after the
    // driver went out at 29.6 m/s; that was the check reading the car he'd left, but the game side gets its own test).
    std::printf("Thrown through the windscreen, five times over:\n");
    {
        const bool god = sim.godMode;
        sim.godMode = true; // (five crashes at 108 km/h would kill him: this is about the ragdoll and the car he leaves)
        const int model = findModel(sim, [](const CarDesign& d, const CarModelData&) { return d.style == BodyStyle::Sedan; });
        int thrown = 0, ragdolled = 0, gotUp = 0;
        bool sane = true;
        for (int round = 0; round < 5; ++round) {
            const glm::vec3 me = sim.player().feet();
            // (The street's collision first: on a loaded Windows runner it came in late, the car sank into the road
            // and the dead stop never threw him: round 2 of PR 445's checks, "still in", feet at -0.4.)
            const auto from = std::chrono::steady_clock::now();
            while (!sim.warmCollision(me + glm::vec3(0.0f, 0.0f, 12.0f), 40.0f) &&
                   std::chrono::steady_clock::now() - from < std::chrono::seconds(30))
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            Car* car = sim.spawnCar(model, 5, me + glm::vec3(0.0f, 0.0f, 12.0f), 0.0f);
            for (int i = 0; i < 30; ++i)
                sim.update({}, Simulation::kStep);
            sim.putPlayerInCar(*car);
            sim.update({}, Simulation::kStep);
            const glm::vec3 fwd = car->current.rotation * glm::vec3(0.0f, 0.0f, 1.0f);
            auto& bodies = sim.physics().bodies();
            for (int i = 0; i < 3; ++i) { // (at 108 km/h for a moment)
                bodies.SetLinearVelocity(car->vehicle->body(), JPH::Vec3(fwd.x * 30.0f, 0.0f, fwd.z * 30.0f));
                sim.update({}, Simulation::kStep);
            }
            bodies.SetLinearVelocity(car->vehicle->body(), JPH::Vec3(0.0f, 0.0f, 0.0f));
            sim.update({}, Simulation::kStep); // (stopped dead)
            thrown += sim.playerCar() == nullptr;
            bool down = false;
            for (float t = 0.0f; t < 30.0f; t += Simulation::kStep) {
                sim.update({}, Simulation::kStep);
                down = down || sim.player().state() == Player::State::Ragdoll;
                const glm::vec3 f = sim.player().feet();
                sane = sane && std::isfinite(f.x) && std::isfinite(f.y) && std::isfinite(f.z) && f.y > -40.0f;
                if (down && sim.player().state() == Player::State::OnFoot)
                    break;
            }
            ragdolled += down;
            gotUp += sim.player().state() == Player::State::OnFoot;
            std::printf("    round %d: %s, %s, state %d, feet at %.1f %.1f %.1f\n", round + 1, sim.playerCar() ? "still in" : "thrown out",
                        down ? "ragdolled" : "never ragdolled", int(sim.player().state()), sim.player().feet().x, sim.player().feet().y, sim.player().feet().z);
            if (sim.playerCar()) { // (move on whatever happened)
                SimInput out;
                out.enterExit = true;
                sim.update(out, Simulation::kStep);
                for (int i = 0; i < 300 && sim.boarding(); ++i)
                    sim.update({}, Simulation::kStep);
            }
            const glm::vec3 f = sim.player().feet();
            sim.dropPlayerAt(f.x + 20.0f, f.z, 0.0f, f.y + 2.5f); // (the street 20 m on, never a roof there: CI once put round 3 on one 86 m up)
            for (int i = 0; i < 30; ++i)
                sim.update({}, Simulation::kStep);
        }
        sim.godMode = god;
        check(thrown == 5, "a dead stop at 108 km/h throws him out every time (5 of 5)", thrown);
        check(ragdolled == 5, "and he goes limp every time", ragdolled);
        check(gotUp == 5, "and gets up again every time", gotUp);
        check(sane, "his body never leaves the world (no NaN, not under the map)", sane ? 1.0 : 0.0);
    }
    if (g_failures)
        std::printf("%d boarding check(s) FAILED\n", g_failures);
    else
        std::printf("All boarding checks passed\n");
    {
        // Dead in the seat of a blown-up car (New Year playtest: the driver of a burning wreck sat up with his hands
        // together on the wheel): slumped, the hands down off the wheel, the chin on the chest.
        const phys::HumanoidRig& rig = sim.player().rig();
        auto world = [&](const phys::HumanoidPose& pose) {
            std::array<phys::BoneTransform, phys::BoneCount> w{};
            rig.poseToWorld(pose, glm::vec3(0.0f), glm::quat(1, 0, 0, 0), w);
            return w;
        };
        const auto drive = world(Occupants::driving(0.0f, 0.0f));
        float drop = 1e9f, chin = 0.0f;
        for (uint64_t seed = 1; seed <= 20; ++seed) {
            const auto dead = world(Occupants::deadInSeat(seed * 7919u));
            for (int b : {int(phys::ForeArmL), int(phys::ForeArmR)}) {
                auto hand = [&](const std::array<phys::BoneTransform, phys::BoneCount>& w) {
                    return w[size_t(b)].position + w[size_t(b)].rotation * glm::vec3(0.0f, -0.27f * rig.scale(), 0.0f);
                };
                drop = std::min(drop, hand(drive).y - hand(dead).y);
            }
            chin += (dead[size_t(phys::Head)].rotation * glm::vec3(0, 0, 1)).y / 20.0f;
        }
        std::printf("dead in the seat (20 of them): hands at least %.2f m under the wheel hold, face pointing %.2f down\n", double(drop), double(-chin));
        check(drop > 0.08f, "dead in a blown-up car: the hands have fallen off the wheel (m lower, least)", drop);
        check(chin < -0.35f, "...and the chin is down on the chest (the face's forward, y)", chin);
    }
    return g_failures ? 1 : 0;
}
