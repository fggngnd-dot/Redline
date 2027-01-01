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
#include "vehicles/SeatFit.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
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
    {
        // (Where his hips should be: on the seat's hip point, moved as Occupants::fitSeat sits him into that cabin.)
        const CarModelData& md = sim.carModels()[size_t(car->model)];
        phys::HumanoidPose sat = Occupants::driving(0.0f, 0.0f);
        Occupants::fitSeat(sim.player().rig(), sat, md, 0);
        Occupants::gripWheel(sim.player().rig(), sat, md, md.driverSeat, 0.0f);
        r.seatError = glm::length(sim.player().bones()[phys::Pelvis].position - (sim.seatPosition(*car) + car->current.rotation * sat.pelvisOffset));
    }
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

    {
        // Every modelled steering wheel: the driving pose's hands reach its rim (the pose alone never looked at the
        // wheel, so on most cars the hands sat below the rim or through it; the L90 loader showed it plainest), with
        // him sat into the seat as its cabin shapes it (Occupants::fitSeat): his head under the roof lining wherever
        // the cabin has room for a 1.78 m driver at all, and his back to a reclined seat's back.
        const auto& rig = sim.player().rig();
        const auto& cat = carCatalogue();
        {
            // Nobody rides on a bus's front door step (the 12-29 playtest: a rider sat where Teo gets on).
            int buses = 0, onStep = 0;
            for (size_t i = 0; i < cat.size() && i < sim.carModels().size(); ++i) {
                if (!cat[i].transitBus && cat[i].livery != Livery::SchoolBus)
                    continue;
                ++buses;
                for (size_t k = 1; k < sim.carModels()[i].seats.size(); ++k)
                    if (std::abs(sim.carModels()[i].seats[k].z - sim.carModels()[i].driverSeat.z) < 0.6f)
                        ++onStep;
            }
            check(buses > 0 && onStep == 0, "no rider beside a bus driver, on the front door's step (seats there)", double(onStep));
        }
        float worst = 0.0f, worstHead = 0.0f, worstGap = 0.0f, worstHips = 0.0f;
        int wheels = 0, measured = 0, tooLow = 0, reclined = 0, tooFar = 0;
        std::string seatsToRedraw; // (for the cars thread: what each seat wants so it fits him)
        std::string liftedNames;
        int liftedFull = 0, topTooHigh = 0;
        for (size_t i = 0; i < cat.size() && i < sim.carModels().size(); ++i) {
            const CarModelData& md = sim.carModels()[i];
            if (md.astride.on || md.seats.empty())
                continue;
            const SeatFit& fit = seatFitOf(md, 0);
            float room = 0.0f; // (the most headroom over the hips above his head: from 20 cm behind them to 10 in front)
            for (float dz : {-0.2f, -0.1f, 0.0f, 0.1f})
                room = std::max(room, fit.liningAt(dz));
            // His back stays on the seat, so a wheel set further off than straight arms reach leaves the hands short of it
            // (a driver would move the seat forward): those cars' seats want moving (listed), the rest are held to the rim.
            bool far = false;
            for (float steer : {0.0f, -1.0f, 1.0f}) {
                phys::HumanoidPose pose = Occupants::driving(steer, 0.0f);
                Occupants::fitSeat(rig, pose, md, 0);
                const float miss = Occupants::gripWheel(rig, pose, md, md.driverSeat, steer);
                if (steer == 0.0f && miss > 0.005f) { // (straight ahead, his hands not on the rim: the seat wants moving)
                    far = true;
                    ++tooFar;
                }
                if (far)
                    continue;
                if (miss > 0.02f)
                    std::printf("    (%s %s: a hand %.3f m short of the rim, steer %.0f)\n", cat[i].make.c_str(), cat[i].model.c_str(), miss, steer);
                worst = std::max(worst, miss);
            }
            phys::HumanoidPose pose = Occupants::driving(0.0f, 0.0f);
            const float over = Occupants::fitSeat(rig, pose, md, 0);
            const Occupants::SeatFitReport report = Occupants::lastSeatFit;
            const float miss = Occupants::gripWheel(rig, pose, md, md.driverSeat, 0.0f);
            if (fit.measured) {
                ++measured;
                // Sat on the cushion, not lifted off it by something over his thighs (the wheel's lower rim, read as seat
                // before 1-1: the Seraph, C86 and S1 drivers floated 12 cm up).
                float topHigh = -1.0f;
                for (float t : fit.seatTop)
                    topHigh = std::max(topHigh, t);
                if (topHigh > 0.18f || pose.pelvisOffset.y > 0.119f)
                    liftedNames += "    (" + cat[i].make + " " + cat[i].model + ": lifted " + std::to_string(int(pose.pelvisOffset.y * 100.0f + 0.5f)) + " cm, seat top up to " + std::to_string(int(topHigh * 100.0f)) + " cm)\n";
                liftedFull += pose.pelvisOffset.y > 0.119f ? 1 : 0;
                topTooHigh += topHigh > 0.18f ? 1 : 0;
                if (std::getenv("BOARDING_ALL"))
                    std::printf("    [%s %s] lift %.3f, seat top %.3f %.3f %.3f %.3f, head over %.3f, slouch %.3f\n", cat[i].make.c_str(), cat[i].model.c_str(), double(pose.pelvisOffset.y),
                                double(fit.seatTop[0]), double(fit.seatTop[1]), double(fit.seatTop[2]), double(fit.seatTop[3]), double(over), double(report.slouch));
                // A 1.78 m driver's hair is about 0.85 m over his hip joints sat upright. Real cars give about 0.95 m from
                // the seat's hip point to the lining (SAE J1100 H61, effective headroom); under 0.90 the cabin is too low
                // for him upright, and he fits as far as lying back (to 45 degrees) and bowing his head go: the rest is
                // the seat's to give (lower).
                const bool low = room > 0.0f && room < 0.90f;
                tooLow += low && over > 0.01f ? 1 : 0;
                if (over > 0.01f && !low)
                    worstHead = std::max(worstHead, over);
                if (over > 0.01f || far || report.bladeGap < -0.03f) {
                    char line[320];
                    std::snprintf(line, sizeof line, "    (%s %s: lining %d cm over the hips; seat back %.0f deg, he lies at %.0f; hips %.0f cm behind the hip point, %.0f forward of the crease; head %.0f cm into the lining; hands %.0f cm short)\n",
                                  cat[i].make.c_str(), cat[i].model.c_str(), int(room * 100.0f), double(report.backDegrees), double(report.torsoDegrees), double(report.hipsBack * 100.0f), double(report.slouch * 100.0f),
                                  double(std::max(over, 0.0f) * 100.0f), double(miss * 100.0f));
                    seatsToRedraw += line;
                }
                // His back on the seat: the shoulder blades on the backrest (a gap: he isn't against it) and the back of the
                // pelvis in the crease.
                if (fit.backDegrees >= 15.0f) {
                    ++reclined;
                    worstGap = std::max(worstGap, report.bladeGap);
                    if (report.bladeGap > 0.03f)
                        std::printf("    (%s %s: shoulders %.2f m off the seat back)\n", cat[i].make.c_str(), cat[i].model.c_str(), report.bladeGap);
                }
                std::array<phys::BoneTransform, phys::BoneCount> w{};
                rig.poseToWorld(pose, md.driverSeat - rig.restJoint(phys::Pelvis), glm::quat(1, 0, 0, 0), w);
                const glm::vec3 back = w[phys::Pelvis].position + w[phys::Pelvis].rotation * glm::vec3(0.0f, 0.02f, -0.10f) * (rig.height() / 1.78f);
                const float hipsGap = (back.z - md.driverSeat.z) - fit.backAt(std::max(back.y - md.driverSeat.y, 0.0f));
                const float outOfCrease = hipsGap - report.slouch; // (a slouch for headroom slides them forward on purpose)
                if (outOfCrease > 0.03f)
                    std::printf("    (%s %s: hips %.2f m out of the seat's crease)\n", cat[i].make.c_str(), cat[i].model.c_str(), hipsGap);
                worstHips = std::max(worstHips, outOfCrease);
            }
            glm::vec3 pivot, axis;
            float degrees;
            wheels += Occupants::steeringOf(md, pivot, axis, degrees) ? 1 : 0;
        }
        std::printf("  Seats the cars thread redraws so he fits (lower, laid back, or nearer the wheel):\n%s", seatsToRedraw.c_str());
        std::printf("  Drivers lifted the full 12 cm off the cushion, or over a seat top read higher than a cushion stands:\n%s", liftedNames.c_str());
        {
            // Dead at the wheel of a blown-up car (New Year playtest): slumped, the hands off the rim, the chin down.
            float nearestRim = 1e9f, chin = 0.0f;
            int dead = 0;
            for (size_t i = 0; i < cat.size() && i < sim.carModels().size() && dead < 20; ++i) {
                const CarModelData& md = sim.carModels()[i];
                if (md.astride.on || md.seats.empty() || !seatFitOf(md, 0).measured)
                    continue;
                glm::vec3 pivot, axis;
                float deg = 0.0f;
                if (!Occupants::steeringOf(md, pivot, axis, deg))
                    continue;
                phys::HumanoidPose pose = Occupants::deadInSeat(uint64_t(i) * 7919u);
                Occupants::fitSeat(rig, pose, md, 0);
                std::array<phys::BoneTransform, phys::BoneCount> w{};
                rig.poseToWorld(pose, md.driverSeat - rig.restJoint(phys::Pelvis), glm::quat(1, 0, 0, 0), w);
                for (int b : {int(phys::ForeArmL), int(phys::ForeArmR)}) {
                    const glm::vec3 hand = w[size_t(b)].position + w[size_t(b)].rotation * glm::vec3(0.0f, -0.27f * rig.scale(), 0.0f);
                    nearestRim = std::min(nearestRim, std::abs(glm::length(hand - pivot) - 0.18f));
                }
                const glm::vec3 fwd = w[size_t(phys::Head)].rotation * glm::vec3(0, 0, 1);
                chin += fwd.y;
                ++dead;
            }
            chin /= float(std::max(dead, 1));
            std::printf("    %d drivers dead at the wheel: nearest hand %.2f m off the rim, face pointing %.2f down\n", dead, double(nearestRim), double(-chin));
            check(dead > 0 && nearestRim > 0.06f, "dead at the wheel, the hands have fallen off the rim (m, nearest)", nearestRim);
            check(dead > 0 && chin < -0.35f, "...and the chin is down on the chest (the face's forward, y)", chin);
        }
        if (!std::getenv("REDLINE_OLD_SEAT_TOP"))
            check(topTooHigh == 0, "the seat under the driver is read off the cushion, not the wheel rim over his thighs (seats)", float(topTooHigh));
        std::printf("  %d modelled steering wheels; %d cabins measured, %d too low for a 1.78 m driver upright, %d reclined seats, %d wheels out of "
                    "his reach with his back on the seat\n", wheels, measured, tooLow, reclined, tooFar);
        check(worst < 0.03f, "hands on the rim of every steering wheel in his reach, turned either way (m short, worst)", worst);
        check(worstHead <= 0.01f, "his head under the lining of every cabin with room for him (m into it, worst)", worstHead);
        check(reclined == 0 || worstGap < 0.03f, "his shoulders on a reclined seat's back (m off it, worst)", worstGap);
        check(measured == 0 || worstHips < 0.03f, "his hips in the seat's crease (m out of it, worst)", worstHips);
    }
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
    if (g_failures)
        std::printf("%d boarding check(s) FAILED\n", g_failures);
    else
        std::printf("All boarding checks passed\n");
    return g_failures ? 1 : 0;
}
